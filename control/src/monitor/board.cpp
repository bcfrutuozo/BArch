#include "board.h"
#include "sys.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QJsonArray>
#include <QMap>
#include <QSet>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThread>
#ifdef Q_OS_WIN
#include "reportsettings.h"

#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrlQuery>
#endif

namespace monitor {

static constexpr int kKeep = 3600;
static const QString kFirst = "Favorites";

void Track::take(const Reading &r, double at, int keep) {
    last = r;
    low = count ? std::min(low, r.value) : r.value;
    top = count ? std::max(top, r.value) : r.value;
    sum += r.value;
    ++count;
    past.append({at, float(r.value)});
    if (past.size() > keep + 200) past.remove(0, past.size() - keep);          // seldom, for it moves them all
}
int Track::state() const {
    if (std::isnan(last.high) || last.kind == "rate") return 0;
    if (last.value >= last.high) return 2;
    const double near = last.kind == "temp" ? last.high - 7 : last.high * 0.93;
    return last.value >= near ? 1 : 0;
}
bool Track::crossed(double limit) {
    if (last.value <= limit) { if (over > 0 || last.value < limit - std::abs(limit) * 0.03) over = 0; return false; }
    if (over < 0) return false;
    if (++over < 3) return false;          // one alone is a spike
    over = -1;
    return true;
}
QVariantMap Track::said(double from, double to) const {
    double least = 0, most = 0, all = 0, begin = 0, end = 0;
    qint64 n = 0;
    for (auto i = std::lower_bound(past.begin(), past.end(), from, [](const auto &p, double at) { return p.first < at; }); i != past.end() && i->first <= to; ++i, ++n) {
        const double v = double(i->second);
        if (!n) { least = most = v; begin = i->first; }
        least = std::min(least, v); most = std::max(most, v); all += v; end = i->first;
    }
    return n ? QVariantMap{{"low", least}, {"top", most}, {"average", all / double(n)}, {"begin", begin}, {"end", end}} : QVariantMap();
}
QVariantList marksOf(const QJsonArray &events) {
    QMap<double, QJsonObject> l;          // in order, whatever order they came in
    for (const QJsonValue &v : events) { double t = v["ts"].toDouble(); while (l.contains(t)) t += 0.001; l[t] = v.toObject(); }
    QVariantList out;
    QHash<QString, QSet<QString>> open;          // a game opens more than one window
    QHash<QString, int> shut;          // where its end was written: it is not one if it comes back at once
    const auto put = [&](double t, const QString &label, bool bad = false) { out << QVariantMap{{"t", t}, {"label", label}, {"bad", bad}}; };
    for (auto i = l.cbegin(); i != l.cend(); ++i) {
        const QString e = i.value()["event"].toString();
        const QJsonObject d = i.value()["data"].toObject();
        if (e.startsWith("window.")) {
            const QString c = d["class"].toString(), title = d["title"].toString();
            if (!c.startsWith("steam_app_") || title.isEmpty()) continue;
            QSet<QString> &w = open[c];
            if (e == "window.open") {
                const bool first = w.isEmpty();
                w << d["address"].toString();
                if (!first) continue;
                if (const int at = shut.value(c, -1); at >= 0 && i.key() - out[at].toMap()["t"].toDouble() < 90) { out[at] = QVariant(); shut.remove(c); continue; }
                put(i.key(), title + " opened");
            } else if (e == "window.close" && w.remove(d["address"].toString()) && w.isEmpty()) { shut[c] = int(out.size()); put(i.key(), title + " closed"); }
        } else if (e == "ups.battery") put(i.key(), "the mains went out", true);
        else if (e == "ups.mains") put(i.key(), "the mains are back");
        else if (e == "boot") put(i.key(), "started");
        else if (e == "failure") put(i.key(), d["unit"].toString().section('.', 0, 0) + " failed", true);
    }
    out.removeIf([](const QVariant &v) { return !v.isValid(); });
    return out;
}
bool hasHistory(const QString &m) {
#ifdef Q_OS_WIN
    return m.startsWith("psu.") || m.startsWith("ups.") || QStringList{"gpu.clock", "gpu.mem_clock", "gpu.power", "gpu.temp", "gpu.util"}.contains(m);
#else
    return !m.isEmpty();
#endif
}
double fromMetric(const QString &metric, double v) { return metric.endsWith("_gb") ? v * 1073741824 : metric.endsWith("_mb") ? v * 1e6 : v; }
QString cell(const QString &t) { return t.contains(',') || t.contains('"') ? '"' + QString(t).replace('"', "\"\"") + '"' : t; }

Board::Board(QObject *parent) : QAbstractListModel(parent), m_feed("BArch Monitor", "all", 1000, this), m_thread(new QThread(this)), m_there(new QObject), m_timer(new QTimer(this)) {
    m_there->moveToThread(m_thread);
    connect(m_thread, &QThread::finished, m_there, &QObject::deleteLater);
    m_thread->setObjectName("sensors");
    m_thread->start();
    m_timer->setInterval(1000);
    connect(m_timer, &QTimer::timeout, this, &Board::ask);
    connect(&m_feed, &Feed::remembered, this, &Board::remembered);
    connect(&m_feed, &Feed::took, this, [this](const QList<Reading> &l, double at, const QString &slowed) { if (alone()) { m_timer->stop(); emit runningChanged(); } m_slowed = slowed; take(l, at); });
    connect(&m_feed, &Feed::lost, this, [this] { if (!alone()) { m_timer->start(); ask(); emit runningChanged(); } });          // it is seen even when the service is what is broken
}
Board::~Board() { *m_gone = true; m_feed.stop(); m_thread->quit(); m_thread->wait(); }

void Board::setRunning(bool on) {
    if (on == running()) return;
    m_on = on;
#ifdef Q_OS_WIN          // there is no service to ask: it reads by itself, and only while it is looked at
    if (on) { m_timer->start(); ask(); } else m_timer->stop();
    emit runningChanged();
    return;
#endif
    if (on) m_feed.start(m_seen > 0 ? std::min<double>(kKeep, double(QDateTime::currentSecsSinceEpoch()) - m_seen) : kKeep);          // what went by while nobody looked
    else { m_feed.stop(); m_timer->stop(); }
    emit runningChanged();
}
void Board::ask() {
    if (m_busy) return;
    m_busy = true;
    QMetaObject::invokeMethod(m_there, [this, gone = m_gone] {
        if (!m_sources) m_sources = std::make_shared<Sources>();          // it is waited for before the window goes, so `this` is there
        const QList<Reading> l = m_sources->read();
        QMetaObject::invokeMethod(qApp, [this, gone, l, slowed = m_sources->slowed()] { if (*gone) return; m_busy = false; if (!alone()) return; m_slowed = slowed; take(l, double(QDateTime::currentMSecsSinceEpoch()) / 1000); }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}
void Board::remembered(const Past &p) {
    for (auto i = p.cbegin(); i != p.cend(); ++i) {
        const auto t = m_all.find(i.key());
        if (t == m_all.end()) { m_before[i.key()] = i.value(); continue; }
        for (const auto &v : i.value()) if (t->past.isEmpty() || v.first > t->past.last().first) t->past << v;
    }
}
void Board::sum(const QList<Reading> &l) {
    QVariantMap m;
    QVariantList cores;
    double read = 0, write = 0, download = 0, upload = 0;
    for (const Reading &r : l) {
        if (r.device == "Threads") cores << r.value;
        else if (r.kind == "rate") { if (r.name == "Read") read += r.value; else if (r.name == "Written") write += r.value; else if (r.name == "Received") download += r.value; else if (r.name == "Sent") upload += r.value; }
        else if (r.key() == "Processor/All of it/load") m["cpu"] = r.value;
        else if (r.metric == "cpu.temp") m["temp"] = r.value;
        else if (r.key() == "Memory/Used/data") { m["memory"] = r.value; m["memoryAll"] = r.high; }
        else if (r.key() == "Memory/Swap used/data") m["swap"] = r.value;
        else if (r.metric == "gpu.util") { m["gpu"] = r.value; m["gpuName"] = r.device; }
        else if (r.metric == "gpu.temp") m["gpuTemp"] = r.value;
        else if (r.metric == "gpu.power") m["watts"] = r.value;
    }
    m["cores"] = cores; m["read"] = read; m["write"] = write; m["download"] = download; m["upload"] = upload;
    m_machine = m;
    for (const auto &[n, v] : {std::pair{"read", read}, std::pair{"write", write}, std::pair{"download", download}, std::pair{"upload", upload}}) { QVariantList o = m_flows[n].toList(); o << v; while (o.size() > 90) o.removeFirst(); m_flows[n] = o; }
}
void Board::take(const QList<Reading> &l, double at) {
    m_seen = at;
    // only what holds it back at work: at rest it is always at some limit
    if (const bool held = m_slowed.contains("power") || m_slowed.contains("heat") || m_slowed.contains("hot"); held && m_machine["gpu"].toDouble() > 50) {
        if (m_held.isEmpty() || at - m_held.last().toMap()["until"].toDouble() > 60) { m_held << QVariantMap{{"t", at}, {"label", "graphics card " + m_slowed}, {"bad", true}, {"until", at}}; emit marksChanged(); }
        else { QVariantMap m = m_held.last().toMap(); m["until"] = at; m_held.last() = m; }
    }
    sum(l);
    if (m_since == 0) m_since = at;
    QStringList order, devices;
    order.reserve(l.size());
    for (const Reading &r : l) {
        const QString key = r.key();
        if (order.isEmpty() || devices.last() != r.device) if (!devices.contains(r.device)) devices << r.device;
        order << key;
        Track &t = m_all[key];
        if (!t.count && t.past.isEmpty()) t.past = m_before.take(key);
        t.take(r, at, kKeep);
        if (const auto limit = m_limits.constFind(key); limit != m_limits.cend() && t.crossed(limit->toDouble())) emit crossed(r.device + ", " + r.name, r.kind, r.value, limit->toDouble());
    }
    if (m_file.isOpen()) write(at);
    const bool same = order == m_order;
    m_order = order;
    if (devices != m_devices) { m_devices = devices; emit devicesChanged(); }
    if (same && !m_rows.isEmpty()) emit dataChanged(index(0), index(int(m_rows.size()) - 1)); else arrange();
    emit changed();
}
void Board::arrange() {
    QList<Row> rows;
    const QStringList words = m_filter.simplified().split(' ', Qt::SkipEmptyParts);
    if (words.isEmpty()) {
        QList<Row> kept;
        for (const QString &k : std::as_const(m_first)) if (m_order.contains(k)) kept << Row{k, false};
        if (!kept.isEmpty()) { rows << Row{kFirst, true}; if (!m_closed.contains(kFirst)) rows += kept; }
    }
    for (const QString &d : std::as_const(m_devices)) {
        QList<Row> mine;
        for (const QString &k : std::as_const(m_order)) {
            const Track &t = m_all[k];
            if (t.last.device != d) continue;
            const QString text = d + ' ' + t.last.name + ' ' + t.last.kind;
            if (std::all_of(words.begin(), words.end(), [&](const QString &w) { return text.contains(w, Qt::CaseInsensitive); })) mine << Row{k, false};
        }
        if (mine.isEmpty()) continue;
        rows << Row{d, true};
        if (!m_closed.contains(d) || !words.isEmpty()) rows += mine;
    }
    beginResetModel();
    m_rows = rows;
    endResetModel();
    emit changed();
}
QVariantMap Board::map(const Track &t) const {
    const QString key = t.last.key();
    return {{"head", false}, {"key", key}, {"device", t.last.device}, {"name", t.last.name}, {"kind", t.last.kind}, {"value", t.last.value}, {"low", t.low}, {"top", t.top}, {"average", t.average()}, {"high", std::isnan(t.last.high) ? QVariant() : QVariant(t.last.high)}, {"state", t.state()}, {"limit", m_limits.value(key)}};
}
QVariant Board::data(const QModelIndex &i, int) const {
    const Row &r = m_rows[i.row()];
    if (!r.head) return map(*m_all.constFind(r.key));
    int worst = 0;
    for (const QString &k : m_order) if (const Track &t = *m_all.constFind(k); r.key == kFirst ? m_first.contains(k) : t.last.device == r.key) worst = std::max(worst, t.state());
    return QVariantMap{{"head", true}, {"key", ""}, {"device", r.key}, {"state", worst}, {"closed", m_closed.contains(r.key) && m_filter.isEmpty()}};
}
int Board::hot() const { return int(std::count_if(m_order.begin(), m_order.end(), [this](const QString &k) { const Track &t = *m_all.constFind(k); return t.state() == 2 && t.last.kind != "load" && t.last.kind != "data"; })); }
QVariantMap Board::at(const QString &key) const { const auto t = m_all.constFind(key); return t == m_all.cend() ? QVariantMap() : map(*t); }
QVariantList Board::of(const QString &device) const { QVariantList l; for (const QString &k : m_order) if (const Track &t = *m_all.constFind(k); t.last.device == device) l << map(t); return l; }
QVariantList Board::past(const QString &key, double seconds) const {
    QVariantList l;
    const auto t = m_all.constFind(key);
    if (t == m_all.cend() || t->past.isEmpty()) return l;
    return between(key, t->past.last().first - seconds, t->past.last().first);
}
QVariantList Board::between(const QString &key, double from, double to) const {
    QVariantList l;
    const auto t = m_all.constFind(key);
    if (t == m_all.cend()) return l;
    const auto begin = std::lower_bound(t->past.begin(), t->past.end(), from, [](const auto &p, double at) { return p.first < at; });
    const auto end = std::upper_bound(begin, t->past.end(), to, [](double at, const auto &p) { return at < p.first; });
    // no more points than a chart has pixels; of each handful the one that sticks out, so a spike is never lost
    const qsizetype n = end - begin, step = std::max<qsizetype>(1, n / 600);
    for (auto i = begin; i < end; i += std::min<qsizetype>(step, end - i)) {
        const auto j = std::max_element(i, i + std::min<qsizetype>(step, end - i), [](const auto &a, const auto &b) { return a.second < b.second; });
        QVariantMap m{{"t", j->first}, {"v", j->second}};
        if (step > 1) m["l"] = std::min_element(i, i + std::min<qsizetype>(step, end - i), [](const auto &a, const auto &b) { return a.second < b.second; })->second;
        l << m;
    }
    return l;
}
QVariantList Board::longer(const QString &key, double seconds) {
    const auto t = m_all.constFind(key);
    if (t == m_all.cend() || !hasHistory(t->last.metric)) return {};
    const QString metric = t->last.metric, id = key + '|' + QString::number(seconds);
    Longer &o = m_longer[id];
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (!o.busy && now - o.at > 60) {
        o.busy = true;
#ifdef Q_OS_WIN
        const auto conf = reportsettings::read();
        QUrl url(conf.url + "/api/series");
        QUrlQuery ask;
        for (const auto &[k, v] : {std::pair<QString, QString>{"source", conf.host}, {"metric", metric}, {"range", QString::number(int(seconds / 3600)) + "h"}, {"points", "400"}}) ask.addQueryItem(k, QString::fromLatin1(QUrl::toPercentEncoding(v)));
        url.setQuery(ask);
        QNetworkRequest request(url);
        request.setRawHeader("X-Barch-Token", conf.token.toUtf8());
        request.setTransferTimeout(10000);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);          // the token goes nowhere else
        if (!m_net) m_net = new QNetworkAccessManager(this);
        QNetworkReply *reply = m_net->get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply, id, metric] { reply->deleteLater(); heard(id, metric, reply->readAll()); });
#else
        kit::run(this, {"barch", "metrics", "series", metric, "--since", QString::number(int(seconds / 60)) + "m", "--points", "400", "--json"}, [this, id, metric](int, const QByteArray &out, const QByteArray &) { heard(id, metric, out); });
#endif
    }
    return o.points;
}
void Board::heard(const QString &id, const QString &metric, const QByteArray &answer) {
    Longer n;
    const QJsonObject all = QJsonDocument::fromJson(answer).object();
    const QJsonArray points = all["points"].toArray();
    double sum = 0;
    for (const QJsonValue &v : points) { const double x = fromMetric(metric, v["v"].toDouble()); sum += x; n.points << QVariantMap{{"t", v["t"].toDouble()}, {"v", x}}; }
    for (const QJsonValue &v : points) {
        const double least = fromMetric(metric, v["min"].toDouble()), most = fromMetric(metric, v["max"].toDouble());
        n.low = n.at ? std::min(n.low, least) : least; n.top = n.at ? std::max(n.top, most) : most; n.at = 1;
    }
    n.average = all.contains("avg") ? fromMetric(metric, all["avg"].toDouble()) : points.isEmpty() ? 0 : sum / double(points.size());          // the collector does not say it
    n.at = QDateTime::currentSecsSinceEpoch();
    m_longer[id] = n;
    emit longerCame();
}
QVariantMap Board::saidLonger(const QString &key, double seconds) const {
    const auto o = m_longer.constFind(key + '|' + QString::number(seconds));
    return o == m_longer.cend() || o->points.isEmpty() ? QVariantMap() : QVariantMap{{"low", o->low}, {"top", o->top}, {"average", o->average}};
}
QVariantMap Board::said(const QString &key, double from, double to) const { const auto t = m_all.constFind(key); return t == m_all.cend() ? QVariantMap() : t->said(from, to); }
QVariantList Board::values(const QString &key, int most) const {
    QVariantList l;
    const auto t = m_all.constFind(key);
    if (t != m_all.cend()) for (qsizetype i = std::max<qsizetype>(0, t->past.size() - most); i < t->past.size(); ++i) l << t->past[i].second;
    return l;
}
QVariantList Board::rows(const QVariantList &keys, double from, double to, int columns) const {
    QVariantList out;
    if (columns < 1 || to <= from) return out;
    for (const QVariant &row : keys) {
        QList<double> most(columns, -1);
        for (const QString &key : row.toStringList()) {
            const auto t = m_all.constFind(key);
            if (t == m_all.cend()) continue;
            for (auto i = std::lower_bound(t->past.begin(), t->past.end(), from, [](const auto &p, double at) { return p.first < at; }); i != t->past.end() && i->first <= to; ++i) { double &v = most[std::min(columns - 1, int((i->first - from) / (to - from) * columns))]; v = std::max(v, double(i->second)); }
        }
        // what was read seldom, before the window opened, holds until the next: a map with stripes says nothing
        const int hold = int(75 / ((to - from) / columns));
        for (int i = 1, since = 0; i < columns; ++i) { if (most[i] >= 0) since = 0; else if (++since <= hold) most[i] = most[i - 1]; }
        QVariantList l;
        for (const double v : std::as_const(most)) l << v;
        out << QVariant(l);
    }
    return out;
}
void Board::lookBack(double seconds) {
#ifndef Q_OS_WIN          // there nothing keeps them
    if (m_asking) return;
    m_asking = true;
    kit::run(this, {"barch", "events", "log", "600", "--since", QString::number(int(seconds / 60) + 1) + "m", "--json"}, [this](int, const QByteArray &out, const QByteArray &) {
        m_asking = false;
        const QVariantList l = marksOf(QJsonDocument::fromJson(out).object()["events"].toArray());
        if (l != m_events) { m_events = l; emit marksChanged(); }
    });
#else
    Q_UNUSED(seconds)
#endif
}
void Board::reset() { for (Track &t : m_all) t.forget(); m_since = double(QDateTime::currentMSecsSinceEpoch()) / 1000; if (!m_rows.isEmpty()) emit dataChanged(index(0), index(int(m_rows.size()) - 1)); emit changed(); }
void Board::fold(const QString &d) { QStringList c = m_closed; if (!c.removeAll(d)) c << d; setClosed(c); }

bool Board::startLog(const QString &folder) {
    stopLog();
    QDir().mkpath(folder);
    m_file.setFileName(folder + "/sensors " + QDateTime::currentDateTime().toString("yyyy-MM-dd HH-mm-ss") + ".csv");
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    m_columns = m_order;
    QStringList head{"time"};
    static const QHash<QString, QString> units{{"temp", "°C"}, {"fan", "rpm"}, {"volt", "V"}, {"amp", "A"}, {"watt", "W"}, {"clock", "MHz"}, {"load", "%"}, {"rate", "B/s"}, {"data", "B"}, {"count", "/s"}};
    for (const QString &k : std::as_const(m_columns)) { const Reading &r = m_all[k].last; head << cell(r.device + " " + r.name + " [" + units.value(r.kind) + "]"); }
    m_file.write((head.join(',') + '\n').toUtf8());
    emit logChanged();
    return true;
}
void Board::write(double at) {
    QStringList l{QDateTime::fromMSecsSinceEpoch(qint64(at * 1000)).toString("yyyy-MM-dd HH:mm:ss.zzz")};
    for (const QString &k : std::as_const(m_columns)) {
        const Track &t = m_all[k];
        l << (!t.past.isEmpty() && t.past.last().first == at ? QString::number(t.last.value, 'f', t.last.kind == "volt" || t.last.kind == "amp" ? 3 : 1) : QString());          // it said nothing this time
    }
    m_file.write((l.join(',') + '\n').toUtf8());
    m_file.flush();
}
void Board::stopLog() { if (m_file.isOpen()) { m_file.close(); emit logChanged(); } }

QString Board::text() const {
    QString out;
    static const QHash<QString, QString> units{{"temp", " °C"}, {"fan", " rpm"}, {"volt", " V"}, {"amp", " A"}, {"watt", " W"}, {"clock", " MHz"}, {"load", " %"}, {"rate", " MB/s"}, {"data", " GB"}, {"count", ""}};
    for (const QString &d : m_devices) {
        out += d + '\n';
        for (const QString &k : m_order) {
            const Track &t = *m_all.constFind(k);
            if (t.last.device != d) continue;
            const double by = t.last.kind == "rate" ? 1e6 : t.last.kind == "data" ? 1e9 : 1;
            const auto n = [&](double v) { return QString::number(v / by, 'f', t.last.kind == "volt" || t.last.kind == "amp" || by > 1 ? 2 : t.last.kind == "temp" || t.last.kind == "load" || t.last.kind == "watt" ? 1 : 0); };
            out += QString("  %1 %2  (from %3 to %4, %5 on average)\n").arg(t.last.name.leftJustified(34), (n(t.last.value) + units.value(t.last.kind)).leftJustified(14), n(t.low), n(t.top), n(t.average()));
        }
    }
    return out;
}

}  // namespace monitor

#include "board.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QThread>

namespace monitor {

static constexpr int kKeep = 3600;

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
QString cell(const QString &t) { return t.contains(',') || t.contains('"') ? '"' + QString(t).replace('"', "\"\"") + '"' : t; }

Board::Board(QObject *parent) : QAbstractListModel(parent), m_thread(new QThread(this)), m_there(new QObject), m_timer(new QTimer(this)) {
    m_there->moveToThread(m_thread);
    connect(m_thread, &QThread::finished, m_there, &QObject::deleteLater);
    m_thread->setObjectName("sensors");
    m_thread->start();
    m_timer->setInterval(1000);
    connect(m_timer, &QTimer::timeout, this, &Board::ask);
}
Board::~Board() { *m_gone = true; m_thread->quit(); m_thread->wait(); }

void Board::setRunning(bool on) {
    if (on == running()) return;
    if (on) { m_timer->start(); ask(); } else m_timer->stop();
    emit runningChanged();
}
void Board::ask() {
    if (m_busy) return;
    m_busy = true;
    QMetaObject::invokeMethod(m_there, [this, gone = m_gone] {
        if (!m_sources) m_sources = std::make_shared<Sources>();          // it is waited for before the window goes, so `this` is there
        const QList<Reading> l = m_sources->read();
        QMetaObject::invokeMethod(qApp, [this, gone, l, slowed = m_sources->slowed()] { if (*gone) return; m_slowed = slowed; take(l); }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}
void Board::take(const QList<Reading> &l) {
    m_busy = false;
    const double at = double(QDateTime::currentMSecsSinceEpoch()) / 1000;
    if (m_since == 0) m_since = at;
    QStringList order, devices;
    order.reserve(l.size());
    for (const Reading &r : l) {
        const QString key = r.key();
        if (order.isEmpty() || devices.last() != r.device) if (!devices.contains(r.device)) devices << r.device;
        order << key;
        Track &t = m_all[key];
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
    for (const QString &k : m_order) if (const Track &t = *m_all.constFind(k); t.last.device == r.key) worst = std::max(worst, t.state());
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
        l << QVariantMap{{"t", j->first}, {"v", j->second}};
    }
    return l;
}
QVariantMap Board::said(const QString &key, double from, double to) const { const auto t = m_all.constFind(key); return t == m_all.cend() ? QVariantMap() : t->said(from, to); }
QVariantList Board::values(const QString &key, int most) const {
    QVariantList l;
    const auto t = m_all.constFind(key);
    if (t != m_all.cend()) for (qsizetype i = std::max<qsizetype>(0, t->past.size() - most); i < t->past.size(); ++i) l << t->past[i].second;
    return l;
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

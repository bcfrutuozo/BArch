#include "feed.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>

namespace monitor {

QString sensorsSocket() {
    const QString given = qEnvironmentVariable("BARCH_SENSORS");
    return given.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/barch-sensors.sock" : given;
}

static double brief(double v) { return std::abs(v) < 1e6 ? double(qRound64(v * 1000)) / 1000 : double(qRound64(v)); }

QJsonObject names(const QList<Reading> &l) {
    QJsonArray a;
    for (const Reading &r : l) a << QJsonArray{r.device, r.name, r.kind, std::isnan(r.high) ? QJsonValue() : QJsonValue(brief(r.high)), r.metric};
    return {{"k", "names"}, {"names", a}};
}
QJsonObject now(const QList<Reading> &l, double at, const QString &slowed) {
    QJsonArray v;
    for (const Reading &r : l) v << brief(r.value);
    return {{"k", "now"}, {"at", at}, {"v", v}, {"slowed", slowed}};
}
QList<Reading> named(const QJsonObject &o) {
    QList<Reading> l;
    for (const QJsonValue &v : o["names"].toArray()) l << Reading{v[0].toString(), v[1].toString(), v[2].toString(), 0, v[3].toDouble(NAN), v[4].toString()};
    return l;
}
bool fill(QList<Reading> *l, const QJsonObject &o) {
    const QJsonArray v = o["v"].toArray();
    if (v.size() != l->size()) return false;
    for (qsizetype i = 0; i < v.size(); ++i) (*l)[i].value = v[i].toDouble();
    return true;
}
QJsonObject pastOf(const Past &p, double from) {
    QJsonObject of;
    for (auto i = p.cbegin(); i != p.cend(); ++i) {
        QJsonArray a;
        for (const auto &[t, v] : i.value()) if (t >= from) { a << brief(t); a << brief(double(v)); }
        if (!a.isEmpty()) of[i.key()] = a;
    }
    return {{"k", "past"}, {"of", of}};
}
Past parsePast(const QJsonObject &o) {
    Past p;
    const QJsonObject of = o["of"].toObject();
    for (auto i = of.begin(); i != of.end(); ++i) {
        const QJsonArray a = i.value().toArray();
        QList<QPair<double, float>> &l = p[i.key()];
        for (qsizetype k = 0; k + 1 < a.size(); k += 2) l.append({a[k].toDouble(), float(a[k + 1].toDouble())});
    }
    return p;
}
QJsonObject basic(const QList<Reading> &l, const QString &card, double at) {
    QJsonObject o{{"k", "basic"}, {"at", at}, {"card", card}};
    double rx = 0, tx = 0, link = 0, read = 0, written = 0, busy = -1;
    QString busiest;
    QJsonArray cards;
    for (const Reading &r : l) {
        const auto put = [&](const char *name, const char *high = nullptr) { o[QLatin1String(name)] = brief(r.value); if (high && !std::isnan(r.high)) o[QLatin1String(high)] = brief(r.high); };
        if (r.device == "Processor") { if (r.name == "All of it") put("cpu"); else if (r.name == "Busiest thread") put("cpu_top"); else if (r.metric == "cpu.temp") put("cpu_temp"); }
        else if (r.device == "Memory") { if (r.name == "Used") put("mem", "mem_all"); else if (r.name == "Swap used") put("swap", "swap_all"); }
        else if (r.device == card) {
            if (r.metric == "gpu.util") put("gpu"); else if (r.metric == "gpu.temp") put("gpu_temp"); else if (r.metric == "gpu.power") put("gpu_watts", "gpu_limit");
            else if (r.metric == "gpu.vram_gb") put("vram", "vram_all"); else if (r.metric == "gpu.clock") put("gpu_clock");
        } else if (r.name == "Time with work") { if (r.value > busy) { busy = r.value; busiest = r.device; }
        } else if (r.device == "Waiting") { if (r.name == "For a disk") put("disk_wait");
        } else if (r.kind == "rate" && r.name == "Read") read += r.value;
        else if (r.kind == "rate" && r.name == "Written") written += r.value;
        else if (r.device.startsWith("Network ") && r.kind == "rate") {
            if (r.name == "Received") { rx += r.value; cards << r.device.mid(8); if (!std::isnan(r.high)) link = std::max(link, r.high / 125000); } else tx += r.value;
        }
    }
    o["rx"] = brief(rx); o["tx"] = brief(tx); o["cards"] = cards; o["link"] = link;
    if (busy >= 0) { o["disk_read"] = brief(read); o["disk_write"] = brief(written); o["disk_busy"] = brief(busy); o["disk_busiest"] = busiest; }          // all of them together, and the one that has the most to do
    return o;
}
static QString hex(const std::vector<uint8_t> &v) { return QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(v.data()), qsizetype(v.size())).toHex()); }
static std::vector<uint8_t> bytes(const QJsonValue &v) { const QByteArray b = QByteArray::fromHex(v.toString().toLatin1()); return {b.begin(), b.end()}; }
QJsonObject rawOf(const psu::Raw &r, const std::vector<uint8_t> &config, const QString &error, double at) {
    if (!error.isEmpty()) return {{"k", "psu"}, {"at", at}, {"error", error}};
    return {{"k", "psu"}, {"at", at}, {"model", QString::fromStdString(r.model)}, {"telemetry", hex(r.telemetry)}, {"safeguard", hex(r.safeguard)}, {"flags", hex(r.flags)}, {"config", hex(config)}};
}
std::optional<psu::Raw> rawFrom(const QJsonObject &o) {
    if (o.contains("error") || o["telemetry"].toString().isEmpty()) return {};
    psu::Raw r;
    r.model = o["model"].toString().toStdString();
    r.telemetry = bytes(o["telemetry"]); r.safeguard = bytes(o["safeguard"]); r.flags = bytes(o["flags"]); r.config = bytes(o["config"]);
    return r;
}

// ---- the listener
Feed::Feed(QString as, QString want, int every, QObject *parent) : QObject(parent), m_socket(this), m_again(this), m_as(std::move(as)), m_want(std::move(want)), m_every(every) {
    m_again.setInterval(2000);
    connect(&m_again, &QTimer::timeout, this, [this] { if (m_on && m_socket.state() == QLocalSocket::UnconnectedState) m_socket.connectToServer(sensorsSocket()); });
    connect(&m_socket, &QLocalSocket::connected, this, &Feed::ask);
    connect(&m_socket, &QLocalSocket::readyRead, this, &Feed::hear);
    connect(&m_socket, &QLocalSocket::stateChanged, this, [this](QLocalSocket::LocalSocketState s) { if (s == QLocalSocket::UnconnectedState && m_on) emit lost(); });
}
void Feed::start(double past) {
    if (m_on) return;
    m_on = true;
    m_past = past;
    m_again.start();
    m_socket.connectToServer(sensorsSocket());
}
void Feed::stop() { m_on = false; m_again.stop(); m_socket.abort(); }
void Feed::setEvery(int ms) { if (ms == m_every) return; m_every = ms; m_past = 0; if (connected()) ask(); }
void Feed::ask() {
    m_socket.write(QJsonDocument(QJsonObject{{"as", m_as}, {"want", m_want}, {"every", m_every}, {"past", m_past}}).toJson(QJsonDocument::Compact) + '\n');
    m_past = 0;          // a service that came back does not bring again what is already here
}
void Feed::hear() {
    while (m_socket.canReadLine()) {
        const QJsonObject o = QJsonDocument::fromJson(m_socket.readLine()).object();
        const QString k = o["k"].toString();
        m_told = true;
        if (k == "names") m_list = named(o);
        else if (k == "now") { if (fill(&m_list, o)) emit took(m_list, o["at"].toDouble(), o["slowed"].toString()); }
        else if (k == "past") emit remembered(parsePast(o));
        else if (!k.isEmpty()) emit said(o);
        if (!m_on) return;          // whoever heard it wants no more
    }
}
bool Feed::wait(int ms) {
    QElapsedTimer t;
    t.start();
    m_told = false;
    if (!connected() && !m_socket.waitForConnected(ms)) return false;
    while (!m_told && t.elapsed() < ms && m_socket.waitForReadyRead(int(ms - t.elapsed()))) {}
    return m_told;
}

Live::Live(QString as, QString want, int every, QObject *parent) : QObject(parent), m_feed(std::move(as), std::move(want), every, this), m_idle(this), m_every(every) {
    m_idle.setSingleShot(true);
    m_idle.setInterval(every * 5);
    connect(&m_idle, &QTimer::timeout, &m_feed, &Feed::stop);
    connect(&m_feed, &Feed::said, this, [this](const QJsonObject &o) { m_last = o; m_at.start(); });
}
std::optional<QJsonObject> Live::now(int wait) {
    m_idle.start();
    if (!m_feed.on()) { m_at.invalidate(); m_feed.start(); if (wait) m_feed.wait(wait); }
    if (!m_at.isValid() || m_at.elapsed() > m_every * 3) return {};
    return m_last;
}

}  // namespace monitor

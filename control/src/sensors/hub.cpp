#include "hub.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>
#include <ctime>

namespace monitor {

static constexpr double kKept = 3600, kApart = 5;          // seconds
static constexpr int kFastest = 250, kSlowest = 60000;

static bool averaged(const QString &kind) { return kind == "load" || kind == "rate" || kind == "watt" || kind == "clock" || kind == "count"; }
void Sum::add(const QList<Reading> &l) {
    for (const Reading &r : l) if (averaged(r.kind)) { auto &s = m_sum[r.key()]; s.first += r.value; ++s.second; }
}
QList<Reading> Sum::take(const QList<Reading> &last) {
    QList<Reading> out = last;
    for (Reading &r : out) if (const auto s = m_sum.constFind(r.key()); s != m_sum.cend() && s->second > 1) r.value = s->first / s->second;
    m_sum.clear();
    return out;
}
void remember(Past *p, const QList<Reading> &l, double at, double seconds, double apart) {
    for (const Reading &r : l) {
        auto &past = (*p)[r.key()];
        if (!past.isEmpty() && at - past.last().first < apart && at >= past.last().first) continue;
        past.append({at, float(r.value)});
        if (past.first().first < at - seconds - 60) past.removeIf([&](const auto &v) { return v.first < at - seconds; });          // seldom, for it moves them all
    }
}
bool due(qint64 since, int every, int tick) { return since >= every - tick / 2; }

Hub::Hub(QObject *parent) : QObject(parent), m_server(this), m_timer(this), m_soon(this) {
    m_clock.start();
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    m_soon.setSingleShot(true);
    connect(&m_server, &QLocalServer::newConnection, this, &Hub::hello);
    connect(&m_timer, &QTimer::timeout, this, &Hub::look);
    connect(&m_soon, &QTimer::timeout, this, &Hub::look);
}
bool Hub::listen() {
    QLocalSocket there;
    there.connectToServer(sensorsSocket());
    if (there.waitForConnected(500)) return false;
    QLocalServer::removeServer(sensorsSocket());          // left by one that ended badly
    return m_server.listen(sensorsSocket());
}
void Hub::hello() {
    while (QLocalSocket *s = m_server.nextPendingConnection()) {
        connect(s, &QLocalSocket::readyRead, this, [this, s] { hear(s); });
        connect(s, &QLocalSocket::disconnected, this, [this, s] { m_clients.erase(s); s->deleteLater(); pace(); }, Qt::QueuedConnection);          // later: it may happen while they are being told
        hear(s);
    }
}
void Hub::hear(QLocalSocket *s) {
    if (!s->canReadLine() && s->bytesAvailable() > 4096) return s->abort();
    while (s->canReadLine()) {
        const QJsonObject o = QJsonDocument::fromJson(s->readLine()).object();
        const QString want = o["want"].toString();
        if (want == "who") { tell(s, who()); continue; }
        if (want != "all" && want != "basic" && want != "card" && want != "psu" && want != "some") { tell(s, {{"k", "error"}, {"error", "want: all, basic, card, psu, some (with keys) or who"}}); continue; }
        Client &c = m_clients[s];
        if (c.want == want && o["past"].toDouble() <= 0) { c.every = std::clamp(o["every"].toInt(1000), want == "psu" ? 1000 : kFastest, kSlowest); c.told = -1; }          // asked again: at once, and with the average since the last time
        else c = {o["as"].toString("?"), want, {}, std::clamp(o["every"].toInt(1000), want == "psu" ? 1000 : kFastest, kSlowest), -1, {}, {}, QDateTime::currentSecsSinceEpoch()};
        c.keys.clear();
        for (const QJsonValue &k : o["keys"].toArray()) if (c.keys.size() < 20) c.keys << k.toString();
        if (const double past = o["past"].toDouble(); past > 0) tell(s, pastOf(m_past, double(c.began) - past));
        pace();
        m_soon.start(int(std::max<qint64>(0, 250 - (m_clock.elapsed() - m_last))));          // at once, but not so close to the last look that a second's worth is guessed from nothing
    }
}
void Hub::pace() {
    if (m_clients.empty()) { m_timer.stop(); m_soon.stop(); return; }
    int least = kSlowest;
    for (const auto &[s, c] : m_clients) least = std::min(least, c.every);
    m_timer.setTimerType(least < 1000 ? Qt::PreciseTimer : Qt::CoarseTimer);
    if (!m_timer.isActive() || m_timer.interval() != least) m_timer.start(least);
}
void Hub::tell(QLocalSocket *s, const QJsonObject &o) {
    if (s->bytesToWrite() > 8 << 20) { qWarning("sensors: one that does not listen was let go"); QMetaObject::invokeMethod(s, [s] { s->abort(); }, Qt::QueuedConnection); return; }
    s->write(QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n');
}
void Hub::look() {
    const qint64 now = m_clock.elapsed();
    const int tick = m_timer.interval();
    const auto ready = [&](const Client &c) { return c.told < 0 || due(now - c.told, c.every, tick); };
    bool whole = false, any = false, power = false;
    for (const auto &[s, c] : m_clients) {
        if (c.want == "psu") { power |= ready(c); continue; }
        any = true;
        whole |= ready(c) && c.want != "basic";
    }
    const double at = double(QDateTime::currentMSecsSinceEpoch()) / 1000;
    if (power && now - m_psuAt >= 900) {          // someone looks at the power supply alone; its own limits seldom change
        const bool config = m_psuCount++ % 30 == 0 || m_config.empty();
        if (m_sources.readPsu(config) && config) m_config = m_sources.psuRaw().config;
        m_psuAt = now;
    }
    QList<Reading> l;
    if (any) {
        l = m_sources.read(whole);
        remember(&m_past, l, at, kKept, kApart);
        ++(whole ? m_whole : m_small);
    }
    m_last = m_clock.elapsed();
    for (auto &[s, c] : m_clients) {
        if (c.want != "psu") c.sum.add(l);
        if (!ready(c)) continue;
        c.told = now;
        if (c.want == "psu") { tell(s, rawOf(m_sources.psuRaw(), m_config, m_sources.psuError(), at)); continue; }
        const QList<Reading> mine = c.sum.take(l);
        if (c.want == "basic") { tell(s, monitor::basic(mine, m_sources.card(), at)); continue; }
        if (c.want == "card") { tell(s, cardOf(mine)); continue; }
        if (c.want == "some") {          // the sensors someone keeps in the bar
            QJsonObject v, high;
            for (const Reading &r : mine) if (const QString k = r.key(); c.keys.contains(k)) { v[k] = r.value; if (!std::isnan(r.high)) high[k] = r.high; }
            tell(s, {{"k", "some"}, {"v", v}, {"high", high}});
            continue;
        }
        const QJsonObject head = names(mine);
        if (const QByteArray b = QJsonDocument(head).toJson(QJsonDocument::Compact); b != c.names) { c.names = b; tell(s, head); }
        tell(s, monitor::now(mine, at, m_sources.slowed()));
        if (c.every >= 5000) tell(s, rawOf(m_sources.psuRaw(), m_config, m_sources.psuError(), at));          // who keeps the history judges the wires too
    }
}
// the card as nvidia-smi names it, for the page that was written for it
QJsonObject Hub::cardOf(const QList<Reading> &l) const {
    QJsonObject o = QJsonObject::fromVariantMap(m_sources.cardFacts());
    static const QHash<QString, QString> as{{"Core/load", "utilization.gpu"}, {"Memory controller/load", "utilization.memory"}, {"Temperature/temp", "temperature.gpu"}, {"Fan/load", "fan.speed"}, {"Fan 1/load", "fan.speed"},
        {"Core clock/clock", "clocks.gr"}, {"Memory clock/clock", "clocks.mem"}, {"Power/watt", "power.draw"}, {"Memory used/data", "memory.used"}, {"Video encoder/load", "utilization.encoder"}, {"Video decoder/load", "utilization.decoder"}};
    const QString card = m_sources.card();
    for (const Reading &r : l) {
        if (r.device != card) continue;
        const QString name = as.value(r.name + '/' + r.kind);
        if (name.isEmpty()) continue;
        o[name] = r.kind == "data" ? r.value / 1048576 : r.value;
        if (std::isnan(r.high)) continue;
        if (r.kind == "data") o["memory.total"] = r.high / 1048576;
        else if (r.kind == "watt") o["enforced.power.limit"] = r.high;
        else if (r.kind == "temp") o["temperature.gpu.tlimit"] = r.high - r.value;
    }
    o["k"] = "card";
    return o;
}
QJsonObject Hub::who() const {
    QJsonArray l;
    for (const auto &[s, c] : m_clients) l << QJsonObject{{"as", c.as}, {"want", c.want}, {"every", c.every}, {"since", double(c.began)}};
    return {{"k", "who"}, {"clients", l}, {"every", m_clients.empty() ? 0 : m_timer.interval()}, {"small", double(m_small)}, {"whole", double(m_whole)},
        {"cpu_s", double(std::clock()) / CLOCKS_PER_SEC}, {"up_s", double(m_clock.elapsed()) / 1000}, {"kept", int(m_past.size())}};
}

}  // namespace monitor

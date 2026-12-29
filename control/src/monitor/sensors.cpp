#include "sensors.h"
#include "gpu.h"

#include <QThread>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>


namespace monitor {

QHash<QString, Tick> parseTicks(const QByteArray &text) {
    static const QRegularExpression whole("^(nvme\\d+n\\d+|sd[a-z]+|mmcblk\\d+)$");
    QHash<QString, Tick> out;
    for (const QByteArray &l : text.split('\n')) {
        const QList<QByteArray> f = l.simplified().split(' ');
        if (f.size() < 13 || !whole.match(QString::fromLatin1(f[2])).hasMatch()) continue;
        out[QString::fromLatin1(f[2])] = {f[5].toULongLong() * 512, f[9].toULongLong() * 512, f[12].toULongLong()};
    }
    return out;
}
double parsePressure(const QByteArray &text) {
    const qsizetype at = text.indexOf("avg10=");
    return at < 0 ? NAN : text.mid(at + 6, text.indexOf(' ', at) - at - 6).toDouble();
}
QString throttled(quint64 r) {
    QStringList l;
    if (r & 0x4) l << "at its power limit";
    if (r & (0x20 | 0x40)) l << "too hot";
    if (r & 0x80) l << "the power supply asked it to slow down";
    if ((r & 0x8) && !(r & 0xC0)) l << "slowed down by the hardware";
    if (r & 0x2) l << "clocks set by hand";
    if (r & 0x400) l << "at its voltage limit";
    if (r & 0x1) l << "nothing to do";
    return l.join(", ");
}

// the names are agent/events.py's; a metric in _gb is in GiB, one in _mb in millions of bytes a second
QString metricOf(const Reading &r, const QString &card) {
    static const QHash<QString, QString> known{
        {"Processor/All of it/load", "cpu.pct"}, {"Processor/Tctl, what the fans follow/temp", "cpu.temp"}, {"Processor/Power/watt", "cpu.power"},
        {"Processor/Fastest core/clock", "cpu.clock_max"}, {"Processor/Average of the cores/clock", "cpu.clock"}, {"Memory/Used/data", "ram.used_gb"},
        {"Power supply/Given to the PC/watt", "psu.out_w"}, {"Power supply/Taken from the wall/watt", "psu.in_w"}, {"Power supply/Efficiency/load", "psu.eff"},
        {"Power supply/Temperature/temp", "psu.temp"}, {"Power supply/Fan/fan", "psu.fan"},
        {"Power supply/12 V/volt", "psu.12v.v"}, {"Power supply/12 V/amp", "psu.12v.a"}, {"Power supply/5 V/volt", "psu.5v.v"}, {"Power supply/5 V/amp", "psu.5v.a"},
        {"Power supply/3.3 V/volt", "psu.3v3.v"}, {"Power supply/3.3 V/amp", "psu.3v3.a"},
        {"UPS/Load/load", "ups.load.pct"}, {"UPS/From the wall/volt", "ups.mains.v"}, {"UPS/Battery/volt", "ups.battery.v"}, {"UPS/Battery charge/load", "ups.charge"}, {"UPS/Temperature/temp", "ups.temp"}};
    static const QHash<QString, QString> graphics{
        {"Temperature/temp", "gpu.temp"}, {"Memory temperature/temp", "gpu.mem_temp"}, {"Core/load", "gpu.util"}, {"Power/watt", "gpu.power"}, {"Core clock/clock", "gpu.clock"},
        {"Memory clock/clock", "gpu.mem_clock"}, {"Memory used/data", "gpu.vram_gb"}, {"Fan/load", "gpu.fan"}, {"Fan 1/load", "gpu.fan"}};
    if (!card.isEmpty() && r.device == card) return graphics.value(r.name + '/' + r.kind);
    if (r.device.startsWith("Graphics cable ")) {
        const QString at = "psu.c" + r.device.section(' ', -1) + '.';
        return r.name == "All of it" ? at + "watts" : r.name.startsWith("Wire ") ? at + 'p' + r.name.mid(5) : at + "spread";
    }
    return known.value(r.key());
}

QString Sources::card() const { return m_gpu->card ? m_gpu->name : QString(); }
QVariantMap Sources::cardFacts() const {
    QVariantMap m;
    if (!m_gpu->card) return m;
    unsigned v = 0;
    const auto put = [&](const char *key, bool ok) { if (ok) m[key] = v; };
    put("clocks.max.gr", m_gpu->of("nvmlDeviceGetMaxClockInfo", 0, &v));
    put("clocks.max.mem", m_gpu->of("nvmlDeviceGetMaxClockInfo", 2, &v));
    put("pcie.link.gen.current", m_gpu->one("nvmlDeviceGetCurrPcieLinkGeneration", &v));
    put("pcie.link.width.current", m_gpu->one("nvmlDeviceGetCurrPcieLinkWidth", &v));
    put("pcie.link.gen.max", m_gpu->one("nvmlDeviceGetMaxPcieLinkGeneration", &v));
    put("pcie.link.width.max", m_gpu->one("nvmlDeviceGetMaxPcieLinkWidth", &v));
    if (m_gpu->one("nvmlDeviceGetPerformanceState", &v)) m["pstate"] = "P" + QString::number(v);
    unsigned long long r = 0;
    if (const auto f = m_gpu->get<int (*)(void *, unsigned long long *)>("nvmlDeviceGetCurrentClocksEventReasons"); f && f(m_gpu->card, &r) == 0)
        for (const auto &[bit, n] : {std::pair{0x1, "gpu_idle"}, std::pair{0x4, "sw_power_cap"}, std::pair{0x8, "hw_slowdown"}, std::pair{0x20, "sw_thermal_slowdown"}, std::pair{0x40, "hw_thermal_slowdown"}, std::pair{0x80, "hw_power_brake_slowdown"}})
            m[QString("clocks_event_reasons.") + n] = r & quint64(bit) ? "Active" : "Not Active";
    return m;
}

QList<Reading> Sources::read(bool all, bool power) {
    QList<Reading> out;
    if (m_found.elapsed() > 20000) find();
    if (!m_clock.isValid() || (all && !m_slow.isValid())) { look(&out, all); out.clear(); QThread::msleep(120); }          // what is counted by the second needs two looks
    look(&out, all);
    const QString graphics = card();
    bool wired = false;          // the network's metric is of the first card that is up
    for (Reading &r : out) {
        if (r.metric.isEmpty()) r.metric = metricOf(r, graphics);
        if (r.device.startsWith("Network ") && r.kind == "rate" && !wired) { r.metric = r.name == "Received" ? "net.rx_mb" : "net.tx_mb"; wired = r.name == "Sent"; }
    }
    if (!all) return out;
    m_slowed = m_gpu->slowed();
    // ---- the power supply over its cable: every other second at most, and seldom when there is none
    if (power && (!m_psuClock.isValid() || m_psuClock.elapsed() >= (m_psuFails > 2 ? 60000 : 1900))) readPsu(false);
    for (Reading &r : m_psu) r.metric = metricOf(r, graphics);
    out += m_psu;
    // ---- the UPS: barch-ups.service (on Windows barch-reportd) asks it, and leaves the answer here
    QFile ups(QDir::homePath() + "/.local/state/barch/ups.json");
    const QJsonObject u = ups.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(ups.readAll()).object() : QJsonObject();
    if (u["ok"].toBool() && double(QDateTime::currentSecsSinceEpoch()) - u["at"].toDouble() < 90) {
        const QString d = "UPS";
        const auto say = [&](const char *key, const char *n, const char *kind, double high = NAN) { if (u[key].isDouble()) { out.append({d, n, kind, u[key].toDouble(), high}); out.last().metric = metricOf(out.last(), graphics); } };
        say("load_pct", "Load", "load", 90);
        say("mains_v", "From the wall", "volt");
        say("out_v", "To the PC", "volt");
        say("battery_v", "Battery", "volt");
        say("charge", "Battery charge", "load");
        say("temp", "Temperature", "temp");
    }
    return out;
}

bool Sources::readPsu(bool config) {
    m_psuClock.start();
    try {
        m_raw = psu::read(config);
        const psu::Snapshot p = psu::summarize(m_raw);
        const QString d = "Power supply";
        m_psu = {{d, "Given to the PC", "watt", p.outW}, {d, "Efficiency", "load", p.eff}, {d, "Temperature", "temp", p.temp, psu::kHotC}, {d, "Fan", "fan", double(p.fan)}};
        if (p.inW) m_psu.insert(1, {d, "Taken from the wall", "watt", *p.inW});
        for (const auto &[n, r] : {std::pair{"12 V", p.v12}, std::pair{"5 V", p.v5}, std::pair{"3.3 V", p.v33}}) { m_psu << Reading{d, n, "volt", r.volts} << Reading{d, n, "amp", r.amps}; }
        for (const auto &c : p.connectors) if (c.inUse) {
            const QString g = QString("Graphics cable %1").arg(c.n);
            m_psu << Reading{g, "All of it", "watt", c.watts};
            for (int i = 0; i < 6; ++i) m_psu << Reading{g, QString("Wire %1").arg(i + 1), "amp", c.pins[size_t(i)], psu::kPinRatingA};
            m_psu << Reading{g, "Between the hottest and the coolest wire", "amp", c.spread, psu::kUnevenA};
        }
        m_psuFails = 0;
        m_psuError.clear();
    } catch (const std::exception &e) {
        m_psuError = QString::fromUtf8(e.what());
        if (++m_psuFails > 2) m_psu.clear();
    }
    return m_psuError.isEmpty();
}

}  // namespace monitor

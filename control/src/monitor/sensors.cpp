#include "sensors.h"
#include "small.h"

#include <QThread>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <algorithm>
#include <dlfcn.h>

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

// ---- the graphics card
struct Sources::Gpu {
    struct Field { unsigned id, scope; long long at, latency; int type, status; union { double d; unsigned u; unsigned long l; unsigned long long ll; } value; };
    void *lib = nullptr, *card = nullptr;
    QString name;
    double limit = NAN;
    template <class F> F get(const char *n) const { return lib ? reinterpret_cast<F>(::dlsym(lib, n)) : nullptr; }
    Gpu() {
        lib = ::dlopen("libnvidia-ml.so.1", RTLD_NOW | RTLD_LOCAL);
        const auto init = get<int (*)()>("nvmlInit_v2");
        const auto handle = get<int (*)(unsigned, void **)>("nvmlDeviceGetHandleByIndex_v2");
        if (!init || !handle || init() != 0 || handle(0, &card) != 0) { card = nullptr; return; }
        char n[128]{};
        if (const auto f = get<int (*)(void *, char *, unsigned)>("nvmlDeviceGetName"); f && f(card, n, sizeof n) == 0) name = QString::fromUtf8(n).remove("NVIDIA ");
    }
    ~Gpu() { if (card) if (const auto f = get<int (*)()>("nvmlShutdown")) f(); if (lib) ::dlclose(lib); }
    bool one(const char *n, unsigned *v) const { const auto f = get<int (*)(void *, unsigned *)>(n); return f && f(card, v) == 0; }
    bool of(const char *n, int what, unsigned *v) const { const auto f = get<int (*)(void *, int, unsigned *)>(n); return f && f(card, what, v) == 0; }
    QString slowed() const { unsigned long long r = 0; const auto f = get<int (*)(void *, unsigned long long *)>("nvmlDeviceGetCurrentClocksEventReasons"); return card && f && f(card, &r) == 0 ? throttled(r) : QString(); }
    void read(QList<Reading> *out, bool all) {
        if (!card) return;
        const auto say = [&](const char *n, const char *kind, double v, double high = NAN) { out->append({name, n, kind, v, high}); };
        unsigned v = 0, w = 0, two[2]{};
        // this generation tells how far it is from its limit instead of the limit
        struct { unsigned version; int left; } margin{sizeof margin | 1u << 24, 0};
        const auto left = get<int (*)(void *, void *)>("nvmlDeviceGetMarginTemperature");
        const bool far = left && left(card, &margin) == 0;
        if (of("nvmlDeviceGetTemperature", 0, &v)) say("Temperature", "temp", v, far ? double(v) + margin.left : of("nvmlDeviceGetTemperatureThreshold", 3, &w) && w ? double(w) : NAN);
        Field f[2]{};
        f[0].id = 82; f[1].id = 186;          // the memory's temperature; the power now, not its average
        if (const auto g = get<int (*)(void *, int, Field *)>("nvmlDeviceGetFieldValues"); g && g(card, 2, f) == 0) if (f[0].status == 0 && f[0].value.u) say("Memory temperature", "temp", f[0].value.u);
        if (one("nvmlDeviceGetEnforcedPowerLimit", &v)) limit = v / 1000.0;
        if (f[1].status == 0 && f[1].value.u) say("Power", "watt", f[1].value.u / 1000.0, limit);
        else if (one("nvmlDeviceGetPowerUsage", &v)) say("Power", "watt", v / 1000.0, limit);
        if (one("nvmlDeviceGetUtilizationRates", two)) say("Core", "load", two[0]);
        unsigned long long memory[3]{};
        if (const auto g = get<int (*)(void *, unsigned long long *)>("nvmlDeviceGetMemoryInfo"); g && g(card, memory) == 0) say("Memory used", "data", double(memory[2]), double(memory[0]));
        if (of("nvmlDeviceGetClockInfo", 0, &v)) say("Core clock", "clock", v);
        if (!all) return;
        say("Memory controller", "load", two[1]);
        if (one("nvmlDeviceGetNumFans", &w)) for (unsigned i = 0; i < w; ++i) {
            struct { unsigned version, fan, rpm; } rpm{sizeof rpm | 1u << 24, i, 0};
            const QByteArray n = w > 1 ? "Fan " + QByteArray::number(i + 1) : QByteArray("Fan");
            if (const auto g = get<int (*)(void *, void *)>("nvmlDeviceGetFanSpeedRPM"); g && g(card, &rpm) == 0) say(n, "fan", rpm.rpm);
            if (const auto g = get<int (*)(void *, unsigned, unsigned *)>("nvmlDeviceGetFanSpeed_v2"); g && g(card, i, &v) == 0) say(n, "load", v);
        }
        for (const auto &[i, n] : {std::pair{2, "Memory clock"}, std::pair{3, "Video clock"}}) if (of("nvmlDeviceGetClockInfo", i, &v)) say(n, "clock", v);
        for (const auto &[what, n] : {std::pair{"nvmlDeviceGetEncoderUtilization", "Video encoder"}, std::pair{"nvmlDeviceGetDecoderUtilization", "Video decoder"}})
            if (const auto g = get<int (*)(void *, unsigned *, unsigned *)>(what); g && g(card, &v, &w) == 0) say(n, "load", v);
        if (of("nvmlDeviceGetPcieThroughput", 1, &v)) say("PCIe received", "rate", v * 1024.0);
        if (of("nvmlDeviceGetPcieThroughput", 0, &v)) say("PCIe sent", "rate", v * 1024.0);
    }
};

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

// ---- what is there to be read
Sources::Sources() : m_gpu(std::make_unique<Gpu>()) {
    const QString cpu = "/sys/devices/system/cpu/";
    QHash<QString, int> ccd;
    QSet<int> seen;
    const int n = line(cpu + "present").section('-', -1).toInt() + 1;
    for (int i = 0; i < n; ++i) {
        if (seen.contains(i)) continue;
        QList<int> threads;
        for (const QString &r : line(cpu + QString("cpu%1/topology/thread_siblings_list").arg(i)).split(',')) for (int t = r.section('-', 0, 0).toInt(); t <= r.section('-', -1).toInt(); ++t) { threads << t; seen << t; }
        const QString cache = line(cpu + QString("cpu%1/cache/index3/shared_cpu_list").arg(i));
        if (!ccd.contains(cache)) ccd.insert(cache, int(ccd.size()));
        m_ccd[int(m_cores.size())] = ccd[cache];
        m_cores << (threads.isEmpty() ? QList<int>{i} : threads);
    }
    find();
}
Sources::~Sources() = default;

// what may come and go while the service lives: a stick, a module loaded later, the graphics card's driver at the start
void Sources::find() {
    m_found.start();
    QStringList there;
    for (const char *d : {"/sys/class/hwmon", "/sys/block", "/sys/class/net"}) there += QDir(d).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    if (!m_gpu->card) m_gpu = std::make_unique<Gpu>();
    if (there == m_there) return;
    m_there = there;
    m_disks.clear(); m_removable.clear(); m_cards.clear(); m_chips.clear();
    for (const QString &d : QDir("/sys/block").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString model = line("/sys/block/" + d + "/device/model");
        if (model.isEmpty() || !line("/sys/block/" + d + "/size").toULongLong()) continue;
        m_disks[d] = model;
        if (line("/sys/block/" + d + "/removable") == "1") m_removable << d;
    }
    const QStringList models = m_disks.values();
    for (auto i = m_disks.begin(); i != m_disks.end(); ++i) if (models.count(i.value()) > 1) i.value() += " (" + i.key() + ')';          // two alike are two
    for (const QString &c : QDir("/sys/class/net").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) if (QFileInfo::exists("/sys/class/net/" + c + "/device")) m_cards[c] = "Network " + c;
    hwmon();
}

void Sources::hwmon() {
    static const QHash<QString, QPair<QString, double>> kinds{{"temp", {"temp", 1e-3}}, {"fan", {"fan", 1}}, {"in", {"volt", 1e-3}}, {"curr", {"amp", 1e-3}}, {"power", {"watt", 1e-6}}, {"freq", {"clock", 1e-6}}, {"humidity", {"load", 1e-3}}};
    static const QRegularExpression file("^(temp|fan|in|curr|power|freq|humidity)(\\d+)_(input|average)$");
    int chipset = 0;
    QStringList dirs = QDir("/sys/class/hwmon").entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    QHash<QString, QString> one;          // temp.<chip>: of two alike, the one agent/events.py takes when it reads them itself
    for (const QString &h : QDir("/sys/class/hwmon").entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Unsorted)) if (QFileInfo::exists("/sys/class/hwmon/" + h + "/temp1_input")) one[line("/sys/class/hwmon/" + h + "/name")] = h;
    std::sort(dirs.begin(), dirs.end(), [](const QString &a, const QString &b) { return a.mid(5).toInt() < b.mid(5).toInt(); });
    for (const QString &h : dirs) {
        const QString at = "/sys/class/hwmon/" + h + '/', chip = line(at + "name"), where = QFileInfo(at + "device").canonicalFilePath();
        QString device = chip, only;
        if (chip == "k10temp" || chip == "coretemp" || chip == "zenpower") device = "Processor";
        else if (chip == "nvme") for (auto i = m_disks.cbegin(); i != m_disks.cend(); ++i) { if (i.key().startsWith(where.section('/', -1) + 'n')) device = i.value(); }
        else if (chip == "spd5118" || chip == "jc42") {          // its address says the slot: 0x50 is the first
            const int slot = where.section('-', -1).toInt(nullptr, 16) - 0x50;
            device = "Memory"; only = QString("Module %1").arg(slot + 1);
        }
        else if (chip.startsWith("prom21")) { device = "Board"; only = QString("Chipset %1").arg(++chipset); }
        else if (chip.startsWith("nct6") || chip.startsWith("it8") || chip.startsWith("f718") || chip.contains("ec_sensors") || chip == "gigabyte_wmi" || chip == "acpitz") device = "Board";
        else {
            for (auto i = m_cards.cbegin(); i != m_cards.cend(); ++i) if (chip == i.key() || where == QFileInfo("/sys/class/net/" + i.key() + "/device").canonicalFilePath() || where.contains(QFileInfo("/sys/class/net/" + i.key() + "/device").canonicalFilePath() + '/')) device = i.value();
            if (chip == "drivetemp") for (auto i = m_disks.cbegin(); i != m_disks.cend(); ++i) if (QFileInfo("/sys/block/" + i.key() + "/device").canonicalFilePath() == where) device = i.value();
        }
        for (const QString &f : QDir(at).entryList(QDir::Files)) {
            const auto m = file.match(f);
            if (!m.hasMatch() || (m.captured(3) == "average" && QFileInfo::exists(at + m.captured(1) + m.captured(2) + "_input"))) continue;
            const QString stem = m.captured(1) + m.captured(2), label = line(at + stem + "_label");
            const auto kind = kinds[m.captured(1)];
            Chip c{device, !only.isEmpty() ? only : !label.isEmpty() ? label : m.captured(1) == "temp" ? "Temperature" : stem, at + f, kind.first, kind.second};
            if (c.name == "Tctl") c.name = "Tctl, what the fans follow";
            else if (c.name == "Composite") c.name = "Temperature";
            else if (c.name.startsWith("Tccd")) {          // the chiplet with the most cache is the games' one
                const int k = c.name.mid(4).toInt() - 1;
                double most = 0, mine = 0;
                for (int i = 0; i < m_cores.size(); ++i) { const double s = line(QString("/sys/devices/system/cpu/cpu%1/cache/index3/size").arg(m_cores[i][0])).remove('K').toDouble(); most = std::max(most, s); if (m_ccd[i] == k) mine = s; }
                c.name = QString("CCD %1").arg(k + 1) + (mine == most && mine > 65536 ? " (3D cache)" : "");
            } else if (!label.isEmpty()) c.name = QString(label).replace(" Temperature", "");
            for (const char *l : {"_max", "_crit"}) { const double v = line(at + stem + l).toDouble() * c.scale; if (std::isnan(c.high) && v > 1 && v < (c.kind == "temp" ? 150 : 1e9)) c.high = v; }
            if (device == "Processor" && std::isnan(c.high) && c.kind == "temp") c.high = 95;
            if (stem == "temp1" && one.value(chip) == h && device != "Processor") c.metric = "temp." + chip;
            if (device == "Board" && c.kind == "fan") c.metric = "fan." + stem.mid(3);
            if (device == "Board" && c.kind == "fan") c.name = "Fan " + stem.mid(3);
            m_chips << c;
        }
    }
    // the board's: temperatures, fans in order, voltages; and none with the name of another
    static const QStringList order{"temp", "fan", "volt"};
    static const QRegularExpression number("(\\d+)_[a-z]+$");
    const auto rank = [](const Chip &c) { const qsizetype i = order.indexOf(c.kind); return std::pair(i < 0 ? order.size() : i, c.kind == "temp" ? 0 : number.match(c.file).captured(1).toInt()); };
    std::stable_sort(m_chips.begin(), m_chips.end(), [&](const Chip &a, const Chip &b) { return a.device == "Board" && b.device == "Board" ? rank(a) < rank(b) : a.device != "Board" && b.device == "Board"; });
    QHash<QString, int> same;
    for (Chip &c : m_chips) if (const int n = ++same[c.device + '/' + c.name + '/' + c.kind]; n > 1) c.name += QString(" (%1)").arg(n);
}

void Sources::look(QList<Reading> *out, bool whole) {
    const auto since = [](QElapsedTimer &t) { return t.isValid() ? std::max(0.05, double(t.restart()) / 1000.0) : (t.start(), 0.0); };
    double s = since(m_clock);          // of what is being told: the slow ones are read less often
    const double often = s, slow = whole ? since(m_slow) : 0;
    const auto rate = [&s](quint64 now, quint64 was) { return s > 0 && was && now > was ? double(now - was) / s : 0.0; };
    const auto say = [&](const QString &d, const QString &n, const char *kind, double v, double high = NAN) { if (!std::isnan(v)) out->append({d, n, kind, v, high}); };
    const auto chips = [&](const auto &wanted) {
        for (const Chip &c : std::as_const(m_chips)) if (wanted(c)) {
            const QByteArray t = slurp(c.file.toLocal8Bit().constData()).trimmed();
            if (c.device == "Board" && c.kind == "fan") { if (t.toDouble() > 0) m_turned << c.name; else if (!m_turned.contains(c.name)) continue; }
            if (!t.isEmpty()) out->append({c.device, c.name, c.kind, t.toDouble() * c.scale, c.high, c.metric});          // one that sleeps does not answer
        }
    };

    // ---- the processor
    const QByteArray stat = slurp("/proc/stat");
    const QList<Cpu> cpu = parseCpu(stat);
    const auto busy = [&](int i) { const quint64 all = cpu[i].all - m_cpu.value(i).all; return m_cpu.size() == cpu.size() && all ? 100.0 * double(cpu[i].busy - m_cpu[i].busy) / double(all) : 0.0; };
    if (!cpu.isEmpty()) say("Processor", "All of it", "load", busy(0));
    double top = 0;
    for (int i = 1; i < cpu.size(); ++i) top = std::max(top, busy(i));
    if (cpu.size() > 1) say("Processor", "Busiest thread", "load", top);
    chips([&](const Chip &c) { return c.device == "Processor" && (whole || c.name.startsWith("Tctl")); });
    if (whole) {
        s = slow;
        // the counter of the energy it used is root's, unless a rule opened it
        if (const quint64 e = line("/sys/class/powercap/intel-rapl:0/energy_uj").toULongLong()) { if (m_energy && e > m_energy && s > 0) say("Processor", "Power", "watt", double(e - m_energy) / 1e6 / s); m_energy = e; }
        QList<double> clocks;
        double sum = 0, most = 0;
        for (const auto &c : std::as_const(m_cores)) {
            double best = 0;
            for (const int t : c) best = std::max(best, line(QString("/sys/devices/system/cpu/cpu%1/cpufreq/scaling_cur_freq").arg(t)).toDouble() / 1000);
            clocks << best; sum += best; most = std::max(most, best);
        }
        if (most > 0) { say("Processor", "Fastest core", "clock", most); say("Processor", "Average of the cores", "clock", sum / double(clocks.size())); }
        quint64 switches = 0, interrupts = 0;
        for (const QByteArray &l : stat.split('\n')) { if (l.startsWith("ctxt ")) switches = l.mid(5).toULongLong(); else if (l.startsWith("intr ")) interrupts = l.mid(5, l.indexOf(' ', 5) - 5).toULongLong(); }
        say("Processor", "Context switches a second", "count", rate(switches, m_switches));
        say("Processor", "Interrupts a second", "count", rate(interrupts, m_interrupts));
        m_switches = switches; m_interrupts = interrupts;
        if (most > 0) for (int i = 0; i < clocks.size(); ++i) say("Cores", QString("Core %1, CCD %2").arg(i).arg(m_ccd[i] + 1), "clock", clocks[i]);
        s = often;
        for (int i = 1; i < cpu.size(); ++i) say("Threads", QString("Thread %1").arg(i - 1), "load", busy(i));
    }
    m_cpu = cpu;

    // ---- memory, and what waits
    const auto mem = parseMem(slurp("/proc/meminfo"));
    const double all = double(mem["MemTotal"]);
    say("Memory", "Used", "data", all - double(mem["MemAvailable"]), all);
    if (whole) {
        say("Memory", "Files kept in it", "data", double(mem["Cached"] + mem["Buffers"]));
        say("Memory", "Still to be written", "data", double(mem["Dirty"] + mem["Writeback"]));
    }
    if (mem["SwapTotal"]) say("Memory", "Swap used", "data", double(mem["SwapTotal"] - mem["SwapFree"]), double(mem["SwapTotal"]));
    if (whole) {
        chips([](const Chip &c) { return c.device == "Memory"; });
        say("Waiting", "For the processor", "load", parsePressure(slurp("/proc/pressure/cpu")));
        say("Waiting", "For memory", "load", parsePressure(slurp("/proc/pressure/memory")));
    }
    say("Waiting", "For a disk", "load", parsePressure(slurp("/proc/pressure/io")));

    m_gpu->read(out, whole);
    QStringList names;

    // ---- disks and network
    if (whole) chips([](const Chip &c) { return c.device == "Board"; });
    {          // one file has them all, however many they are
        const auto ticks = parseTicks(slurp("/proc/diskstats"));
        names = m_disks.keys();
        names.sort();
        for (const QString &d : std::as_const(names)) {
            if (!ticks.contains(d)) continue;
            const Tick t = ticks[d], was = m_ticks.value(d);
            if (m_removable.contains(d) && !m_used.contains(d)) {          // a card reader or a stick in its port: once something is read or written
                if (!m_sticks.contains(d)) m_sticks[d] = t;
                if (t.read + t.write < m_sticks[d].read + m_sticks[d].write + (1 << 20)) continue;
                m_used << d;
            }
            const QString device = m_disks[d];
            if (whole) chips([&](const Chip &c) { return c.device == device; });
            say(device, "Read", "rate", rate(t.read, was.read));
            say(device, "Written", "rate", rate(t.write, was.write));
            say(device, "Time with work", "load", s > 0 && was.busy && t.busy >= was.busy ? std::min(100.0, double(t.busy - was.busy) / s / 10) : 0);
        }
        m_ticks = ticks;
    }
    names = m_cards.keys();
    names.sort();
    const QByteArray net = slurp("/proc/net/dev");
    for (const QString &c : std::as_const(names)) {
        if (line("/sys/class/net/" + c + "/operstate") != "up") continue;
        const Flow f = parseNet(net, {c}), was = m_net.value(c);
        const QString device = m_cards[c];
        if (whole) chips([&](const Chip &k) { return k.device == device; });
        const double link = line("/sys/class/net/" + c + "/speed").toDouble();
        say(device, "Received", "rate", rate(f.in, was.in), link > 0 ? link * 125000 : NAN);
        say(device, "Sent", "rate", rate(f.out, was.out), link > 0 ? link * 125000 : NAN);
        m_net[c] = f;
    }
    if (!whole) return;
    const QStringList mine = QStringList{"Processor", "Memory", "Board"} + m_disks.values() + m_cards.values();
    chips([&](const Chip &c) { return !mine.contains(c.device); });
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
    // ---- the UPS: barch-ups.service asks it, and leaves the answer here
    const QJsonObject u = QJsonDocument::fromJson(slurp((QDir::homePath() + "/.local/state/barch/ups.json").toLocal8Bit().constData())).object();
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

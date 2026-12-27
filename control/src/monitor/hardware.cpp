#include "hardware.h"
#include "background.h"
#include "small.h"
#include "sys.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <dlfcn.h>
#include <sys/utsname.h>

namespace monitor {

bool parseEdid(const QByteArray &e, Screen *s) {
    const auto b = [&](qsizetype i) { return i < e.size() ? int(quint8(e[i])) : 0; };
    if (e.size() < 128 || !e.startsWith(QByteArray("\x00\xff\xff\xff\xff\xff\xff\x00", 8))) return false;
    const int id = b(8) << 8 | b(9);
    QString three;
    for (const int by : {10, 5, 0}) three += QChar('A' - 1 + (id >> by & 31));
    static const QHash<QString, QString> makers{{"DEL", "Dell"}, {"SAM", "Samsung"}, {"GSM", "LG"}, {"AUS", "ASUS"}, {"ACI", "ASUS"}, {"ACR", "Acer"}, {"BNQ", "BenQ"}, {"AOC", "AOC"}, {"MSI", "MSI"}, {"GBT", "Gigabyte"}, {"HWP", "HP"}, {"LEN", "Lenovo"}, {"PHL", "Philips"}, {"SNY", "Sony"}, {"VSC", "ViewSonic"}};
    s->maker = makers.value(three, three);
    s->week = b(16) >= 1 && b(16) <= 53 ? b(16) : 0;
    s->year = 1990 + b(17);
    s->cmWide = b(21); s->cmHigh = b(22);
    if (b(20) & 0x80) { static const int depth[] = {0, 6, 8, 10, 12, 14, 16, 0}; s->bits = depth[b(20) >> 4 & 7]; }
    for (int at : {54, 72, 90, 108}) {
        if (const int clock = b(at) | b(at + 1) << 8) {          // a mode: the first is the screen's own
            if (s->wide) continue;
            s->wide = b(at + 2) | (b(at + 4) & 0xf0) << 4;
            s->high = b(at + 5) | (b(at + 7) & 0xf0) << 4;
            const int across = s->wide + (b(at + 3) | (b(at + 4) & 15) << 8), down = s->high + (b(at + 6) | (b(at + 7) & 15) << 8);
            if (across && down) s->hz = clock * 10000.0 / across / down;
            const double mm = b(at + 12) | (b(at + 14) & 0xf0) << 4, tall = b(at + 13) | (b(at + 14) & 15) << 8;
            if (mm > 0 && tall > 0) { s->cmWide = mm / 10; s->cmHigh = tall / 10; }
        } else if (b(at + 3) == 0xfc) s->name = QString::fromLatin1(e.mid(at + 5, 13)).section('\n', 0, 0).trimmed();
        else if (b(at + 3) == 0xfd) s->hz = std::max(s->hz, double(b(at + 6) + (b(at + 4) & 2 ? 255 : 0)));          // up to where it goes
    }
    for (qsizetype x = 128; x + 128 <= e.size(); x += 128) {
        if (b(x) != 2) continue;
        for (qsizetype i = x + 4; i < x + std::min(b(x + 2), 127);) {
            const int tag = b(i) >> 5, n = b(i) & 31;
            if (tag == 7 && b(i + 1) == 6 && n >= 3) {          // what it says of its HDR
                s->hdr = b(i + 2) & 4;
                const auto nits = [](int v) { return v ? 50 * std::pow(2, v / 32.0) : 0; };
                if (n >= 4) s->nits = nits(b(i + 4));
                if (n >= 5) s->fullNits = nits(b(i + 5));
                if (n >= 6) s->black = s->nits * std::pow(b(i + 6) / 255.0, 2) / 100;
            }
            i += n + 1;
        }
    }
    return true;
}
QString pcieSaid(const QString &speed, const QString &width) {
    static const QHash<QString, QString> gens{{"2.5", "1.0"}, {"5.0", "2.0"}, {"8.0", "3.0"}, {"16.0", "4.0"}, {"32.0", "5.0"}, {"64.0", "6.0"}};
    const QString gen = gens.value(speed.section(' ', 0, 0));
    return gen.isEmpty() || width.toInt() <= 0 || width.toInt() > 32 ? QString() : "PCIe " + gen + " x" + width;
}
QList<QVariantMap> parseModules(const QByteArray &udev) {
    QHash<int, QHash<QString, QString>> all;
    static const QRegularExpression rx("^E: MEMORY_DEVICE_(\\d+)_([A-Z_]+)=(.*)$");
    for (const QByteArray &l : udev.split('\n')) if (const auto m = rx.match(QString::fromUtf8(l)); m.hasMatch()) all[m.captured(1).toInt()][m.captured(2)] = m.captured(3);
    QList<int> n = all.keys();
    std::sort(n.begin(), n.end());
    QList<QVariantMap> out;
    for (const int i : std::as_const(n)) {
        const auto &d = all[i];
        const auto known = [&](const char *k) { const QString v = d.value(k); return v == "Unknown" || v == "Not Specified" ? QString() : v; };
        out << QVariantMap{{"slot", d.value("LOCATOR")}, {"bank", d.value("BANK_LOCATOR")}, {"size", d.value("SIZE").toDouble()}, {"type", known("TYPE")}, {"speed", d.value("SPEED_MTS").toInt()}, {"runs", d.value("CONFIGURED_SPEED_MTS").toInt()}, {"part", known("PART_NUMBER").trimmed()}, {"maker", known("MANUFACTURER")}, {"ranks", d.value("RANK").toInt()}, {"form", known("FORM_FACTOR")}};
    }
    return out;
}

static QByteArray ran(const QString &program, const QStringList &args) { QProcess p; p.start(program, args); return p.waitForFinished(6000) ? p.readAllStandardOutput() : QByteArray(); }
static QString glyph(uint c) { return QString::fromUcs4(reinterpret_cast<const char32_t *>(&c), 1); }

namespace {
struct Part {
    QVariantMap at;
    QVariantList rows;
    Part(const QString &title, uint icon, const QString &about = {}) : at{{"title", title}, {"icon", glyph(icon)}, {"about", about}} {}
    Part &row(const QString &k, const QString &v, const QString &bad = {}) { if (!v.trimmed().isEmpty()) rows << QVariantMap{{"k", k}, {"v", v.trimmed()}, {"bad", bad}}; return *this; }
    Part &head(const QString &t) { rows << QVariantMap{{"k", t}, {"v", ""}, {"head", true}}; return *this; }
};
struct Pci { QString at, kind, maker, name, driver, now, best; };
}

static QList<Pci> pci() {
    QList<Pci> out;
    for (const QByteArray &block : ran("lspci", {"-vmm", "-D", "-k"}).split('\0').value(0).replace("\n\n", QByteArray(1, '\0')).split('\0')) {
        Pci p;
        for (const QByteArray &l : block.split('\n')) {
            const QString k = QString::fromUtf8(l).section(":\t", 0, 0), v = QString::fromUtf8(l).section(":\t", 1);
            if (k == "Slot") p.at = v; else if (k == "Class") p.kind = v; else if (k == "Vendor") p.maker = v; else if (k == "Device") p.name = v; else if (k == "Driver") p.driver = v;
        }
        if (p.at.isEmpty()) continue;
        const QString d = "/sys/bus/pci/devices/" + p.at + '/';
        p.now = pcieSaid(line(d + "current_link_speed"), line(d + "current_link_width"));
        p.best = pcieSaid(line(d + "max_link_speed"), line(d + "max_link_width"));
        // what is inside the processor or the chipset is on no real lanes: what it says of them means nothing
        if (p.maker.contains("AMD") && (p.kind.startsWith("USB") || p.kind.startsWith("SATA") || p.kind.startsWith("Audio") || p.kind.startsWith("Encryption"))) p.now.clear();
        out << p;
    }
    return out;
}
static QString shorter(QString maker) {
    if (const auto m = QRegularExpression("\\[([^\\]]+)\\]$").match(maker); m.hasMatch()) return m.captured(1);
    return maker.remove(QRegularExpression(",? (Inc|Corp|Co|Ltd|Corporation|Technology|Semiconductor|Electronics|International)\\b\\.?,?", QRegularExpression::CaseInsensitiveOption)).simplified();
}
// the narrow or slow link, when it is not only asleep: the width does not shrink to save power as the speed does
static QString slow(const Pci &p) {
    const int now = p.now.section('x', -1).toInt(), best = p.best.section('x', -1).toInt();
    return now && best && now < best ? QString("It could use %1 lanes and has %2: the slot, or what shares its lanes").arg(best).arg(now) : QString();
}

QVariantList inventory() {
    QList<Part> out;
    const QString cpu = "/sys/devices/system/cpu/", dmi = "/sys/class/dmi/id/";
    const QList<Pci> cards = pci();

    // ---- the system
    {
        QHash<QString, QString> os;
        for (const QByteArray &l : slurp("/etc/os-release").split('\n')) os[QString::fromUtf8(l).section('=', 0, 0)] = QString::fromUtf8(l).section('=', 1).remove('"');
        utsname u{};
        ::uname(&u);
        Part p("System", 0xF0379, os["PRETTY_NAME"]);
        p.row("Distribution", os["PRETTY_NAME"]).row("Kernel", QString::fromUtf8(u.release)).row("Built", QString::fromUtf8(u.version));
        if (const QString v = QString::fromUtf8(ran("hyprctl", {"version"})).section('\n', 0, 0).section(" built", 0, 0); v.startsWith("Hyprland")) p.row("Desktop", v);
        p.row("Starts by", QFileInfo::exists("/sys/firmware/efi") ? "UEFI" : "BIOS");
        for (const QString &f : QDir("/sys/firmware/efi/efivars").entryList({"SecureBoot-*"}, QDir::Files)) { const QByteArray v = slurp(("/sys/firmware/efi/efivars/" + f).toLocal8Bit()); if (v.size() == 5) p.row("Secure Boot", v[4] ? "On" : "Off"); }
        if (const QString v = line("/sys/class/tpm/tpm0/tpm_version_major"); !v.isEmpty()) p.row("TPM", v + ".0");
        p.row("Kernel tainted by", line("/proc/sys/kernel/tainted") == "0" ? "Nothing" : QString::fromUtf8(ran("sh", {"-c", "cat /sys/module/*/taint 2>/dev/null | tr -d '\\n' | grep -q O && echo 'Modules from outside the kernel, such as NVIDIA’s'"})).trimmed());
        out << p;
    }
    // ---- the processor
    {
        QHash<QString, QString> f;
        for (const QByteArray &l : slurp("/proc/cpuinfo").split('\n')) { const QString k = QString::fromUtf8(l).section(':', 0, 0).trimmed(); if (!f.contains(k)) f[k] = QString::fromUtf8(l).section(':', 1).trimmed(); }
        const QString name = QString(f["model name"]).remove(QRegularExpression(" \\d+-Core Processor|\\(R\\)|\\(TM\\)"));
        Part p("Processor", 0xF061A, name);
        const int threads = line(cpu + "present").section('-', -1).toInt() + 1;
        p.row("Name", f["model name"]).row("Cores and threads", f["cpu cores"] + " cores, " + QString::number(threads) + " threads");
        p.row("Family, model, stepping", f["cpu family"] + ", " + f["model"] + ", " + f["stepping"]).row("Microcode", f["microcode"]);
        QStringList seen;
        QHash<QString, double> size;
        for (int i = 0; i < threads; ++i) { const QString c = cpu + QString("cpu%1/cache/index3/").arg(i), l = line(c + "shared_cpu_list"); if (!l.isEmpty() && !seen.contains(l)) { seen << l; size[l] = line(c + "size").remove('K').toDouble() / 1024; } }
        for (int i = 0; i < seen.size(); ++i) p.row(seen.size() > 1 ? QString("Chiplet %1").arg(i + 1) : "Third cache", QString("%1 MB of L3%2, threads %3").arg(size[seen[i]]).arg(size[seen[i]] >= 90 ? " (3D V-Cache)" : "", QString(seen[i]).replace(",", " and ")));
        p.row("First and second cache, each core", line(cpu + "cpu0/cache/index0/size").replace("K", " KB") + " of data, " + line(cpu + "cpu0/cache/index1/size").replace("K", " KB") + " of code, " + line(cpu + "cpu0/cache/index2/size").replace("K", " KB") + " of L2");
        const auto mhz = [&](const char *n) { return QString::number(std::round(line(cpu + "cpu0/cpufreq/" + n).toDouble() / 1000)) + " MHz"; };
        p.row("Clock", mhz("cpuinfo_min_freq") + " to " + mhz("cpuinfo_max_freq")).row("Driver of the clock", line(cpu + "cpu0/cpufreq/scaling_driver") + ", " + line(cpu + "cpu0/cpufreq/scaling_governor") + ", prefers " + line(cpu + "cpu0/cpufreq/energy_performance_preference"));
        QList<QPair<int, int>> rank;
        for (int i = 0; i < threads; ++i) if (const int r = line(cpu + QString("cpu%1/cpufreq/amd_pstate_prefcore_ranking").arg(i)).toInt(); r && line(cpu + QString("cpu%1/topology/thread_siblings_list").arg(i)).section(QRegularExpression("[,-]"), 0, 0).toInt() == i) rank << qMakePair(-r, i);
        std::sort(rank.begin(), rank.end());
        QStringList best;
        for (const auto &r : rank) best << QString::number(r.second);
        p.row("Its best cores, in order", best.join(", "));
        const QStringList flags = f["flags"].split(' ');
        QStringList can;
        for (const auto &[flag, said] : {std::pair{"sse4_2", "SSE4.2"}, {"avx2", "AVX2"}, {"avx512f", "AVX-512"}, {"avx512_vnni", "VNNI"}, {"aes", "AES"}, {"sha_ni", "SHA"}, {"svm", "AMD-V"}, {"vmx", "VT-x"}}) if (flags.contains(flag)) can << said;
        p.row("Can do", can.join(", "));
        QStringList open;
        const QString holes = cpu + "vulnerabilities/";
        for (const QString &h : QDir(holes).entryList(QDir::Files)) if (line(holes + h).startsWith("Vulnerable")) open << h;
        p.row("Known flaws", open.isEmpty() ? "None left open" : "Open: " + open.join(", "), open.isEmpty() ? "" : "The kernel has no cure in place for these");
        out << p;
    }
    // ---- memory
    {
        const QList<QVariantMap> l = parseModules(ran("udevadm", {"info", "/sys/devices/virtual/dmi/id"}));
        double all = 0;
        QString type;
        for (const auto &m : l) { all += m["size"].toDouble(); if (!m["type"].toString().isEmpty()) type = m["type"].toString(); }
        Part p("Memory", 0xF035B, all > 0 ? QString("%1 GB of %2").arg(all / 1073741824.0).arg(type) : QString());
        for (const auto &m : l) {
            if (m["size"].toDouble() <= 0) { p.row(m["slot"].toString(), "Empty"); continue; }
            const int runs = m["runs"].toInt(), speed = m["speed"].toInt();
            p.row(m["slot"].toString(), QString("%1 GB, %2, %3 MT/s%4").arg(m["size"].toDouble() / 1073741824.0).arg(m["part"].toString()).arg(runs).arg(m["ranks"].toInt() > 1 ? QString(", %1 ranks").arg(m["ranks"].toInt()) : ""), runs && speed && runs < speed ? QString("It is made for %1 MT/s: the EXPO profile is off in the BIOS").arg(speed) : "");
        }
        const auto mem = slurp("/proc/meminfo");
        for (const QByteArray &x : mem.split('\n')) if (x.startsWith("MemTotal:")) p.row("Left for the system", QString::number(x.simplified().split(' ').value(1).toDouble() / 1048576, 'f', 1) + " GB");
        QStringList swaps;
        for (const QByteArray &x : slurp("/proc/swaps").split('\n').mid(1)) if (const auto c = x.simplified().split(' '); c.size() > 2) swaps << QString::fromUtf8(c[0]) + ", " + QString::number(c[2].toDouble() / 1048576, 'f', 1) + " GB";
        p.row("Swap", swaps.join("; "));
        out << p;
    }
    // ---- the board
    {
        Part p("Board", 0xF0697, line(dmi + "board_name"));
        const QString date = line(dmi + "bios_date");
        p.row("Maker", line(dmi + "board_vendor")).row("Model", line(dmi + "board_name")).row("BIOS", line(dmi + "bios_version") + " of " + date.section('/', 2, 2) + "-" + date.section('/', 0, 0) + "-" + date.section('/', 1, 1));
        for (const Pci &c : cards) if (c.kind == "ISA bridge" || c.kind == "SMBus") p.row(c.kind, shorter(c.maker) + " " + c.name);
        QStringList chips;
        for (const Pci &c : cards) if (c.name.contains("Chipset USB")) chips << c.name.section(" Chipset", 0, 0);
        chips.removeDuplicates();
        p.row("Chipset", chips.join(", "));
        out << p;
    }
    // ---- the graphics card
    if (void *lib = ::dlopen("libnvidia-ml.so.1", RTLD_NOW | RTLD_LOCAL)) {
        void *card = nullptr;
        const auto init = reinterpret_cast<int (*)()>(::dlsym(lib, "nvmlInit_v2"));
        const auto handle = reinterpret_cast<int (*)(unsigned, void **)>(::dlsym(lib, "nvmlDeviceGetHandleByIndex_v2"));
        if (init && handle && init() == 0) {
            if (handle(0, &card) == 0) {
                const auto text = [&](const char *n) { char b[160]{}; const auto f = reinterpret_cast<int (*)(void *, char *, unsigned)>(::dlsym(lib, n)); return f && f(card, b, sizeof b) == 0 ? QString::fromUtf8(b) : QString(); };
                const auto number = [&](const char *n) { unsigned v = 0; const auto f = reinterpret_cast<int (*)(void *, unsigned *)>(::dlsym(lib, n)); return f && f(card, &v) == 0 ? v : 0u; };
                const auto of = [&](const char *n, int what) { unsigned v = 0; const auto f = reinterpret_cast<int (*)(void *, int, unsigned *)>(::dlsym(lib, n)); return f && f(card, what, &v) == 0 ? v : 0u; };
                const QString name = text("nvmlDeviceGetName");
                Part p("Graphics card", 0xF08AE, QString(name).remove("NVIDIA "));
                p.row("Name", name).row("Driver", line("/sys/module/nvidia/version")).row("VBIOS", text("nvmlDeviceGetVbiosVersion"));
                if (const unsigned c = number("nvmlDeviceGetNumGpuCores")) p.row("CUDA cores", QString::number(c));
                unsigned long long m[3]{}, bar[3]{};
                if (const auto f = reinterpret_cast<int (*)(void *, void *)>(::dlsym(lib, "nvmlDeviceGetMemoryInfo")); f && f(card, m) == 0) p.row("Memory", QString("%1 GB%2").arg(std::round(double(m[0]) / 1073741824.0)).arg(number("nvmlDeviceGetMemoryBusWidth") ? QString(", %1 bits wide").arg(number("nvmlDeviceGetMemoryBusWidth")) : ""));
                if (const auto f = reinterpret_cast<int (*)(void *, void *)>(::dlsym(lib, "nvmlDeviceGetBAR1MemoryInfo")); f && f(card, bar) == 0) p.row("Resizable BAR", bar[0] > 1073741824 ? "On, " + QString::number(double(bar[0]) / 1073741824, 'f', 0) + " GB seen at once" : "Off", bar[0] > 1073741824 ? "" : "The processor sees 256 MB of its memory at a time: games lose a little");
                p.row("Clocks it may reach", QString("%1 MHz, memory %2 MHz").arg(of("nvmlDeviceGetMaxClockInfo", 0)).arg(of("nvmlDeviceGetMaxClockInfo", 2)));
                unsigned low = 0, high = 0;
                if (const auto f = reinterpret_cast<int (*)(void *, unsigned *, unsigned *)>(::dlsym(lib, "nvmlDeviceGetPowerManagementLimitConstraints")); f && f(card, &low, &high) == 0) p.row("Power limit", QString("%1 W now, from %2 to %3 W").arg(number("nvmlDeviceGetEnforcedPowerLimit") / 1000).arg(low / 1000).arg(high / 1000));
                const unsigned gen = number("nvmlDeviceGetMaxPcieLinkGeneration"), wide = number("nvmlDeviceGetMaxPcieLinkWidth"), now = number("nvmlDeviceGetCurrPcieLinkWidth");
                p.row("Link", QString("PCIe %1.0 x%2 now, up to %3.0 x%4 (it slows down at rest)").arg(number("nvmlDeviceGetCurrPcieLinkGeneration")).arg(now).arg(gen).arg(wide), now && now < wide ? "It has fewer lanes than it could use" : "");
                out << p;
            }
            if (const auto f = reinterpret_cast<int (*)()>(::dlsym(lib, "nvmlShutdown"))) f();
        }
        ::dlclose(lib);
    } else for (const Pci &c : cards) if (c.kind.contains("VGA") || c.kind.contains("3D")) out << Part("Graphics card", 0xF08AE, c.name).row("Name", c.maker + " " + c.name).row("Driver", c.driver).row("Link", c.now);
    // ---- the screens
    {
        QHash<QString, QJsonObject> modes;
        for (const QJsonValue &v : QJsonDocument::fromJson(ran("hyprctl", {"monitors", "all", "-j"})).array()) modes[v["name"].toString()] = v.toObject();
        QStringList names;
        Part p("Screens", 0xF0379);
        for (const QString &c : QDir("/sys/class/drm").entryList({"card*-*"}, QDir::Dirs)) {
            Screen s;
            if (!parseEdid(slurp(("/sys/class/drm/" + c + "/edid").toLocal8Bit()), &s)) continue;
            const QString at = c.section('-', 1);
            if (s.name.startsWith(s.maker, Qt::CaseInsensitive)) s.name = s.name.mid(s.maker.size()).trimmed();
            names << s.name;
            p.head(s.maker + " " + s.name).row("On", at);
            const double inches = std::hypot(s.cmWide, s.cmHigh) / 2.54;
            p.row("Panel", QString("%1 x %2, %3 inches, %4 dots an inch").arg(s.wide).arg(s.high).arg(inches, 0, 'f', 1).arg(inches > 0 ? std::hypot(s.wide, s.high) / inches : 0, 0, 'f', 0));
            p.row("Up to", QString::number(s.hz, 'f', 0) + " Hz" + (s.bits ? QString(", %1 bits a color").arg(s.bits) : ""));
            if (const QJsonObject m = modes.value(at); !m.isEmpty()) p.row("Now", QString("%1 x %2 at %3 Hz, %4").arg(m["width"].toInt()).arg(m["height"].toInt()).arg(m["refreshRate"].toDouble(), 0, 'f', 0).arg(m["colorManagementPreset"].toString().toUpper()));
            if (s.hdr) p.row("HDR", s.nits > 0 ? QString("Yes: %1 nits at the most, %2 over the whole screen, by its own word").arg(s.nits, 0, 'f', 0).arg(s.fullNits, 0, 'f', 0) : QString("Yes"));
            p.row("Made in", s.week ? QString("week %1 of %2").arg(s.week).arg(s.year) : QString::number(s.year));
        }
        p.at["about"] = names.join(", ");
        out << p;
    }
    // ---- disks
    {
        Part p("Disks", 0xF02CA);
        int n = 0;
        for (const QString &d : QDir("/sys/block").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString at = "/sys/block/" + d + '/', model = line(at + "device/model");
            const double size = line(at + "size").toDouble() * 512;
            if (model.isEmpty() || size <= 0) continue;
            ++n;
            p.head(line(at + "device/vendor").startsWith("0x") ? model : (line(at + "device/vendor") + " " + model).simplified()).row("Is", "/dev/" + d + ", " + kit::Sys::size(size));
            p.row("Firmware", line(at + (d.startsWith("nvme") ? "device/firmware_rev" : "device/rev")));
            const QString bus = QFileInfo(at + "device").canonicalFilePath();
            for (const Pci &c : cards) if (d.startsWith("nvme") && bus.contains('/' + c.at + '/')) if (c.kind.contains("Non-Volatile")) p.row("Link", c.now + (c.now == c.best ? "" : ", up to " + c.best), slow(c));
            if (bus.contains("/usb")) for (QDir u(bus); u.cdUp() && u.path().contains("/usb");) if (const QString s = line(u.path() + "/speed"); !s.isEmpty()) { p.row("Link", "USB, " + (s.toDouble() >= 1000 ? QString::number(s.toDouble() / 1000) + " Gb/s" : s + " Mb/s"), s.toDouble() < 1000 ? "A slow port or a slow stick: 480 Mb/s is some 40 MB/s" : ""); break; }
            p.row("Blocks", line(at + "queue/logical_block_size") + " bytes, " + line(at + "queue/physical_block_size") + " inside").row("Scheduler", QString(line(at + "queue/scheduler")).section('[', 1).section(']', 0, 0)).row("Trims", line(at + "queue/discard_max_bytes") != "0" ? "Yes" : "No");
        }
        p.at["about"] = QString("%1").arg(n);
        out << p;
    }
    // ---- network
    {
        Part p("Network", 0xF0317);
        QStringList up;
        for (const QString &c : QDir("/sys/class/net").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString at = "/sys/class/net/" + c + '/', dev = QFileInfo(at + "device").canonicalFilePath();
            if (dev.isEmpty()) continue;
            QString name = c;
            Pci mine;
            for (const Pci &x : cards) if (dev.endsWith(x.at)) { name = shorter(x.maker) + " " + x.name; mine = x; }
            const bool on = line(at + "operstate") == "up";
            const double s = line(at + "speed").toDouble();
            p.head(name).row("Is", c + (on ? "" : ", with nothing plugged in")).row("Driver", QFileInfo(at + "device/driver").canonicalFilePath().section('/', -1));
            if (on && s > 0) { p.row("Speed", (s >= 1000 ? QString::number(s / 1000) + " Gb/s" : QString::number(s) + " Mb/s") + (line(at + "duplex") == "full" ? "" : ", one way at a time")); up << c; }
            p.row("Link", mine.now, slow(mine)).row("Packets up to", line(at + "mtu") + " bytes");
        }
        p.at["about"] = up.join(", ");
        out << p;
    }
    // ---- sound
    {
        Part p("Sound", 0xF057E);
        const QList<QByteArray> l = slurp("/proc/asound/cards").split('\n');
        for (qsizetype i = 0; i + 1 < l.size(); i += 2) p.row(QString::fromUtf8(l[i]).section(" - ", 1), QString::fromUtf8(l[i + 1]).trimmed().section(" at ", 0, 0) + ", " + (l[i].contains("USB-Audio") ? "USB" : "PCIe"));
        if (!p.rows.isEmpty()) p.at["about"] = QString::number(p.rows.size()) + (p.rows.size() == 1 ? " device" : " devices");
        out << p;
    }
    // ---- what is plugged into USB
    {
        Part p("USB", 0xF0553);
        int n = 0;
        QStringList at = QDir("/sys/bus/usb/devices").entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString &d : std::as_const(at)) {
            const QString u = "/sys/bus/usb/devices/" + d + '/';
            if (d.contains(':') || d.startsWith("usb") || line(u + "bDeviceClass") == "09") continue;          // interfaces, the controllers, hubs
            QString name = (line(u + "manufacturer") + " " + line(u + "product")).simplified();
            if (name.isEmpty()) name = QString::fromUtf8(ran("lsusb", {"-d", line(u + "idVendor") + ":" + line(u + "idProduct")})).section(line(u + "idProduct"), 1).section('\n', 0, 0).trimmed();
            const double s = line(u + "speed").toDouble();
            p.row(name.isEmpty() ? line(u + "idVendor") + ":" + line(u + "idProduct") : name, QString("%1, port %2%3").arg(s >= 1000 ? QString::number(s / 1000) + " Gb/s" : QString::number(s) + " Mb/s", d, line(u + "bMaxPower") == "0mA" ? "" : ", may take " + line(u + "bMaxPower").replace("mA", " mA")));
            ++n;
        }
        p.at["about"] = QString("%1").arg(n);
        out << p;
    }
    // ---- everything on PCIe
    {
        Part p("PCIe", 0xF048D);
        int n = 0;
        for (const Pci &c : cards) {
            if (c.kind == "Host bridge" || c.kind == "PCI bridge" || c.name.contains("Dummy")) continue;
            p.row(shorter(c.maker) + " " + c.name, QStringList{c.kind, c.now.isEmpty() || c.now == c.best ? c.now : c.now + " of " + c.best, c.driver}.filter(QRegularExpression(".")).join(", "), c.kind.contains("VGA") ? "" : slow(c));
            ++n;
        }
        p.at["about"] = QString("%1").arg(n);
        out << p;
    }
    QVariantList l;
    for (const Part &p : std::as_const(out)) { QVariantMap m = p.at; m["rows"] = p.rows; l << m; }
    return l;
}

void Hardware::look() {
    if (m_busy) return;
    m_busy = true;
    emit changed();
    files::pool()->start([this, gone = m_gone] {
        const QVariantList l = inventory();
        QMetaObject::invokeMethod(qApp, [this, gone, l] { if (*gone) return; m_parts = l; m_busy = false; emit changed(); }, Qt::QueuedConnection);
    });
}
bool Hardware::save(const QString &file) const { QSaveFile f(file); return f.open(QIODevice::WriteOnly) && f.write(text().toUtf8()) >= 0 && f.commit(); }
QString Hardware::text() const {
    QString out;
    for (const QVariant &v : m_parts) {
        const QVariantMap p = v.toMap();
        out += "## " + p["title"].toString() + "\n\n";
        for (const QVariant &r : p["rows"].toList()) { const QVariantMap m = r.toMap(); out += m["head"].toBool() ? "\n### " + m["k"].toString() + "\n\n" : "- " + m["k"].toString() + ": " + m["v"].toString() + (m["bad"].toString().isEmpty() ? "" : " (" + m["bad"].toString() + ")") + "\n"; }
        out += '\n';
    }
    return out;
}

}  // namespace monitor

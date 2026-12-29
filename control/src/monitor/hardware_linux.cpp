// The inventory on Linux: /sys, the firmware's tables udev already read, lspci and Hyprland
#include "part.h"
#include "small.h"
#include "sys.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>
#include <sys/utsname.h>

namespace monitor {

static QByteArray ran(const QString &program, const QStringList &args) { QProcess p; p.start(program, args); return p.waitForFinished(6000) ? p.readAllStandardOutput() : QByteArray(); }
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
        const auto id = [&](const char *n) { return line(d + n).remove("0x"); };
        const QString by = assembler(id("subsystem_vendor").toInt(nullptr, 16));
        p.ids = id("vendor") + ":" + id("device") + " revision " + id("revision") + (by.isEmpty() ? "" : ", assembled by " + by);
        out << p;
    }
    return out;
}
static QString version(const QString &driver) { const QString v = driver.isEmpty() ? QString() : line("/sys/module/" + QString(driver).replace('-', '_') + "/version"); return driver + (v.isEmpty() ? "" : " " + v); }
static QMap<int, QByteArray> spds() {          // what is written in each DDR5 stick: the kernel's spd5118 lets anyone read it
    QMap<int, QByteArray> out;
    static const QRegularExpression rx("-00(5[0-7])$");
    for (const QString &d : QDir("/sys/bus/i2c/devices").entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        if (const auto m = rx.match(d); m.hasMatch()) if (const QByteArray b = slurp(("/sys/bus/i2c/devices/" + d + "/eeprom").toLocal8Bit()); b.size() == 1024) out[m.captured(1).toInt(nullptr, 16) - 0x50] = b;
    return out;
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
        p.pictured("Arch Linux", "Arch Linux", "system");
        p.row("Distribution", os["PRETTY_NAME"]).row("Kernel", QString::fromUtf8(u.release)).row("Built", QString::fromUtf8(u.version));
        if (const QString v = QString::fromUtf8(ran("hyprctl", {"version"})).section('\n', 0, 0).section(" built", 0, 0); v.startsWith("Hyprland")) p.row("Desktop", v);
        p.row("Starts by", QFileInfo::exists("/sys/firmware/efi") ? "UEFI" : "BIOS");
        for (const QString &f : QDir("/sys/firmware/efi/efivars").entryList({"SecureBoot-*"}, QDir::Files)) { const QByteArray v = slurp(("/sys/firmware/efi/efivars/" + f).toLocal8Bit()); if (v.size() == 5) p.row("Secure Boot", v[4] ? "On" : "Off"); }
        if (const QString v = line("/sys/class/tpm/tpm0/tpm_version_major"); !v.isEmpty()) p.row("TPM", v + ".0");
        QStringList tainted;
        for (const QString &m : QDir("/sys/module").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) if (!line("/sys/module/" + m + "/taint").isEmpty()) tainted << m;
        p.row("Kernel tainted by", line("/proc/sys/kernel/tainted") == "0" ? "Nothing" : tainted.isEmpty() ? "Something, by no module's own word" : tainted.join(", "));
        out << p;
    }
    // ---- the processor
    {
        QHash<QString, QString> f;
        for (const QByteArray &l : slurp("/proc/cpuinfo").split('\n')) { const QString k = QString::fromUtf8(l).section(':', 0, 0).trimmed(); if (!f.contains(k)) f[k] = QString::fromUtf8(l).section(':', 1).trimmed(); }
        const QString name = QString(f["model name"]).remove(QRegularExpression(" \\d+-Core Processor|\\(R\\)|\\(TM\\)"));
        Part p("Processor", 0xF061A, name);
        p.pictured(f["vendor_id"] == "GenuineIntel" ? "Intel" : f["vendor_id"] == "AuthenticAMD" ? "AMD" : QString(), name, "cpu");
        const int threads = line(cpu + "present").section('-', -1).toInt() + 1;
        p.row("Name", f["model name"]).row("Cores and threads", f["cpu cores"] + " cores, " + QString::number(threads) + " threads");
        p.row("Microcode", f["microcode"]);
        QStringList seen;
        QHash<QString, double> size;
        for (int i = 0; i < threads; ++i) { const QString c = cpu + QString("cpu%1/cache/index3/").arg(i), l = line(c + "shared_cpu_list"); if (!l.isEmpty() && !seen.contains(l)) { seen << l; size[l] = line(c + "size").remove('K').toDouble() / 1024; } }
        for (int i = 0; i < seen.size(); ++i) p.row(seen.size() > 1 ? QString("Chiplet %1").arg(i + 1) : "Third cache", QString("%1 MB of L3%2, threads %3").arg(size[seen[i]]).arg(size[seen[i]] >= 90 ? " (3D V-Cache)" : "", QString(seen[i]).replace(",", " and ")));
        const auto mhz = [&](const char *n) { return QString::number(std::round(line(cpu + "cpu0/cpufreq/" + n).toDouble() / 1000)) + " MHz"; };
        p.row("Clock", mhz("cpuinfo_min_freq") + " to " + mhz("cpuinfo_max_freq")).row("Driver of the clock", line(cpu + "cpu0/cpufreq/scaling_driver") + ", " + line(cpu + "cpu0/cpufreq/scaling_governor") + ", prefers " + line(cpu + "cpu0/cpufreq/energy_performance_preference"));
        QList<QPair<int, int>> rank;
        for (int i = 0; i < threads; ++i) if (const int r = line(cpu + QString("cpu%1/cpufreq/amd_pstate_prefcore_ranking").arg(i)).toInt(); r && line(cpu + QString("cpu%1/topology/thread_siblings_list").arg(i)).section(QRegularExpression("[,-]"), 0, 0).toInt() == i) rank << qMakePair(-r, i);
        std::sort(rank.begin(), rank.end());
        QStringList best;
        for (const auto &r : rank) best << QString::number(r.second);
        p.row("Its best cores, in order", best.join(", "));
        chip(&p);
        QStringList open;
        const QString holes = cpu + "vulnerabilities/";
        for (const QString &h : QDir(holes).entryList(QDir::Files)) if (line(holes + h).startsWith("Vulnerable")) open << h;
        p.row("Known flaws", open.isEmpty() ? "None left open" : "Open: " + open.join(", "), open.isEmpty() ? "" : "The kernel has no cure in place for these");
        out << p;
    }
    // ---- memory
    {
        const QByteArray said = ran("udevadm", {"info", "/sys/devices/virtual/dmi/id"});
        const QList<QVariantMap> l = parseModules(said);
        Part p = memory(l, parseArray(said));
        const auto mem = slurp("/proc/meminfo");
        for (const QByteArray &x : mem.split('\n')) if (x.startsWith("MemTotal:")) p.row("Left for the system", QString::number(x.simplified().split(' ').value(1).toDouble() / 1048576, 'f', 1) + " GB");
        QStringList swaps;
        for (const QByteArray &x : slurp("/proc/swaps").split('\n').mid(1)) if (const auto c = x.simplified().split(' '); c.size() > 2) swaps << QString::fromUtf8(c[0]) + ", " + QString::number(c[2].toDouble() / 1048576, 'f', 1) + " GB";
        p.row("Swap", swaps.join("; "));
        sticks(&p, l, spds());
        out << p;
    }
    // ---- the board
    {
        Part p("Board", 0xF0697, line(dmi + "board_name"));
        p.pictured(shorter(line(dmi + "board_vendor")), line(dmi + "board_name"), "board");
        const QString date = line(dmi + "bios_date");
        const auto real = [](const QString &s) { return s.contains("filled by", Qt::CaseInsensitive) || s.contains("default string", Qt::CaseInsensitive) ? QString() : s; };
        p.row("Maker", line(dmi + "board_vendor")).row("Model", line(dmi + "board_name")).row("Revision", real(line(dmi + "board_version"))).row("Product", real(line(dmi + "product_name"))).row("BIOS", line(dmi + "bios_version") + " of " + date.section('/', 2, 2) + "-" + date.section('/', 0, 0) + "-" + date.section('/', 1, 1));
        p.row("BIOS made by", line(dmi + "bios_vendor") + (line(dmi + "bios_release").isEmpty() ? "" : ", core " + line(dmi + "bios_release")));
        for (const Pci &c : cards) if (c.kind == "ISA bridge" || c.kind == "SMBus") p.row(c.kind, shorter(c.maker) + " " + c.name);
        QStringList chips;
        for (const Pci &c : cards) if (c.name.contains("Chipset USB")) chips << c.name.section(" Chipset", 0, 0);
        chips.removeDuplicates();
        p.row("Chipset", chips.join(", "));
        out << p;
    }
    // ---- the graphics card
    if (!nvidia(&out, line("/sys/module/nvidia/version"))) for (const Pci &c : cards) if (c.kind.contains("VGA") || c.kind.contains("3D")) out << Part("Graphics card", 0xF08AE, c.name).row("Name", c.maker + " " + c.name).row("Driver", c.driver).row("Link", c.now);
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
            const QJsonObject m = modes.value(at);
            names << screen(&p, s, at, m.isEmpty() ? QString() : QString("%1 x %2 at %3 Hz, %4").arg(m["width"].toInt()).arg(m["height"].toInt()).arg(m["refreshRate"].toDouble(), 0, 'f', 0).arg(m["colorManagementPreset"].toString().toUpper()));
        }
        p.at["about"] = names.join(", ");
        out << p;
    }
    // ---- disks
    {
        Part p("Disks", 0xF02CA);
        int n = 0;
        QFile kept(QDir::homePath() + "/.local/state/barch/disk/health.json");          // what barch-disk-health, root, wrote in the last hour (agent/disk.py)
        const QJsonObject smart = kept.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(kept.readAll()).object()["smart"].toObject() : QJsonObject();
        for (const QString &d : QDir("/sys/block").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString at = "/sys/block/" + d + '/', model = line(at + "device/model");
            const double size = line(at + "size").toDouble() * 512;
            if (model.isEmpty() || size <= 0) continue;
            ++n;
            const QString shown = line(at + "device/vendor").startsWith("0x") ? model : (line(at + "device/vendor") + " " + model).simplified();
            p.head(shown, "", model, "disk").row("Is", "/dev/" + d + ", " + kit::Sys::size(size));
            p.row("Firmware", line(at + (d.startsWith("nvme") ? "device/firmware_rev" : "device/rev")));
            const QString bus = QFileInfo(at + "device").canonicalFilePath();
            for (auto i = smart.begin(); i != smart.end(); ++i) if (const QString disk = i.key().section('/', -1); disk == d || (disk.startsWith("nvme") && d.startsWith(disk + "n"))) {
                const QJsonObject x = i.value().toObject(), s = x["nvme_smart_health_information_log"].toObject();
                const auto v = [&](const char *k) { return s[k].toDouble(); };
                if (!s.isEmpty()) health(&p, {.warning = s["critical_warning"].toInt(), .temperature = v("temperature"), .spare = s["available_spare"].toInt(), .spareLow = s["available_spare_threshold"].toInt(), .worn = s["percentage_used"].toInt(), .read = v("data_units_read") * 512000, .written = v("data_units_written") * 512000, .busy = v("controller_busy_time"),
                                              .starts = v("power_cycles"), .hours = v("power_on_hours"), .unsafe = v("unsafe_shutdowns"), .errors = v("media_errors"), .logged = v("num_err_log_entries"), .hot = v("warning_temp_time"), .critical = v("critical_comp_time")});
                else if (const QJsonValue ok = x["smart_status"].toObject()["passed"]; ok.isBool()) p.row("Health", ok.toBool() ? "Good" : "Failing", ok.toBool() ? "" : "Copy what is on it").row("On for", x["power_on_time"].toObject()["hours"].isDouble() ? QString::number(x["power_on_time"].toObject()["hours"].toInt()) + " hours" : QString());
            }
            for (const Pci &c : cards) if (d.startsWith("nvme") && bus.contains('/' + c.at + '/')) if (c.kind.contains("Non-Volatile")) p.row("Link", c.now + (c.now == c.best ? "" : ", up to " + c.best), slow(c));
            if (bus.contains("/usb")) for (QDir u(bus); u.cdUp() && u.path().contains("/usb");) if (const QString s = line(u.path() + "/speed"); !s.isEmpty()) { p.row("Link", "USB, " + (s.toDouble() >= 1000 ? QString::number(s.toDouble() / 1000) + " Gb/s" : s + " Mb/s"), s.toDouble() < 1000 ? "A slow port or a slow stick: 480 Mb/s is some 40 MB/s" : ""); break; }
            p.row("Blocks", line(at + "queue/logical_block_size") + " bytes, " + line(at + "queue/physical_block_size") + " inside").row("Scheduler", QString(line(at + "queue/scheduler")).section('[', 1).section(']', 0, 0)).row("Trims", line(at + "queue/discard_max_bytes") != "0" ? "Yes" : "No");
        }
        p.at["about"] = QString("%1 disks").arg(n);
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
            p.head(name, mine.at.isEmpty() ? QString() : shorter(mine.maker), name, "network").row("Is", c + (on ? "" : ", with nothing plugged in")).row("Driver", version(QFileInfo(at + "device/driver").canonicalFilePath().section('/', -1)));
            if (!mine.at.isEmpty()) p.row("PCI", mine.ids + ", at " + mine.at.section(':', 1));
            for (const QByteArray &l : ran("ethtool", {"-i", c}).split('\n')) if (l.startsWith("firmware-version:")) p.row("Firmware", QString::fromUtf8(l).section(':', 1).trimmed().remove("N/A"));
            if (on && s > 0) { p.row("Speed", (s >= 1000 ? QString::number(s / 1000) + " Gb/s" : QString::number(s) + " Mb/s") + (line(at + "duplex") == "full" ? "" : ", one way at a time")); up << c; }
            p.row("Link", mine.now, slow(mine)).row("Packets up to", line(at + "mtu") + " bytes");
            const auto count = [&](const char *k) { return line(at + "statistics/" + k).toDouble(); };
            if (on) p.row("Since it came up", kit::Sys::size(count("rx_bytes")) + " received, " + kit::Sys::size(count("tx_bytes")) + " sent").row("Errors", count("rx_errors") + count("tx_errors") > 0 ? QString("%1 received, %2 sent").arg(count("rx_errors")).arg(count("tx_errors")) : "None");
        }
        p.at["about"] = up.join(", ");
        out << p;
    }
    // ---- sound
    {
        Part p("Sound", 0xF057E);
        const auto codecs = [](const QString &card) {
            QString s;
            for (const QString &f : QDir("/proc/asound/card" + card).entryList({"codec#*"}, QDir::Files)) s += ", " + QString::fromUtf8(slurp(("/proc/asound/card" + card + "/" + f).toLocal8Bit())).section('\n', 0, 0).section(": ", 1);
            return s;
        };
        const QList<QByteArray> l = slurp("/proc/asound/cards").split('\n');
        int n = 0;
        for (qsizetype i = 0; i + 1 < l.size(); i += 2) {
            const QString title = QString::fromUtf8(l[i]).section(" - ", 1), chips = codecs(QString::fromUtf8(l[i]).trimmed().section(' ', 0, 0));
            p.head(title, "", title + chips, "sound").sort(sortOf(title + " audio")).row("Connected by", l[i].contains("USB-Audio") ? "USB" : "PCIe").row("Chips", chips.mid(2)).row("Is", QString::fromUtf8(l[i + 1]).trimmed().section(" at ", 0, 0));
            ++n;
        }
        if (n) p.at["about"] = QString::number(n) + (n == 1 ? " device" : " devices");
        out << p;
    }
    // ---- what is plugged into USB
    {
        Part p("USB", 0xF0553);
        int n = 0;
        QList<Usb> wires;
        QStringList at = QDir("/sys/bus/usb/devices").entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString &d : std::as_const(at)) {
            const QString u = "/sys/bus/usb/devices/" + d + '/';
            if (d.contains(':') || d.startsWith("usb")) continue;          // interfaces, the controllers
            const bool hubItself = line(u + "bDeviceClass") == "09";
            Usb wire{d, QFileInfo("/sys/bus/usb/devices/usb" + d.section('-', 0, 0)).canonicalFilePath().section('/', -2, -2), {}, {}, line(u + "idVendor"), line(u + "speed").toDouble(), hubItself, 0};
            wire.maker = usbMaker(line(u + "manufacturer"), QString::fromUtf8(ran("udevadm", {"info", "-q", "property", "--property=ID_VENDOR_FROM_DATABASE", "--value", u})));
            if (hubItself) { wire.name = (wire.maker + " hub").trimmed(); wires << wire; continue; }
            QString name = (line(u + "manufacturer") + " " + line(u + "product")).simplified();
            if (name.isEmpty()) name = QString::fromUtf8(ran("lsusb", {"-d", line(u + "idVendor") + ":" + line(u + "idProduct")})).section(line(u + "idProduct"), 1).section('\n', 0, 0).trimmed();
            const double s = line(u + "speed").toDouble();
            const QString shown = name.isEmpty() ? line(u + "idVendor") + ":" + line(u + "idProduct") : name;
            QStringList classes;
            for (const QString &i : QDir("/sys/bus/usb/devices").entryList({d + ":*"}, QDir::Dirs)) classes << line("/sys/bus/usb/devices/" + i + "/bInterfaceClass") + '/' + line("/sys/bus/usb/devices/" + i + "/bInterfaceProtocol");
            // the hub it hangs from shares its cable with the others there
            const QString hub = d.contains('.') ? d.section('.', 0, -2) : QString();
            p.head(shown, "", shown, "usb").group(hub.isEmpty() ? "On the machine's own ports" : "Behind the hub on port " + hub).by(wire.maker).sort(sortOf(shown, classes))
                .row("Speed", s >= 1000 ? QString::number(s / 1000) + " Gb/s" : QString::number(s) + " Mb/s").row("Port", d).row("May take", line(u + "bMaxPower") == "0mA" ? QString() : line(u + "bMaxPower").replace("mA", " mA"))
                .row("Speaks", "USB " + line(u + "version").trimmed()).row("ID", line(u + "idVendor") + ":" + line(u + "idProduct"));
            const Sort is = sortOf(shown, classes);
            wire.name = line(u + "product").simplified();          // its maker is beside it; a bare port or no name at all: what it is
            if (wire.name.isEmpty() || wire.name.startsWith("USB Serial", Qt::CaseInsensitive)) wire.name = is.word;
            wire.icon = is.icon;
            wires << wire;
            ++n;
        }
        QMap<QString, QString> chips;
        QMap<QString, int> same, given;
        for (const Pci &c : cards) if (c.kind.contains("USB") && std::any_of(wires.cbegin(), wires.cend(), [&](const Usb &w) { return w.chip == c.at; })) {
            const QString what = c.name.contains("Chipset") ? "Chipset" : c.name.contains("USB 4") || c.name.contains("USB4") || c.name.contains("Thunderbolt") || c.name.contains("ASM4242") ? "USB4 chip" : c.maker.contains("AMD") ? "Processor" : shorter(c.maker) + " chip";
            chips[c.at] = what;
            ++same[what];
        }
        for (QString &c : chips) if (same.value(c) > 1) { const QString what = c; c += " " + QString::number(++given[what]); }
        p.at["wires"] = wiresOf(wires, chips);
        p.at["about"] = QString("%1 devices").arg(n);
        out << p;
    }
    // ---- everything on PCIe
    {
        Part p("PCIe", 0xF048D);
        int n = 0;
        for (const Pci &c : cards) {
            if (c.kind == "Host bridge" || c.kind == "PCI bridge" || c.name.contains("Dummy")) continue;
            p.head(shorter(c.maker) + " " + c.name, shorter(c.maker), c.name, "pcie").sort({c.kind, sortOf(c.kind + ' ' + c.name).icon}).row("Link", c.now.isEmpty() || c.now == c.best ? c.now : c.now + " of " + c.best, c.kind.contains("VGA") ? "" : slow(c))
                .row("Driver", version(c.driver)).row("At", c.at.section(':', 1)).row("ID", c.ids);
            ++n;
        }
        p.at["about"] = QString("%1 devices").arg(n);
        out << p;
    }
    QVariantList l;
    for (const Part &p : std::as_const(out)) { QVariantMap m = p.at; m["rows"] = p.rows; l << m; }
    return l;
}

}  // namespace monitor

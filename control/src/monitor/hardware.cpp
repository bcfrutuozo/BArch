#include "hardware.h"
#include "background.h"
#include "library.h"
#include "part.h"

#include <QCoreApplication>
#include <QHash>
#include <QPointF>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>
#include <cmath>
#include <tuple>

namespace monitor {

// how much of a space of colors a screen's covers, both by their three corners in xy: the area they share over the space's
static double covers(const QList<QPointF> &screen, const QList<QPointF> &space) {
    const auto side = [](QPointF a, QPointF b, QPointF p) { return (b.x() - a.x()) * (p.y() - a.y()) - (b.y() - a.y()) * (p.x() - a.x()); };
    const auto area = [](const QList<QPointF> &l) { double a = 0; for (qsizetype i = 0; i < l.size(); ++i) { const QPointF p = l[i], q = l[(i + 1) % l.size()]; a += p.x() * q.y() - q.x() * p.y(); } return std::abs(a) / 2; };
    QList<QPointF> in = space;          // red, green, blue: counterclockwise
    for (int i = 0; i < 3 && !in.isEmpty(); ++i) {
        const QPointF a = screen[i], b = screen[(i + 1) % 3];
        QList<QPointF> out;
        for (qsizetype k = 0; k < in.size(); ++k) {
            const QPointF p = in[k], q = in[(k + 1) % in.size()];
            const double sp = side(a, b, p), sq = side(a, b, q);
            if (sp >= 0) out << p;
            if ((sp >= 0) != (sq >= 0)) out << p + (q - p) * (sp / (sp - sq));
        }
        in = out;
    }
    return in.size() < 3 ? 0 : area(in) / area(space);
}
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
    if (b(20) & 0x80) { static const int depth[] = {0, 6, 8, 10, 12, 14, 16, 0}; s->bits = depth[b(20) >> 4 & 7]; static const char *const by[] = {"", "DVI", "HDMI", "HDMI", "MDDI", "DisplayPort"}; if ((b(20) & 15) < 6) s->input = by[b(20) & 15]; }
    s->code = b(10) | b(11) << 8;
    if (b(23) != 0xFF) s->gamma = b(23) / 100.0 + 1;
    const auto corner = [&](int x, int y, int low, int shift) { return QPointF((b(x) << 2 | (b(low) >> (shift + 2) & 3)) / 1024.0, (b(y) << 2 | (b(low) >> shift & 3)) / 1024.0); };
    if (const QList<QPointF> own{corner(27, 28, 25, 0), corner(29, 30, 26, 4), corner(31, 32, 26, 0)}; b(28) && b(30)) {
        s->srgb = covers(own, {{0.64, 0.33}, {0.30, 0.60}, {0.15, 0.06}});
        s->p3 = covers(own, {{0.68, 0.32}, {0.265, 0.69}, {0.15, 0.06}});
    }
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
        else if (b(at + 3) == 0xfd) { s->slowest = b(at + 5) + ((b(at + 4) & 3) == 3 ? 255 : 0); s->hz = std::max(s->hz, double(b(at + 6) + (b(at + 4) & 2 ? 255 : 0))); }          // up to where it goes
    }
    for (qsizetype x = 128; x + 128 <= e.size(); x += 128) {
        if (b(x) != 2) continue;
        for (qsizetype i = x + 4; i < x + std::min(b(x + 2), 127);) {
            const int tag = b(i) >> 5, n = b(i) & 31;
            if (tag == 7 && b(i + 1) == 6 && n >= 3) {          // what it says of its HDR
                s->hdr = b(i + 2) & 4;
                if (s->hdr) s->hdrKinds << "HDR10";
                if (b(i + 2) & 8) s->hdrKinds << "HLG";
                const auto nits = [](int v) { return v ? 50 * std::pow(2, v / 32.0) : 0; };
                if (n >= 4) s->nits = nits(b(i + 4));
                if (n >= 5) s->fullNits = nits(b(i + 5));
                if (n >= 6) s->black = s->nits * std::pow(b(i + 6) / 255.0, 2) / 100;
            }
            if (tag == 7 && b(i + 1) == 5 && n >= 2) for (const auto &[at, bit, said] : {std::tuple{2, 7, "BT.2020"}, {3, 7, "DCI-P3"}}) if (n >= at && b(i + at) >> bit & 1) s->colors << said;
            if (tag == 7 && b(i + 1) == 1 && n >= 4 && b(i + 2) == 0x46 && b(i + 3) == 0xD0) s->hdrKinds << "Dolby Vision";
            if (tag == 7 && b(i + 1) == 1 && n >= 4 && b(i + 2) == 0x8B && b(i + 3) == 0x84) s->hdrKinds << "HDR10+";
            if (tag == 3 && n >= 3) {          // who wrote it, backwards
                const int who = b(i + 1) | b(i + 2) << 8 | b(i + 3) << 16;
                if (who == 0x00001A) s->can << "FreeSync";
                if (who == 0xC45DD8) {
                    static const int lanes[] = {0, 9, 18, 24, 32, 40, 48};
                    if (n >= 7) if (const int f = b(i + 7) >> 4; f >= 1 && f <= 6) s->lines = lanes[f];
                    if (n >= 8 && b(i + 8) & 2) s->can << "low latency mode (ALLM)";
                    if (n >= 9 && b(i + 9) & 0x3F) s->can << "HDMI VRR";
                }
            }
            if (tag == 1 && n >= 3) { int most = 0; for (int k = i + 1; k + 2 <= i + n; k += 3) most = std::max(most, (b(k) & 7) + 1); s->sound = most > 2 ? QString("%1 channels").arg(most) : "Stereo"; }
            i += n + 1;
        }
    }
    s->hdrKinds.removeDuplicates();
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

Slots parseArray(const QByteArray &udev) {
    Slots s;
    for (const QByteArray &l : udev.split('\n')) {
        const QString v = QString::fromUtf8(l).section('=', 1);
        if (l.startsWith("E: MEMORY_ARRAY_MAX_CAPACITY=")) s.most = v.toDouble();
        else if (l.startsWith("E: MEMORY_ARRAY_EC_TYPE=")) s.corrects = v;
    }
    return s;
}
Firmware parseSmbios(const QByteArray &t) {
    Firmware f;
    static const QHash<int, QString> types{{0x18, "DDR3"}, {0x1A, "DDR4"}, {0x22, "DDR5"}, {0x23, "LPDDR5"}, {0x1E, "LPDDR4"}};
    for (qsizetype at = 0; at + 4 <= t.size();) {
        const auto b = [&](int i) { return i < int(quint8(t[at + 1])) && at + i < t.size() ? quint32(quint8(t[at + i])) : 0u; };          // an old firmware's are shorter
        const auto w = [&](int i) { return b(i) | b(i + 1) << 8; };
        const auto d = [&](int i) { return w(i) | w(i + 2) << 16; };
        const int type = int(b(0)), size = int(quint8(t[at + 1]));
        if (size < 4) break;
        qsizetype end = at + size;
        QStringList words;
        while (end < t.size() && t[end]) { const qsizetype z = t.indexOf('\0', end); if (z < 0) return f; words << QString::fromLatin1(t.mid(end, z - end)).trimmed(); end = z + 1; }
        end += words.isEmpty() ? 2 : 1;
        const auto text = [&](int i) { const QString s = words.value(int(b(i)) - 1); return s == "Unknown" || s == "Not Specified" ? QString() : s; };
        if (type == 0) { f.biosMaker = text(4); f.bios = text(5); f.date = text(8); f.romKb = b(9) == 0xFF ? int(w(0x18) & 0x3FFF) * (w(0x18) >> 14 ? 1048576 : 1024) : int(b(9) + 1) * 64; f.major = int(b(0x14)); f.minor = int(b(0x15)); }
        else if (type == 1) f.product = text(5);
        else if (type == 4 && f.socket.isEmpty()) { f.socket = text(4); f.clock = int(w(0x12)); f.fastest = int(w(0x14)); }
        else if (type == 8) { if (const QString n = text(6).isEmpty() ? text(4) : text(6); !n.isEmpty()) f.plugs << n; }
        else if (type == 9) {
            static const QHash<int, int> lanes{{8, 1}, {9, 2}, {10, 4}, {11, 8}, {12, 12}, {13, 16}};
            const int k = int(b(5));
            f.places << Firmware::Slot{text(4), k >= 0x14 && k <= 0x17 ? "M.2" : k >= 0xA5 ? "PCIe" : k == 6 ? "PCI" : QString(), lanes.value(int(b(6))), size > 0x10 ? int(b(0x0F)) : -1, size > 0x10 ? int(b(0x10)) : -1};
        }
        else if (type == 16) { static const QHash<int, QString> kinds{{3, "None"}, {4, "Parity"}, {5, "One bit (ECC)"}, {6, "Many bits (ECC)"}}; f.memory = {d(7) == 0x80000000 ? 0 : double(d(7)) * 1024, kinds.value(int(b(6)))}; }
        else if (type == 41 && int(b(5) & 127) == 7) f.sound = text(4);
        else if (type == 2 && f.board.isEmpty()) { f.maker = text(4); f.board = text(5); f.version = text(6); }
        else if (type == 17) {
            const quint32 mb = w(0x0C);
            const double bytes = !mb || mb == 0xFFFF ? 0 : mb == 0x7FFF ? double(d(0x1C) & 0x7FFFFFFF) * 1048576 : mb & 0x8000 ? double(mb & 0x7FFF) * 1024 : double(mb) * 1048576;
            f.modules << QVariantMap{{"slot", text(0x10)}, {"bank", text(0x11)}, {"size", bytes}, {"type", types.value(int(b(0x12)))}, {"speed", w(0x15)}, {"runs", w(0x20)}, {"part", text(0x1A)}, {"maker", text(0x17)}, {"ranks", int(b(0x1B) & 15)}};
        }
        at = end;
    }
    return f;
}

QString usbMaker(const QString &said, const QString &known) {
    QString m = shorter(said.trimmed());
    if (m.isEmpty() || m.compare("Generic", Qt::CaseInsensitive) == 0) m = shorter(known.section(" (", 0, 0).trimmed());
    if (m.startsWith("Micro-Star", Qt::CaseInsensitive) || m.startsWith("Micro Star", Qt::CaseInsensitive)) return "MSI";
    if (m.startsWith("Genesys", Qt::CaseInsensitive)) return "Genesys";
    return m.section(QRegularExpression("[ ,/]"), 0, 0);
}
QVariantList wiresOf(const QList<Usb> &l, const QMap<QString, QString> &chips) {
    QMap<QString, QString> twin, first;          // a hub's id -> the one that stands for both
    QMap<QString, double> fastest;
    for (const Usb &u : l) if (u.hub) {
        const QString &one = twin[u.id] = first.value(u.chip + u.vendor + u.id.section('-', 1), u.id);
        first[u.chip + u.vendor + u.id.section('-', 1)] = one;
        fastest[one] = std::max(fastest.value(one), u.speed);
    }
    QMap<QString, QList<Usb>> under;
    for (const Usb &u : l) {
        if (u.hub && twin.value(u.id) != u.id) continue;
        const QString hub = u.id.contains('.') ? u.id.section('.', 0, -2) : QString();
        under[hub.isEmpty() ? u.chip : twin.value(hub, u.chip)] << u;
    }
    QVariantList out;
    const auto down = [&](const auto &self, const QString &up, int level) -> void {
        for (const Usb &u : under.value(up)) {
            out << QVariantMap{{"id", u.id}, {"up", up}, {"level", level}, {"hub", u.hub}, {"name", u.name}, {"maker", u.maker}, {"glyph", u.icon ? QString::fromUcs4(reinterpret_cast<const char32_t *>(&u.icon), 1) : QString()}, {"speed", u.hub ? fastest.value(u.id) : u.speed}};
            if (u.hub) self(self, u.id, level + 1);
        }
    };
    for (auto c = chips.cbegin(); c != chips.cend(); ++c) if (under.contains(c.key())) {
        out << QVariantMap{{"id", c.key()}, {"up", ""}, {"level", 0}, {"hub", true}, {"name", c.value()}, {"maker", ""}, {"glyph", ""}, {"speed", 0}};
        down(down, c.key(), 1);
    }
    return out;
}
QString shorter(QString maker) {
    if (const auto m = QRegularExpression("\\[([^\\]]+)\\]$").match(maker); m.hasMatch()) return m.captured(1);
    return maker.remove(QRegularExpression(",? (Inc|Corp|Co|Ltd|Corporation|Technology|Semiconductor|Electronics|International)\\b\\.?,?", QRegularExpression::CaseInsensitiveOption)).simplified();
}
QString assembler(int id) {
    static const QHash<int, QString> all{{0x1043, "ASUS"}, {0x1462, "MSI"}, {0x1458, "Gigabyte"}, {0x10DE, "NVIDIA"}, {0x19DA, "Zotac"}, {0x1569, "Palit"}, {0x10B0, "Gainward"}, {0x196E, "PNY"}, {0x3842, "EVGA"}, {0x1B4C, "KFA2"}, {0x7377, "Colorful"}, {0x1DA2, "Sapphire"}, {0x148C, "PowerColor"}, {0x1682, "XFX"}, {0x1849, "ASRock"}, {0x1002, "AMD"}, {0x1022, "AMD"}, {0x8086, "Intel"}, {0x1028, "Dell"}, {0x103C, "HP"}, {0x17AA, "Lenovo"}};
    return all.value(id);
}
// the narrow or slow link, when it is not only asleep: the width does not shrink to save power as the speed does
QString slow(const Pci &p) {
    const int now = p.now.section('x', -1).toInt(), best = p.best.section('x', -1).toInt();
    return now && best && now < best ? QString("It could use %1 lanes and has %2: the slot, or what shares its lanes").arg(best).arg(now) : QString();
}

bool nvidia(QList<Part> *out, const QString &driver) {
    void *lib = library::nvml();
    if (!lib) return false;
    bool said = false;
    void *card = nullptr;
    const auto init = reinterpret_cast<int (*)()>(library::symbol(lib, "nvmlInit_v2"));
    const auto handle = reinterpret_cast<int (*)(unsigned, void **)>(library::symbol(lib, "nvmlDeviceGetHandleByIndex_v2"));
    if (init && handle && init() == 0) {
        if (handle(0, &card) == 0) {
            const auto text = [&](const char *n) { char b[160]{}; const auto f = reinterpret_cast<int (*)(void *, char *, unsigned)>(library::symbol(lib, n)); return f && f(card, b, sizeof b) == 0 ? QString::fromUtf8(b) : QString(); };
            const auto number = [&](const char *n) { unsigned v = 0; const auto f = reinterpret_cast<int (*)(void *, unsigned *)>(library::symbol(lib, n)); return f && f(card, &v) == 0 ? v : 0u; };
            const auto of = [&](const char *n, int what) { unsigned v = 0; const auto f = reinterpret_cast<int (*)(void *, int, unsigned *)>(library::symbol(lib, n)); return f && f(card, what, &v) == 0 ? v : 0u; };
            const auto version = [&] { char b[80]{}; const auto f = reinterpret_cast<int (*)(char *, unsigned)>(library::symbol(lib, "nvmlSystemGetDriverVersion")); return f && f(b, sizeof b) == 0 ? QString::fromUtf8(b) : QString(); };
            const QString name = text("nvmlDeviceGetName");
            Part p("Graphics card", 0xF08AE, QString(name).remove("NVIDIA "));
            p.pictured("NVIDIA", QString(name).remove("NVIDIA "), "gpu");
            p.row("Name", name).row("Driver", driver.isEmpty() ? version() : driver).row("VBIOS", text("nvmlDeviceGetVbiosVersion"));
            struct { char old[16]; unsigned domain, bus, device, id, sub; char at[32]; } where{};
            if (const auto f = reinterpret_cast<int (*)(void *, void *)>(library::symbol(lib, "nvmlDeviceGetPciInfo_v3")); f && f(card, &where) == 0) {
                p.row("Card made by", assembler(int(where.sub & 0xFFFF)));
                p.row("PCI", QString("%1:%2, card %3:%4, at %5").arg(where.id & 0xFFFF, 4, 16, QChar('0')).arg(where.id >> 16, 4, 16, QChar('0')).arg(where.sub & 0xFFFF, 4, 16, QChar('0')).arg(where.sub >> 16, 4, 16, QChar('0')).arg(QString::fromLatin1(where.at).section(':', 1).toLower()));
            }
            static const QHash<unsigned, QString> designs{{6, "Turing"}, {7, "Ampere"}, {8, "Ada Lovelace"}, {9, "Hopper"}, {10, "Blackwell"}};
            p.row("Design", designs.value(number("nvmlDeviceGetArchitecture")));
            int cuda = 0, major = 0, minor = 0;
            if (const auto f = reinterpret_cast<int (*)(int *)>(library::symbol(lib, "nvmlSystemGetCudaDriverVersion_v2")); f && f(&cuda) == 0) {
                const auto g = reinterpret_cast<int (*)(void *, int *, int *)>(library::symbol(lib, "nvmlDeviceGetCudaComputeCapability"));
                p.row("CUDA", QString("%1.%2").arg(cuda / 1000).arg(cuda % 1000 / 10) + (g && g(card, &major, &minor) == 0 ? QString(", compute capability %1.%2").arg(major).arg(minor) : ""));
            }
            p.row("Part number", text("nvmlDeviceGetBoardPartNumber")).row("Its processor's firmware (GSP)", text("nvmlDeviceGetGspFirmwareVersion"));
            if (const unsigned c = number("nvmlDeviceGetNumGpuCores")) p.row("CUDA cores", QString::number(c));
            unsigned long long m[3]{}, bar[3]{};
            if (const auto f = reinterpret_cast<int (*)(void *, void *)>(library::symbol(lib, "nvmlDeviceGetMemoryInfo")); f && f(card, m) == 0) p.row("Memory", QString("%1 GB%2").arg(std::round(double(m[0]) / 1073741824.0)).arg(number("nvmlDeviceGetMemoryBusWidth") ? QString(", %1 bits wide").arg(number("nvmlDeviceGetMemoryBusWidth")) : ""));
            if (const auto f = reinterpret_cast<int (*)(void *, void *)>(library::symbol(lib, "nvmlDeviceGetBAR1MemoryInfo")); f && f(card, bar) == 0) p.row("Resizable BAR", bar[0] > 1073741824 ? "On, " + QString::number(double(bar[0]) / 1073741824, 'f', 0) + " GB seen at once" : "Off", bar[0] > 1073741824 ? "" : "The processor sees 256 MB of its memory at a time: games lose a little");
            p.row("Clocks it may reach", QString("%1 MHz, memory %2 MHz").arg(of("nvmlDeviceGetMaxClockInfo", 0)).arg(of("nvmlDeviceGetMaxClockInfo", 2)));
            // both edges of two clocks: what GDDR6X and GDDR7 carry in one of NVIDIA's MHz
            if (const double mhz = of("nvmlDeviceGetMaxClockInfo", 2), wide = number("nvmlDeviceGetMemoryBusWidth"); mhz > 9000 && wide > 0) p.row("Memory bandwidth", QString("%1 GB/s, %2 Gb/s a pin").arg(mhz * 2 * wide / 8000, 0, 'f', 0).arg(mhz * 2 / 1000, 0, 'f', 0));
            QStringList limits;
            for (const auto &[what, said] : {std::pair{3, "slows from %1 °C"}, {1, "forced down at %1 °C"}, {0, "off at %1 °C"}, {2, "memory up to %1 °C"}}) if (const unsigned t = of("nvmlDeviceGetTemperatureThreshold", what); t && t < 200) limits << QString(said).arg(t);
            p.row("Temperatures", limits.join(", ")).row("Fans", number("nvmlDeviceGetNumFans") ? QString::number(number("nvmlDeviceGetNumFans")) : QString());
            unsigned low = 0, high = 0;
            if (const auto f = reinterpret_cast<int (*)(void *, unsigned *, unsigned *)>(library::symbol(lib, "nvmlDeviceGetPowerManagementLimitConstraints")); f && f(card, &low, &high) == 0) p.row("Power limit", QString("%1 W now, from %2 to %3 W, %4 as it comes").arg(number("nvmlDeviceGetEnforcedPowerLimit") / 1000).arg(low / 1000).arg(high / 1000).arg(number("nvmlDeviceGetPowerManagementDefaultLimit") / 1000));
            const unsigned gen = number("nvmlDeviceGetMaxPcieLinkGeneration"), wide = number("nvmlDeviceGetMaxPcieLinkWidth"), now = number("nvmlDeviceGetCurrPcieLinkWidth");
            p.row("Link", QString("PCIe %1.0 x%2 now, up to %3.0 x%4 (it slows down at rest)").arg(number("nvmlDeviceGetCurrPcieLinkGeneration")).arg(now).arg(gen).arg(wide), now && now < wide ? "It has fewer lanes than it could use" : "");
            out->append(p);
            said = true;
        }
        if (const auto f = reinterpret_cast<int (*)()>(library::symbol(lib, "nvmlShutdown"))) f();
    }
    library::close(lib);
    return said;
}
QString screen(Part *p, Screen s, const QString &at, const QString &now) {
    if (s.name.startsWith(s.maker, Qt::CaseInsensitive)) s.name = s.name.mid(s.maker.size()).trimmed();
    p->head(s.maker + " " + s.name, s.maker, s.name, "screen").row("On", at);
    const double inches = std::hypot(s.cmWide, s.cmHigh) / 2.54;
    p->row("Panel", QString("%1 x %2, %3 inches, %4 dots an inch").arg(s.wide).arg(s.high).arg(inches, 0, 'f', 1).arg(inches > 0 ? std::hypot(s.wide, s.high) / inches : 0, 0, 'f', 0));
    p->row("Up to", QString::number(s.hz, 'f', 0) + " Hz" + (s.bits ? QString(", %1 bits a color").arg(s.bits) : ""));
    p->row("Now", now);
    if (s.slowest > 0 && s.hz > s.slowest) p->row("Refresh range", QString("%1 to %2 Hz").arg(s.slowest).arg(s.hz, 0, 'f', 0));
    if (s.srgb > 0) p->row("Colors", QString("%1 % of sRGB, %2 % of DCI-P3").arg(s.srgb * 100, 0, 'f', 0).arg(s.p3 * 100, 0, 'f', 0) + (s.gamma > 0 ? QString(", gamma %1").arg(s.gamma, 0, 'f', 1) : ""));
    p->row("Takes", s.colors.join(", ")).row("Can do", s.can.join(", ")).row("Sound", s.sound);
    if (s.lines) p->row("HDMI", QString("2.1, up to %1 Gb/s").arg(s.lines));
    if (s.hdrKinds.size() > 1) p->row("Kinds of HDR", s.hdrKinds.join(", "));
    if (s.hdr) p->row("HDR", s.nits > 0 ? QString("Yes: %1 nits at the most, %2 over the whole screen, by its own word").arg(s.nits, 0, 'f', 0).arg(s.fullNits, 0, 'f', 0) : QString("Yes"));
    p->row("Made in", s.week ? QString("week %1 of %2").arg(s.week).arg(s.year) : QString::number(s.year));
    return s.name;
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
Sort sortOf(const QString &name, const QStringList &classes) {
    const auto called = [&](const char *words) { return QRegularExpression(words, QRegularExpression::CaseInsensitiveOption).match(name).hasMatch(); };
    const auto is = [&](const char *c) { return std::any_of(classes.begin(), classes.end(), [&](const QString &x) { return x.startsWith(c); }); };
    // by name first: half of what is on a board says it is a keyboard, or nothing
    if (called("watch.*charg|magnetic charg")) return {"Watch charger", 0xF0597};
    if (called("ragtech|\\bups\\b|no-break")) return {"UPS", 0xF0084};
    if (called("\\bAi1300|power supply|\\bpsu\\b")) return {"Power supply", 0xF06A5};
    if (called("dashboard|display iii|\\blcd\\b")) return {"Small screen", 0xF0379};
    if (called("mystic light|\\bargb\\b|\\brgb\\b|aura|led controller")) return {"Lights", 0xF0335};
    if (called("receiver|slipstream|unifying|dongle")) return {"Wireless receiver", 0xF037D};
    if (called("micro(ph)?one?\\b|\\bmic\\b")) return {"Microphone", 0xF036C};
    if (called("keyboard")) return {"Keyboard", 0xF030C};
    if (called("mouse")) return {"Mouse", 0xF037D};
    if (called("gamepad|controller for|xbox|dualsense|joystick")) return {"Gamepad", 0xF0297};
    if (called("iphone|ipad|android|pixel|galaxy")) return {"Phone", 0xF011C};
    if (called("webcam|camera|\\bbrio\\b") || is("0e")) return {"Camera", 0xF05A0};
    if (called("bluetooth") || is("e0")) return {"Bluetooth", 0xF00AF};
    if (called("ethernet|\\bnic\\b|gigabit|network")) return {"Network", 0xF0200};
    if (called("wi-?fi|wireless|802\\.11")) return {"Wi-Fi", 0xF05A9};
    if (called("nvme|\\bssd\\b|sata|non-volatile")) return {"Storage", 0xF02CA};
    if (called("vga|display|3d controller|geforce|radeon")) return {"Graphics", 0xF08AE};
    if (called("audio|sound|\\bdac\\b") || is("01")) return {"Sound", 0xF057E};
    if (is("08") || called("mass storage|flash")) return {"Stick or card", 0xF02CA};
    if (called("usb|thunderbolt|xhci")) return {"USB ports", 0xF0553};
    if (called("encryption|psp|security")) return {"Security", 0xF0498};
    if (is("07")) return {"Printer", 0xF042A};
    if (is("03/01")) return {"Keyboard", 0xF030C};
    if (is("03/02")) return {"Mouse", 0xF037D};
    if (is("03")) return {"Control", 0xF0493};
    return {"Device", 0xF061A};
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

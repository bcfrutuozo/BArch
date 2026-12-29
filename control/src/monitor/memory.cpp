// The memory: what the firmware says of its slots, and what each DDR5 stick says of itself in its SPD (JEDEC JESD400-5), with
// its EXPO and XMP profiles. The bytes come from the kernel's spd5118 driver on Linux, from barch-lightsd on Windows (src/deep).
#include "part.h"

#include <QHash>


#include <algorithm>
#include <cmath>

namespace monitor {

// JEP106: how many banks to skip, then the maker, without the parity bit
QString chipMaker(int bank, int id) {
    static const QHash<int, QString> makers{{0x004E, "Samsung"}, {0x002D, "SK hynix"}, {0x002C, "Micron"}, {0x044D, "G.Skill"}, {0x021E, "Corsair"}, {0x0118, "Kingston"}, {0x051B, "Crucial"}, {0x044B, "ADATA"}, {0x046F, "Team Group"}, {0x030B, "Nanya"}, {0x0A11, "CXMT"},
        {0x0502, "Patriot"}, {0x0033, "Renesas"}, {0x0632, "Montage"}, {0x0A0C, "Richtek"}, {0x0B10, "Anpec"}, {0x0017, "Texas Instruments"}};
    const int at = (bank & 0x7F) << 8 | (id & 0x7F);
    return makers.value(at).isEmpty() ? QString("JEDEC %1 %2").arg(bank, 2, 16, QChar('0')).arg(id, 2, 16, QChar('0')).toUpper() : makers.value(at);
}
static int crc16(const QByteArray &d, int from, int n) {
    int c = 0;
    for (int i = from; i < from + n; ++i) { c ^= quint8(d[i]) << 8; for (int b = 0; b < 8; ++b) c = (c & 0x8000 ? c << 1 ^ 0x1021 : c << 1) & 0xFFFF; }
    return c;
}
bool parseSpd(const QByteArray &d, Spd *s) {
    const auto b = [&](int i) { return int(quint8(d[i])); };
    const auto w = [&](int i) { return b(i) | b(i + 1) << 8; };
    if (d.size() < 1024 || b(2) != 0x12 || crc16(d, 0, 510) != w(510)) return false;
    static const QHash<int, QString> kinds{{1, "RDIMM"}, {2, "UDIMM"}, {3, "SO-DIMM"}, {4, "LRDIMM"}, {5, "CUDIMM"}, {6, "CSO-DIMM"}, {8, "CAMM2"}};
    static const int sizes[] = {0, 4, 8, 12, 16, 24, 32, 48, 64};
    s->kind = kinds.value(b(3) & 15, "DIMM");
    s->gigabits = (b(4) & 31) <= 8 ? sizes[b(4) & 31] : 0;
    s->wide = 4 << (b(6) >> 5 & 3);
    s->groups = 1 << (b(7) >> 5);
    s->banks = 1 << (b(7) & 7);
    s->ranks = (b(234) >> 3 & 7) + 1;
    s->channels = 1 << (b(235) >> 5 & 3);
    s->bits = 8 << (b(235) & 7);
    s->corrects = b(235) >> 3 & 3;
    s->bytes = s->wide ? double(s->gigabits) / 8 * s->bits / s->wide * s->channels * s->ranks * 1073741824.0 : 0;
    s->revision = QString("%1.%2").arg(b(1) >> 4).arg(b(1) & 15);
    s->maker = chipMaker(b(512), b(513));
    if (b(516) && b(516) <= 0x53) s->made = QString("week %1 of 20%2").arg(b(516), 0, 16).arg(b(515), 2, 16, QChar('0'));          // the digits are the number's
    s->part = QString::fromLatin1(d.mid(521, 30)).section(QChar(0), 0, 0).trimmed();
    if (b(552) || b(553)) s->chips = chipMaker(b(552), b(553));
    if (b(554) && b(554) != 0xFF) s->stepping = QString::number(b(554), 16).toUpper();
    if (b(194) || b(195)) s->hub = chipMaker(b(194), b(195));
    if (b(198) || b(199)) s->power = chipMaker(b(198), b(199)) + ((b(200) & 15) < 3 ? QStringList{" PMIC5000", " PMIC5010", " PMIC5100"}[b(200) & 15] : QString());

    const auto volts = [](int v) { return (v >> 5 & 3) + (v & 31) * 0.05; };
    const auto profile = [&](const QString &name, int clock, int first, double vdd, double vddq, double vpp) {          // tCK, then tAA, tRCD, tRP, tRAS, tRC, tWR and tRFC in a row
        const int ck = w(clock);
        if (ck < 100 || ck > 1300) return;
        const auto turns = [&](int i) { return int((w(first + 2 * i) * 997LL / ck + 1000) / 1000); };          // JEDEC's own rounding
        s->profiles << Spd::Profile{name, int(std::lround(2e4 / ck)) * 100, (turns(0) + 1) / 2 * 2, turns(1), turns(2), turns(3), turns(4), double(w(first + 12)), vdd, vddq, vpp};
    };
    profile("JEDEC", 20, 30, 1.1, 1.1, 1.8);
    if (d.mid(832, 4) == "EXPO" && crc16(d, 832, 126) == w(958)) for (int i = 0; i < 2; ++i) if (const int at = 842 + 40 * i; b(at)) profile(QString("EXPO %1").arg(i + 1), at + 4, at + 6, volts(b(at)), volts(b(at + 1)), volts(b(at + 2)));
    if (b(640) == 0x0C && b(641) == 0x4A) for (int i = 0; i < 3; ++i) if (const int at = 704 + 64 * i; b(643) >> i & 1 && crc16(d, at, 62) == w(at + 62)) profile(QString("XMP %1").arg(i + 1), at + 5, at + 13, volts(b(at + 1)), volts(b(at + 2)), volts(b(at)));
    return true;
}

Part memory(const QList<QVariantMap> &l, const Slots &s) {
    double all = 0;
    int used = 0, runs = 0;
    QString type;
    for (const auto &m : l) if (m["size"].toDouble() > 0) { all += m["size"].toDouble(); ++used; type = m["type"].toString(); runs = m["runs"].toInt(); }
    Part p("Memory", 0xF035B, all > 0 ? QString("%1 GB of %2").arg(all / 1073741824.0).arg(type) : QString());
    if (all <= 0) return p;
    p.row("In all", QString("%1 GB of %2 in %3 sticks").arg(all / 1073741824.0).arg(type).arg(used));
    if (runs) p.row("Running at", QString("%1 MT/s, a clock of %2 MHz").arg(runs).arg(runs / 2));
    p.row("Slots", QString("%1, %2 of them empty").arg(l.size()).arg(l.size() - used) + (s.most > 0 ? QString("; up to %1 GB, by the firmware's word").arg(s.most / 1073741824.0) : QString()));
    p.row("Error correction", s.corrects);
    return p;
}
void sticks(Part *p, const QList<QVariantMap> &l, const QMap<int, QByteArray> &spd) {
    // the stick at the bus' address 0x50 + n is the firmware's nth slot; where the two disagree, they are taken in order
    QList<int> used;
    for (int i = 0; i < l.size(); ++i) if (l[i]["size"].toDouble() > 0) used << i;
    const QList<int> at = spd.keys();
    const bool same = std::all_of(at.begin(), at.end(), [&](int i) { return used.contains(i); });
    QString maker;          // its logo, shown for the whole part, but only when every stick fitted is the same brand
    bool mixed = false;
    for (int i = 0; i < l.size(); ++i) {
        const QVariantMap &m = l[i];
        if (m["size"].toDouble() <= 0) continue;
        const QString slot = m["slot"].toString();
        Spd s;
        const bool told = parseSpd(spd.value(same ? i : at.value(used.indexOf(i), -1)), &s);
        const int runs = m["runs"].toInt();
        int speed = m["speed"].toInt();
        for (const auto &x : std::as_const(s.profiles)) speed = std::max(speed, x.speed);
        if (told) {
            p->head(slot + ": " + s.maker + " " + s.part, s.maker, s.part, "memory");
            if (maker.isEmpty()) maker = s.maker; else if (s.maker != maker) mixed = true;
        } else p->head(slot + ": " + m["part"].toString());
        p->row("Part number", told ? s.part : m["part"].toString());
        p->row("Size", QString("%1 GB of %2").arg(m["size"].toDouble() / 1073741824.0).arg(m["type"].toString()) + (told ? " " + s.kind : m["form"].toString().isEmpty() ? QString() : " " + m["form"].toString()));
        p->row("Runs at", runs ? QString("%1 MT/s").arg(runs) : QString(), runs && speed && runs < speed ? QString("It is made for %1 MT/s: its EXPO or XMP profile is off in the BIOS").arg(speed) : "");
        if (!told) { p->row("Ranks", m["ranks"].toInt() ? QString::number(m["ranks"].toInt()) : QString()).row("Bank", m["bank"].toString()); continue; }
        p->row("Made by", s.maker + (s.made.isEmpty() ? "" : ", in " + s.made));
        p->row("Memory chips", QString("%1, %2 Gb each%3").arg(s.chips.isEmpty() ? "Maker not told" : s.chips).arg(s.gigabits).arg(s.stepping.isEmpty() ? "" : ", stepping " + s.stepping));
        p->row("Organized as", QString("%1Rx%2: %3, %4 chips, %5 groups of %6 banks").arg(s.ranks).arg(s.wide).arg(s.ranks == 1 ? QString("1 rank") : QString("%1 ranks").arg(s.ranks)).arg(s.bits / s.wide * s.channels * s.ranks).arg(s.groups).arg(s.banks));
        p->row("Bus", QString("%1 channels of %2 bits%3").arg(s.channels).arg(s.bits).arg(s.corrects ? ", with ECC" : ", no ECC but the one inside each chip"));
        for (const auto &x : std::as_const(s.profiles))
            p->row(x.name, QString("%1 MT/s at %2-%3-%4-%5, tRC %6, tRFC %7 ns, %8 V").arg(x.speed).arg(x.cl).arg(x.rcd).arg(x.rp).arg(x.ras).arg(x.rc).arg(x.rfc).arg(x.vdd, 0, 'f', 2) + (x.vddq != x.vdd ? QString(", VDDQ %1 V").arg(x.vddq, 0, 'f', 2) : "") + (x.vpp != 1.8 ? QString(", VPP %1 V").arg(x.vpp, 0, 'f', 2) : ""));
        p->row("Power regulator", s.power).row("Hub", s.hub.isEmpty() ? QString() : s.hub + ", with its own thermometer").row("Its SPD", "revision " + s.revision);
    }
    if (!maker.isEmpty() && !mixed) p->pictured(maker, maker, "memory");          // every stick is the one brand: its logo for the whole part, not just each one
}

}  // namespace monitor

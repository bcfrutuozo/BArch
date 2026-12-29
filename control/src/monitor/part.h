// What the two inventories (hardware_linux.cpp, hardware_win.cpp) are written with, and the parts that read the same on both
#pragma once
#include "hardware.h"
#include "picture.h"

#include <QMap>

namespace monitor {

inline QString glyph(uint c) { return QString::fromUcs4(reinterpret_cast<const char32_t *>(&c), 1); }

struct Part {
    QVariantMap at;
    QVariantList rows;
    Part(const QString &title, uint icon, const QString &about = {}) : at{{"title", title}, {"icon", glyph(icon)}, {"about", about}} {}
    Part &row(const QString &k, const QString &v, const QString &bad = {}) { if (!v.trimmed().isEmpty()) rows << QVariantMap{{"k", k}, {"v", v.trimmed()}, {"bad", bad}}; return *this; }
    Part &head(const QString &t) { rows << QVariantMap{{"k", t}, {"v", ""}, {"head", true}}; return *this; }
    // the same, for a sub-item (a stick, a disk, a screen, a network card, a sound or USB or PCIe device) with a logo looked for by
    // vendor and model (kind: cpu, board, gpu, memory, disk, system, screen, network, sound, usb, pcie)
    Part &head(const QString &t, const QString &vendor, const QString &model, const QString &kind) {
        QVariantMap m{{"k", t}, {"v", ""}, {"head", true}, {"vendor", vendor}, {"model", model}, {"kind", kind}};
        if (const QString pic = picture(vendor, model, kind); !pic.isEmpty()) m["picture"] = pic;
        rows << m;
        return *this;
    }
    Part &group(const QString &g) { if (!rows.isEmpty()) { QVariantMap m = rows.last().toMap(); m["group"] = g; rows.last() = m; } return *this; }
    Part &by(const QString &maker) { if (!rows.isEmpty()) { QVariantMap m = rows.last().toMap(); m["maker"] = maker; rows.last() = m; } return *this; }          // written where there is no logo of it
    // what a device is, on the head it was just given
    Part &sort(const Sort &s) { if (!rows.isEmpty() && s.icon) { QVariantMap m = rows.last().toMap(); m["glyph"] = glyph(s.icon); rows.last() = m; row("Kind", s.word); } return *this; }
    // the whole part's own photo (the Processor, the Board, the Graphics card), not a sub-item's
    Part &pictured(const QString &vendor, const QString &model, const QString &kind) {
        at["vendor"] = vendor;
        at["model"] = model;
        at["kind"] = kind;
        if (const QString pic = picture(vendor, model, kind); !pic.isEmpty()) at["picture"] = pic;
        return *this;
    }
};
struct Pci { QString at, kind, maker, name, driver, now, best, ids; };          // ids: 10de:2b85, who assembled it, its revision
QString shorter(QString maker);          // without its Inc. and Co.
QString slow(const Pci &p);          // why its link is narrow, or nothing
bool nvidia(QList<Part> *out, const QString &driver = {});          // the graphics card as NVIDIA's library tells it; false: there is none
Part memory(const QList<QVariantMap> &modules, const Slots &all);          // from parseModules() or parseSmbios()
void sticks(Part *p, const QList<QVariantMap> &modules, const QMap<int, QByteArray> &spd);          // each slot, with what its stick says of itself: by bus address, from 0x50
void chip(Part *p);          // what the processor says of itself
void health(Part *p, const Health &h);
void controller(Part *p, const QByteArray &identify);          // what an NVMe says it is
QString assembler(int id);          // who built the card around the chip, by its PCI number
QString screen(Part *p, Screen s, const QString &at, const QString &now);          // one more in the part: its name

}  // namespace monitor

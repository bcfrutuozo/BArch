#include "disk.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <functional>

namespace disks {

QStringList columns() { return {"-J", "-b", "-o", "NAME,PATH,TYPE,SIZE,START,FSTYPE,LABEL,UUID,PARTUUID,PARTLABEL,PARTTYPENAME,MOUNTPOINTS,FSUSED,PTTYPE,PARTTYPE,MODEL,SERIAL,TRAN,RM,HOTPLUG,RO,LOG-SEC"}; }

static QStringList mounts(const QJsonObject &o) { QStringList l; for (const QJsonValue &v : o["mountpoints"].toArray()) if (!v.toString().isEmpty()) l << v.toString(); return l; }
static double number(const QJsonValue &v) { return v.isString() ? v.toString().toDouble() : v.toDouble(); }

QList<Disk> read(const QByteArray &lsblk, const QByteArray &fstab, const QStringList &kept, const QStringList &freed) {
    struct Entry { QString what, where; };
    QList<Entry> table;
    for (const QByteArray &raw : fstab.split('\n')) {
        const QStringList f = QString::fromUtf8(raw).simplified().split(' ');
        if (f.size() >= 2 && !f[0].startsWith('#')) { QString what = f[0]; what.remove('"'); table << Entry{what, QString(f[1]).replace("\\040", " ")}; }
    }
    QList<Disk> out;
    for (const QJsonValue &v : QJsonDocument::fromJson(lsblk).object()["blockdevices"].toArray()) {
        const QJsonObject o = v.toObject();
        const QString type = o["type"].toString(), name = o["name"].toString();
        if ((type != "disk" && type != "loop") || name.startsWith("zram") || name.startsWith("ram") || number(o["size"]) <= 0) continue;
        Disk d;
        d.path = o["path"].toString();
        d.model = o["model"].toString().simplified();
        d.serial = o["serial"].toString().trimmed();
        d.bus = o["tran"].toString();
        d.size = number(o["size"]);
        d.table = o["pttype"].toString();
        d.loop = type == "loop";
        d.removable = o["rm"].toBool() || o["hotplug"].toBool() || d.bus == "usb";
        d.readOnly = o["ro"].toBool();
        if (d.model.isEmpty()) d.model = d.loop ? "Virtual disk" : "Disk";

        // ---- everything on it, however deep: what is mounted, encrypted, or this machine's own
        QString why;
        const auto because = [&](const QString &w) { if (why.isEmpty()) why = w; };
        bool encrypted = false, stacked = false;
        QString mine, busy;
        const std::function<void(const QJsonObject &)> each = [&](const QJsonObject &x) {
            const QString fs = x["fstype"].toString(), t = x["type"].toString();
            if (fs == "crypto_LUKS" || fs == "BitLocker" || t == "crypt") encrypted = true;
            if (t == "lvm" || t.startsWith("raid") || fs == "LVM2_member" || fs == "linux_raid_member" || fs == "zfs_member") stacked = true;
            const QStringList names{x["path"].toString(), "UUID=" + x["uuid"].toString(), "PARTUUID=" + x["partuuid"].toString(), "LABEL=" + x["label"].toString(), "PARTLABEL=" + x["partlabel"].toString()};
            for (const Entry &e : std::as_const(table)) if (!e.what.endsWith('=') && names.contains(e.what) && mine.isEmpty()) mine = e.where;
            for (const QString &m : mounts(x)) {
                if (m == "/" || m == "[SWAP]" || m.startsWith("/boot") || m == "/home" || m == "/usr" || m == "/var") because("This system runs from it.");
                else if (!m.startsWith("/run/media/") && !m.startsWith("/media/") && busy.isEmpty()) busy = m;
            }
            for (const QJsonValue &c : x["children"].toArray()) each(c.toObject());
        };
        each(o);
        if (!mine.isEmpty()) because("It is one of this machine's own: /etc/fstab mounts it at " + mine + ".");
        if (encrypted && !freed.contains(d.id())) { d.sealed = why.isEmpty(); because("Part of it is encrypted: what is in there cannot be seen, only lost."); }
        if (stacked) because("It is part of a larger volume.");
        if (!busy.isEmpty()) because("It is in use at " + busy + ".");
        if (!d.removable && !d.loop) because("It is inside the machine. Only sticks, cards and external disks are erased from here.");
        if (d.readOnly) because("It only lets itself be read.");
        if (kept.contains(d.id())) because("You protected it.");
        d.guard = why;

        // ---- its partitions, in their places, and the room between them
        const double sector = 512;          // START is in these, whatever the disk's own
        for (const QJsonValue &c : o["children"].toArray()) {
            const QJsonObject p = c.toObject();
            Part q;
            q.path = q.dev = p["path"].toString();
            q.holder = QStringList{"0x5", "0xf", "0x85"}.contains(p["parttype"].toString());
            q.size = number(p["size"]);
            q.start = number(p["start"]) * sector;
            q.partuuid = p["partuuid"].toString();
            q.about = p["parttypename"].toString();
            QJsonObject in = p;
            q.locked = p["fstype"].toString() == "crypto_LUKS" || p["fstype"].toString() == "BitLocker";
            while (in["children"].toArray().size() == 1) { in = in["children"].toArray()[0].toObject(); q.dev = in["path"].toString(); }          // what is inside, when it is open
            q.fs = in["fstype"].toString();
            q.label = in["label"].toString().isEmpty() ? p["label"].toString() : in["label"].toString();
            q.uuid = in["uuid"].toString();
            q.mounts = mounts(in);
            if (!in["fsused"].isNull() && !in["fsused"].isUndefined()) q.used = number(in["fsused"]);
            d.parts << q;
        }
        std::sort(d.parts.begin(), d.parts.end(), [](const Part &a, const Part &b) { return a.start < b.start; });
        if (d.parts.isEmpty()) {
            Part q;
            q.path = q.dev = d.path;
            q.size = d.size;
            q.fs = o["fstype"].toString();
            q.label = o["label"].toString();
            q.uuid = o["uuid"].toString();
            q.mounts = mounts(o);
            q.free = q.fs.isEmpty();
            q.locked = q.fs == "crypto_LUKS" || q.fs == "BitLocker";
            if (!o["fsused"].isNull() && !o["fsused"].isUndefined()) q.used = number(o["fsused"]);
            d.parts << q;
        } else {
            QList<Part> all;
            double at = 0;
            const double least = std::max(d.size * 0.002, 16.0 * 1048576);          // the alignment's crumbs are not room
            const auto gap = [&](double to) { if (to - at > least) { Part g; g.free = true; g.start = at; g.size = to - at; all << g; } };
            for (const Part &q : std::as_const(d.parts)) { gap(q.start); all << q; at = std::max(at, q.start + q.size); }
            gap(d.size);
            d.parts = all;
        }
        out << d;
    }
    std::stable_sort(out.begin(), out.end(), [](const Disk &a, const Disk &b) { return a.removable < b.removable; });
    return out;
}

QVariantMap map(const Disk &d) {
    QVariantList parts;
    for (const Part &p : d.parts) parts << QVariantMap{{"path", p.path}, {"dev", p.dev}, {"holder", p.holder}, {"fs", p.fs}, {"label", p.label}, {"about", p.about}, {"mounts", p.mounts}, {"size", p.size}, {"start", p.start}, {"used", p.used}, {"free", p.free}, {"locked", p.locked}, {"uuid", p.uuid}};
    return {{"path", d.path}, {"model", d.model}, {"serial", d.serial}, {"bus", d.bus}, {"size", d.size}, {"removable", d.removable}, {"loop", d.loop}, {"readOnly", d.readOnly}, {"guard", d.guard}, {"sealed", d.sealed}, {"table", d.table}, {"parts", parts}, {"id", d.id()}};
}
QString refuse(const Disk &d, const Disk &chosen, double needs) {
    if (d.path.isEmpty() || d.path != chosen.path || d.id() != chosen.id()) return "It is not the disk that was chosen any more: nothing was written.";
    if (!d.guard.isEmpty()) return d.guard;
    const auto said = [](double b) { return b < 1e9 ? QString::number(b / 1e6, 'f', 0) + " MB" : QString::number(b / 1e9, 'f', 1) + " GB"; };
    if (needs > d.size) return "It does not fit: it needs " + said(needs) + " and the disk has " + said(d.size) + ".";
    return {};
}


// ---- one partition
static bool windows(const QString &fs) { return fs == "vfat" || fs == "exfat" || fs == "ntfs"; }
const Part *same(const Disk &d, const Part &c) {
    for (const Part &p : d.parts) if (!p.free && !p.holder && p.path == c.path && p.path != d.path && p.start == c.start && p.size == c.size && p.fs == c.fs && p.uuid == c.uuid) return &p;
    return nullptr;
}
Room room(const Disk &d, const Part &p, double used) {
    Room r{p.size, p.size, false, {}};
    if (p.path == d.path) { r.why = "The disk has no partitions: the file system takes all of it."; return r; }
    if (p.locked) { r.why = "What is encrypted keeps its size."; return r; }
    for (qsizetype i = 0; i + 1 < d.parts.size(); ++i) if (d.parts[i].path == p.path && d.parts[i + 1].free) r.most += d.parts[i + 1].size;
    static const QHash<QString, double> least{{"ext4", 16e6}, {"ext3", 16e6}, {"ext2", 16e6}, {"btrfs", 256e6}, {"ntfs", 16e6}, {"vfat", 64e6}};          // that shrink where they are
    r.rebuild = p.fs == "exfat" || p.fs == "f2fs" || p.fs == "xfs";
    if (!r.rebuild && !least.contains(p.fs)) { r.why = p.fs.isEmpty() ? "There is no file system in it." : "This file system keeps its size."; return r; }
    // room to work in: a file system filled to the brim does not shrink, nor would it be of use
    if (used >= 0) r.least = std::min(p.size, std::max(r.rebuild ? 64e6 : least[p.fs], used * 1.08 + 48e6));
    return r;
}
QString unfit(const QString &fs, const QString &name, bool link, double size) {
    if (!windows(fs)) return {};
    if (link && fs != "ntfs") return "links to other files do not exist there";
    if (fs == "vfat" && size > 4294967295.0) return "no file there may pass 4 GB";
    for (const QChar c : name) if (c.unicode() < 32 || QString("<>:\"\\|?*").contains(c)) return "names there cannot have " + (c.unicode() < 32 ? QString("that character") : QString(c));
    if (name.endsWith('.') || name.endsWith(' ')) return "names there cannot end with a dot or a space";
    return {};
}
QString labelFor(const QString &fs, const QString &label) {
    QString l = label.simplified();
    if (fs == "vfat") { l = l.toUpper(); for (const QChar c : QString("*?.,;:/\\|+=<>[]\"")) l.remove(c); return l.left(11); }
    return l.left(fs == "exfat" ? 11 : fs == "ext4" ? 16 : fs == "xfs" ? 12 : fs == "ntfs" ? 32 : 64);
}
Kind_ kindOfPart(const QString &k) {
    if (k == "efi") return {"c12a7328-f81f-11d2-ba4b-00a0c93ec93b", "0xef"};
    if (k == "linux") return {"0fc63daf-8483-4772-8e79-3d69d8477de4", "0x83"};
    return {"ebd0a0a2-b9e5-4433-87c0-68b6b72699c7", "0x07"};
}

}  // namespace disks

#include "change.h"
#include "engine/operation.h"

#include <QDateTime>
#include <QDBusObjectPath>
#include <QDBusUnixFileDescriptor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QThread>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fcntl.h>
#include <map>
#include <sys/statvfs.h>
#include <thread>
#include <unistd.h>

namespace disks {

static const QVariantMap none;
static bool windows(const QString &fs) { return fs == "vfat" || fs == "exfat" || fs == "ntfs"; }
static QVariantMap how(const New &n) {
    QVariantMap m{{"take-ownership", !windows(n.fs)}, {"update-partition-type", true}};
    if (const QString l = labelFor(n.fs, n.label); !l.isEmpty()) m["label"] = l;
    if (!n.pass.isEmpty()) { m["encrypt.passphrase"] = n.pass; m["encrypt.type"] = "luks2"; }
    if (n.wipe) m["erase"] = "zero";
    return m;
}
static int patience(bool wipe) { return wipe ? 24 * 3600 : 1800; }

// ---- the whole disk
QString formatDisk(const Disk &chosen, const Rights &r, const New &n) {
    Disk d;
    if (const QString e = take(chosen, r, 0, &d); !e.isEmpty()) return e;
    QVariantMap whole;
    if (n.wipe) whole["erase"] = "zero";
    // sticks get the old table: TVs, cars and cameras know no other
    if (const QString e = why(call(object(d.path), "Block", "Format", {windows(n.fs) && n.pass.isEmpty() && d.size < 2e12 ? "dos" : "gpt", whole}, patience(n.wipe))); !e.isEmpty()) return e;
    settled(d.path);
    New one = n;
    one.wipe = false;          // done just above
    const QString e = why(call(object(d.path), "PartitionTable", "CreatePartitionAndFormat", {qulonglong(1048576), qulonglong(0), QString(), QString(), none, n.fs, how(one)}, patience(false)));
    settled(d.path);
    return e;
}
QString writeDisk(const Disk &chosen, const Rights &r, const QString &image, const Told &told, const std::atomic<bool> &stop) {
    Disk d;
    if (const QString e = take(chosen, r, plainSize(image), &d); !e.isEmpty()) return e;
    QString error;
    const int fd = opened(d.path, "rw", &error);
    if (fd < 0) return error;
    const Written w = writeImage(image, fd, d.size, told, stop);
    ::close(fd);
    settled(d.path, true);
    return w.error;
}
QString newTable(const Disk &chosen, const Rights &r, const QString &type) {
    Disk d;
    if (const QString e = take(chosen, r, 0, &d); !e.isEmpty()) return e;
    const QString e = why(call(object(d.path), "Block", "Format", {type == "dos" ? "dos" : "gpt", none}, 300));
    settled(d.path);
    return e;
}

// ---- one partition
// the last look at it, and it let go. Nothing below runs without this
static QString hold(const Disk &chosen, const Rights &r, const Part &p, Disk *d, Part *mine, bool release = true) {
    if (const QString e = still(chosen, r, 0, d); !e.isEmpty()) return e;
    const Part *it = same(*d, p);
    if (!it) return "The partition is not as it was when it was chosen: nothing was done. Look again.";
    *mine = *it;
    return release ? letGo(*it) : QString();
}
static double sizeNow(const QString &path) { QFile f("/sys/class/block/" + path.section('/', -1) + "/size"); return f.open(QIODevice::ReadOnly) ? f.readAll().trimmed().toDouble() * 512 : -1; }          // the kernel's own word
static void back(const Part &was) { if (!was.mounts.isEmpty() && !was.locked) { QString e; mounted(was.path, false, &e); } }          // it was mounted: so it is again

QString addPart(const Disk &chosen, const Rights &r, double start, double size, const New &n) {
    Disk d;
    if (const QString e = still(chosen, r, 0, &d); !e.isEmpty()) return e;
    if (d.table.isEmpty()) return "The disk has no partition table yet: make one first.";
    const bool room = std::any_of(d.parts.cbegin(), d.parts.cend(), [&](const Part &p) { return p.free && start >= p.start - 1 && start + size <= p.start + p.size + 1; });
    if (!room) return "That room is not free any more: nothing was done. Look again.";
    const QString e = why(call(object(d.path), "PartitionTable", "CreatePartitionAndFormat", {qulonglong(std::max(start, 1048576.0)), qulonglong(size), QString(), QString(), none, n.fs, how(n)}, patience(n.wipe)));
    settled(d.path);
    return e;
}
QString formatPart(const Disk &chosen, const Rights &r, const Part &p, const New &n) {
    Disk d; Part mine;
    if (const QString e = hold(chosen, r, p, &d, &mine); !e.isEmpty()) return e;
    const QString e = why(call(object(mine.path), "Block", "Format", {n.fs, how(n)}, patience(n.wipe)));
    settled(d.path);
    return e;
}
QString removePart(const Disk &chosen, const Rights &r, const Part &p) {
    Disk d; Part mine;
    if (const QString e = hold(chosen, r, p, &d, &mine); !e.isEmpty()) return e;
    const QString e = why(call(object(mine.path), "Partition", "Delete", {none}));
    settled(d.path);
    return e;
}
QString labelPart(const Disk &chosen, const Rights &r, const Part &p, const QString &label) {
    Disk d; Part mine;
    if (const QString e = hold(chosen, r, p, &d, &mine); !e.isEmpty()) return e;
    const QString e = why(call(object(mine.path), "Filesystem", "SetLabel", {labelFor(mine.fs, label), none}));
    settled(d.path);
    back(mine);
    return e;
}
static QString mend(const QString &path) {
    const QDBusMessage m = call(object(path), "Filesystem", "Repair", {none}, 6 * 3600);
    if (const QString e = why(m); !e.isEmpty()) return e;
    return m.arguments().value(0).toBool() ? QString() : QString("It could not be mended: copy what matters from it, then format it");
}
QString repairPart(const Disk &chosen, const Rights &r, const Part &p) {
    Disk d; Part mine;
    if (const QString e = hold(chosen, r, p, &d, &mine); !e.isEmpty()) return e;
    const QString e = mend(mine.path);
    settled(d.path);
    back(mine);
    return e;
}
QString typePart(const Disk &chosen, const Rights &r, const Part &p, const QString &kind) {
    Disk d; Part mine;
    if (const QString e = hold(chosen, r, p, &d, &mine, false); !e.isEmpty()) return e;
    const Kind_ k = kindOfPart(kind);
    const QString e = why(call(object(mine.path), "Partition", "SetType", {QString(d.table == "gpt" ? k.gpt : k.dos), none}));
    settled(d.path);
    return e;
}

double usedIn(const Part &p, QString *error) {
    if (p.used >= 0) return p.used;
    if (p.locked || p.fs.isEmpty()) return -1;
    const QString at = mounted(p.dev, true, error);
    if (at.isEmpty()) return -1;
    struct statvfs s{};
    const double used = ::statvfs(at.toLocal8Bit(), &s) == 0 ? double(s.f_blocks - s.f_bfree) * double(s.f_frsize) : -1;
    if (const QString e = why(call(object(p.dev), "Filesystem", "Unmount", {none})); !e.isEmpty()) *error = e;
    return used;
}

// the file system alone; 0: as much as its partition has
static QString fsSize(const Part &p, double size) {
    const bool inside = p.fs == "btrfs";          // btrfs changes only while mounted, the others only while not
    if (inside) { QString e; mounted(p.path, false, &e); if (!e.isEmpty()) return e; }
    const QString e = why(call(object(p.path), "Filesystem", "Resize", {qulonglong(size), none}, 6 * 3600));
    if (inside) call(object(p.path), "Filesystem", "Unmount", {none});
    return e;
}
QString resizePart(const Disk &chosen, const Rights &r, const Part &p, double size, const Told &told) {
    Disk d; Part mine;
    QString error;
    if (const QString e = hold(chosen, r, p, &d, &mine); !e.isEmpty()) return e;
    Part closed = mine;
    closed.used = -1;
    const double used = usedIn(closed, &error);
    if (used < 0) return error.isEmpty() ? "How full it is cannot be told: nothing was done." : error;
    const Room can = room(d, mine, used);
    if (!can.why.isEmpty()) return can.why;
    if (can.rebuild) return "This file system is not resized where it is.";
    size = std::floor(size / 1048576) * 1048576;
    if (size < can.least - 1048576 || size > can.most + 1048576) return "That size is not possible there.";
    told("checking the file system", 0, 0);
    // NTFS is only looked at by its own tool, which refuses one that Windows left unfinished: mending it here would hide that
    if (mine.fs != "btrfs" && mine.fs != "ntfs") if (const QString e = mend(mine.path); !e.isEmpty()) return e + ". Its size was not changed.";
    settled(d.path);
    QString e;
    if (size < mine.size) {
        told("shrinking the file system", 0, 0);
        // a little less than asked: a file system that ends after its partition is a lost one
        e = fsSize(mine, size - 4 * 1048576);
        if (!e.isEmpty()) { back(mine); return "The file system did not shrink, and the partition was not touched: " + e; }
        told("shrinking the partition", 0, 0);
        e = why(call(object(mine.path), "Partition", "Resize", {qulonglong(size), none}, 300));
        settled(d.path);
        if (const double s = sizeNow(mine.path); s < 0) return "The partition cannot be seen any more: unplug the disk and plug it again. " + e;
        else if (s < size - 4 * 1048576) return "The partition is smaller than its file system: do not write on it, and ask for help. " + e;
    } else if (size > mine.size) {
        told("growing the partition", 0, 0);
        e = why(call(object(mine.path), "Partition", "Resize", {qulonglong(size >= can.most - 2097152 ? 0 : size), none}, 300));
        settled(d.path);
        if (!e.isEmpty()) { back(mine); return e; }
    }
    told("fitting the file system to it", 0, 0);
    // the NTFS tool leaves its mark for Windows to look at it, and with the mark neither it nor Linux goes on. The mark is ours: one
    // that was there before stopped everything at the first step
    const bool marked = mine.fs == "ntfs";
    if (marked && size < mine.size) mend(mine.path);
    const QString fit = fsSize(mine, 0);
    if (marked && fit.isEmpty()) mend(mine.path);
    settled(d.path);
    back(mine);
    return !e.isEmpty() ? e : fit.isEmpty() ? QString() : "The partition has its new size, but the file system still has the old one: " + fit;
}

// ---- with the files out and back
namespace en = engine;
static const QStringList junk{"lost+found", "System Volume Information", "$RECYCLE.BIN"};
struct Count { double bytes = 0; size_t files = 0; };
static QString each(const en::fs::path &dir, bool top, const QString &fs, Count *c) {          // what is in it, and whether it can live over there
    en::Error e;
    std::map<QString, QString> seen;
    for (const en::fs::path &n : en::disk::names(dir, e)) {
        const QString name = QString::fromStdString(en::disk::utf8(n.filename()));
        if (top && junk.contains(name)) continue;
        const en::fs::path at = dir / n.filename();
        const en::Info i = en::disk::look(at, e);
        const QString shown = QString::fromStdString(en::disk::utf8(at));
        if (e) return "“" + shown + "” cannot be read: " + QString::fromStdString(en::disk::explain(e));
        if (i.kind == en::Kind::Other) return "“" + shown + "” is neither a file nor a folder: it cannot be copied";
        if (const QString no = unfit(fs, name, i.kind == en::Kind::Link, i.kind == en::Kind::File ? double(i.size) : 0); !no.isEmpty()) return "“" + shown + "” does not fit in the new file system: " + no;
        if (windows(fs)) { if (const QString twin = seen[name.toLower()]; !twin.isEmpty()) return "“" + shown + "” and “" + twin + "” would be the same name in the new file system"; seen[name.toLower()] = name; }
        ++c->files;
        if (i.kind == en::Kind::File) c->bytes += double(i.size);
        if (i.kind == en::Kind::Dir) if (const QString no = each(at, false, fs, c); !no.isEmpty()) return no;
    }
    return e ? "“" + QString::fromStdString(en::disk::utf8(dir)) + "” cannot be read: " + QString::fromStdString(en::disk::explain(e)) : QString();
}
static QString carry(const en::fs::path &from, const en::fs::path &to, const QString &stage, const Told &told, const std::atomic<bool> *stop, std::vector<en::Made> *made) {
    en::Error e;
    std::vector<en::Pair> what;
    for (const en::fs::path &n : en::disk::names(from, e)) if (!junk.contains(QString::fromStdString(en::disk::utf8(n.filename())))) what.push_back({from / n.filename(), to / n.filename()});
    if (e) return QString::fromStdString(en::disk::explain(e));
    if (what.empty()) return {};
    en::Operation op(false, std::move(what));
    if (!op.plan()) return QString::fromStdString(op.refused);
    if (!op.conflicts.empty()) return "Something is already there";
    std::atomic<bool> over{false};
    std::thread t([&] { op.run(); over = true; });
    while (!over) {
        if (stop && *stop) op.control.cancel();
        const en::Progress p = op.progress();
        told(stage, double(p.bytes), double(p.totalBytes));
        QThread::msleep(100);
    }
    t.join();
    if (stop && *stop) return "Stopped";
    if (!op.stopped.empty()) return QString::fromStdString(op.stopped);
    if (!op.fails.empty()) return "“" + QString::fromStdString(en::disk::utf8(op.fails[0].path)) + "”: " + QString::fromStdString(op.fails[0].why);
    if (op.skipped) return "Some files were left behind";
    if (const en::Error f = en::disk::flushAll(to); f) return QString::fromStdString(en::disk::explain(f));
    *made = std::move(op.made);
    return {};
}
static QString equal(const std::vector<en::Made> &made, const QString &stage, const Told &told, const std::atomic<bool> *stop) {
    double all = 0, done = 0;
    for (const en::Made &m : made) if (!m.dir) all += double(m.size);
    en::Control c;
    for (const en::Made &m : made) {
        if (stop && *stop) return "Stopped";
        en::Error e;
        const en::Info a = en::disk::look(m.from, e), b = en::disk::look(m.to, e);
        if (e || a.kind != b.kind || (a.kind == en::Kind::File && !en::disk::sameContent(m.from, m.to, c)) || (a.kind == en::Kind::Link && en::fs::read_symlink(m.from, e) != en::fs::read_symlink(m.to, e))) return "“" + QString::fromStdString(en::disk::utf8(m.to)) + "” is not equal to what it was copied from";
        if (!m.dir) told(stage, done += double(m.size), all);
    }
    return {};
}
QString rebuildPart(const Disk &chosen, const Rights &r, const Part &p, const New &n, double size, const QString &by, const Told &told, const std::atomic<bool> &stop) {
    Disk d; Part mine;
    QString error;
    if (const QString e = hold(chosen, r, p, &d, &mine); !e.isEmpty()) return e;
    if (mine.locked) return "What is encrypted has to be copied by hand.";
    // ---- out. Read only: nothing of it can change from here to the end
    const auto away = [&] { call(object(mine.path), "Filesystem", "Unmount", {none}); };
    const QString at = mounted(mine.path, true, &error);
    if (at.isEmpty()) return error;
    told("looking at the files", 0, 0);
    const en::fs::path from = en::disk::fromUtf8(at.toStdString());
    Count c;
    if (const QString e = each(from, true, n.fs, &c); !e.isEmpty()) { away(); back(mine); return e + ". Nothing was changed."; }
    const double least = c.bytes * 1.06 + double(c.files) * 4096 + 48e6, to = size > 0 ? size : mine.size;
    QDir().mkpath(by);
    en::Error e2;
    const double has = double(en::disk::freeSpace(en::disk::fromUtf8(by.toStdString()), e2));
    const auto said = [](double b) { return QString::number(b / 1e9, 'f', 1) + " GB"; };
    QString no;
    if (least > to) no = "Its files take " + said(least) + " and it would have " + said(to);
    else if (e2) no = "There is nowhere to keep the files meanwhile: " + QString::fromStdString(en::disk::explain(e2));
    else if (has < c.bytes * 1.02 + 1e9) no = "There is no room to keep the files meanwhile: they take " + said(c.bytes) + " and there are " + said(has);
    if (!no.isEmpty()) { away(); back(mine); return no + ". Nothing was changed."; }
    QString named = (mine.label.isEmpty() ? QString("disk") : mine.label) + QDateTime::currentDateTime().toString(" yyyy-MM-dd HH.mm.ss");
    named.replace('/', '-');
    const QString safe = by + "/" + named;
    if (!QDir().mkdir(safe)) { away(); back(mine); return "“" + safe + "” could not be made. Nothing was changed."; }
    const en::fs::path keep = en::disk::fromUtf8(safe.toStdString());
    const auto drop = [&] { std::error_code x; en::fs::remove_all(keep, x); };          // the folder made just above
    std::vector<en::Made> made;
    error = carry(from, keep, "copying the files out", told, &stop, &made);
    if (error.isEmpty() && made.size() != c.files) error = "Not every file came out";
    if (error.isEmpty()) error = equal(made, "checking the copy", told, &stop);
    away();
    if (!error.isEmpty()) { drop(); back(mine); return error + ". Nothing was changed in the disk."; }

    // ---- made again. From here on only the copy has the files: it is never removed on an error
    const auto lost = [&](const QString &e) { return e + ". Every file is safe in “" + safe + "”"; };
    told("making the file system", 0, 0);
    if (const QString e = hold(chosen, r, p, &d, &mine); !e.isEmpty()) return lost(e);
    if (size > 0 && std::abs(size - mine.size) > 1048576) {
        const Room can = room(d, mine, 0);
        if (size > can.most + 1048576) return lost("That size is not possible there");
        if (const QString e = why(call(object(mine.path), "Partition", "Resize", {qulonglong(size >= can.most - 2097152 ? 0 : std::floor(size / 1048576) * 1048576), none}, 300)); !e.isEmpty()) return lost(e);
        settled(d.path);
    }
    if (const QString e = why(call(object(mine.path), "Block", "Format", {n.fs, how(n)}, patience(n.wipe))); !e.isEmpty()) return lost(e);
    settled(d.path);
    QString dev = mine.path;
    if (!n.pass.isEmpty()) {
        const QString open = prop(object(mine.path), "Encrypted", "CleartextDevice").value<QDBusObjectPath>().path();
        dev = open.length() > 1 ? QString::fromUtf8(prop(open, "Block", "Device").toByteArray()).remove(QChar(0)) : QString();
        if (dev.isEmpty()) return lost("The new safe did not open");
    }
    // ---- and back
    const auto put = [&](bool ro) { const QString m = mounted(dev, ro, &error); return m; };
    QString there = put(false);
    if (there.isEmpty()) return lost(error);
    std::vector<en::Made> again;
    if (error = carry(keep, en::disk::fromUtf8(there.toStdString()), "copying them back", told, nullptr, &again); !error.isEmpty()) return lost(error);
    if (const QString e = why(call(object(dev), "Filesystem", "Unmount", {none})); !e.isEmpty()) return lost(e);          // so that what is compared comes from the disk
    there = put(true);
    if (there.isEmpty()) return lost(error);
    error = again.size() == made.size() ? equal(again, "checking every file", told, nullptr) : QString("Some files did not come back");
    call(object(dev), "Filesystem", "Unmount", {none});
    if (!error.isEmpty()) return lost(error);
    drop();
    if (!mine.mounts.isEmpty()) put(false);
    return {};
}

// ---- safes, and files as disks
QString unlock(const QString &path, const QString &pass) { return why(call(object(path), "Encrypted", "Unlock", {pass, none})); }
QString lock(const Part &p) { return letGo(p); }
QString attach(const QString &image, bool readOnly, QString *path) {
    const int fd = ::open(image.toLocal8Bit(), (readOnly ? O_RDONLY : O_RDWR) | O_CLOEXEC);
    if (fd < 0) return "It could not be opened";
    const QVariantMap options{{"read-only", readOnly}};
    const QDBusMessage r = call(bus + "Manager", "Manager", "LoopSetup", {QVariant::fromValue(QDBusUnixFileDescriptor(fd)), options});
    ::close(fd);
    *path = "/dev/" + r.arguments().value(0).value<QDBusObjectPath>().path().section('/', -1);
    if (const QString e = why(r); !e.isEmpty()) return e;
    settled(*path);
    return {};
}

}  // namespace disks

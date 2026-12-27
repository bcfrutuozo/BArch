#include "store.h"
#include "background.h"
#include "probe.h"
#include "raw.h"
#include "speed.h"
#include "sys.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>

#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

#include <utility>

namespace disks {

// ---- the window's
Store::Store(QObject *parent) : QObject(parent), m_timer(new QTimer(this)) {
    m_timer->setInterval(3000);
    connect(m_timer, &QTimer::timeout, this, &Store::look);
    m_timer->start();
    look();
    kit::run(this, {"python3", qEnvironmentVariable("BARCH_REPO") + "/agent/disk.py", "status", "--json"}, [this](int, const QByteArray &out, const QByteArray &) {
        const QJsonObject o = QJsonDocument::fromJson(out).object();
        for (const QJsonValue &v : o["disks"].toArray()) m_health[v["name"].toString()] = v.toObject().toVariantMap();
        m_health["problems"] = o["problems"].toArray().toVariantList();
        emit healthChanged();
    });
}
Store::~Store() { *m_gone = true; stop(); }

void Store::look() {
    files::pool()->start([this, gone = m_gone, r = rights(), first = m_formats.isEmpty()] {
        QVariantList l;
        for (const Disk &d : now(r.kept, r.freed)) l << map(d);
        QStringList can;
        if (first) for (const QString &t : {"vfat", "exfat", "ntfs", "ext4", "btrfs", "xfs", "f2fs"}) {
            const QDBusMessage r = call(bus + "Manager", "Manager", "CanFormat", {t}, 10);
            if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty()) continue;
            const QDBusArgument a = r.arguments().first().value<QDBusArgument>();
            bool ok = false;
            QString missing;
            a.beginStructure(); a >> ok >> missing; a.endStructure();
            if (ok) can << t;
        }
        QMetaObject::invokeMethod(qApp, [this, gone, l, can, first] {
            if (*gone) return;
            const bool same = l == m_list && (!first || can.isEmpty());
            m_list = l;
            if (first) m_formats = can;
            if (!same) emit changed();
        }, Qt::QueuedConnection);
    });
}

void Store::ask(const std::function<QString()> &call_, const QString &good) {
    files::pool()->start([this, gone = m_gone, call_, good] {
        const QString e = call_();
        QMetaObject::invokeMethod(qApp, [this, gone, e, good] { if (*gone) return; if (!e.isEmpty() || !good.isEmpty()) emit told(e.isEmpty() ? good : e, !e.isEmpty()); look(); }, Qt::QueuedConnection);
    });
}
void Store::mount(const QString &path) { ask([path] { const QVariantMap none; return why(call(object(path), "Filesystem", "Mount", {none})); }, "Mounted"); }
void Store::unmount(const QString &path) { ask([path] { const QVariantMap none; return why(call(object(path), "Filesystem", "Unmount", {none})); }, "Unmounted"); }
void Store::eject(const QString &path) {
    ask([path, r = rights()] {
        Disk d;
        for (const Disk &x : now(r.kept, r.freed)) if (x.path == path) d = x;
        for (const Part &p : std::as_const(d.parts)) if (!p.free) if (const QString e = disks::letGo(p); !e.isEmpty()) return e;
        const QVariantMap none;
        if (d.loop) return why(call(object(path), "Loop", "Delete", {none}));
        const QString drive = prop(object(path), "Block", "Drive").value<QDBusObjectPath>().path();
        return why(call(drive, "Drive", "PowerOff", {none}));
    }, "It can be pulled out");
}
void Store::check(const QString &path) {
    ask([path] {
        const QVariantMap none;
        const QDBusMessage r = call(object(path), "Filesystem", "Check", {none}, 3600);
        if (const QString e = why(r); !e.isEmpty()) return e;
        return r.arguments().value(0).toBool() ? QString() : QString("It has errors: copy what matters from it, then format it");
    }, "No errors found in it");
}

static Disk chosen(const QVariantMap &m) { Disk d; d.path = m["path"].toString(); d.model = m["model"].toString(); d.serial = m["serial"].toString(); d.size = m["size"].toDouble(); return d; }
void Store::begin(const QString &what, const QString &path, const QString &good, Work work) {
    if (!m_job.isEmpty()) { emit told("One thing at a time: something is still going on", true); return; }
    m_stop = std::make_shared<std::atomic<bool>>(false);
    m_job = {{"what", what}, {"path", path}, {"stage", "starting"}, {"done", 0.0}, {"all", 0.0}};
    m_timer->stop();          // no looks at a disk being written
    emit jobChanged();
    auto *t = QThread::create([this, gone = m_gone, stop = m_stop, what, path, good, work = std::move(work)] {
        auto last = std::make_shared<std::pair<QString, qint64>>();
        const auto said = [this, gone, last](const QString &stage, double done, double all) {
            const qint64 ms = QDateTime::currentMSecsSinceEpoch();
            if (last->first == stage && ms - last->second < 150 && done < all) return;
            *last = {stage, ms};
            QMetaObject::invokeMethod(qApp, [this, gone, stage, done, all] { if (*gone || m_job.isEmpty()) return; m_job["stage"] = stage; m_job["done"] = done; m_job["all"] = all; emit jobChanged(); }, Qt::QueuedConnection);
        };
        const QString e = work(*stop, said);
        QMetaObject::invokeMethod(qApp, [this, gone, what, path, good, e] {
            if (*gone) return;
            m_job.clear();
            m_timer->start();
            emit jobChanged();
            emit finished(what, path, e.isEmpty(), e.isEmpty() ? good : e);
            look();
        }, Qt::QueuedConnection);
    });
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
}
static Part part(const QVariantMap &m) { Part p; p.path = m["path"].toString(); p.dev = m["dev"].toString(); p.fs = m["fs"].toString(); p.label = m["label"].toString(); p.uuid = m["uuid"].toString(); p.size = m["size"].toDouble(); p.start = m["start"].toDouble(); p.used = m["used"].toDouble(); p.locked = m["locked"].toBool(); p.mounts = m["mounts"].toStringList(); return p; }
static New fresh(const QVariantMap &m) { return {m["fs"].toString(), m["label"].toString(), m["pass"].toString(), m["wipe"].toBool()}; }
void Store::letGo(const QString &id, bool on) { m_freed.removeAll(id); if (on) m_freed << id; look(); }
void Store::format(const QVariantMap &disk, const QVariantMap &how) {
    if (!how["pass"].toString().isEmpty()) letGo(disk["id"].toString(), true);          // the safe made here is not a stranger's
    begin("format", disk["path"].toString(), "Formatted, and empty", [d = chosen(disk), r = rights(), n = fresh(how)](std::atomic<bool> &, const auto &told) { told(n.wipe ? "erasing" : "formatting", 0, 0); return formatDisk(d, r, n); });
}
void Store::table(const QVariantMap &disk, const QString &type) {
    begin("table", disk["path"].toString(), "A new table, with nothing in it", [d = chosen(disk), r = rights(), type](std::atomic<bool> &, const auto &told) { told("making the table", 0, 0); return newTable(d, r, type); });
}
void Store::addPart(const QVariantMap &disk, double start, double size, const QVariantMap &how) {
    if (!how["pass"].toString().isEmpty()) letGo(disk["id"].toString(), true);
    begin("add", disk["path"].toString(), "The partition is ready", [=, d = chosen(disk), r = rights(), n = fresh(how)](std::atomic<bool> &, const auto &told) { told("making the partition", 0, 0); return disks::addPart(d, r, start, size, n); });
}
void Store::formatPart(const QVariantMap &disk, const QVariantMap &p, const QVariantMap &how) {
    if (!how["pass"].toString().isEmpty()) letGo(disk["id"].toString(), true);
    begin("format", disk["path"].toString(), "Formatted, and empty", [d = chosen(disk), r = rights(), p = part(p), n = fresh(how)](std::atomic<bool> &, const auto &told) { told(n.wipe ? "erasing" : "formatting", 0, 0); return disks::formatPart(d, r, p, n); });
}
void Store::removePart(const QVariantMap &disk, const QVariantMap &p) {
    begin("remove", disk["path"].toString(), "Deleted: its room is free", [d = chosen(disk), r = rights(), p = part(p)](std::atomic<bool> &, const auto &told) { told("deleting the partition", 0, 0); return disks::removePart(d, r, p); });
}
void Store::resizePart(const QVariantMap &disk, const QVariantMap &p, double size) {
    begin("resize", disk["path"].toString(), "It has its new size, with everything in it", [d = chosen(disk), r = rights(), p = part(p), size](std::atomic<bool> &, const auto &told) { return disks::resizePart(d, r, p, size, told); });
}
void Store::rebuildPart(const QVariantMap &disk, const QVariantMap &p, const QVariantMap &how, double size, const QString &by) {
    if (!how["pass"].toString().isEmpty()) letGo(disk["id"].toString(), true);
    begin("rebuild", disk["path"].toString(), "Done: every file is back, read again and equal", [d = chosen(disk), r = rights(), p = part(p), n = fresh(how), size, by](std::atomic<bool> &stop, const auto &told) { return disks::rebuildPart(d, r, p, n, size, by, told, stop); });
}
void Store::labelPart(const QVariantMap &disk, const QVariantMap &p, const QString &label) {
    begin("label", disk["path"].toString(), "Renamed", [d = chosen(disk), r = rights(), p = part(p), label](std::atomic<bool> &, const auto &told) { told("changing its name", 0, 0); return disks::labelPart(d, r, p, label); });
}
void Store::repairPart(const QVariantMap &disk, const QVariantMap &p) {
    begin("repair", disk["path"].toString(), "Looked over and in order", [d = chosen(disk), r = rights(), p = part(p)](std::atomic<bool> &, const auto &told) { told("repairing the file system", 0, 0); return disks::repairPart(d, r, p); });
}
void Store::typePart(const QVariantMap &disk, const QVariantMap &p, const QString &kind) {
    begin("type", disk["path"].toString(), "Its type changed", [d = chosen(disk), r = rights(), p = part(p), kind](std::atomic<bool> &, const auto &told) { told("changing its type", 0, 0); return disks::typePart(d, r, p, kind); });
}
void Store::room(const QVariantMap &disk, const QVariantMap &m) {
    files::pool()->start([this, gone = m_gone, d = chosen(disk), p = part(m), r = rights()] {
        Disk is;
        QString error = still(d, r, 0, &is);
        double used = -1;
        Room o;
        if (error.isEmpty()) {
            const Part *it = same(is, p);
            if (!it) error = "The partition is not as it was: look again";
            else if (o = disks::room(is, *it, -1); o.why.isEmpty()) { const Part mine = *it; used = usedIn(mine, &error); o = disks::room(is, mine, used); if (used < 0 && error.isEmpty()) error = "How full it is cannot be told"; }
        }
        const QVariantMap m2{{"least", o.least}, {"most", o.most}, {"rebuild", o.rebuild}, {"why", error.isEmpty() ? o.why : error}, {"used", used}};
        QMetaObject::invokeMethod(qApp, [this, gone, path = p.path, m2] { if (!*gone) emit roomKnown(path, m2); }, Qt::QueuedConnection);
    });
}
void Store::unlock(const QString &path, const QString &pass) { ask([path, pass] { return disks::unlock(path, pass); }, "Open"); }
void Store::lock(const QVariantMap &p) { ask([p = part(p)] { return disks::lock(p); }, "Closed"); }
void Store::attach(const QString &image, bool readOnly) {
    files::pool()->start([this, gone = m_gone, image, readOnly] {
        QString path;
        const QString e = disks::attach(image, readOnly, &path);
        QMetaObject::invokeMethod(qApp, [this, gone, e, path] { if (*gone) return; if (e.isEmpty()) emit attached(path); else emit told(e, true); look(); }, Qt::QueuedConnection);
    });
}
void Store::surface(const QVariantMap &disk) {
    begin("surface", disk["path"].toString(), "", [this, gone = m_gone, d = chosen(disk)](std::atomic<bool> &stop, const auto &said) {
        QString error;
        const int fd = opened(d.path, "r", &error, false);
        if (fd < 0) return error;
        const Surface s = readAll(of(fd), d.size, said, stop);
        ::close(fd);
        QMetaObject::invokeMethod(qApp, [this, gone, s] { if (!*gone) emit told(s.text, s.bad > 0); }, Qt::QueuedConnection);
        return s.bad > 0 ? s.text : QString();
    });
}
void Store::capacity(const QVariantMap &disk, bool whole) {
    begin("capacity", disk["path"].toString(), "It is as big as it says, and gave back everything. It is empty now: format it to use it.", [d = chosen(disk), r = rights(), whole](std::atomic<bool> &stop, const auto &told) {
        Disk is;
        if (const QString e = take(d, r, 0, &is); !e.isEmpty()) return e;
        QString error;
        const int fd = opened(d.path, "rw", &error);
        if (fd < 0) return error;
        error = tryAll(of(fd), is.size, whole, told, stop);
        ::close(fd);
        const QVariantMap none;
        call(object(d.path), "Block", "Format", {QString("empty"), none}, 300);          // no half table of before left there
        settled(d.path);
        return error;
    });
}
void Store::write(const QVariantMap &disk, const QString &image) {
    begin("write", disk["path"].toString(), "Written, read back and the same: “" + QFileInfo(image).fileName() + "” is in it", [d = chosen(disk), r = rights(), image](std::atomic<bool> &stop, const auto &told) { return writeDisk(d, r, image, told, stop); });
}
void Store::saveTo(const QVariantMap &disk, const QString &image) {
    begin("save", disk["path"].toString(), "Saved in “" + QFileInfo(image).fileName() + "”", [d = chosen(disk), image](std::atomic<bool> &stop, const auto &told) {
        QString error;
        const int fd = opened(d.path, "r", &error, false);          // only read: it may be in use
        if (fd < 0) return error;
        const Written w = saveImage(fd, d.size, image, told, stop);
        ::close(fd);
        return w.error;
    });
}
void Store::measure(const QString &path, const QString &folder) {
    begin("speed", path, "Measured", [this, gone = m_gone, path, folder](std::atomic<bool> &stop, const auto &told) {
        const auto tell = [this, gone, path](const Speed &s) { QMetaObject::invokeMethod(qApp, [this, gone, path, s] { if (!*gone) emit measured(path, {{"read", s.read}, {"write", s.write}, {"read1", s.read1}, {"write1", s.write1}, {"readMany", s.readMany}, {"writeMany", s.writeMany}, {"when", QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm")}}); }, Qt::QueuedConnection); };
        const Speed s = disks::measure(folder, [&](const QString &stage, double part, const Speed &so) { told(stage, part, 1); tell(so); }, stop);
        if (s.error.isEmpty()) tell(s);
        return s.error;
    });
}
void Store::compare(const QString &image) {
    begin("compare", image, "", [this, gone = m_gone, image](std::atomic<bool> &stop, const auto &told) {
        const QString sum = digest(image, told, stop), want = promised(image);
        if (sum.isEmpty()) return QString(stop ? "Stopped" : "It cannot be read");
        QMetaObject::invokeMethod(qApp, [this, gone, image, sum, want] { if (!*gone) emit compared(image, sum, want); }, Qt::QueuedConnection);
        return QString();
    });
}
QVariantMap Store::about(const QString &image) const {
    const QFileInfo f(image);
    return {{"name", f.fileName()}, {"path", image}, {"size", double(f.size())}, {"plain", plainSize(image)}, {"packed", packed(image)}, {"warn", kindOf(image)}, {"promised", !promised(image).isEmpty()}};
}
QString Store::folder(const QStringList &mounts) const {
    const QString home = QDir::homePath();
    for (const QString &m : mounts) {
        if (m == "/" || m == "/home") { const QString c = home + "/.cache"; if (QFileInfo(c).isWritable()) return c; }
        if (QFileInfo(m).isWritable()) return m;
    }
    return {};
}

}  // namespace disks

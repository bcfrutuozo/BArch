#include "store.h"
#include "background.h"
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

static const QString service = "org.freedesktop.UDisks2", root = "/org/freedesktop/UDisks2/";

// ---- udisks. Each call waits: from a thread of its own. The time is generous, for a password may be asked in between
static QString object(const QString &dev) { QString n = dev.section('/', -1); QString out; for (const QChar c : n) out += c.isLetterOrNumber() ? QString(c) : QString("_%1").arg(int(c.unicode()), 2, 16, QChar('0')); return root + "block_devices/" + out; }
static QDBusMessage call(const QString &path, const QString &interface, const QString &method, const QVariantList &args, int seconds = 180) {
    QDBusMessage m = QDBusMessage::createMethodCall(service, path, service + '.' + interface, method);
    m.setArguments(args);
    m.setInteractiveAuthorizationAllowed(true);
    return QDBusConnection::systemBus().call(m, QDBus::Block, seconds * 1000);
}
static QString why(const QDBusMessage &r) {
    if (r.type() != QDBusMessage::ErrorMessage) return {};
    if (r.errorName().contains("NotAuthorized")) return "Not allowed: the password was not given";
    if (r.errorName().endsWith("DeviceBusy")) return "Something is still using it";
    QString s = r.errorMessage();
    s.remove("GDBus.Error:");
    return s.section('\n', 0, 0);
}
static QVariant prop(const QString &path, const QString &interface, const QString &name) {
    QDBusMessage m = QDBusMessage::createMethodCall(service, path, "org.freedesktop.DBus.Properties", "Get");
    m.setArguments({service + '.' + interface, name});
    const QDBusMessage r = QDBusConnection::systemBus().call(m, QDBus::Block, 5000);
    return r.arguments().isEmpty() ? QVariant() : r.arguments().first().value<QDBusVariant>().variant();
}
static QString quietly(const QString &dev) { const QVariantMap none; return why(call(object(dev), "Filesystem", "Unmount", {none})); }

static QByteArray slurp(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
QList<Disk> now(const QStringList &kept) {
    QProcess p;
    p.start("lsblk", columns());
    p.waitForFinished(8000);
    return read(p.readAllStandardOutput(), slurp("/etc/fstab"), kept);
}

// the last look, and everything on it let go
static QString take(const Disk &chosen, const QStringList &kept, double needs, Disk *found) {
    for (const Disk &d : now(kept)) if (d.path == chosen.path) *found = d;
    if (const QString no = refuse(*found, chosen, needs); !no.isEmpty()) return no;
    if (prop(object(chosen.path), "Block", "HintSystem").toBool() && !found->loop && found->bus != "usb") return "The system says this disk is its own.";
    for (const Part &p : std::as_const(found->parts)) if (!p.mounts.isEmpty()) if (const QString e = quietly(p.path); !e.isEmpty()) return e;
    return {};
}
static int opened(const QString &dev, const QString &mode, QString *error) {          // O_EXCL: the kernel itself refuses one that is in use
    const QVariantMap options{{"flags", int(O_EXCL | O_CLOEXEC)}};
    const QDBusMessage r = call(object(dev), "Block", "OpenDevice", {mode, options});
    if (*error = why(r); !error->isEmpty()) return -1;
    const auto fd = r.arguments().value(0).value<QDBusUnixFileDescriptor>();
    const int mine = fd.isValid() ? ::fcntl(fd.fileDescriptor(), F_DUPFD_CLOEXEC, 3) : -1;
    if (mine < 0) *error = "It could not be opened";
    return mine;
}
static void settled(const QString &dev) { const QVariantMap none; call(object(dev), "Block", "Rescan", {none}, 30); QProcess::execute("udevadm", {"settle", "--timeout=10"}); }

QString formatDisk(const Disk &chosen, const QStringList &kept, const QString &type, const QString &label, bool wipe) {
    Disk d;
    if (const QString e = take(chosen, kept, 0, &d); !e.isEmpty()) return e;
    const bool fat = type == "vfat" || type == "exfat" || type == "ntfs";
    QVariantMap whole;
    if (wipe) whole["erase"] = "zero";
    // sticks get the old table: TVs, cars and cameras know no other
    if (const QString e = why(call(object(d.path), "Block", "Format", {fat && d.size < 2e12 ? "dos" : "gpt", whole}, wipe ? 24 * 3600 : 300)); !e.isEmpty()) return e;
    settled(d.path);
    QVariantMap how{{"take-ownership", !fat}, {"update-partition-type", true}};
    if (!label.isEmpty()) how["label"] = label;
    const QVariantMap none;
    const qulonglong start = 1048576, size = 0;          // to the end
    const QDBusMessage r = call(object(d.path), "PartitionTable", "CreatePartitionAndFormat", {start, size, QString(), QString(), none, type, how}, 1800);
    const QString e = why(r);
    settled(d.path);
    return e;
}
QString writeDisk(const Disk &chosen, const QStringList &kept, const QString &image, const std::function<void(const QString &, double, double)> &told, const std::atomic<bool> &stop) {
    Disk d;
    if (const QString e = take(chosen, kept, plainSize(image), &d); !e.isEmpty()) return e;
    QString error;
    const int fd = opened(d.path, "rw", &error);
    if (fd < 0) return error;
    const Written w = writeImage(image, fd, d.size, told, stop);
    ::close(fd);
    settled(d.path);
    return w.error;
}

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
    files::pool()->start([this, gone = m_gone, kept = m_kept, first = m_formats.isEmpty()] {
        QVariantList l;
        for (const Disk &d : now(kept)) l << map(d);
        QStringList can;
        if (first) for (const QString &t : {"vfat", "exfat", "ntfs", "ext4", "btrfs", "xfs", "f2fs"}) {
            const QDBusMessage r = call(root + "Manager", "Manager", "CanFormat", {t}, 10);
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
void Store::unmount(const QString &path) { ask([path] { return quietly(path); }, "Unmounted"); }
void Store::eject(const QString &path) {
    ask([path, kept = m_kept] {
        Disk d;
        for (const Disk &x : now(kept)) if (x.path == path) d = x;
        for (const Part &p : std::as_const(d.parts)) if (!p.mounts.isEmpty()) if (const QString e = quietly(p.path); !e.isEmpty()) return e;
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
void Store::format(const QVariantMap &disk, const QString &type, const QString &label, bool wipe) {
    begin("format", disk["path"].toString(), "Formatted, and empty", [d = chosen(disk), kept = m_kept, type, label, wipe](std::atomic<bool> &, const auto &told) { told(wipe ? "erasing" : "formatting", 0, 0); return formatDisk(d, kept, type, label, wipe); });
}
void Store::write(const QVariantMap &disk, const QString &image) {
    begin("write", disk["path"].toString(), "Written, read back and the same: “" + QFileInfo(image).fileName() + "” is in it", [d = chosen(disk), kept = m_kept, image](std::atomic<bool> &stop, const auto &told) { return writeDisk(d, kept, image, told, stop); });
}
void Store::saveTo(const QVariantMap &disk, const QString &image) {
    begin("save", disk["path"].toString(), "Saved in “" + QFileInfo(image).fileName() + "”", [d = chosen(disk), image](std::atomic<bool> &stop, const auto &told) {
        QString error;
        const QVariantMap options{{"flags", int(O_CLOEXEC)}};          // only read: it may be in use
        const QDBusMessage r = call(object(d.path), "Block", "OpenDevice", {QString("r"), options});
        if (error = why(r); !error.isEmpty()) return error;
        const auto fd = r.arguments().value(0).value<QDBusUnixFileDescriptor>();
        return fd.isValid() ? saveImage(fd.fileDescriptor(), d.size, image, told, stop).error : QString("It could not be opened");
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
QString Store::room(const QStringList &mounts) const {
    const QString home = QDir::homePath();
    for (const QString &m : mounts) {
        if (m == "/" || m == "/home") { const QString c = home + "/.cache"; if (QFileInfo(c).isWritable()) return c; }
        if (QFileInfo(m).isWritable()) return m;
    }
    return {};
}

}  // namespace disks

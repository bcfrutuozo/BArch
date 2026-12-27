#include "udisks.h"

#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QDBusUnixFileDescriptor>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QThread>

#include <cerrno>
#include <fcntl.h>

namespace disks {

static const QString service = "org.freedesktop.UDisks2";
QString object(const QString &dev) { QString n = dev.section('/', -1); QString out; for (const QChar c : n) out += c.isLetterOrNumber() ? QString(c) : QString("_%1").arg(int(c.unicode()), 2, 16, QChar('0')); return bus + "block_devices/" + out; }
QDBusMessage call(const QString &path, const QString &interface, const QString &method, const QVariantList &args, int seconds) {
    QDBusMessage m = QDBusMessage::createMethodCall(service, path, service + '.' + interface, method);
    m.setArguments(args);
    m.setInteractiveAuthorizationAllowed(true);
    // a partition whose table was just read again goes away for a moment, and comes back: what was asked of nothing did nothing, so it is asked again
    for (int i = 0;; ++i) {
        const QDBusMessage r = QDBusConnection::systemBus().call(m, QDBus::Block, seconds * 1000);
        if (i >= 40 || r.type() != QDBusMessage::ErrorMessage || !r.errorName().startsWith("org.freedesktop.DBus.Error.Unknown") || !QFileInfo::exists("/dev/" + path.section('/', -1))) return r;
        QThread::msleep(150);
    }
}
QString why(const QDBusMessage &r) {
    if (r.type() != QDBusMessage::ErrorMessage) return {};
    if (r.errorName().contains("NotAuthorized")) return "Not allowed: the password was not given";
    if (r.errorName().endsWith("DeviceBusy")) return "Something is still using it";
    QString s = r.errorMessage();
    s.remove("GDBus.Error:");
    return s.section('\n', 0, 0);
}
QVariant prop(const QString &path, const QString &interface, const QString &name) {
    QDBusMessage m = QDBusMessage::createMethodCall(service, path, "org.freedesktop.DBus.Properties", "Get");
    m.setArguments({service + '.' + interface, name});
    const QDBusMessage r = QDBusConnection::systemBus().call(m, QDBus::Block, 5000);
    return r.arguments().isEmpty() ? QVariant() : r.arguments().first().value<QDBusVariant>().variant();
}
QString letGo(const Part &p) {
    const QVariantMap none;
    if (!p.mounts.isEmpty()) if (const QString e = why(call(object(p.dev), "Filesystem", "Unmount", {none})); !e.isEmpty()) return e;
    return p.locked && p.dev != p.path ? why(call(object(p.path), "Encrypted", "Lock", {none})) : QString();
}
QString mounted(const QString &dev, bool readOnly, QString *error) {
    QVariantMap how;
    if (readOnly) how["options"] = "ro";
    const QDBusMessage r = call(object(dev), "Filesystem", "Mount", {how});
    *error = why(r);
    return error->isEmpty() ? r.arguments().value(0).toString() : QString();          // an error's first argument is its text
}

static QByteArray slurp(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
QList<Disk> now(const QStringList &kept, const QStringList &freed) {
    QProcess p;
    p.start("lsblk", columns());
    p.waitForFinished(8000);
    return read(p.readAllStandardOutput(), slurp("/etc/fstab"), kept, freed);
}

// the last look, and everything on it let go
QString still(const Disk &chosen, const Rights &r, double needs, Disk *found) {
    for (const Disk &d : now(r.kept, r.freed)) if (d.path == chosen.path) *found = d;
    if (const QString no = refuse(*found, chosen, needs); !no.isEmpty()) return no;
    if (prop(object(chosen.path), "Block", "HintSystem").toBool() && !found->loop && found->bus != "usb") return "The system says this disk is its own.";
    return {};
}
QString take(const Disk &chosen, const Rights &r, double needs, Disk *found) {
    if (const QString e = still(chosen, r, needs, found); !e.isEmpty()) return e;
    for (const Part &p : std::as_const(found->parts)) if (!p.free) if (const QString e = letGo(p); !e.isEmpty()) return e;
    return {};
}
int opened(const QString &dev, const QString &mode, QString *error, bool alone) {
    const QVariantMap options{{"flags", int((alone ? O_EXCL : 0) | O_CLOEXEC)}};
    const QDBusMessage r = call(object(dev), "Block", "OpenDevice", {mode, options});
    if (*error = why(r); !error->isEmpty()) return -1;
    const auto fd = r.arguments().value(0).value<QDBusUnixFileDescriptor>();
    const int mine = fd.isValid() ? ::fcntl(fd.fileDescriptor(), F_DUPFD_CLOEXEC, 3) : -1;
    if (mine < 0) *error = "It could not be opened";
    return mine;
}
void settled(const QString &dev, bool again) {
    const QVariantMap none;
    if (again) call(object(dev), "Block", "Rescan", {none}, 30);
    // udev has seen it, and udisks tells the same as the kernel, twice in a row
    for (int i = 0, good = 0; i < 60 && good < 2; ++i) {
        QProcess::execute("udevadm", {"settle", "--timeout=10"});
        bool same = true;
        const QString name = dev.section('/', -1);
        for (const QString &p : QDir("/sys/block/" + name).entryList({name + "*"}, QDir::Dirs)) {
            QFile f("/sys/block/" + name + "/" + p + "/size");
            const double real = f.open(QIODevice::ReadOnly) ? f.readAll().trimmed().toDouble() * 512 : -1;
            if (prop(object("/dev/" + p), "Block", "Size").toDouble() != real) same = false;
        }
        good = same ? good + 1 : 0;
        QThread::msleep(120);
    }
}


}  // namespace disks

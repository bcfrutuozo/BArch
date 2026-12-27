// What is asked of udisks, which asks for the password when it has to. Every call waits: never from the window's thread.
#pragma once
#include "disk.h"

#include <QDBusMessage>
#include <QVariant>

namespace disks {

inline const QString bus = "/org/freedesktop/UDisks2/";
struct Rights { QStringList kept, freed; };          // ids the user protected, and the ones whose encrypted parts may be lost
QString object(const QString &dev);          // /dev/sda1 -> its object
QDBusMessage call(const QString &path, const QString &interface, const QString &method, const QVariantList &args, int seconds = 180);          // generous: a password may be asked in between
QString why(const QDBusMessage &r);          // the error, or nothing
QVariant prop(const QString &path, const QString &interface, const QString &name);
QList<Disk> now(const QStringList &kept, const QStringList &freed = {});
QString still(const Disk &chosen, const Rights &r, double needs, Disk *found);          // the last look: is it that one, and may it be written? Empty, or why not
QString take(const Disk &chosen, const Rights &r, double needs, Disk *found);          // the same, and everything on it let go
QString letGo(const Part &p);          // unmounted, and its safe closed
QString mounted(const QString &dev, bool readOnly, QString *error);          // where
int opened(const QString &dev, const QString &mode, QString *error, bool alone = true);          // alone: the kernel itself refuses one that is in use
// until the system has seen what changed. again: read its table once more, after bytes written straight on it
void settled(const QString &dev, bool again = false);


}  // namespace disks

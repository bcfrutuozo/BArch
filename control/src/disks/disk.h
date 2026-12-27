// The disks as lsblk tells them, and above all which ones may never be written over. Pure (tests/test_disks.cpp).
#pragma once
#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariant>

namespace disks {

struct Part {
    QString path, fs, label, uuid, partuuid, about;          // about: "EFI System", from the table
    QStringList mounts;
    double size = 0, start = 0, used = -1;          // used: -1, not known (not mounted)
    bool free = false;          // room no partition has
    bool locked = false;          // LUKS; inside, once open, are the values of the file system above
};
struct Disk {
    QString path, model, serial, bus;
    double size = 0;
    bool removable = false, loop = false, readOnly = false;
    QString guard;          // why it may not be written over; empty: it may
    QList<Part> parts;
    QString id() const { return serial + '|' + model + '|' + QString::number(size, 'f', 0); }          // the same one, whatever letter it has now
};
// fstab: what this machine mounts by itself is never a disk to erase. kept: ids the user protected
QList<Disk> read(const QByteArray &lsblk, const QByteArray &fstab, const QStringList &kept);
QStringList columns();          // what lsblk is asked for
QVariantMap map(const Disk &d);
QString refuse(const Disk &d, const Disk &chosen, double needs);          // the last look before writing: is it still that one, and may it? Empty, or why not

}  // namespace disks

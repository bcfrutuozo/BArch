// The disks as lsblk tells them, and above all which ones may never be written over. Pure (tests/test_disks.cpp).
#pragma once
#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariant>

namespace disks {

struct Part {
    QString path, dev, fs, label, uuid, partuuid, about;          // dev: what is inside, when it is an open safe; about: "EFI System", from the table
    QStringList mounts;
    double size = 0, start = 0, used = -1;          // used: -1, not known (not mounted)
    bool free = false;          // room no partition has
    bool holder = false;          // an extended partition: it only holds others
    bool locked = false;          // LUKS; inside, once open, are the values of the file system above
};
struct Disk {
    QString path, model, serial, bus, table;          // table: gpt, dos or nothing
    double size = 0;
    bool removable = false, loop = false, readOnly = false;
    QString guard;          // why it may not be written over; empty: it may
    bool sealed = false;          // only because of what is encrypted in it: that one the user may let go
    QList<Part> parts;
    QString id() const { return serial + '|' + model + '|' + QString::number(size, 'f', 0); }          // the same one, whatever letter it has now
};
// fstab: what this machine mounts by itself is never a disk to erase. kept: ids the user protected
QList<Disk> read(const QByteArray &lsblk, const QByteArray &fstab, const QStringList &kept, const QStringList &freed = {});          // freed: ids whose encrypted parts may be lost
QStringList columns();          // what lsblk is asked for
QVariantMap map(const Disk &d);
QString refuse(const Disk &d, const Disk &chosen, double needs);          // the last look before writing: is it still that one, and may it? Empty, or why not


// ---- one partition
struct Room { double least = 0, most = 0; bool rebuild = false; QString why; };          // rebuild: only by taking the files out and back; why: not at all
Room room(const Disk &d, const Part &p, double used);          // how small and how big it may get where it is
const Part *same(const Disk &d, const Part &chosen);          // the partition that was chosen, if it is still there as it was
QString unfit(const QString &fs, const QString &name, bool link, double size);          // why a file cannot live in that file system, or nothing
QString labelFor(const QString &fs, const QString &label);          // as that file system can keep it
struct Kind_ { const char *gpt, *dos; };
Kind_ kindOfPart(const QString &kind);          // efi, data, linux -> the table's own numbers

}  // namespace disks

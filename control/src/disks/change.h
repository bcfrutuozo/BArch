// What changes a disk: whole, or one partition of it. Each function looks again at the disk before it touches it, waits for udisks,
// and returns the error or nothing. For a thread of their own; tests/disks-vm.sh tries every one in a virtual machine.
#pragma once
#include "raw.h"
#include "udisks.h"

namespace disks {

struct New { QString fs, label, pass; bool wipe = false; };          // pass: encrypted with it (LUKS)

QString formatDisk(const Disk &chosen, const Rights &r, const New &n);          // a table, and one partition that takes all of it
QString writeDisk(const Disk &chosen, const Rights &r, const QString &image, const Told &told, const std::atomic<bool> &stop);
QString newTable(const Disk &chosen, const Rights &r, const QString &type);          // gpt or dos, with nothing in it

QString addPart(const Disk &chosen, const Rights &r, double start, double size, const New &n);          // size 0: all the room there
QString formatPart(const Disk &chosen, const Rights &r, const Part &p, const New &n);
QString removePart(const Disk &chosen, const Rights &r, const Part &p);
QString resizePart(const Disk &chosen, const Rights &r, const Part &p, double size, const Told &told);          // the files stay
QString labelPart(const Disk &chosen, const Rights &r, const Part &p, const QString &label);
QString repairPart(const Disk &chosen, const Rights &r, const Part &p);
QString typePart(const Disk &chosen, const Rights &r, const Part &p, const QString &kind);          // efi, data, linux
// Another file system, another size, or both, with the files: copied to `by` (a folder with room), read back, and only then is the
// partition made again and filled. The copy in `by` goes away once every file is back and equal; if anything fails it stays, and the error says where.
QString rebuildPart(const Disk &chosen, const Rights &r, const Part &p, const New &n, double size, const QString &by, const Told &told, const std::atomic<bool> &stop);
double usedIn(const Part &p, QString *error);          // mounted only to read, for a moment, when it is not

QString unlock(const QString &path, const QString &pass);
QString lock(const Part &p);
QString attach(const QString &image, bool readOnly, QString *path);          // a file as if it were a disk

}  // namespace disks

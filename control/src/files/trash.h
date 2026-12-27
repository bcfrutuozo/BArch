// The trash (freedesktop's: files/ and info/), one per disk like every file manager here, and deleting for good. The one part of
// BArch Files that removes the user's files, kept apart from the rest and covered by tests/test_files.cpp.
#pragma once
#include "engine/disk.h"

#include <QDateTime>
#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

namespace files {

struct Purged { int done = 0; QStringList failed; QString error; };          // the names left, and why the first one was

QString homeTrash();                                   // ~/.local/share/Trash, which need not be there yet
QStringList allTrashes();                              // the ones there are: home's, and the .Trash-<uid> of this machine's other disks
bool isTrash(const QString &trash);                    // a real one of mine, by its name and its owner
QStringList trashNames(const QString &trash);          // what is in it now, hidden ones too
// removes these from the trash at `trash` (.../Trash). A name is one thing directly in files/: anything with a path in it is refused.
// A link is removed, never what it points to.
Purged purge(const QString &trash, const QStringList &names);

struct Thrown { QString from, trash, name; };          // name: what it is called in there
struct Throwing {
    QList<Thrown> done;
    QStringList homeless;          // on a share, or a disk without a trash: only deleting for good is left, and that is asked
    QList<QPair<QString, QString>> failed;          // path, why
};
Throwing toTrash(const QStringList &paths);
struct Origin { QString path; QDateTime when; };
Origin origin(const QString &trash, const QString &name);          // where it was and when it was thrown away
struct Restoring { QStringList back; QList<QPair<QString, QString>> failed; };
// to where they were; the folder is made again if it is gone, and a name taken meanwhile gets a number
Restoring restore(const QString &trash, const QStringList &names);

// deletes for good, asked for by name: never a disk's own folder, the home, or anything that holds them
Purged erase(const QStringList &paths, engine::Control &control);

}  // namespace files

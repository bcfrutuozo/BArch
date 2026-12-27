// What is inside a zip, a 7z, a tar...: listed by bsdtar (Windows has it too, as tar.exe), so an archive opens like a folder.
// Taking things out and making new ones is in Ops, always into a folder apart that only gets its name once it is complete.
#pragma once
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

#include <atomic>

class QProcess;

namespace files {

struct Packed { QString name; bool dir = false, link = false; qint64 size = 0; QDateTime modified; };          // name: its path inside
bool isArchive(const QString &name);
QString archiveStem(const QString &name);          // "a.tar.gz" -> "a"
// "/x/a.zip/dir": the archive and what is asked of it. Looks at the disk
struct Within { QString file, inside; };
Within within(const QString &path);
QList<Packed> parseTar(const QByteArray &list, const QDate &today);          // of `bsdtar -tv` in C.UTF-8; folders nobody wrote down are added
QList<Packed> packedList(const QString &file, QString *error, const std::atomic<bool> &stop);          // the last few are remembered
QList<Packed> packedIn(const QList<Packed> &all, const QString &inside);          // directly in a folder of it, with their names alone

QString tarProgram();
void quiet(QProcess &p);          // no terminal to ask a password on, and names in UTF-8
QString tarPattern(const QString &name);          // a name that is only itself
bool wantsPassword(const QString &error);

}  // namespace files

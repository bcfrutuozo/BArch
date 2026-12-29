// The rules of BArch Files with no window and no disk in them: names, sizes, dates, paths, mounts, git's answer, the colors of
// a text. Covered by tests/test_files.cpp.
#pragma once
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace files {

QString sizeText(qint64 bytes);
QString whenText(const QDateTime &when, const QDateTime &now);
QString fold(const QString &s);                                  // lower case, no accents: "Ação" is found by "acao"
bool nameMatches(const QString &name, const QString &query);     // every word somewhere in the name, or a pattern with * and ?

// what a search lets through besides the name; empty: anything
struct Filter {
    QString type, size, when;          // folder image video audio document text archive; small 1M 10M 100M 1G; today week month year
    bool empty() const { return type.isEmpty() && size.isEmpty() && when.isEmpty(); }
    bool operator==(const Filter &) const = default;
};
bool passes(const Filter &f, const QString &kind, const QString &name, qint64 bytes, const QDateTime &modified, const QDateTime &now);

struct Root { QString label, path; };
struct Crumb { QString label, path; };
QList<Crumb> crumbs(const QString &path, const QList<Root> &roots);          // from the closest root down
QString typedPath(QString text, const QString &here, const QString &home);   // what was typed in the path bar, as a clean path

struct Mount { QString source, target, type; bool readOnly = false; };
QList<Mount> parseMounts(const QString &mountinfo);
bool isNetwork(const QString &fsType);

struct Volume { QString label, path, device, type; qint64 size = 0; bool removable = false, mounted = false; };
QList<Volume> parseVolumes(const QByteArray &lsblkJson);         // what a person would call a disk: no swap, ESP or subvolumes
QList<Root> networkPlaces(const QList<Mount> &mounts);           // the shares of one server are one place

// git status --porcelain -z, as tags for what is directly in `prefix` (the folder's path in its repository, "" or "a/b/")
QHash<QString, QString> gitTags(const QByteArray &porcelain, const QString &prefix);

struct Line { bool found = false; int number = 0; QString text; };
Line findInText(const QByteArray &data, const QString &query);   // the first line with it, case ignored; never in a binary

// how a text's letters are written: UTF-8 but for what Windows and its old programs leave behind
enum class Letters { Utf8, Utf16, Utf16Swapped, Latin };
Letters lettersOf(const QByteArray &head);
QString decoded(const QByteArray &data, Letters l);              // the mark at the beginning too, if there is one
bool looksBinary(const QByteArray &head);
bool mostlyText(const QByteArray &head);                         // a log with some zeros in it: to be looked at, not edited
QString highlight(const QString &text, const QString &suffix, const QVariantMap &colors);          // as StyledText

}  // namespace files

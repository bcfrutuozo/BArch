#include "trash.h"
#include "core.h"
#include "engine/operation.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QUrl>

#ifndef Q_OS_WIN
#include <unistd.h>
#else
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#endif

namespace fs = std::filesystem;
namespace disk = engine::disk;
using engine::Info;
using engine::Kind;

namespace files {

static fs::path native(const QString &p) { return fs::path(p.toStdU16String()); }
static QString text(const engine::Error &e) { return QString::fromStdString(disk::explain(e)); }
static QString own() {
#ifndef Q_OS_WIN
    return ".Trash-" + QString::number(getuid());
#else
    return ".Trash-0";
#endif
}

QString homeTrash() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Trash"; }

bool isTrash(const QString &trash) {
    // a link in the place of any of them would lead the deleting elsewhere
    const QFileInfo t(trash), f(trash + "/files");
    if ((t.fileName() != "Trash" && t.fileName() != own()) || !f.isDir() || f.isSymLink() || t.isSymLink()) return false;
#ifndef Q_OS_WIN
    return f.ownerId() == getuid();
#else
    return true;
#endif
}

QStringList allTrashes() {
    QStringList list{homeTrash()};
#ifndef Q_OS_WIN
    QFile info("/proc/self/mountinfo");
    if (info.open(QIODevice::ReadOnly))
        for (const Mount &m : parseMounts(QString::fromUtf8(info.readAll()))) {
            if (isNetwork(m.type)) continue;          // a share that is away would hold the answer
            const QString t = QDir::cleanPath(m.target + "/" + own());
            if (!list.contains(t) && isTrash(t)) list << t;
        }
#endif
    return list;
}

QStringList trashNames(const QString &trash) {
    return QDir(trash + "/files").entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
}

// a folder and what is in it, from the inside out. It does not go through links, nor into another disk mounted inside
static engine::Error removeTree(const fs::path &p, const Info &i, engine::Control &c, fs::path &where) {
    if (!c.go()) return std::make_error_code(std::errc::operation_canceled);
    where = p;
    if (i.kind != Kind::Dir) return disk::removeFile(p);
    engine::Error first, e;
    std::vector<fs::path> list = disk::names(p, e);
    // folders thrown away without write permission still have to be emptied: they are the user's, and leaving
    if (disk::unlock(p, true) && e) list = disk::names(p, e);
    if (e) return e;
    fs::path bad;
    for (const fs::path &n : list) {
        const Info in = disk::look(p / n, e);
        if (in.kind == Kind::None && !e) continue;
        if (!e && in.mount != i.mount) e = std::make_error_code(std::errc::device_or_resource_busy);
        fs::path at = p / n;
        if (!e) e = removeTree(p / n, in, c, at);
        if (e && !first) { first = e; bad = at; }
        if (first == std::errc::operation_canceled) break;
    }
    if (first) { where = bad; return first; }
    where = p;
    return disk::removeDir(p);
}

Purged purge(const QString &trash, const QStringList &names) {
    Purged out;
    if (!isTrash(trash)) {
        out.failed = names;
        out.error = "This is not a trash";
        return out;
    }
    engine::Control c;
    for (const QString &name : names) {
        engine::Error e;
        if (name.isEmpty() || name == "." || name == ".." || name.contains('/') || name.contains('\\')) {
            e = std::make_error_code(std::errc::invalid_argument);
        } else {
            const fs::path at = native(trash + "/files/" + name);
            const Info i = disk::look(at, e);
            fs::path where;
            if (!e && i.kind != Kind::None) e = removeTree(at, i, c, where);          // gone already: only its note is left
        }
        if (e) {
            out.failed << name;
            if (out.error.isEmpty()) out.error = text(e);
            continue;
        }
        // where it came from, last: while the file is there it can still be put back
        QFile::remove(trash + "/info/" + name + ".trashinfo");
        ++out.done;
    }
    return out;
}

Purged erase(const QStringList &paths, engine::Control &control) {
    Purged out;
    const auto refuse = [&](const QString &p, const QString &why) { out.failed << p; if (out.error.isEmpty()) out.error = why; };
    const QString home = QFileInfo(QDir::homePath()).canonicalFilePath();
    for (const QString &p : paths) {
        const QString path = QDir::cleanPath(p), parent = QFileInfo(path).path();
        engine::Error e;
        const Info i = disk::look(native(path), e), above = disk::look(native(QFileInfo(parent).canonicalFilePath()), e);
        if (!QDir::isAbsolutePath(path) || path == parent || (i.kind == Kind::Dir && (home + '/').startsWith(QFileInfo(path).canonicalFilePath() + '/')))
            refuse(p, "This folder is never deleted from here");
        else if (i.kind == Kind::Dir && i.mount != above.mount) refuse(p, "A disk is mounted here");
        else if (i.kind == Kind::None && !e) continue;
        else {
            fs::path where;
            if (!e) e = removeTree(native(path), i, control, where);
            if (e == std::errc::operation_canceled) return out;
            if (e) refuse(p, text(e)); else ++out.done;
        }
    }
    return out;
}

#ifndef Q_OS_WIN
// the trash for what is in `dir`: home's if it is the same file system, else the one at the top of its disk, made if it can be
static QString trashFor(const QString &dir, QString *why) {
    engine::Error e;
    const fs::path at = native(QFileInfo(dir).canonicalFilePath());
    const Info here = disk::look(at, e);
    if (e || here.kind != Kind::Dir) { *why = e ? text(e) : "It is not there anymore"; return {}; }
    const QString home = homeTrash();
    QDir().mkpath(QFileInfo(home).path());
    const Info data = disk::look(native(QFileInfo(QFileInfo(home).path()).canonicalFilePath()), e);
    QString trash = home;
    if (here.device != data.device || here.mount != data.mount) {
        if (disk::lanes(at).network) return {};
        fs::path top = at;
        while (top.has_relative_path() && disk::look(top.parent_path(), e).mount == here.mount) top = top.parent_path();
        // a subvolume inside a disk has no place of its own for one
        if (disk::look(top, e).device != here.device) return {};
        trash = QDir::cleanPath(QString::fromStdString(top.string()) + '/' + own());
    }
    for (const QString &d : {trash, trash + "/files", trash + "/info"}) {
        if (disk::look(native(d), e).kind == Kind::None && disk::makeDir(native(d), 0700)) return {};
    }
    return isTrash(trash) ? trash : QString();
}

// to another place of the same disk
static engine::Error put(const fs::path &from, const fs::path &to) {
    engine::Error e = disk::rename(from, to, false), skip;
    if (e != std::errc::permission_denied) return e;
    const Info i = disk::look(from, skip);          // a read only folder has to be opened for its ".." to change
    if (i.kind != Kind::Dir || !disk::unlock(from, true)) return e;
    e = disk::rename(from, to, false);
    disk::unlock(e ? from : to, false, i.mode);
    return e;
}

Throwing toTrash(const QStringList &paths) {
    Throwing out;
    QHash<QString, QString> known;
    const QString home = QFileInfo(QDir::homePath()).canonicalFilePath();
    for (const QString &p : paths) {
        const QString path = QDir::cleanPath(p);
        const QFileInfo f(path);
        const QString dir = f.path();
        if (dir == path || (f.isDir() && !f.isSymLink() && (home + '/').startsWith(f.canonicalFilePath() + '/'))) { out.failed.append({p, "This folder is never deleted from here"}); continue; }
        if (!known.contains(dir)) {
            QString why;
            known[dir] = trashFor(dir, &why);
            if (!why.isEmpty()) { out.failed.append({p, why}); known.remove(dir); continue; }
        }
        const QString trash = known[dir];
        if (trash.isEmpty()) { out.homeless << p; continue; }
        if ((path + '/').startsWith(trash + '/') || (trash + '/').startsWith(path + '/')) { out.failed.append({p, "The trash cannot go to the trash"}); continue; }
        // the note first, and only if nobody has that name: whoever finds a file in there must find where it came from
        const QString real = QFileInfo(dir).canonicalFilePath() + '/' + f.fileName();
        const QString top = trash == homeTrash() ? QString() : QFileInfo(trash).path();
        const QByteArray note = "[Trash Info]\nPath=" + QUrl::toPercentEncoding(top.isEmpty() ? real : real.mid(top == "/" ? 1 : top.size() + 1), "/")
            + "\nDeletionDate=" + QDateTime::currentDateTime().toString("yyyy-MM-ddTHH:mm:ss").toLatin1() + "\n";
        QString name = f.fileName();
        engine::Error e;
        for (int tries = 0;; ++tries) {
            const fs::path to = native(trash + "/files/" + name);
            QFile info(trash + "/info/" + name + ".trashinfo");
            if (disk::look(to, e).kind != Kind::None || !info.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
                if (tries < 10000 && (QFileInfo::exists(info.fileName()) || disk::look(to, e).kind != Kind::None)) {
                    const qsizetype dot = f.fileName().lastIndexOf('.');
                    name = dot > 0 ? f.fileName().left(dot) + '.' + QString::number(tries + 2) + f.fileName().mid(dot) : f.fileName() + '.' + QString::number(tries + 2);
                    continue;
                }
                e = std::make_error_code(std::errc::permission_denied);
                break;
            }
            const bool written = info.write(note) == note.size() && info.flush();
            info.close();
            e = written ? put(native(path), to) : std::make_error_code(std::errc::no_space_on_device);
            if (e) info.remove();
            if (e != std::errc::file_exists) break;
        }
        if (e == std::errc::cross_device_link) out.homeless << p;
        else if (e) out.failed.append({p, text(e)});
        else out.done.append({path, trash, name});
    }
    return out;
}

Origin origin(const QString &trash, const QString &name) {
    QFile f(trash + "/info/" + name + ".trashinfo");
    Origin o;
    if (!f.open(QIODevice::ReadOnly)) return o;
    for (const QByteArray &line : f.read(65536).split('\n')) {
        if (line.startsWith("Path=") && o.path.isEmpty()) o.path = QUrl::fromPercentEncoding(line.mid(5).trimmed());
        else if (line.startsWith("DeletionDate=")) o.when = QDateTime::fromString(QString::fromLatin1(line.mid(13).trimmed()), Qt::ISODate);
    }
    if (!o.path.isEmpty() && !o.path.startsWith('/')) o.path = QDir::cleanPath(QFileInfo(trash).path() + '/' + o.path);
    return o;
}

Restoring restore(const QString &trash, const QStringList &names) {
    Restoring out;
    if (!isTrash(trash)) return out;
    for (const QString &name : names) {
        if (name.isEmpty() || name.contains('/') || name == "." || name == "..") continue;
        const QString to = QDir::cleanPath(origin(trash, name).path);
        if (to.isEmpty() || to == "/" || !to.startsWith('/')) { out.failed.append({name, "Nothing says where it was: drag it out instead"}); continue; }
        const QString dir = QFileInfo(to).path();
        if (!QDir().mkpath(dir)) { out.failed.append({name, "The folder it was in cannot be made again"}); continue; }
        const fs::path from = native(trash + "/files/" + name);
        fs::path at = native(to);
        engine::Error e, skip;
        for (int tries = 0; tries < 50; ++tries) {
            e = put(from, at);
            if (e != std::errc::file_exists && e != std::errc::directory_not_empty) break;
            at = at.parent_path() / engine::freeName(at.parent_path(), at.filename(), disk::look(from, skip).kind == Kind::Dir, false);
        }
        if (e) { out.failed.append({name, text(e)}); continue; }
        QFile::remove(trash + "/info/" + name + ".trashinfo");
        out.back << QString::fromStdString(disk::utf8(at));
    }
    return out;
}
#else
// Windows has its own trash, and it alone knows how to fill it; what comes out of it comes out in its own window
Throwing toTrash(const QStringList &paths) {
    Throwing out;
    for (const QString &p : paths) {
        engine::Error e;
        const fs::path at = native(QDir::toNativeSeparators(p));
        if (disk::look(at, e).kind == Kind::None) { out.failed.append({p, "It is not there anymore"}); continue; }
        const engine::Lanes l = disk::lanes(at);
        if (l.network || l.removable) { out.homeless << p; continue; }          // there it would be deleted without a word
        std::wstring from = at.native();
        from.append(2, L'\0');
        SHFILEOPSTRUCTW op{};
        op.wFunc = FO_DELETE;
        op.pFrom = from.c_str();
        op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT | FOF_WANTNUKEWARNING;
        const int code = SHFileOperationW(&op);
        if (code == 0 && !op.fAnyOperationsAborted) out.done.append({p, QString(), QFileInfo(p).fileName()});
        else out.failed.append({p, "Windows did not take it to the Recycle Bin: a program may be using it"});
    }
    return out;
}
Origin origin(const QString &, const QString &) { return {}; }
Restoring restore(const QString &, const QStringList &) { return {}; }
#endif

}  // namespace files

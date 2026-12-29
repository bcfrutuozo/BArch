#include "desk.h"
#include "linuxdrive.h"
#include "background.h"
#include "core.h"
#include "icons.h"
#include "trash.h"

#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

namespace files {

void Desk::run(const QStringList &command, std::function<void(int, const QByteArray &, const QByteArray &)> done, int seconds) {
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [p, done](int code, QProcess::ExitStatus how) {
        p->deleteLater();
        done(how == QProcess::NormalExit ? code : -1, p->readAllStandardOutput(), p->readAllStandardError());
    });
    connect(p, &QProcess::errorOccurred, this, [p, done](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;
        p->deleteLater();
        done(-1, {}, (p->program() + " is not installed").toUtf8());
    });
    QTimer::singleShot(seconds * 1000, p, &QProcess::kill);
    p->start(command.first(), command.mid(1));
}

void Desk::start(const QStringList &command, const QString &dir) {
    QStringList c = command;
#ifndef Q_OS_WIN
    // its own scope: closing Files, or running out of memory in one, must not take the other
    if (!QStandardPaths::findExecutable("uwsm").isEmpty()) c = QStringList{"uwsm", "app", "--"} + c;
#endif
    QProcess p;
    p.setProgram(c.first());
    p.setArguments(c.mid(1));
    if (!dir.isEmpty()) p.setWorkingDirectory(dir);
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    p.startDetached();
}

QStringList Desk::python(const QString &script) {
    const QString file = qEnvironmentVariable("BARCH_REPO") + "/agent/" + script;
#ifdef Q_OS_WIN
    return {"python", "-I", "-X", "utf8", file};
#else
    return {"python3", "-I", file};
#endif
}

void Desk::open(const QString &path) {
#ifdef Q_OS_WIN
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
#else
    start({"gio", "open", path});
#endif
}

void Desk::choose(const QString &path) {
#ifdef Q_OS_WIN
    start({"rundll32.exe", "shell32.dll,OpenAs_RunDLL", QDir::toNativeSeparators(path)});
#else
    Q_UNUSED(path);
#endif
}

// a desktop entry's name and file, from the folders they live in
static QPair<QString, QString> entry(const QString &id) {
    const QString file = QStandardPaths::locate(QStandardPaths::ApplicationsLocation, id);
    if (file.isEmpty()) return {};
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return {};
    bool in = false;
    for (const QString &line : QString::fromUtf8(f.readAll()).split('\n')) {
        if (line.startsWith('[')) in = line.trimmed() == "[Desktop Entry]";
        else if (in && line.startsWith("Name=")) return {line.mid(5).trimmed(), file};
    }
    return {id, file};
}

// what the page wants called: only the window's thread may copy it or let it go
static std::shared_ptr<QJSValue> hold(const QJSValue &f) { return std::make_shared<QJSValue>(f); }

void Desk::apps(const QString &path, const QJSValue &done) {
    const QString type = QFileInfo(path).isDir() ? QString("inode/directory") : mimeOf(QFileInfo(path).fileName()).name();
    run({"env", "LC_ALL=C", "gio", "mime", type}, [this, done](int, const QByteArray &out, const QByteArray &) {
        QVariantList list;
        QStringList ids;
        static const QRegularExpression rx("([^\\s:]+\\.desktop)");
        for (auto it = rx.globalMatch(QString::fromUtf8(out)); it.hasNext();) {
            const QString id = it.next().captured(1);
            if (ids.contains(id)) continue;
            ids << id;
            const auto e = entry(id);
            if (!e.second.isEmpty()) list.append(QVariantMap{{"id", e.second}, {"name", e.first}});
        }
        done.call({qjsEngine(this)->toScriptValue(list)});
    }, 10);
}

void Desk::openWith(const QString &app, const QStringList &paths) { start(QStringList{"gio", "launch", app} + paths); }

void Desk::terminal(const QString &dir) {
#ifdef Q_OS_WIN
    start({"wt.exe", "-d", QDir::toNativeSeparators(dir)});
#else
    start({"foot", "--working-directory=" + dir});
#endif
}

void Desk::edit(const QString &path) {
#ifdef Q_OS_WIN
    start({"wt.exe", "-d", QDir::toNativeSeparators(QFileInfo(path).path()), "nvim", QDir::toNativeSeparators(path)});
#else
    start({"foot", "--working-directory=" + QFileInfo(path).path(), "nvim", "--", path});
#endif
}

void Desk::editAsRoot(const QString &path) {
#ifndef Q_OS_WIN
    // sudoedit, not an editor run by root: Neovim stays mine, with my settings and plugins, over a copy, and only what was saved in
    // it is written back when it closes. It refuses links, so the file itself is named.
    const QString file = QFileInfo(path).canonicalFilePath().isEmpty() ? path : QFileInfo(path).canonicalFilePath();
    start({"foot", "-T", "Root: " + file, "sh", "-c",
           "printf 'Editing as root: %s\\nIt is written when Neovim closes.\\n\\n' \"$1\"; "
           "SUDO_EDITOR=nvim sudoedit -- \"$1\" || { printf '\\nThe file was not changed. Enter closes this window. '; read -r _; }",
           "sh", file});
#else
    Q_UNUSED(path);
#endif
}

void Desk::editable(const QString &path, const QJSValue &done) {
    pool()->start([job = std::make_shared<Job>(), path, held = hold(done)] {
        const bool yes = files::editable(path);
        Job::deliver(job, [held, yes] { std::exchange(*held, {}).call({yes}); });
    });
}

QString Desk::uris(const QStringList &paths) const {
    QString s;
    for (const QString &p : paths) s += QUrl::fromLocalFile(p).toString(QUrl::FullyEncoded) + "\r\n";
    return s;
}

void Desk::notify(const QString &title, const QString &text) {
#ifndef Q_OS_WIN
    run({"barch", "notify", "--app", "BArch Files", "--", title, text}, [](int, const QByteArray &, const QByteArray &) {}, 10);
#else
    Q_UNUSED(title);
    Q_UNUSED(text);
#endif
}

void Desk::copyText(const QString &text) { QGuiApplication::clipboard()->setText(text); }

static QString reason(int code, const QByteArray &err) {
    if (code == 0) return {};
    QString e = QString::fromUtf8(err).trimmed().section('\n', -1);
    const qsizetype at = e.lastIndexOf(": ");          // udisks puts its error's class before what happened
    if (e.contains("GDBus.Error") && at > 0) e = e.mid(at + 2);
    if (e.contains("busy", Qt::CaseInsensitive)) e = "A program is still using it";
    return e.isEmpty() ? QString("It did not work") : e;
}

#ifdef Q_OS_WIN
static QString linuxDrive(const char *what) {
    QProcess p;          // it stays while the drive is open: nothing of this program's may be held by it
    p.setProgram("pythonw");
    p.setArguments({linuxdrive::script(), what});
    p.setStandardInputFile(QProcess::nullDevice());
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    return p.startDetached() ? QString() : QString("Python is not installed");
}
#endif

void Desk::mount(const QString &device, const QJSValue &done) {
#ifdef Q_OS_WIN
    if (device == linuxdrive::kDevice) { done.call({linuxDrive("unlock")}); return; }
#endif
    run({"udisksctl", "mount", "-b", device}, [done](int code, const QByteArray &, const QByteArray &err) { done.call({reason(code, err)}); });
}

void Desk::eject(const QString &device, const QJSValue &done) {
#ifdef Q_OS_WIN
    if (device == linuxdrive::kDevice) { done.call({linuxDrive("lock")}); return; }
#endif
    // One the system mounts by itself (fstab: the Toolkit) lives in this machine: it stays in the list, a click from being back.
    // The power goes only from a visitor, since only unplugging and plugging it again brings a disk back from that.
    run({"findmnt", "-sn", "-o", "TARGET", "-S", device}, [this, device, done](int, const QByteArray &resident, const QByteArray &) {
        // unmounting writes what is still in memory
        run({"udisksctl", "unmount", "-b", device}, [this, device, done, stays = !resident.trimmed().isEmpty()](int code, const QByteArray &, const QByteArray &err) {
            if (code != 0 || stays) { done.call({reason(code, err)}); return; }
            run({"udisksctl", "power-off", "-b", device}, [done](int, const QByteArray &, const QByteArray &) { done.call({QString()}); });          // unmounted is already safe
        }, 300);
    });
}

void Desk::details(const QString &what, const QString &path, const QJSValue &done) {
    run(python("fileinfo.py") + QStringList{what, "--", path}, [this, done](int code, const QByteArray &out, const QByteArray &err) {
        QVariantMap answer = QJsonDocument::fromJson(out).object().toVariantMap();
        if (answer.isEmpty()) answer = {{"error", reason(code ? code : 1, err)}};
        done.call({qjsEngine(this)->toScriptValue(answer)});
    }, 900);          // the hash of a game's file takes its time
}

void Desk::trashed(const QJSValue &done) {
    pool()->start([this, job = std::make_shared<Job>(), held = hold(done)] {
        QStringList paths;
        for (const QString &t : allTrashes()) for (const QString &n : trashNames(t)) paths << t + "/files/" + n;
        Job::deliver(job, [this, held, paths] { std::exchange(*held, {}).call({qjsEngine(this)->toScriptValue(paths)}); });
    });
}

void Desk::purge(const QStringList &paths, const QJSValue &done) {
    pool()->start([job = std::make_shared<Job>(), paths, held = hold(done)] {
        QHash<QString, QStringList> of;
        for (const QString &p : paths) if (const QFileInfo f(p); QFileInfo(f.path()).fileName() == "files") of[QFileInfo(f.path()).path()] << f.fileName();
        Purged all;
        for (auto it = of.cbegin(); it != of.cend(); ++it) {
            const Purged p = files::purge(it.key(), it.value());
            all.done += p.done;
            all.failed += p.failed;
            if (all.error.isEmpty()) all.error = p.error;
        }
        const QString failed = all.failed.isEmpty() ? QString() : QString("%1 could not be deleted (%2): %3").arg(all.failed.size()).arg(all.failed.first(), all.error);
        Job::deliver(job, [held, n = all.done, failed] { std::exchange(*held, {}).call({n, failed}); });
    });
}

void Desk::versions(const QString &path, bool backup, const QJSValue &done) {
    run(python("versions.py") + QStringList{backup ? "backup" : "local", "--", path}, [this, done](int, const QByteArray &out, const QByteArray &) {
        QVariantList list;
        const QDateTime now = QDateTime::currentDateTime();
        for (const QJsonValue &v : QJsonDocument::fromJson(out).array()) {
            QVariantMap m = v.toObject().toVariantMap();
            m["when"] = whenText(QDateTime::fromSecsSinceEpoch(m["time"].toLongLong()), now);
            m["sizeText"] = m.contains("size") ? sizeText(m["size"].toLongLong()) : QString();
            list.append(m);
        }
        done.call({qjsEngine(this)->toScriptValue(list)});
    }, 60);
}

void Desk::openVersion(const QString &path, const QString &kind, const QString &id, const QJSValue &done) {
    run(python("versions.py") + QStringList{"get", kind, id, "--", path}, [this, done](int code, const QByteArray &out, const QByteArray &err) {
        const QString file = QString::fromUtf8(out).trimmed();
        if (code == 0 && !file.isEmpty()) open(file);
        done.call({reason(code, err)});
    }, 600);
}

void Desk::versionFile(const QString &path, const QString &kind, const QString &id, const QJSValue &done) {
    run(python("versions.py") + QStringList{"get", kind, id, "--", path}, [done](int code, const QByteArray &out, const QByteArray &err) {
        done.call({QString::fromUtf8(out).trimmed(), reason(code, err)});
    }, 600);
}

void Desk::compare(const QString &old, const QString &now, const QJSValue &done) {
    // the user's git may color, page or hand it to another program: none of that here
    run({"git", "-c", "core.quotepath=false", "--no-pager", "diff", "--no-index", "--no-color", "--no-ext-diff", "--no-textconv", "-U3", "--", old, now}, [this, done](int code, const QByteArray &out, const QByteArray &err) {
        QVariantList list;
        if (code > 1 || code < 0) { done.call({qjsEngine(this)->toScriptValue(list), reason(code, err)}); return; }
        static const QRegularExpression hunk("^@@ -(\\d+)(?:,\\d+)? \\+(\\d+)(?:,\\d+)? @@");
        int a = 0, b = 0;
        bool in = false, binary = false;
        for (const QString &line : QString::fromUtf8(out).split('\n')) {
            if (list.size() >= 20000) break;
            if (const auto m = hunk.match(line); m.hasMatch()) {
                a = m.captured(1).toInt(); b = m.captured(2).toInt(); in = true;
                list.append(QVariantMap{{"kind", "@"}, {"text", "Line " + m.captured(2)}, {"a", QString()}, {"b", QString()}});
            } else if (!in) binary = binary || line.startsWith("Binary files");
            else if (line.startsWith('+')) list.append(QVariantMap{{"kind", "+"}, {"text", line.mid(1)}, {"a", QString()}, {"b", QString::number(b++)}});
            else if (line.startsWith('-')) list.append(QVariantMap{{"kind", "-"}, {"text", line.mid(1)}, {"a", QString::number(a++)}, {"b", QString()}});
            else if (line.startsWith(' ')) list.append(QVariantMap{{"kind", " "}, {"text", line.mid(1)}, {"a", QString::number(a++)}, {"b", QString::number(b++)}});
        }
        done.call({qjsEngine(this)->toScriptValue(list), binary ? QString("They are different, and not texts") : QString()});
    }, 60);
}

}  // namespace files

#include "platformcommand.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace {

#ifdef Q_OS_WIN
// Git for Windows' bash (its bin/bash.exe puts the POSIX tools on PATH), never System32's, which is WSL's
QString gitBash() {
    const QString git = QStandardPaths::findExecutable("git");
    if (!git.isEmpty()) {
        const QString bash = QFileInfo(git).dir().absoluteFilePath("../bin/bash.exe");
        if (QFile::exists(bash)) return QDir::cleanPath(bash);
    }
    return "C:/Program Files/Git/bin/bash.exe";
}

// the repo's barch (this program runs from <repo>/control/build/<preset>[/dist]); Windows has no ~/.local/bin/barch
QString repoBarch() {
    QDir d(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 5; ++i) {
        const QString f = d.absoluteFilePath("bin/.local/bin/barch");
        if (QFile::exists(f)) return f;
        if (!d.cdUp()) break;
    }
    return {};
}
#endif

}  // namespace

// The shared Stores run Linux commands; on Windows the few they use are mapped: sh to Git's bash, python3
// to python -X utf8, and a script (barch above all) run by that bash. Elsewhere the command is left as it is.
QStringList platformCommand(QStringList c) {
#ifdef Q_OS_WIN
    if (c.isEmpty()) return c;
    QString &prog = c.first();
    if (prog == "sh" || prog == "bash") {
        prog = gitBash();
    } else if (prog == "python3") {
        prog = "python";
        c.insert(1, "utf8");          // its output in UTF-8, not the console's code page (cp1252 into a pipe)
        c.insert(1, "-X");
    } else if (prog.endsWith("/.local/bin/barch") && !QFile::exists(prog)) {
        const QString barch = repoBarch();
        if (!barch.isEmpty()) c = QStringList{gitBash(), barch} + c.mid(1);
    } else if (QFileInfo(prog).isFile() && !prog.endsWith(".exe", Qt::CaseInsensitive)) {
        c.prepend(gitBash());
    }
#endif
    return c;
}

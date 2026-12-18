#include "process.h"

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
QStringList Process::platformCommand(QStringList c) {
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

Process::Process(QObject *parent) : QObject(parent) {
    connect(&m_process, &QProcess::started, this, &Process::started);
    connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) { finish(code, status); });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) finish(127, QProcess::CrashExit);      // a command that is not there
    });
}

Process::~Process() {
    disconnect(&m_process, nullptr, this, nullptr);
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished(500);
    }
}

void Process::setCommand(const QStringList &command) {
    if (command == m_command) return;
    m_command = command;
    emit commandChanged();
}

void Process::setRunning(bool running) {
    if (running == m_running) return;
    if (!running) {
        m_process.terminate();
        return;
    }
    if (m_command.isEmpty()) return;
    m_running = true;
    emit runningChanged();
    const QStringList c = platformCommand(m_command);
    m_process.start(c.first(), c.mid(1), QIODevice::ReadOnly);
}

// the streams first, then exited: the callers read what was collected in onExited
void Process::finish(int code, int status) {
    m_running = false;
    const QByteArray out = m_process.readAllStandardOutput();
    QByteArray err = m_process.readAllStandardError();
    if (err.isEmpty() && m_process.error() == QProcess::FailedToStart) err = m_process.errorString().toUtf8();
    if (m_out) m_out->finish(out);
    if (m_err) m_err->finish(err);
    emit runningChanged();
    emit exited(code, status);
}

#include "runprocess.h"

#include "platformcommand.h"


Process::Process(QObject *parent) : QObject(parent) {
    connect(&m_process, &QProcess::started, this, &Process::started);
    connect(&m_process, &QProcess::readyReadStandardOutput, this, &Process::onOutput);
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

void Process::componentComplete() {
    m_complete = true;
    if (m_wanted) setRunning(true);
}

void Process::setRunning(bool running) {
    m_wanted = running;
    if (!m_complete) return;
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

void Process::setOut(QObject *parser) {
    m_out = parser;
    emit streamsChanged();
}

// the lines as they come (nvidia-smi -lms never ends); without a SplitParser everything waits for the end
void Process::onOutput() {
    if (auto *lines = qobject_cast<SplitParser *>(m_out)) lines->feed(m_process.readAllStandardOutput());
}

// the streams first, then exited: the callers read what was collected in onExited
void Process::finish(int code, int status) {
    m_running = false;
    const QByteArray out = m_process.readAllStandardOutput();
    QByteArray err = m_process.readAllStandardError();
    if (err.isEmpty() && m_process.error() == QProcess::FailedToStart) err = m_process.errorString().toUtf8();
    if (auto *all = qobject_cast<StdioCollector *>(m_out)) all->finish(out);
    else if (auto *lines = qobject_cast<SplitParser *>(m_out)) {
        lines->feed(out);
        lines->finish();
    }
    if (m_err) m_err->finish(err);
    emit runningChanged();
    emit exited(code, status);
}

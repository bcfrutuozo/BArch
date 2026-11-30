#include "reportmodel.h"

#include "reportsettings.h"

#include <QCoreApplication>
#include <QDebug>
#include <QProcess>
#include <QSettings>

#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace {
constexpr auto kRunKey = R"(HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run)";
}

Report::Report(QObject *parent) : QObject(parent) {
    m_check.setSingleShot(true);
    m_check.setInterval(1500);
    connect(&m_check, &QTimer::timeout, this, &Report::changed);
}

bool Report::available() const {
#ifdef Q_OS_WIN
    return true;
#else
    return false;
#endif
}

QString Report::host() const { return reportsettings::read().host; }

bool Report::enabled() const { return available() && QSettings(kRunKey, QSettings::NativeFormat).contains("BArchReport"); }

bool Report::running() const {
#ifdef Q_OS_WIN
    const HANDLE h = OpenMutexW(SYNCHRONIZE, FALSE, reportsettings::kMutex);
    if (h) CloseHandle(h);
    return h != nullptr;
#else
    return false;
#endif
}

void Report::setEnabled(bool v) {
#ifdef Q_OS_WIN
    const QString exe = QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/barch-reportd.exe");
    QSettings run(kRunKey, QSettings::NativeFormat);
    if (v) {
        run.setValue("BArchReport", QString('"' + exe + '"'));
        if (!running() && !QProcess::startDetached(exe, {})) qWarning() << "report: could not start" << exe;
    } else {
        run.remove("BArchReport");
        if (const HANDLE stop = OpenEventW(EVENT_MODIFY_STATE, FALSE, reportsettings::kStop)) {
            SetEvent(stop);
            CloseHandle(stop);
        }
    }
    emit changed();
    m_check.start();
#else
    Q_UNUSED(v)
#endif
}

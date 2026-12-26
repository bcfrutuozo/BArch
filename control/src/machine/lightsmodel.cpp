#include "lightsmodel.h"

#include "lightsettings.h"
#include "mousestate.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSettings>

#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <shellapi.h>

#include <string>
#endif

namespace {
#ifdef Q_OS_WIN
constexpr auto kRunKey = R"(HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run)";

// barch-lightsd runs elevated, which the memory's SMBus (PawnIO) needs: a task at this user's logon, at the highest
// level, that the user may start without being asked again. Registering it asks once (UAC).
constexpr auto kTask = "BArch Lights";

int schtasks(const QStringList &args, QString *out = nullptr) {
    QProcess p;
    p.start("schtasks.exe", args);
    if (!p.waitForFinished(10000)) return -1;
    if (out) *out = QString::fromLocal8Bit(p.readAllStandardOutput());
    return p.exitCode();
}

// the task is there and starts this build's program
bool taskReady(const QString &exe) {
    QString xml;
    return schtasks({"/query", "/tn", kTask, "/xml"}, &xml) == 0 && xml.contains(exe.toHtmlEscaped(), Qt::CaseInsensitive);
}

bool registerTask(const QString &exe) {
    const QString user = qEnvironmentVariable("USERDOMAIN") + '\\' + qEnvironmentVariable("USERNAME");
    const QString xml = QString(R"(<?xml version="1.0" encoding="UTF-16"?>
<Task version="1.2" xmlns="http://schemas.microsoft.com/windows/2004/02/mit/task">
  <RegistrationInfo><Description>BArch Control: barch-lightsd, the lights of the whole machine (elevated for the memory's SMBus)</Description></RegistrationInfo>
  <Triggers><LogonTrigger><UserId>%1</UserId></LogonTrigger></Triggers>
  <Principals><Principal id="Author"><UserId>%1</UserId><LogonType>InteractiveToken</LogonType><RunLevel>HighestAvailable</RunLevel></Principal></Principals>
  <Settings>
    <MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>
    <DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>
    <StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>
    <ExecutionTimeLimit>PT0S</ExecutionTimeLimit>
    <Priority>5</Priority>
    <IdleSettings><StopOnIdleEnd>false</StopOnIdleEnd><RestartOnIdle>false</RestartOnIdle></IdleSettings>
  </Settings>
  <Actions Context="Author"><Exec><Command>"%2"</Command></Exec></Actions>
</Task>
)").arg(user.toHtmlEscaped(), exe.toHtmlEscaped());
    const QString file = QDir::temp().filePath("barch-lights-task.xml");
    QFile f(file);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write("\xFF\xFE", 2);          // UTF-16 with its mark, as the declaration says
    f.write(reinterpret_cast<const char *>(xml.utf16()), xml.size() * 2);
    f.close();
    const std::wstring params = QString(R"(/create /tn "%1" /xml "%2" /f)").arg(kTask, QDir::toNativeSeparators(file)).toStdWString();
    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof info;
    info.fMask = SEE_MASK_NOCLOSEPROCESS;
    info.lpVerb = L"runas";
    info.lpFile = L"schtasks.exe";
    info.lpParameters = params.c_str();
    info.nShow = SW_HIDE;
    const bool started = ShellExecuteExW(&info) && info.hProcess;          // false: the prompt was declined
    DWORD code = 1;
    if (started) {
        WaitForSingleObject(info.hProcess, 15000);
        GetExitCodeProcess(info.hProcess, &code);
        CloseHandle(info.hProcess);
    }
    QFile::remove(file);
    return started && code == 0;
}
#endif
}  // namespace

Lights::Lights(QObject *parent) : QObject(parent) {
    load();
    m_flush.setSingleShot(true);
    m_flush.setInterval(120);          // a slider being dragged
    connect(&m_flush, &QTimer::timeout, this, &Lights::flush);
    m_check.setSingleShot(true);
    m_check.setInterval(1200);
    connect(&m_check, &QTimer::timeout, this, &Lights::runningChanged);
    const auto look = [this] {
        watch();
        load();
        loadMouse();          // mouse.json is in the same folder
    };
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, look);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, look);
    QDir().mkpath(QFileInfo(lightsettings::path()).absolutePath());
    watch();
    loadMouse();
    m_mouseAge.setInterval(60000);
    connect(&m_mouseAge, &QTimer::timeout, this, &Lights::loadMouse);
    m_mouseAge.start();
    if (m_control) startService();
}

Lights::~Lights() { flush(); }

bool Lights::running() const {
#ifdef Q_OS_WIN
    const HANDLE h = OpenMutexW(SYNCHRONIZE, FALSE, lightsettings::kMutex);
    if (h) CloseHandle(h);
    return h != nullptr || GetLastError() == ERROR_ACCESS_DENIED;          // an elevated service's: there, not ours to open
#else
    return lightsettings::lockHeld();
#endif
}

// the file is replaced when written, which ends its watch: the folder's says so
void Lights::watch() {
    const QFileInfo f(lightsettings::path());
    if (!m_watcher.directories().contains(f.absolutePath())) m_watcher.addPath(f.absolutePath());
    if (f.exists() && !m_watcher.files().contains(f.absoluteFilePath())) m_watcher.addPath(f.absoluteFilePath());
}

void Lights::loadMouse() {
    const mousestate::State s = mousestate::read();
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const QVariantMap m{{"known", mousestate::known(s, now)}, {"low", mousestate::low(s, now)}, {"link", s.link},
                        {"battery", s.battery}, {"text", mousestate::describe(s, now)}};
    if (m == m_mouse) return;
    m_mouse = m;
    emit mouseChanged();
}

void Lights::load() {
    if (!m_pending.isEmpty()) return;          // ours is newer and about to be written
    const QJsonObject o = lightsettings::read();
    m_on = o["enabled"].toBool(true);
    m_color = o["color"].toString("accent");
    m_brightness = qBound(0, o["brightness"].toInt(100), 100);
    m_effect = o["effect"].toString("static") == "rainbow" ? QStringLiteral("rainbow") : QStringLiteral("static");
    m_speed = qBound(1, o["speed"].toInt(1), 5);
    m_peripherals = qBound(0, o["peripherals"].toInt(100), 100);
    m_control = o["control"].toBool(false);
    emit changed();
}

void Lights::set(const QString &key, const QJsonValue &v, bool now) {
    m_pending[key] = v;
    m_pending["base"] = baseColor();
    emit changed();
    if (now) flush();
    else if (!m_flush.isActive()) m_flush.start();
}

void Lights::flush() {
    m_flush.stop();
    if (m_pending.isEmpty()) return;
    if (!lightsettings::merge(m_pending)) qWarning() << "lights: could not write" << lightsettings::path();
    m_pending = {};
    watch();
}

QString Lights::baseColor() const { return m_color.startsWith('#') ? m_color : m_palette.value(m_color, m_palette.value("accent")).toString(); }

void Lights::setPalette(const QVariantMap &p) {
    if (p == m_palette) return;
    m_palette = p;
    emit changed();
    if (m_control && lightsettings::read()["base"].toString() != baseColor()) {
        m_pending["base"] = baseColor();
        flush();
    }
}

void Lights::setControl(bool v) {
    if (v == m_control) return;
    m_control = v;
    set("control", v, true);
    if (v) {
        startService();
    } else {          // the service gives the devices back and leaves when it reads the file
#ifdef Q_OS_WIN
        QSettings(kRunKey, QSettings::NativeFormat).remove("BArchLights");
#endif
        m_check.start();
    }
}

// now, and at every logon (the task starts it then; off, it leaves at once). Without the task, declined, it runs
// from the Run key, not elevated: everything but the memory
void Lights::startService() {
#ifdef Q_OS_WIN
    // a Control tried from the build's folder must not take the task from the installed one (dist): with no Qt beside it, the
    // service would not even start at the next logon
    if (!QFile::exists(QCoreApplication::applicationDirPath() + "/Qt6Core.dll")) return;
    const QString exe = QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/barch-lightsd.exe");
    if (taskReady(exe) || registerTask(exe)) {
        QSettings(kRunKey, QSettings::NativeFormat).remove("BArchLights");
        if (!running() && schtasks({"/run", "/tn", kTask}) != 0) qWarning() << "lights: could not start the task" << kTask;
        m_check.start();
        return;
    }
    QSettings(kRunKey, QSettings::NativeFormat).setValue("BArchLights", QString('"' + exe + '"'));
    if (!running() && !QProcess::startDetached(exe, {})) qWarning() << "lights: could not start" << exe;
#else
    // enabled for good (packages/user-services.txt): it leaves by itself while the control is off
    if (!running() && !QProcess::startDetached("systemctl", {"--user", "restart", "barch-lightsd.service"})) qWarning() << "lights: could not start barch-lightsd.service";
#endif
    m_check.start();
}

void Lights::setOn(bool v) {
    if (v == m_on) return;
    m_on = v;
    set("enabled", v, true);
}

void Lights::setColor(const QString &v) {
    if (v == m_color) return;
    m_color = v;
    m_on = true;
    m_pending["enabled"] = true;
    set("color", v, false);
}

void Lights::setEffect(const QString &v) {
    static const QStringList known{"static", "rainbow"};
    if (v == m_effect || !known.contains(v)) return;
    m_effect = v;
    set("effect", v, true);
}

void Lights::setSpeed(int v) {
    v = qBound(1, v, 5);
    if (v == m_speed) return;
    m_speed = v;
    set("speed", v, false);
}

void Lights::setPeripherals(int v) {
    v = qBound(0, v, 100);
    if (v == m_peripherals) return;
    m_peripherals = v;
    set("peripherals", v, false);
}

void Lights::setBrightness(int v) {
    v = qBound(0, v, 100);
    if (v == m_brightness) return;
    m_brightness = v;
    set("brightness", v, false);
}

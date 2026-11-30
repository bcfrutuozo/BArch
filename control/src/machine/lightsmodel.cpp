#include "lightsmodel.h"

#include "lightsettings.h"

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
    };
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, look);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, look);
    QDir().mkpath(QFileInfo(lightsettings::path()).absolutePath());
    watch();
    if (direct() && m_control) startService();
}

Lights::~Lights() { flush(); }

bool Lights::direct() const {
#ifdef Q_OS_WIN
    return true;
#else
    return false;
#endif
}

bool Lights::running() const {
#ifdef Q_OS_WIN
    const HANDLE h = OpenMutexW(SYNCHRONIZE, FALSE, lightsettings::kMutex);
    if (h) CloseHandle(h);
    return h != nullptr;
#else
    return true;
#endif
}

// the file is replaced when written, which ends its watch: the folder's says so
void Lights::watch() {
    const QFileInfo f(lightsettings::path());
    if (!m_watcher.directories().contains(f.absolutePath())) m_watcher.addPath(f.absolutePath());
    if (f.exists() && !m_watcher.files().contains(f.absoluteFilePath())) m_watcher.addPath(f.absoluteFilePath());
}

void Lights::load() {
    if (!m_pending.isEmpty()) return;          // ours is newer and about to be written
    const QJsonObject o = lightsettings::read();
    m_on = o["enabled"].toBool(true);
    m_color = o["color"].toString("accent");
    m_brightness = qBound(0, o["brightness"].toInt(100), 100);
    m_control = direct() ? o["control"].toBool(false) : true;
    emit changed();
}

void Lights::set(const QString &key, const QJsonValue &v, bool now) {
    m_pending[key] = v;
    if (direct()) m_pending["base"] = baseColor();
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
    if (direct() && m_control && lightsettings::read()["base"].toString() != baseColor()) {
        m_pending["base"] = baseColor();
        flush();
    }
}

void Lights::setControl(bool v) {
    if (v == m_control || !direct()) return;
    m_control = v;
    set("control", v, true);
    if (v) {
        startService();
    } else {          // the service gives the devices back and leaves when it reads the file
        QSettings(kRunKey, QSettings::NativeFormat).remove("BArchLights");
        m_check.start();
    }
}

// now, and at every logon while the lights are controlled
void Lights::startService() {
    if (!direct()) return;
    const QString exe = QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/barch-lightsd.exe");
    QSettings(kRunKey, QSettings::NativeFormat).setValue("BArchLights", QString('"' + exe + '"'));
    if (!running() && !QProcess::startDetached(exe, {})) qWarning() << "lights: could not start" << exe;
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

void Lights::setBrightness(int v) {
    v = qBound(0, v, 100);
    if (v == m_brightness) return;
    m_brightness = v;
    set("brightness", v, false);
}

// ~/.local/state/barch/rgb.json, the settings of `barch rgb`: enabled, color (a tone or #rrggbb), brightness.
// Also control (the lights are ours) and base (the color as #rrggbb, for when there is no theme file).
// The panel and the service both write it, each only the keys it changes.
#pragma once
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QString>
#ifdef Q_OS_LINUX
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace lightsettings {

inline QString path() { return QDir::homePath() + QStringLiteral("/.local/state/barch/rgb.json"); }

// a flash asked for (`barch rgb flash`): {color: #rrggbb, times, at: seconds}
inline QString flashPath() { return QDir::homePath() + QStringLiteral("/.local/state/barch/rgb-flash.json"); }

inline QJsonObject readJson(const QString &file) {
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

inline QJsonObject read() { return readJson(path()); }

inline bool mergeJson(const QString &file, const QJsonObject &changes) {
    QJsonObject o = readJson(file);
    for (auto it = changes.begin(); it != changes.end(); ++it) o[it.key()] = it.value();
    QDir().mkpath(QFileInfo(file).absolutePath());
    QSaveFile f(file);
    return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(o).toJson()) >= 0 && f.commit();
}

inline bool merge(const QJsonObject &changes) { return mergeJson(path(), changes); }

inline constexpr const wchar_t *kMutex = L"Local\\BArchLights";          // held while the service runs (Windows)
#ifdef Q_OS_LINUX
inline int openLock() { return ::open(QFile::encodeName(qEnvironmentVariable("XDG_RUNTIME_DIR", "/tmp") + "/barch-lightsd.lock").constData(), O_RDWR | O_CREAT | O_CLOEXEC, 0600); }
// the service's, until it ends
inline bool holdLock() {
    const int fd = openLock();
    return fd >= 0 && ::flock(fd, LOCK_EX | LOCK_NB) == 0;
}
inline bool lockHeld() {
    const int fd = openLock();
    if (fd < 0) return false;
    const bool held = ::flock(fd, LOCK_SH | LOCK_NB) != 0;
    ::close(fd);
    return held;
}
#endif

}  // namespace lightsettings

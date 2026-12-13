// ~/.local/state/barch/rgb.json, the settings of `barch rgb`: enabled, color (a tone or #rrggbb), brightness.
// On Windows also control (the lights are ours) and base (the color as #rrggbb, for when there is no theme file).
// The panel and the service both write it, each only the keys it changes.
#pragma once
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QString>

namespace lightsettings {

inline QString path() { return QDir::homePath() + QStringLiteral("/.local/state/barch/rgb.json"); }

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

inline constexpr const wchar_t *kMutex = L"Local\\BArchLights";          // held while the service runs

}  // namespace lightsettings

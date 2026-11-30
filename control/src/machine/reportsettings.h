// ~/.config/barch/collector.json (server/collector): url, token and, optionally, host: this PC's name there, the
// same on Windows and Linux so both make one history.
#pragma once
#include "../reportd/minute.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QSysInfo>

namespace reportsettings {

struct Conf {
    QString url, token, host;
    bool ok() const { return !url.isEmpty() && !token.isEmpty(); }
};

inline QString path() { return qEnvironmentVariable("BARCH_COLLECTOR_CONF", QDir::homePath() + QStringLiteral("/.config/barch/collector.json")); }
// what was already notified
inline QString seenPath() { return qEnvironmentVariable("BARCH_NOTICES_STATE", QDir::homePath() + QStringLiteral("/.local/state/barch/notices.json")); }

inline Conf read() {
    QFile f(path());
    const QJsonObject o = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
    Conf c{o["url"].toString(), o["token"].toString(), o["host"].toString()};
    while (c.url.endsWith('/')) c.url.chop(1);
    c.host = QString::fromStdString(report::hostName((c.host.isEmpty() ? QSysInfo::machineHostName() : c.host).toStdString()));
    return c;
}

inline constexpr const wchar_t *kMutex = L"Local\\BArchReport";          // held while the service runs
inline constexpr const wchar_t *kStop = L"Local\\BArchReportStop";       // set to make it leave

}  // namespace reportsettings

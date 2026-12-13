// ~/.local/state/barch/dashboard.json, what the board's screen shows (dashboard.h). Written by BArch Control's
// Dashboard page, followed by barch-lightsd while the lights are controlled:
//   mode         monitor | clock | animation | media | off
//   brightness   0..100
//   style        the monitoring pages' look, 1..3; items: what they show (dashboard::Item), up to 30
//   clock        its style, 0..9; hours24
//   animation    one of the screen's own, 0..5
//   upload, uploadHash   a converted video waiting to go to the screen (the page prepares it, Send asks for it)
//   sent         the hash of the last video the screen received: the service only uploads what differs
#pragma once
#include "lightsettings.h"

namespace dashboardsettings {

inline QString path() { return QDir::homePath() + QStringLiteral("/.local/state/barch/dashboard.json"); }
inline QJsonObject read() { return lightsettings::readJson(path()); }
inline bool merge(const QJsonObject &changes) { return lightsettings::mergeJson(path(), changes); }

}  // namespace dashboardsettings

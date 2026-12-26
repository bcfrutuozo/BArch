// The settings both systems share, changed on either: what the mouse's buttons do (keys.json), the board's screen
// (dashboard.json, its video and MSI's preview pictures), the lights (rgb.json), the palette of each mode and the
// wallpaper (flavors.json, wallpaper.json; the photos of one's own, mine.json and its pictures), and how to reach the pipelines (music.json, video.json, torrents.json).
// Both systems are on one machine and see one disk, the games': the folder BArch/settings on it holds the copy they meet
// at (never the repo, which is public); without the folder nothing is synced. That disk is not encrypted, so everything
// there is sealed (sealed.h). The key stays on each system's own disk, which is: ~/.config/barch/settings.key, made the
// first time from the collector's token, which both have (collector.json); later changes of the token do not matter. A
// system with another key says so and touches nothing: copy settings.key over from the other one.
//
// barch-lightsd syncs as it starts and whenever a file changes, BArch Control as it opens and closes, and on Linux
// barch-settings.service at login and logout. Only one of the systems runs at a time, so a change is there when the other
// one starts. sync.json, on each system, keeps the hash of what it last had in common with the copy: whichever side
// differs from it is the one that changed; with both, the newest file wins and the other is kept as <name>.bak. The first
// copy of each file comes from the system it was made on (kItems), of the photos from either. Covered by tests/test_settingsync.cpp.
#pragma once
#include <QByteArray>
#include <QString>
#include <QStringList>

namespace settingsync {

QString folder();                         // <disk>/BArch/settings, empty when it is not there
QByteArray key(const QString &home);          // empty: no settings.key and no collector.json to make it from
QStringList files(const QString &home);       // this system's, to watch

// home: this system's. Returns whether a file of this system changed
bool sync(const QString &home, const QString &shared, const QByteArray &key, bool windows);

bool run();          // this machine's

// Windows's version for Limine's menu, "11 26H2 (26300.10253)": run() on Windows leaves it in BArch/windows-version, next
// to the settings and not sealed, and a hook of Limine's on Linux reads it (50-barch-windows-version, docs/machine.md)
QString versionText(const QString &build, const QString &release, const QString &revision);     // empty: not a version
bool noteVersion(const QString &shared, const QString &version);        // shared: folder(). Writes only a change

}  // namespace settingsync

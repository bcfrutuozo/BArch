#include "settingsync.h"

#include "lightsettings.h"
#include "sealed.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QDirIterator>
#include <QJsonArray>
#include <QMessageAuthenticationCode>
#include <QRegularExpression>

#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <QSettings>
#endif

#include <optional>

namespace settingsync {
namespace {

constexpr auto kPreviews = "/.local/share/barch/dashboard-previews";
constexpr auto kVideos = "/.local/share/barch/dashboard";
constexpr auto kPhotos = "/.local/share/barch/wallpapers";

struct Item {
    const char *name, *local;
    bool windows;          // whose copy is the first
    bool either = false;   // whoever has one first
};
// the lights last: they say whether the mouse is ours, and by then its binds are there
constexpr Item kItems[] = {{"music", "/.config/barch/music.json", false},
                           {"video", "/.config/barch/video.json", false},
                           {"torrents", "/.config/barch/torrents.json", false},
                           {"flavors", "/.local/state/quickshell/flavors.json", true},
                           {"wallpapers", "/.local/share/barch/wallpapers/mine.json", false, true},          // before the choice of one
                           {"wallpaper", "/.local/state/quickshell/wallpaper.json", true},
                           {"keys", "/.config/barch/keys.json", true},
                           {"dashboard", "/.local/state/barch/dashboard.json", true},
                           {"rgb", "/.local/state/barch/rgb.json", true}};

std::optional<QByteArray> readAll(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? std::optional(f.readAll()) : std::nullopt;
}

bool writeAll(const QString &path, const QByteArray &data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);          // some hold keys
        if (f.write(data) == data.size() && f.commit()) return true;
    }
    qWarning() << "settings: could not write" << path;
    return false;
}

// nullopt: not there, or not an object (half written, or somebody's to mend): left alone
std::optional<QJsonObject> object(const std::optional<QByteArray> &data) {
    const auto doc = QJsonDocument::fromJson(data.value_or(QByteArray()));
    return doc.isObject() ? std::optional(doc.object()) : std::nullopt;
}

bool save(const QString &path, const QJsonObject &o) { return writeAll(path, QJsonDocument(o).toJson()); }

// the shared disk's side: sealed, each under its path in the folder
struct Shared {
    QString dir;
    QByteArray key;
    QString path(const QString &name) const { return dir + '/' + name + ".sealed"; }
    std::optional<QByteArray> read(const QString &name) const {
        const auto file = readAll(path(name));
        if (!file) return std::nullopt;
        auto data = sealed::open(key, name.toUtf8(), *file);
        if (!data) qWarning() << "settings: not sealed with this system's key (~/.config/barch/settings.key), left alone:" << path(name);
        return data;
    }
    bool write(const QString &name, const QByteArray &data) const {
        const QByteArray file = sealed::seal(key, name.toUtf8(), data);
        return !file.isEmpty() && writeAll(path(name), file);
    }
};

// either system's path: the last part
QString fileName(const QString &path) { return path.section('/', -1).section('\\', -1); }

// without what is this system's alone: the video's folder, and the theme's color of the moment
QJsonObject common(const QString &name, QJsonObject o) {
    if (name == "rgb") o.remove("base");
    if (name == "dashboard" && o.contains("upload")) o["upload"] = fileName(o["upload"].toString());
    return o;
}

QString hash(const QJsonObject &o) {
    return QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(o).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256).toHex());
}

// one file, whichever way; what is there already stays (a video is named after its content, MSI's pictures never change)
bool send(const QString &file, const Shared &s, const QString &name) {
    if (QFileInfo::exists(s.path(name))) return true;
    const auto data = readAll(file);
    return data && s.write(name, *data);
}
bool bring(const Shared &s, const QString &name, const QString &file) {
    if (QFileInfo::exists(file)) return true;
    const auto data = QFileInfo::exists(s.path(name)) ? s.read(name) : std::nullopt;
    return data && writeAll(file, *data);
}

// the video the dashboard names and its first frame
QStringList videoFiles(const QString &video) {
    return video.isEmpty() ? QStringList() : QStringList{video, QFileInfo(video).completeBaseName() + ".png"};
}

// the pictures of the user's wallpapers (tools/my_wallpapers.py), named after their content
QStringList photoFiles(const QJsonObject &mine) {
    static const QRegularExpression shape(R"(^mine-[0-9a-f]{10}-(night|day)$)");
    QStringList out;
    for (const auto &v : mine["scenes"].toArray())
        if (const QString id = v.toObject()["id"].toString(); shape.match(id).hasMatch()) out << id + ".jpg";
    return out;
}

// the pictures of the ones taken off the list
void prunePhotos(const QString &dir, const QStringList &keep, const QString &suffix) {
    for (const QString &f : QDir(dir).entryList({"mine-*.jpg" + suffix}, QDir::Files))
        if (!keep.contains(f.chopped(suffix.size()))) QFile::remove(dir + '/' + f);
}

QStringList filesIn(const QString &dir) {
    QStringList out;
    for (QDirIterator it(dir, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) out << QDir(dir).relativeFilePath(it.next());
    return out;
}

// MSI's preview pictures, to the side without them; "all" is written last, so a copy cut short is taken up again
void previews(const QString &home, const Shared &s) {
    const QString mine = home + kPreviews, base = "dashboard-previews/";
    const bool here = QFileInfo::exists(mine), there = QFileInfo::exists(s.path(base + "all"));
    if (here && !there) {
        const QStringList list = filesIn(mine);
        for (const QString &f : list)
            if (!send(mine + '/' + f, s, base + f)) return;
        s.write(base + "all", list.join('\n').toUtf8());
    } else if (there && !here) {
        const auto list = s.read(base + "all");
        if (!list) return;
        const QString part = mine + ".part";
        for (const QString &f : QString::fromUtf8(*list).split('\n', Qt::SkipEmptyParts))
            if (f.contains("..") || !bring(s, base + f, part + '/' + f)) return;
        QDir().rename(part, mine);
    }
}

}  // namespace

QString folder() {
#ifdef Q_OS_WIN
    const DWORD drives = GetLogicalDrives();
    for (int i = 2; i < 26; i++) {
        const wchar_t root[] = {static_cast<wchar_t>(L'A' + i), L':', L'\\', 0};
        if (!(drives >> i & 1) || GetDriveTypeW(root) != DRIVE_FIXED) continue;          // a network drive may take long to answer
        const QString dir = QString(QChar(u'A' + i)) + QStringLiteral(":/BArch/settings");
        if (QFileInfo(dir).isDir()) return dir;
    }
    return {};
#else
    const QString dir = QStringLiteral("/games/BArch/settings");
    return QFileInfo(dir).isDir() ? dir : QString();
#endif
}

QByteArray key(const QString &home) {
    const QString file = home + "/.config/barch/settings.key";
    if (const auto k = readAll(file)) {
        const QByteArray b = QByteArray::fromHex(k->trimmed());
        if (b.size() != sealed::kKey) qWarning() << "settings:" << file << "is not a key";
        return b.size() == sealed::kKey ? b : QByteArray();
    }
    const QByteArray token = lightsettings::readJson(home + "/.config/barch/collector.json")["token"].toString().toUtf8();
    if (token.size() < 32) return {};          // 32 random bytes in base64: as good as a key
    const QByteArray b = QMessageAuthenticationCode::hash("BArch settings v1", token, QCryptographicHash::Sha256);
    return writeAll(file, b.toHex() + '\n') ? b : QByteArray();
}

QStringList files(const QString &home) {
    QStringList out;
    for (const Item &i : kItems) out << home + i.local;
    return out;
}

bool sync(const QString &home, const QString &shared, const QByteArray &key, bool windows) {
    if (key.size() != sealed::kKey) return false;
    const Shared s{shared, key};
    bool changed = false;
    const QString known = home + "/.local/state/barch/sync.json";
    const QJsonObject was = lightsettings::readJson(known);
    QJsonObject now = was;
    for (const Item &i : kItems) {
        const QString name = i.name, mine = home + i.local, theirs = s.path(name);
        const bool isThere = QFileInfo::exists(theirs);
        const auto a = object(readAll(mine)), b = isThere ? object(s.read(name)) : std::nullopt;
        if (isThere && !b) continue;          // not understood, on either side: nobody's change
        if (!a && (!b || QFileInfo::exists(mine))) continue;
        if (!b && windows != i.windows && !i.either) continue;
        const QJsonObject here = a ? common(name, *a) : QJsonObject(), there = b.value_or(QJsonObject());
        const QString base = was[name].toString();
        if (a && b && here == there) {
            now[name] = hash(here);
            continue;
        }
        bool push = !b;
        if (a && b) {
            const bool changedHere = hash(here) != base, changedThere = hash(there) != base;
            // new to the copy (a fresh system): it takes what is there
            push = !base.isEmpty() && changedHere && (!changedThere || QFileInfo(mine).lastModified() > QFileInfo(theirs).lastModified());
            if (base.isEmpty() || (changedHere && changedThere)) {
                if (push) s.write(name + ".bak", QJsonDocument(*b).toJson());
                else save(mine + ".bak", *a);
            }
        }
        if (push) {
            for (const QString &f : videoFiles(here.value("upload").toString())) send(home + kVideos + '/' + f, s, "dashboard/" + f);
            const QStringList photos = name == "wallpapers" ? photoFiles(here) : QStringList();
            for (const QString &f : photos) send(home + kPhotos + '/' + f, s, "wallpapers/" + f);
            if (!s.write(name, QJsonDocument(here).toJson())) continue;
            if (name == "wallpapers") prunePhotos(shared + "/wallpapers", photos, ".sealed");
            now[name] = hash(here);
        } else {
            QJsonObject o = there;
            if (const QString v = there.value("upload").toString(); !v.isEmpty()) {
                for (const QString &f : videoFiles(v)) bring(s, "dashboard/" + f, home + kVideos + '/' + f);
                o["upload"] = QString(home + kVideos + '/' + v);
            }
            if (name == "rgb" && a && a->contains("base")) o["base"] = a->value("base");
            const QStringList photos = name == "wallpapers" ? photoFiles(there) : QStringList();
            for (const QString &f : photos) bring(s, "wallpapers/" + f, home + kPhotos + '/' + f);
            if (!save(mine, o)) continue;
            if (name == "wallpapers") prunePhotos(home + kPhotos, photos, {});
            now[name] = hash(there);
            changed = true;
        }
        qInfo().noquote() << "settings:" << name << (push ? "sent to the other system" : "brought from the other system");
    }
    if (now != was) save(known, now);
    previews(home, s);
    return changed;
}

QString versionText(const QString &build, const QString &release, const QString &revision) {
    const QString v = QString("%1 %2 (%3.%4)").arg(build.toInt() >= 22000 ? "11" : "10", release, build, revision);
    static const QRegularExpression shape(R"(^1\d \d\dH[12] \(\d{5}\.\d{1,6}\)$)");
    return shape.match(v).hasMatch() ? v : QString();
}

bool noteVersion(const QString &shared, const QString &version) {
    const QString file = QDir::cleanPath(shared + "/../windows-version");
    const QByteArray data = version.toUtf8() + '\n';
    return version.isEmpty() || readAll(file) == data || writeAll(file, data);
}

bool run() {
    const QString dir = folder();
    if (dir.isEmpty()) return false;
#ifdef Q_OS_WIN
    const QSettings v(R"(HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Windows NT\CurrentVersion)", QSettings::NativeFormat);
    if (!noteVersion(dir, versionText(v.value("CurrentBuild").toString(), v.value("DisplayVersion").toString(), v.value("UBR").toString())))
        qWarning() << "settings: Windows's version could not be noted";
#endif
    const QByteArray k = key(QDir::homePath());
    if (k.isEmpty()) qWarning() << "settings: no key (settings.key or collector.json in ~/.config/barch): not synced";
#ifdef Q_OS_WIN
    constexpr bool windows = true;
#else
    constexpr bool windows = false;
#endif
    return sync(QDir::homePath(), dir, k, windows);
}

}  // namespace settingsync

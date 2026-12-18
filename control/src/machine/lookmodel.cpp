#include "lookmodel.h"

#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QUrl>

namespace {

QString stateDir() { return QDir::homePath() + "/.local/state/quickshell"; }
QString wallpapers() { return QDir::homePath() + "/Pictures/Wallpapers"; }

// the theme's palettes.json: the repo's (this program runs from <repo>/control/build/<preset>[/dist]) or, on Linux,
// the one the bar reads
QString palettesFile() {
    QDir d(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 5; ++i) {
        const QString f = d.absoluteFilePath("quickshell/.config/quickshell/theme/palettes.json");
        if (QFile::exists(f)) return f;
        if (!d.cdUp()) break;
    }
    return QDir::homePath() + "/.config/quickshell/theme/palettes.json";
}

QJsonObject readJson(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

bool writeJson(const QString &path, const QJsonObject &o) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    return f.commit();
}

const char *kTones[] = {"crust", "base", "surface", "overlay", "subtext", "text", "accent", "green", "yellow", "red"};

}  // namespace

Looks::Looks(QObject *parent) : QObject(parent) {
    // a write comes as several events (a save replaces the file): one reload once they settle
    m_settle.setSingleShot(true);
    m_settle.setInterval(150);
    connect(&m_settle, &QTimer::timeout, this, [this] { load(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_settle, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_settle, qOverload<>(&QTimer::start));
    load();
}

void Looks::load() {
    const QJsonObject all = readJson(palettesFile());
    m_palettes.clear();
    for (const bool wantDark : {true, false}) {         // the dark side first, each in the file's order
        for (auto it = all.begin(); it != all.end(); ++it) {
            const QJsonObject p = it.value().toObject();
            const bool isDark = QColor(p.value("base").toString()).lightnessF() < 0.5;    // palette.js's isDark
            if (isDark != wantDark) continue;
            QVariantMap colors;
            for (const char *t : kTones) colors[t] = p.value(t).toString();
            m_palettes.append(QVariantMap{{"id", it.key()}, {"label", p.value("label").toString(it.key())},
                                          {"dark", isDark}, {"colors", colors}});
        }
    }
    const QJsonObject flavors = readJson(stateDir() + "/flavors.json");
    auto pick = [&](const char *side, const char *fallback) {
        const QString v = flavors.value(side).toString();
        return all.contains(v) ? v : QString(fallback);
    };
    m_darkPick = pick("dark", "dracula");
    m_lightPick = pick("light", "latte");
    m_dark = readJson(stateDir() + "/theme.json").value("dark").toBool(true);
    m_scene = readJson(stateDir() + "/wallpaper.json").value("desktop").toString("mountains");

    // the catalog of scenes and which of them this palette has drawn
    const QString pal = current();
    const QJsonArray catalog = readJson(wallpapers() + "/scenes.json").value("scenes").toArray();
    const QJsonArray ready = readJson(wallpapers() + "/" + pal + "/scenes.json").value("scenes").toArray();
    m_drawn = !ready.isEmpty();
    m_scenes.clear();
    for (const auto &v : catalog) {
        const QJsonObject s = v.toObject();
        const QString id = s.value("id").toString();
        // a scene of one side only (rain at night, sunflowers by day): the other side's folder holds its pair
        const QString only = s.value("only").toString();
        if (!only.isEmpty() && only != (m_dark ? "dark" : "light")) continue;
        const QString thumb = wallpapers() + "/" + pal + "/" + id + "/thumb.png";
        m_scenes.append(QVariantMap{{"id", id}, {"label", s.value("label").toString(id)},
                                    {"description", s.value("description").toString()},
                                    {"thumb", QFile::exists(thumb) ? QUrl::fromLocalFile(thumb).toString() : QString()},
                                    {"ready", ready.contains(QJsonValue(id))}});
    }
    watch();
    emit changed();
}

void Looks::watch() {
    const QStringList files = {palettesFile(), stateDir() + "/flavors.json", stateDir() + "/theme.json",
                               stateDir() + "/wallpaper.json", wallpapers() + "/scenes.json",
                               wallpapers() + "/" + current() + "/scenes.json"};
    const QStringList dirs = {stateDir(), wallpapers()};       // for files that do not exist yet
    if (!m_watcher.files().isEmpty()) m_watcher.removePaths(m_watcher.files());
    if (!m_watcher.directories().isEmpty()) m_watcher.removePaths(m_watcher.directories());
    for (const auto &f : files) if (QFile::exists(f)) m_watcher.addPath(f);
    for (const auto &d : dirs) if (QDir(d).exists()) m_watcher.addPath(d);
}

void Looks::paint() {
#ifdef Q_OS_WIN
    QProcess::startDetached(QCoreApplication::applicationDirPath() + "/barch-theme.exe", {"apply"});
#endif
}

void Looks::pin(const QString &id) {
    QString side;
    for (const auto &v : m_palettes) {
        const QVariantMap p = v.toMap();
        if (p.value("id").toString() == id) side = p.value("dark").toBool() ? "dark" : "light";
    }
    if (side.isEmpty()) return;
#ifdef Q_OS_WIN
    QJsonObject flavors = readJson(stateDir() + "/flavors.json");
    flavors[side] = id;
    if (writeJson(stateDir() + "/flavors.json", flavors)) paint();
#else
    QProcess::startDetached("barch", {"theme", side, id});
#endif
    load();
}

void Looks::setScene(const QString &id) {
#ifdef Q_OS_WIN
    QJsonObject w = readJson(stateDir() + "/wallpaper.json");
    w["desktop"] = id;
    w["lock"] = id;
    if (writeJson(stateDir() + "/wallpaper.json", w)) paint();
#else
    QProcess::startDetached("barch", {"wallpaper", id});
#endif
    load();
}

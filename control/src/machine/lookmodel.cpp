#include "lookmodel.h"
#include "scenepick.h"

#include <QColor>
#include <QDateTime>
#include <QDebug>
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

    // the photos of each mode and what each mode has chosen ("rotate": all of its photos in turn)
    m_scenes.clear();
    for (const auto &v : readJson(wallpapers() + "/scenes.json").value("scenes").toArray()) {
        const QJsonObject s = v.toObject();
        const QString id = s.value("id").toString(), side = s.value("side").toString();
        if (side.isEmpty()) continue;
        const QString thumb = wallpapers() + "/" + id + "/thumb.png";
        m_scenes.append(QVariantMap{{"id", id}, {"side", side}, {"label", s.value("label").toString(id)},
                                    {"description", s.value("description").toString()},
                                    {"mine", s.value("mine").toBool()}, {"turn", s.value("turn").toBool(true)},
                                    {"thumb", QFile::exists(thumb) ? QUrl::fromLocalFile(thumb).toString() : QString()}});
    }
    const QJsonObject desktop = readJson(stateDir() + "/wallpaper.json").value("desktop").toObject();
    auto chosen = [&](const char *side) {
        const QString id = desktop.value(side).toString();
        for (const auto &v : m_scenes)
            if (v.toMap().value("id") == id && v.toMap().value("side").toString() == side) return id;
        return QString("rotate");
    };
    m_night = chosen("dark");
    m_day = chosen("light");
    watch();
    emit changed();
}

void Looks::watch() {
    const QStringList files = {palettesFile(), stateDir() + "/flavors.json", stateDir() + "/theme.json",
                               stateDir() + "/wallpaper.json", wallpapers() + "/scenes.json"};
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

void Looks::addPhotos(bool dark, const QList<QUrl> &files) {
    QStringList args = {"add", dark ? "night" : "day"};
    for (const QUrl &u : files) if (u.isLocalFile()) args << u.toLocalFile();
    if (args.size() > 2) return photos(args);
    m_problem = "Only files of this computer: save the picture first.";
    emit changed();
}
void Looks::removePhoto(const QString &id) { photos({"remove", id}); }
void Looks::setTurn(const QString &id, bool on) { photos({"turn", id, on ? "on" : "off"}); }

void Looks::photos(const QStringList &args) {
    if (m_busy) return;
    m_busy = true;
    m_problem.clear();
    emit changed();
    auto *p = new QProcess(this);
    const auto done = [this, p](const QString &problem) {
        p->deleteLater();
        m_busy = false;
        m_problem = problem;
        load();
        paint();
    };
    connect(p, &QProcess::finished, this, [p, done] {
        const QJsonObject o = QJsonDocument::fromJson(p->readAllStandardOutput().trimmed()).object();
        if (o.isEmpty()) qWarning().noquote() << "my_wallpapers.py:" << p->readAllStandardError();
        done(o.value("ok").toBool() ? QString() : o.value("error").toString("tools/my_wallpapers.py failed: Python needs Pillow and NumPy."));
    });
    connect(p, &QProcess::errorOccurred, this, [done](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) done("Python was not found.");
    });
    const QString script = qEnvironmentVariable("BARCH_REPO") + "/tools/my_wallpapers.py";
#ifdef Q_OS_WIN
    p->start("python", QStringList{"-X", "utf8", script} + args);
#else
    p->start("python3", QStringList{script} + args);
#endif
}

QString Looks::showing(bool dark) const {
    auto text = [](const QString &path) {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll().toStdString() : std::string();
    };
    return QString::fromStdString(scenepick::scene(scenepick::parse(text(wallpapers() + "/scenes.json")),
                                                   text(stateDir() + "/wallpaper.json"), "desktop", dark,
                                                   QDateTime::currentSecsSinceEpoch()));
}

void Looks::setScene(bool dark, const QString &id) {
#ifdef Q_OS_WIN
    QJsonObject w = readJson(stateDir() + "/wallpaper.json");
    for (const char *target : {"desktop", "lock"}) {
        QJsonObject t = w[QLatin1String(target)].toObject();
        t[QLatin1String(dark ? "dark" : "light")] = id;
        w[QLatin1String(target)] = t;
    }
    if (writeJson(stateDir() + "/wallpaper.json", w)) paint();
#else
    QProcess::startDetached("barch", id == "rotate" ? QStringList{"wallpaper", "rotate", dark ? "--night" : "--day"}
                                                    : QStringList{"wallpaper", id});
#endif
    load();
}

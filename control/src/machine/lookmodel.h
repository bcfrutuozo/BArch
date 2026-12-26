// The Look pages for QML: the palettes of the theme (the repo's palettes.json) with the one pinned on each side, and the
// wallpapers, the repo's photos and the user's own for each mode: one of them, or all in turn (on the desktop and the lock screen, like
// `barch wallpaper <photo>`). A pin or a photo is the same choice as on Linux:
// ~/.local/state/quickshell/flavors.json and wallpaper.json. On Windows this writes them and asks barch-theme to
// paint (`barch-theme apply`: the accent, Windows Terminal, the wallpaper and the lock screen); on Linux the bar is their only writer, so it goes through `barch theme` and `barch wallpaper`.
// The user's own photos are added and removed by tools/my_wallpapers.py on both.
#pragma once
#include <QFileSystemWatcher>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <qqmlintegration.h>

class Looks : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList palettes READ palettes NOTIFY changed)      // {id, label, dark, colors: {tone: "#rrggbb"}}
    Q_PROPERTY(QString darkPick READ darkPick NOTIFY changed)
    Q_PROPERTY(QString lightPick READ lightPick NOTIFY changed)
    Q_PROPERTY(bool dark READ dark NOTIFY changed)                      // the mode the apps are in
    Q_PROPERTY(QString current READ current NOTIFY changed)             // that mode's palette
    Q_PROPERTY(QVariantList scenes READ scenes NOTIFY changed)          // {id, side: "dark" | "light", label, description, thumb, mine, turn (in the rotation)}
    Q_PROPERTY(QString night READ night NOTIFY changed)                 // the dark mode's choice: a photo's id or "rotate"
    Q_PROPERTY(QString day READ day NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)                      // a photo is being added or removed
    Q_PROPERTY(QString problem READ problem NOTIFY changed)             // why the last one was refused
public:
    explicit Looks(QObject *parent = nullptr);

    QVariantList palettes() const { return m_palettes; }
    QString darkPick() const { return m_darkPick; }
    QString lightPick() const { return m_lightPick; }
    bool dark() const { return m_dark; }
    QString current() const { return m_dark ? m_darkPick : m_lightPick; }
    QVariantList scenes() const { return m_scenes; }
    QString night() const { return m_night; }
    QString day() const { return m_day; }
    bool busy() const { return m_busy; }
    QString problem() const { return m_problem; }

    Q_INVOKABLE void pin(const QString &id);           // on its own side (dark or light, from its base)
    Q_INVOKABLE void setScene(bool dark, const QString &id);   // of that mode, or "rotate"
    Q_INVOKABLE QString showing(bool dark) const;              // the photo that mode shows at this moment

    Q_INVOKABLE void addPhotos(bool dark, const QList<QUrl> &files);        // the user's own, to that mode
    Q_INVOKABLE void removePhoto(const QString &id);                        // one of those
    Q_INVOKABLE void setTurn(const QString &id, bool on);                   // whether it takes turns when all do

signals:
    void changed();

private:
    void load();
    void watch();
    void photos(const QStringList &args);               // tools/my_wallpapers.py
    void paint();                                       // Windows: barch-theme apply

    QFileSystemWatcher m_watcher;
    QTimer m_settle;
    QVariantList m_palettes, m_scenes;
    QString m_darkPick, m_lightPick, m_night = "rotate", m_day = "rotate";
    QString m_problem;
    bool m_dark = true, m_busy = false;
};

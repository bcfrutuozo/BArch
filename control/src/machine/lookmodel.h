// The Look pages for QML: the palettes of the theme (the repo's palettes.json) with the one pinned on each side, and the
// wallpaper scenes in the colors of the mode in use (a scene goes to the desktop and the lock screen, like
// `barch wallpaper <scene>`). A pin or a scene is the same choice as on Linux:
// ~/.local/state/quickshell/flavors.json and wallpaper.json. On Windows this writes them and asks barch-theme to
// paint (`barch-theme apply`: the accent, Windows Terminal, the wallpaper and the lock screen, drawing a palette's set first when it has
// none); on Linux the bar is their only writer, so it goes through `barch theme` and `barch wallpaper`.
#pragma once
#include <QFileSystemWatcher>
#include <QObject>
#include <QString>
#include <QTimer>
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
    Q_PROPERTY(QVariantList scenes READ scenes NOTIFY changed)          // {id, label, description, thumb, ready}
    Q_PROPERTY(QString scene READ scene NOTIFY changed)                 // the desktop's
    Q_PROPERTY(bool drawn READ drawn NOTIFY changed)                    // the current palette has its wallpapers
public:
    explicit Looks(QObject *parent = nullptr);

    QVariantList palettes() const { return m_palettes; }
    QString darkPick() const { return m_darkPick; }
    QString lightPick() const { return m_lightPick; }
    bool dark() const { return m_dark; }
    QString current() const { return m_dark ? m_darkPick : m_lightPick; }
    QVariantList scenes() const { return m_scenes; }
    QString scene() const { return m_scene; }
    bool drawn() const { return m_drawn; }

    Q_INVOKABLE void pin(const QString &id);           // on its own side (dark or light, from its base)
    Q_INVOKABLE void setScene(const QString &id);

signals:
    void changed();

private:
    void load();
    void watch();
    void paint();                                       // Windows: barch-theme apply

    QFileSystemWatcher m_watcher;
    QTimer m_settle;
    QVariantList m_palettes, m_scenes;
    QString m_darkPick, m_lightPick, m_scene;
    bool m_dark = true, m_drawn = false;
};

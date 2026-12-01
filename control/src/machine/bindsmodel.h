// The bound keys' panel for QML. It only edits keys.json (bindsettings.h): what plays them is barch-lightsd, which
// follows the file. While `listening`, pressed() tells which of them is pressed.
#pragma once
#include "hid.h"

#include <QDir>
#include <QFileSystemWatcher>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <qqmlintegration.h>

#include <memory>
#include <thread>
#include <vector>

class KeyBinds : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QVariantList keys READ keys CONSTANT)              // what a bind can press: { label, value }
    Q_PROPERTY(QStringList apps READ apps NOTIFY changed)         // the programs with binds of their own
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    Q_PROPERTY(bool listening READ listening WRITE setListening NOTIFY listeningChanged)
public:
    explicit KeyBinds(QObject *parent = nullptr);
    ~KeyBinds() override;

    QVariantList keys() const;
    QStringList apps() const;
    int revision() const { return m_revision; }
    bool listening() const { return m_listening; }
    void setListening(bool v);

    Q_INVOKABLE QString name(const QString &button) const;                                       // "Side 1"
    Q_INVOKABLE QVariantMap action(const QString &app, const QString &button) const;             // app "": everywhere
    Q_INVOKABLE bool set(const QString &app, const QString &button, const QVariantMap &action);  // empty: not bound. False: not saved
    Q_INVOKABLE QString problem(const QVariantMap &action) const;                                // empty: it can be saved
    Q_INVOKABLE QString describe(const QVariantMap &action) const;
    Q_INVOKABLE QString keyOfScan(uint scan) const;                                              // Qt's nativeScanCode
    Q_INVOKABLE bool isModifier(const QString &key) const;
    Q_INVOKABLE QString addApp(const QString &exe);                                              // as it was added
    Q_INVOKABLE void removeApp(const QString &exe);
    Q_INVOKABLE QStringList openPrograms() const;
    Q_INVOKABLE QString localPath(const QUrl &file) const { return QDir::toNativeSeparators(file.toLocalFile()); }

signals:
    void changed();
    void listeningChanged();
    void pressed(const QString &button, bool down);

private:
    void load();
    bool save(const QJsonObject &o);
    void watch();
    void listen();
    void stopListening();

    QFileSystemWatcher m_watcher;
    QJsonObject m_file;
    int m_revision = 0;
    bool m_listening = false;
    std::vector<std::unique_ptr<hid::Listener>> m_listeners;
    std::vector<std::thread> m_threads;
};

// Quickshell.Hyprland's Hyprland singleton, only its events (Hyprland's socket2): what the Hyprland section listens to.
#pragma once
#include <QLocalSocket>
#include <QObject>
#include <QVariantMap>
#include <qqmlintegration.h>

class Hyprland : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    explicit Hyprland(QObject *parent = nullptr);

signals:
    void rawEvent(const QVariantMap &event);          // { name, data }

private:
    QLocalSocket m_socket;
};

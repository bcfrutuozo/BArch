// What this PC sends to the collector on the NAS, for QML: whether barch-reportd runs, and turning it on and off.
#pragma once
#include <QObject>
#include <QString>
#include <QTimer>
#include <qqmlintegration.h>

class Report : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available CONSTANT)          // the service is ours (Windows)
    Q_PROPERTY(QString host READ host CONSTANT)                 // this PC's name in the collector
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)        // starts at logon
    Q_PROPERTY(bool running READ running NOTIFY changed)
public:
    explicit Report(QObject *parent = nullptr);

    bool available() const;
    QString host() const;
    bool enabled() const;
    bool running() const;
    Q_INVOKABLE void setEnabled(bool v);

signals:
    void changed();

private:
    QTimer m_check;              // whether it came up or left, after asking it to
};

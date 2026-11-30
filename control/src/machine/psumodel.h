// The power supply for QML: read once a second in a thread of its own, only while `active`.
#pragma once
#include <QObject>
#include <QString>
#include <QThread>
#include <QVariantList>
#include <QVariantMap>
#include <qqmlintegration.h>

// lives in the thread; one reading per sample()
class PsuWorker : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    void sample();

signals:
    void read(const QVariantMap &snapshot);
    void failed(const QString &error);

private:
    int m_count = 0;
    QVariantMap m_config;          // the PSU's own limits, asked for now and then
    bool m_protectionOff = false;
};

class Psu : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(QVariantMap snap READ snap NOTIFY changed)
    Q_PROPERTY(QVariantMap peaks READ peaks NOTIFY changed)
    Q_PROPERTY(QVariantList history READ history NOTIFY historyChanged)        // [{ t, out, in, temp, pins: [6], wire }]
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    explicit Psu(QObject *parent = nullptr);
    ~Psu() override;

    bool active() const { return m_active; }
    void setActive(bool active);
    QVariantMap snap() const { return m_snap; }
    QVariantMap peaks() const { return m_peaks; }
    QVariantList history() const { return m_history; }
    QString error() const { return m_error; }
    Q_INVOKABLE void resetPeaks();

signals:
    void activeChanged();
    void changed();
    void historyChanged();
    void wanted();

private:
    void onRead(const QVariantMap &snapshot);
    void onFailed(const QString &error);
    void next();
    void addPeaks();

    QThread m_thread;
    QVariantMap m_snap, m_peaks;
    QVariantList m_history;
    QString m_error;
    bool m_active = false;
    int m_sinceDraw = 0;
    bool m_waiting = false;          // a reading is on its way, or the pause before the next one
};

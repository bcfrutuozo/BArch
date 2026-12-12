// What barch-lightsd does: the NZXT keyboard and the Corsair mouse in the color of rgb.json, and the mouse's bound
// buttons (keyengine.h). It sleeps until a file or the theme changes, one of those buttons is pressed, a device is
// plugged in, the mouse wakes up or the machine does; every ten seconds it asks the mouse whether it is still ours.
#pragma once
#include "corsair.h"
#include "keyengine.h"

#include <QFileSystemWatcher>
#include <QObject>
#include <QThread>
#include <QTimer>

#include <atomic>
#include <memory>

// lives in a thread
class Painter : public QObject {
    Q_OBJECT
public:
    std::atomic<quint64> wanted = 0;          // the newest job: an older one gives up
    std::atomic<uint32_t> bound = 0;          // the mouse's buttons that are ours besides the side ones (corsair::software)
    void paint(quint64 job, uint rgb, bool full);
    void check();
    void release();

signals:
    void failed();          // a device that is there did not take it
    void lost();            // the mouse is back on its own profile: woke up, or plugged again
};

class LightsService : public QObject {
    Q_OBJECT
public:
    explicit LightsService(QObject *parent = nullptr);
    ~LightsService() override;
    void devicesChanged() {          // plugged in, or the machine woke up
        m_retries = 0;
        m_again.start();
    }

private:
    void watch();
    void follow();
    void retry();          // a device failed: again in a moment, a few times
    bool loadKeys();          // whether the mouse must be told
    void apply(bool full);
    uint target() const;

    QThread m_thread;
    Painter *m_painter;
    KeyEngine m_engine;
    DeviceKeys m_mouse{m_engine};
    QFileSystemWatcher m_watcher;
    QTimer m_follow;          // a write or two become one look
    QTimer m_again;
    QTimer m_alive;
    int m_retries = 0;
    uint m_shown = 0;
    QJsonObject m_binds;
};

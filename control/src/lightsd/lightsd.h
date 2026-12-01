// What barch-lightsd does: the Corsair keyboard and mouse in the color of rgb.json, the keyboard's light key stepping
// the brightness, and their bound keys (keyengine.h). It sleeps until a file or the theme changes, one of those keys is
// pressed, a device is plugged in or the machine wakes up.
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
    std::atomic<bool> wheelBound = false;     // the mouse's wheel click is ours
    void paint(quint64 job, uint rgb, bool full);
    void release();

signals:
    void failed();          // a device that is there did not take it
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
    void step();
    void retry();          // a device failed: again in a moment, a few times
    bool loadKeys();          // whether the mouse must be told
    void apply(bool full);
    uint target() const;

    QThread m_thread;
    Painter *m_painter;
    KeyEngine m_engine;
    DeviceKeys m_keyboard{corsair::kKeyboard, m_engine};
    DeviceKeys m_mouse{corsair::kMouse, m_engine};
    QFileSystemWatcher m_watcher;
    QTimer m_follow;          // a write or two become one look
    QTimer m_again;
    int m_retries = 0;
    uint m_shown = 0;
    QJsonObject m_binds;
};

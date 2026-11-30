// What barch-lightsd does: the Corsair keyboard and mouse in the color of rgb.json, and the keyboard's light key
// stepping the brightness. It sleeps until the file or the theme changes, the key is pressed, a device is
// plugged in or the machine wakes up.
#pragma once
#include "corsair.h"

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
    void paint(quint64 job, uint rgb, bool full);
    void release();
};

// the keyboard's light key, as it is pressed
class LightKey : public QThread {
    Q_OBJECT
public:
    ~LightKey() override { end(); }
    void begin();
    void end();

signals:
    void pressed();

protected:
    void run() override;

private:
    std::unique_ptr<hid::Listener> m_listener;
};

class LightsService : public QObject {
    Q_OBJECT
public:
    explicit LightsService(QObject *parent = nullptr);
    ~LightsService() override;
    void devicesChanged() { m_again.start(); }          // plugged in, or the machine woke up

private:
    void watch();
    void follow();
    void step();
    void apply(bool full);
    uint target() const;

    QThread m_thread;
    Painter *m_painter;
    LightKey m_key;
    QFileSystemWatcher m_watcher;
    QTimer m_follow;          // a write or two become one look
    QTimer m_again;
    uint m_shown = 0;
};

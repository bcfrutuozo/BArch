// The bound keys of the mouse and the keyboard, from their reports to what they do. A thread per device sleeps until it
// reports, one plays (binds::Player); neither has a timer while nothing is pressed.
#pragma once
#include "bindsettings.h"

#include <QObject>
#include <QThread>

#include <condition_variable>
#include <deque>
#include <mutex>
#include <set>
#include <thread>

// plays what the keys do, in its own thread
class KeyEngine {
public:
    KeyEngine();
    ~KeyEngine();
    void setConfig(bindsettings::Config config);
    void key(int button, bool down);

private:
    struct Event {
        int button;
        bool down;
    };
    void run();

    std::mutex m_mutex;
    std::condition_variable m_wake;
    std::deque<Event> m_events;
    std::shared_ptr<const bindsettings::Config> m_config;
    bool m_stop = false;
    std::thread m_thread;
};

// a device's reports
class DeviceKeys : public QThread {
    Q_OBJECT
public:
    DeviceKeys(uint16_t product, KeyEngine &engine, QObject *parent = nullptr) : QThread(parent), m_product(product), m_engine(engine) {}
    ~DeviceKeys() override { end(); }
    void begin();          // nothing when it listens already, or is not plugged in
    void end();

signals:
    void light();          // the keyboard's light key
    void failed();         // it listens no more, or could not

protected:
    void run() override;

private:
    const uint16_t m_product;
    KeyEngine &m_engine;
    std::unique_ptr<hid::Listener> m_listener;
};

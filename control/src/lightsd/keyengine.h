// The mouse's bound buttons, from its events to what they do. A thread sleeps until it reports, another plays
// (binds::Player); neither has a timer while nothing is pressed.
#pragma once
#include "bindsettings.h"

#include <QObject>
#include <QThread>

#include <atomic>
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

// the mouse's events, through the receiver or the cable
class DeviceKeys : public QThread {
    Q_OBJECT
public:
    explicit DeviceKeys(KeyEngine &engine, QObject *parent = nullptr) : QThread(parent), m_engine(engine) {}
    ~DeviceKeys() override { end(); }
    void begin();          // nothing when it listens already, or is not plugged in
    std::atomic<uint32_t> ours = corsair::kSideBits;          // the buttons that only report: the others act by themselves
    void end();

signals:
    void failed();         // it listens no more, or could not
    void connection();     // the mouse woke up or went to sleep

protected:
    void run() override;

private:
    KeyEngine &m_engine;
    std::unique_ptr<hid::Listener> m_listener;
};

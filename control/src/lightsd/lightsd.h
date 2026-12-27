// What barch-lightsd does: the NZXT keyboard, the Corsair mouse, the MSI board with what hangs on its headers, the MSI
// fan hub, the ASUS graphics card and the G.Skill memory in the color of rgb.json, and the mouse's bound buttons
// (keyengine.h). It sleeps until a file or the theme changes, one of those buttons is pressed, a device is plugged in,
// the mouse wakes up or the machine does; every ten seconds it asks the mouse whether it is still ours, and its
// battery (mousestate.h). On Windows the memory needs Administrator (PawnIO): BArch Control starts it through the
// "BArch Lights" task, which runs it elevated; on Linux it is barch-lightsd.service, the devices opened by udev's
// 70-barch-control.rules.
#pragma once
#include "corsair.h"
#include "effect.h"
#include "keyengine.h"
#include "mousestate.h"
#include "sysload.h"

#include <optional>
#include <QFileSystemWatcher>
#include <QJsonObject>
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
    std::atomic<bool> leaving = false;        // what is queued is dropped: the devices are about to be given back
    std::atomic<bool> feeding = false;        // a reading is on its way to the screen: a slow one is not queued behind
    std::atomic<bool> screenMute = false;     // it stopped taking commands (each waits seconds): left alone until it comes back or is told something new
    std::atomic<mousestate::Wait> waiting = mousestate::Wait::Nothing;          // the reading check() is to believe (mousestate.h)
    std::atomic<bool> checking = false;       // a check is queued or running
    std::atomic<bool> rewrite = false;        // mouse.json was written by the service itself: the next reading is written whatever it is
    std::atomic<uint32_t> bound = 0;          // the mouse's buttons that are ours besides the side ones (corsair::software)
    void paint(quint64 job, effect::Look look, bool full);
    void check();
    void release();
    void flash(effect::Rgb c, int times, bool keys);          // the mouse and (keys) the keyboard, then the caller paints again
    // the board's screen: what dashboard.json asks for (a video only when it differs from the one sent), and its data
    void screen(const QJsonObject &cfg);
    void feedScreen();
    void screenTime(bool hours24);
    void screenClock(int style, bool hours24);          // what the screen keeps while nothing feeds it

signals:
    void failed();          // a device that is there did not take it
    void screenFailed();    // the board's screen did not
    void answered();        // the reading waited for came, and was written
    void lost();            // the mouse is back on its own profile: woke up, or plugged again

private:
    void paintMachine(const effect::Look &look, bool full);
    void heard(bool answered);          // the keyboard, to a frame
    int m_silent = 0;                   // frames in a row it did not answer
    bool m_gpuWarned = false, m_dimmsWarned = false;          // said once: the buses do not change
    mousestate::State m_mouseState;                           // the last written to mouse.json
    std::unique_ptr<SysLoad> m_load;                          // made in this thread, on the first feed
};

class LightsService : public QObject {
    Q_OBJECT
public:
    explicit LightsService(QObject *parent = nullptr);
    ~LightsService() override;
    void devicesChanged() {          // plugged in, or the machine woke up
        m_retries = 0;
        m_tellScreen = true;
        m_again.start();
        mouseChanged();
    }
    // the mouse alone came or went (the receiver says so), or lost our mode: the screen is not told again, which holds
    // everything for seconds when it does not answer
    void mouseChanged();
    void mouseCable(bool in);          // the kernel says the mouse on its cable came or went: written at once
    // Windows is shutting down, restarting, logging off or going to sleep: the screen goes to its own clock, so no
    // stale use is left on it through the firmware, the boot loader or the other system; back to what dashboard.json
    // asks for when the service starts again or the machine wakes (devicesChanged)
    void farewell();
    void leave();          // the mouse back on its own profile: the service ends, or gives the devices back
    void flash(const QJsonObject &o);

private:
    void watch();
    void follow();
    void retry();          // a device failed: again in a moment, a few times
    void await(mousestate::Wait w, int ms);          // asks the mouse until it answers that way
    bool loadKeys();          // whether the mouse must be told
    void apply(bool full);
    effect::Look target() const;
    void applyScreen();

    QThread m_thread;
    Painter *m_painter;
    KeyEngine m_engine;
    DeviceKeys m_mouse{m_engine};
    QFileSystemWatcher m_watcher;
    QTimer m_follow;          // a write or two become one look
    QTimer m_again;
    QTimer m_alive;
    QTimer m_screenFeed;          // the monitoring pages' data, once a second
    QTimer m_screenClock;         // the clock's time, once a minute
    std::optional<QJsonObject> m_screen;          // what the screen was last told, none: tell it
    int m_retries = 0;
    bool m_tellScreen = false;          // the next m_again tells the screen too
    std::optional<bool> m_cable;        // what the kernel last said of the mouse's cable
    QTimer m_ask;                       // while a reading is waited for
    qint64 m_askUntil = 0;
    effect::Look m_shown;
    QJsonObject m_binds;
    double m_flashed = 0;          // the last flash asked for that was played
};

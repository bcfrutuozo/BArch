// barch-lightsd on Linux (barch-lightsd.service, a user service): the same service as on Windows. What the system tells it
// comes from udev's netlink (a device plugged in), logind (sleep, with a delay lock so the screen gets its clock first) and
// SIGTERM (the session or the machine ending: the clock on the screen, the mouse back on its own profile).
#include "feed.h"
#include "lightsd.h"

#include "lightsettings.h"
#include "recorder.h"
#include "settingsync.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>
#include <QDebug>
#include <QSocketNotifier>

#include <csignal>
#include <cstring>
#include <linux/netlink.h>
#include <optional>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <unistd.h>

class Machine : public QObject {
    Q_OBJECT
public:
    explicit Machine(LightsService &s) : m_service(s) {
        QDBusConnection::systemBus().connect(kLogin, kPath, kManager, "PrepareForSleep", this, SLOT(sleeping(bool)));
        hold();
    }

public slots:
    void sleeping(bool before) {
        if (before) {
            m_service.farewell();
            m_lock.reset();          // now it may sleep
        } else {
            hold();
            m_service.devicesChanged();
        }
    }

private:
    void hold() {
        QDBusInterface login(kLogin, kPath, kManager, QDBusConnection::systemBus());
        const QDBusReply<QDBusUnixFileDescriptor> r = login.call("Inhibit", "sleep", "BArch lights", "the board's screen goes to its clock", "delay");
        if (r.isValid()) m_lock = r.value();
        else qWarning() << "lights: no sleep lock:" << r.error().message();
    }

    static constexpr auto kLogin = "org.freedesktop.login1", kPath = "/org/freedesktop/login1", kManager = "org.freedesktop.login1.Manager";
    LightsService &m_service;
    std::optional<QDBusUnixFileDescriptor> m_lock;
};

// the kernel's own events (group 1), which need no privilege
static int hotplug() {
    const int fd = ::socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC | SOCK_NONBLOCK, NETLINK_KOBJECT_UEVENT);
    sockaddr_nl a{};
    a.nl_family = AF_NETLINK;
    a.nl_groups = 1;
    if (fd >= 0 && ::bind(fd, reinterpret_cast<const sockaddr *>(&a), sizeof a) == 0) return fd;
    qWarning("lights: devices plugged in later will not be noticed");
    if (fd >= 0) ::close(fd);
    return -1;
}

int main(int argc, char *argv[]) {
    if (argc > 1 && std::strcmp(argv[1], "--sync") == 0) {          // barch-settings.service, `barch control sync`
        settingsync::run();
        return 0;
    }
    if (!lightsettings::holdLock()) return 0;          // one is running

    // before any thread: they all leave these to the descriptor
    sigset_t ends;
    sigemptyset(&ends);
    sigaddset(&ends, SIGTERM);
    sigaddset(&ends, SIGINT);
    sigprocmask(SIG_BLOCK, &ends, nullptr);
    const int endings = ::signalfd(-1, &ends, SFD_CLOEXEC | SFD_NONBLOCK);

    QCoreApplication app(argc, argv);
    LightsService s;
    Machine machine(s);
    // every game's frames and use (src/perf); the graphics card's comes from barch-sensors, in the recorder's own thread
    perf::Background recording([live = std::shared_ptr<monitor::Live>()](perf::Load &l) mutable {
        if (!live) live = std::make_shared<monitor::Live>("the games' recorder", "basic", 1000);
        const auto o = live->now();
        if (!o || !o->contains("gpu")) return false;
        l.gpu = (*o)["gpu"].toDouble(); l.mhz = (*o)["gpu_clock"].toDouble(-1); l.watts = (*o)["gpu_watts"].toDouble(-1); l.temp = (*o)["gpu_temp"].toDouble(-1);
        l.vram = o->contains("vram") ? (*o)["vram"].toDouble() / 1048576 : -1;
        return true;
    });

    QSocketNotifier ending(endings, QSocketNotifier::Read);
    QObject::connect(&ending, &QSocketNotifier::activated, &app, [&] {
        signalfd_siginfo i{};
        if (::read(endings, &i, sizeof i) != sizeof i) return;
        s.farewell();
        s.leave();
        QCoreApplication::quit();
    });

    const int plugs = hotplug();
    std::optional<QSocketNotifier> plugged;
    if (plugs >= 0) {
        plugged.emplace(plugs, QSocketNotifier::Read);
        QObject::connect(&*plugged, &QSocketNotifier::activated, &app, [&] {
            char buf[8192];
            bool ours = false;
            for (ssize_t n = 0; (n = ::recv(plugs, buf, sizeof buf, 0)) > 0;) {          // "add@/devices/.../hidraw/hidraw3", then its variables
                const QByteArrayView event(buf, static_cast<qsizetype>(qstrnlen(buf, static_cast<size_t>(n))));
                if (!event.contains("/hidraw/")) continue;
                const bool add = event.startsWith("add@");
                if (event.contains(":1B1C:2B22.")) {          // the mouse on its cable (corsair::kWired)
                    if (add || event.startsWith("remove@")) s.mouseCable(add);
                }
                else ours = ours || add;
            }
            if (ours) s.devicesChanged();
        });
    }
    return QCoreApplication::exec();
}

#include "main_linux.moc"

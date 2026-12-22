// What the bound buttons do, on Linux (keyengine.cpp includes it): the keys through two uinput devices of ours, a keyboard
// and a pointer (udev's 70-barch-control.rules opens /dev/uinput to the session's user), so games and XWayland get them as
// any keyboard's; a text through wtype, whatever the layout; what is opened, in a scope of its own (uwsm app).
#pragma once
#include "keyengine.h"
#include "programs_linux.h"

#include <QDebug>
#include <QProcess>
#include <QStandardPaths>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/uinput.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <unistd.h>

namespace {

using keynames::Kind;

class Uinput {
public:
    Uinput(const char *name, bool pointer) : m_fd(::open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC)) {
        if (m_fd < 0) {
            qWarning() << "keys: /dev/uinput:" << std::strerror(errno);
            return;
        }
        ::ioctl(m_fd, UI_SET_EVBIT, EV_KEY);
        for (const auto &k : keynames::all())
            if ((k.kind == Kind::Button) == pointer)
                if (const int code = keynames::evdev(k)) ::ioctl(m_fd, UI_SET_KEYBIT, code);
        if (pointer) {
            ::ioctl(m_fd, UI_SET_EVBIT, EV_REL);
            for (const int axis : {REL_X, REL_Y, REL_WHEEL, REL_WHEEL_HI_RES}) ::ioctl(m_fd, UI_SET_RELBIT, axis);
        }
        uinput_setup s{};
        s.id.bustype = BUS_VIRTUAL;
        std::strncpy(s.name, name, sizeof s.name - 1);
        if (::ioctl(m_fd, UI_DEV_SETUP, &s) < 0 || ::ioctl(m_fd, UI_DEV_CREATE) < 0) {
            qWarning() << "keys: uinput:" << std::strerror(errno);
            ::close(m_fd);
            m_fd = -1;
        }
    }
    ~Uinput() {
        if (m_fd < 0) return;
        ::ioctl(m_fd, UI_DEV_DESTROY);
        ::close(m_fd);
    }
    Uinput(const Uinput &) = delete;
    Uinput &operator=(const Uinput &) = delete;

    void send(std::initializer_list<std::array<int, 3>> events) {
        if (m_fd < 0) return;
        for (const auto &e : events) emitOne(e[0], e[1], e[2]);
        emitOne(EV_SYN, SYN_REPORT, 0);
    }

private:
    void emitOne(int type, int code, int value) {
        input_event e{};
        e.type = static_cast<uint16_t>(type);
        e.code = static_cast<uint16_t>(code);
        e.value = value;
        if (::write(m_fd, &e, sizeof e) != sizeof e) qWarning() << "keys: uinput:" << std::strerror(errno);
    }
    int m_fd;
};

void launch(const QString &what, const QString &args) {
    const QString target = what.startsWith("~/") ? QDir::homePath() + what.mid(1) : what;
    const QFileInfo f(target);
    QStringList cmd{"app", "--"};
    if (target.contains("://") || (f.isAbsolute() && f.exists() && (f.isDir() || !f.isExecutable()) && !target.endsWith(".desktop"))) cmd << "xdg-open" << target;
    else cmd << target << QProcess::splitCommand(args);          // uwsm takes a .desktop as well
    if (!QProcess::startDetached("uwsm", cmd, f.isAbsolute() && f.isFile() ? f.absolutePath() : QDir::homePath()))
        qWarning() << "keys: could not open" << what;
}

class UinputSink final : public binds::Sink {
public:
    void key(int key, bool down) override {
        const auto &k = keynames::all()[static_cast<size_t>(key)];
        if (k.kind == Kind::Wheel) {
            const int by = k.scan == 1 ? 1 : -1;
            if (down) m_pointer.send({{EV_REL, REL_WHEEL, by}, {EV_REL, REL_WHEEL_HI_RES, by * 120}});
            return;
        }
        (k.kind == Kind::Button ? m_pointer : m_keyboard).send({{EV_KEY, keynames::evdev(k), down ? 1 : 0}});
    }

    void text(const std::string &utf8) override {
        QProcess p;
        p.start("wtype", {"-"});          // on its input: a text is not for the process list
        p.write(utf8.data(), static_cast<qint64>(utf8.size()));
        p.closeWriteChannel();
        if (!p.waitForFinished(5000) || p.exitCode() != 0) qWarning() << "keys: wtype did not type the text";
    }

    void open(const std::string &target, const std::string &args) override { launch(QString::fromStdString(target), QString::fromStdString(args)); }

private:
    Uinput m_keyboard{"BArch keys", false}, m_pointer{"BArch buttons", true};
};

using SystemSink = UinputSink;
QString foreground() { return programs::front(); }
void hurry() {}          // the compositor and the games share the processor by themselves; no privilege asked for

}  // namespace

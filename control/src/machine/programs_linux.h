// Which programs are open and which one is in front (Linux): Hyprland's socket for the windows, /proc for the program.
// A Wine or Proton game is its .exe there, as on Windows ("wow.exe"), so binds made on one system work on the other.
#pragma once
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

namespace programs {

inline QString socketPath() {
    const QString base = qEnvironmentVariable("XDG_RUNTIME_DIR") + "/hypr/";
    const QString own = base + qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE") + "/.socket.sock";
    if (qEnvironmentVariableIsSet("HYPRLAND_INSTANCE_SIGNATURE") && QFileInfo::exists(own)) return own;
    const QStringList dirs = QDir(base).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time);          // the newest
    return dirs.isEmpty() ? QString() : base + dirs.first() + "/.socket.sock";
}

// "activewindow", "clients": Hyprland's answer, as hyprctl -j gives it
inline QJsonDocument hyprland(const char *what) {
    const QByteArray path = QFile::encodeName(socketPath());
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    if (path.isEmpty() || path.size() >= static_cast<qsizetype>(sizeof a.sun_path)) return {};
    std::copy(path.begin(), path.end(), a.sun_path);
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return {};
    const timeval wait{0, 200000};          // a key press does not wait for a stuck compositor
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
    ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &wait, sizeof wait);
    QByteArray out;
    const QByteArray ask = QByteArray("j/") + what;
    if (::connect(fd, reinterpret_cast<const sockaddr *>(&a), sizeof a) == 0 && ::write(fd, ask.constData(), static_cast<size_t>(ask.size())) == ask.size()) {
        char buf[8192];
        for (ssize_t n = 0; (n = ::read(fd, buf, sizeof buf)) > 0;) out.append(buf, static_cast<qsizetype>(n));
    }
    ::close(fd);
    return QJsonDocument::fromJson(out);
}

// the program's name from its command line, lower case: Wine's is a Windows path
inline QString nameOf(const QByteArray &cmdline, const QString &exe) {
    const QByteArray first = cmdline.left(cmdline.indexOf('\0') < 0 ? cmdline.size() : cmdline.indexOf('\0'));
    if (first.toLower().endsWith(".exe")) {
        const QString s = QString::fromUtf8(first).replace('\\', '/');
        return s.section('/', -1).toLower();
    }
    return QFileInfo(exe).fileName().toLower();
}

inline QString ofPid(qint64 pid) {
    if (pid <= 0) return {};
    const QString proc = QStringLiteral("/proc/%1/").arg(pid);
    QFile f(proc + "cmdline");
    return nameOf(f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(), QFile::symLinkTarget(proc + "exe"));
}

inline QString front() { return ofPid(hyprland("activewindow").object()["pid"].toInteger()); }

}  // namespace programs

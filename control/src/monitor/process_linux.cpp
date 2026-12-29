// What can be asked of a process on Linux, and done to it (table.h)
#include "table.h"

#include <QDateTime>
#include <QDir>
#include <QFile>

#include <cerrno>
#include <csignal>
#include <cstring>
#include <pwd.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace monitor {

QString userName(uint id) {
    static QHash<uint, QString> known;
    if (!known.contains(id)) { const passwd *p = ::getpwuid(id); known[id] = p ? QString::fromLocal8Bit(p->pw_name) : QString::number(id); }
    return known[id];
}
bool mine(const Process &p) { return p.user == ::getuid(); }

QString danger(const QString &id, const QString &kind) {
    if (id == "Hyprland" || id == "Login") return "This is the desktop itself: every window closes with it.";
    if (id == "systemd") return "This starts and keeps everything else: the session ends with it.";
    if (id.startsWith("dbus")) return "Every program talks through this one: the session would not survive it.";
    if (id == "qs" || id == "quickshell") return "This is the bar, and the lock of the screen lives in it: if it is locked, it cannot be opened again.";
    if (id == "pipewire" || id == "wireplumber" || id == "pipewire-pulse") return "The sound stops until it starts again.";
    if (kind == "system") return "This is a service of the system.";
    if (kind == "session") return "The session depends on this one.";
    return {};
}

QString act(int pid, quint64 start, const QString &what) {
    const int fd = int(::syscall(SYS_pidfd_open, pid, 0));
    if (fd < 0) return errno == ESRCH ? QString() : QString::fromLocal8Bit(std::strerror(errno));          // already gone
    QFile f("/proc/" + QString::number(pid) + "/stat");
    Stat s;
    const bool same = f.open(QIODevice::ReadOnly) && parseStat(f.readAll(), &s) && s.start == start;          // the number may be another's by now
    int bad = 0;
    if (same) {
        if (what == "nicer" || what == "normal") bad = ::setpriority(PRIO_PROCESS, id_t(pid), what == "nicer" ? 10 : 0) ? errno : 0;
        else {
            const int sig = what == "kill" ? SIGKILL : what == "pause" ? SIGSTOP : what == "go" ? SIGCONT : what == "end" ? SIGTERM : 0;
            if (sig && ::syscall(SYS_pidfd_send_signal, fd, sig, nullptr, 0) != 0 && errno != ESRCH) bad = errno;
        }
    }
    ::close(fd);
    if (bad == EPERM || bad == EACCES) return what == "normal" ? "Only root may give it back its priority" : "It belongs to another user, only root may";
    return bad ? QString::fromLocal8Bit(std::strerror(bad)) : QString();
}

QString act(const QList<Process> &l, const QString &what) {
    QString error;
    for (const Process &p : l) if (const QString e = act(p.pid, p.stat.start, what); error.isEmpty()) error = e;
    return error;
}

static QByteArray all(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
QVariantList facts(const QList<Process> &l) {
    QVariantList out;
    const auto add = [&](const QString &k, const QString &v) { if (!v.isEmpty()) out << QVariantMap{{"k", k}, {"v", v}}; };
    const Process &p = l.first();
    const QString at = "/proc/" + QString::number(p.pid);
    double boot = 0;
    for (const QByteArray &line : all("/proc/stat").split('\n')) if (line.startsWith("btime ")) boot = line.mid(6).toDouble();
    const QDateTime since = QDateTime::fromSecsSinceEpoch(qint64(boot + double(p.stat.start) / double(::sysconf(_SC_CLK_TCK))));
    add("Started", since.toString(since.date() == QDate::currentDate() ? "HH:mm" : "yyyy-MM-dd HH:mm"));
    if (l.size() == 1) {
        add("Process", QString::number(p.pid) + ", started by " + QString::number(p.parent) + ' ' + QString::fromUtf8(all("/proc/" + QString::number(p.parent) + "/comm")).trimmed());
        add("Command", p.title);
        add("Program", p.exe);
        add("Works in", QFile::symLinkTarget(at + "/cwd"));
        add("Threads", QString::number(p.stat.threads));
        add("Open files", QString::number(QDir(at + "/fd").entryList(QDir::Files | QDir::System | QDir::NoDotAndDotDot).size()));
        for (const QByteArray &line : all(at + "/smaps_rollup").split('\n')) {          // slow for a big one, exact
            if (line.startsWith("Pss:")) add("Memory, its share", QString::number(line.mid(4).simplified().split(' ').first().toDouble() / 1024, 'f', 1) + " MB");
            if (line.startsWith("Swap:") && line.mid(5).simplified().split(' ').first().toDouble() > 0) add("In swap", QString::number(line.mid(5).simplified().split(' ').first().toDouble() / 1024, 'f', 1) + " MB");
        }
        if (p.stat.nice) add("Priority", QString::number(p.stat.nice) + (p.stat.nice > 0 ? " (gives way to others)" : " (before others)"));
    } else {
        int threads = 0;
        for (const Process &q : l) threads += q.stat.threads;
        add("Processes", QString::number(l.size()) + ", " + QString::number(threads) + " threads");
        add("Program", p.exe);
    }
    add("User", userName(p.user));
    return out;
}

}  // namespace monitor

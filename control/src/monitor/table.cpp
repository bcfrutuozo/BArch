#include "table.h"
#include "background.h"

#include <QCollator>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QThread>
#include <QtQml>

#include <cerrno>
#include <csignal>
#include <pwd.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <utility>

namespace monitor {

// ---- the list
static double weight(const Use &u, const QString &by) {
    if (by == "memory") return u.memory;
    if (by == "gpu") return u.gpu * 1e12 + u.vram;
    if (by == "disk") return u.read + u.write;
    if (by == "net") return u.down + u.up;
    return u.cpu * 1e12 + u.memory;          // the same processor: by memory, not by luck
}
static void put(QVariantMap &m, const Use &u) { m["cpu"] = u.cpu; m["memory"] = u.memory; m["gpu"] = u.gpu; m["vram"] = u.vram; m["read"] = u.read; m["write"] = u.write; m["down"] = u.down; m["up"] = u.up; }
static QString userName(uint id) {
    static QHash<uint, QString> known;
    if (!known.contains(id)) { const passwd *p = ::getpwuid(id); known[id] = p ? QString::fromLocal8Bit(p->pw_name) : QString::number(id); }
    return known[id];
}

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

static QVariantMap one(const Process &p, const Programs &programs) {
    const Program known = programs.of(p.owner.id);
    QVariantMap m{{"name", p.name}, {"about", p.title}, {"pid", p.pid}, {"count", 1}, {"state", QString(QChar(p.stat.state))}, {"kind", p.owner.kind}, {"owner", p.owner.id}, {"user", userName(p.user)}, {"mine", p.user == ::getuid()}, {"nice", p.stat.nice}, {"open", false}, {"icon", Programs::picture(known.icon)}};
    put(m, p.use);
    return m;
}

static bool lets(const Wish &wish, const Programs &programs, const Process &p) {
    for (const QString &w : wish.filter.split(' ', Qt::SkipEmptyParts))
        if (!p.name.contains(w, Qt::CaseInsensitive) && !p.title.contains(w, Qt::CaseInsensitive) && !p.owner.id.contains(w, Qt::CaseInsensitive) && QString::number(p.pid) != w && !programs.of(p.owner.id).name.contains(w, Qt::CaseInsensitive)) return false;
    return true;
}
QList<Process> meant(const QList<Process> &all, const Programs &programs, const Wish &wish, const QString &key) {
    QList<Process> out;
    for (const Process &p : all) if (QString::number(p.pid) == key || (p.owner.kind + ':' + p.owner.id == key && lets(wish, programs, p))) out << p;
    return out;
}

QList<Row> arrange(const QList<Process> &all, const Programs &programs, const Wish &wish) {
    struct Group { QString key; Use use; QList<const Process *> in; };
    const auto wanted = [&](const Process &p) { return lets(wish, programs, p); };
    QCollator c;
    c.setCaseSensitivity(Qt::CaseInsensitive);
    const auto before = [&](const Use &a, const QString &an, const Use &b, const QString &bn) {
        if (wish.sort != "name") { const double x = weight(a, wish.sort), y = weight(b, wish.sort); if (x != y) return wish.down ? x > y : x < y; }
        const int n = c.compare(an, bn);
        return wish.sort == "name" && wish.down ? n > 0 : n < 0;
    };
    QList<Row> out;
    if (wish.flat) {
        QList<const Process *> l;
        for (const Process &p : all) if (wanted(p)) l << &p;
        std::stable_sort(l.begin(), l.end(), [&](const Process *a, const Process *b) { return before(a->use, a->name, b->use, b->name); });
        for (const Process *p : std::as_const(l)) out << Row{QString::number(p->pid), 0, one(*p, programs)};
        return out;
    }
    QHash<QString, int> where;
    QList<Group> groups;
    for (const Process &p : all) {
        if (!wanted(p)) continue;
        const QString key = p.owner.kind + ':' + p.owner.id;
        if (!where.contains(key)) { where[key] = int(groups.size()); groups << Group{key, {}, {}}; }
        Group &g = groups[where[key]];
        g.use.add(p.use);
        g.in << &p;
    }
    const auto name = [&](const Group &g) { const Program known = programs.of(g.in.first()->owner.id); return g.in.first()->owner.kind == "kernel" ? QString("Linux") : known.name.isEmpty() ? pretty(g.in.first()->owner.id) : known.name; };
    std::stable_sort(groups.begin(), groups.end(), [&](const Group &a, const Group &b) { return before(a.use, name(a), b.use, name(b)); });
    for (Group &g : groups) {
        const Process &first = *g.in.first();
        const bool open = wish.open.contains(g.key), kernel = first.owner.kind == "kernel";
        QVariantMap m = one(first, programs);
        m["name"] = name(g);
        m["pid"] = g.in.size() == 1 ? first.pid : 0;
        m["count"] = int(g.in.size());
        m["about"] = kernel ? "the kernel's own threads" : first.owner.kind == "app" ? (g.in.size() == 1 ? first.title : QString()) : first.owner.kind == "service" ? "in the background" : first.owner.kind == "session" ? "part of the desktop" : "service of the system";
        m["state"] = std::all_of(g.in.cbegin(), g.in.cend(), [](const Process *p) { return p->stat.state == 'T'; }) ? "T" : "S";
        m["open"] = open;
        put(m, g.use);
        out << Row{g.key, 0, m};
        if (!open) continue;
        std::stable_sort(g.in.begin(), g.in.end(), [&](const Process *a, const Process *b) { return before(a->use, a->name, b->use, b->name); });
        for (const Process *p : std::as_const(g.in)) { QVariantMap r = one(*p, programs); r["icon"] = QString(); out << Row{QString::number(p->pid), 1, r}; }
    }
    return out;
}

// ---- doing something to one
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

// ---- the model
Table::Table(QObject *parent) : QAbstractListModel(parent), m_sampler(std::make_shared<Sampler>()), m_thread(new QThread), m_there(new QObject), m_timer(new QTimer(this)) {
    m_programs.read(QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation));
    m_programs.games(QDir::homePath() + "/.local/share/Steam");
    m_there->moveToThread(m_thread);
    connect(m_thread, &QThread::finished, m_there, &QObject::deleteLater);
    connect(m_thread, &QThread::finished, m_thread, &QObject::deleteLater);
    m_thread->start();
    connect(m_timer, &QTimer::timeout, this, &Table::ask);
}
Table::~Table() { *m_gone = true; m_thread->quit(); m_thread->wait(3000); }

void Table::setRunning(bool on) {
    if (on == running()) return;
    if (on) { m_timer->start(m_every); ask(); if (m_last.isEmpty()) QTimer::singleShot(400, this, &Table::ask); } else m_timer->stop();          // the second look comes soon: rates need two
    emit runningChanged();
}
void Table::setEvery(int ms) { if (ms < 250 || ms == m_every) return; m_every = ms; if (running()) m_timer->start(ms); emit wishChanged(); }
void Table::ask() {
    if (m_busy) return;
    m_busy = true;
    QMetaObject::invokeMethod(m_there, [this, gone = m_gone, s = m_sampler] {
        const Look l = s->look();
        QMetaObject::invokeMethod(qApp, [this, gone, l] { if (*gone) return; m_busy = false; take(l); }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

static void push(QVariantMap &past, const QString &name, double v, int most = 90) { QVariantList l = past[name].toList(); l << v; while (l.size() > most) l.removeFirst(); past[name] = l; }
void Table::take(const Look &l) {
    const bool first = m_last.isEmpty();
    m_last = l.all;
    const Machine &m = l.machine;
    QVariantList cores;
    for (const double c : m.cores) cores << c;
    int threads = 0;
    for (const Process &p : l.all) threads += p.stat.threads;
    m_machine = {{"cpu", m.cpu}, {"cores", cores}, {"temp", m.temp}, {"cpuName", m.cpuName}, {"load", m.load}, {"up", m.up_}, {"memory", m.memory}, {"memoryAll", m.memoryAll}, {"cached", m.cached}, {"swap", m.swap}, {"swapAll", m.swapAll},
        {"gpu", m.gpu}, {"gpuTemp", m.gpuTemp}, {"watts", m.watts}, {"vram", m.vram}, {"vramAll", m.vramAll}, {"gpuName", m.gpuName}, {"read", m.read}, {"write", m.write}, {"download", m.down}, {"upload", m.up}, {"processes", int(l.all.size())}, {"threads", threads}};
    if (!first) {          // the first look has no rates yet
        push(m_past, "cpu", m.cpu / 100); push(m_past, "memory", m.memoryAll > 0 ? m.memory / m.memoryAll : 0); push(m_past, "gpu", m.gpu / 100);
        push(m_past, "read", m.read); push(m_past, "write", m.write); push(m_past, "download", m.down); push(m_past, "upload", m.up);
        QHash<QString, Use> sums;
        for (const Process &p : l.all) { sums[p.owner.kind + ':' + p.owner.id].add(p.use); sums[QString::number(p.pid)].add(p.use); }
        QHash<QString, QVariantMap> kept;          // what ended is forgotten
        for (auto i = sums.cbegin(); i != sums.cend(); ++i) { QVariantMap h = m_history.value(i.key()); push(h, "cpu", i->cpu, 60); push(h, "memory", i->memory, 60); push(h, "gpu", i->gpu, 60); kept[i.key()] = h; }
        m_history = kept;
    }
    put(arrange(m_last, m_programs, m_wish), m_held);
    emit changed();
}

// the rows change places: none is made again for having moved
void Table::put(QList<Row> rows, bool keep) {
    if (keep && m_rows.size() > 1) {          // the order it had, the new ones last
        QHash<QString, int> was;
        for (int i = 0; i < m_rows.size(); ++i) was[m_rows[i].key] = i;
        std::stable_sort(rows.begin(), rows.end(), [&](const Row &a, const Row &b) { return was.value(a.key, INT_MAX) < was.value(b.key, INT_MAX); });
    }
    QSet<QString> keys;
    for (const Row &r : std::as_const(rows)) keys << r.key;
    for (int i = int(m_rows.size()) - 1; i >= 0; --i) if (!keys.contains(m_rows[i].key)) { beginRemoveRows({}, i, i); m_rows.removeAt(i); endRemoveRows(); }
    for (int i = 0; i < rows.size(); ++i) {
        if (i < m_rows.size() && m_rows[i].key == rows[i].key) { if (m_rows[i].at != rows[i].at || m_rows[i].depth != rows[i].depth) { m_rows[i] = rows[i]; emit dataChanged(index(i), index(i)); } continue; }
        int from = -1;
        for (int j = i + 1; j < m_rows.size(); ++j) if (m_rows[j].key == rows[i].key) { from = j; break; }
        if (from < 0) { beginInsertRows({}, i, i); m_rows.insert(i, rows[i]); endInsertRows(); continue; }
        beginMoveRows({}, from, from, {}, i);
        m_rows.move(from, i);
        endMoveRows();
        m_rows[i] = rows[i];
        emit dataChanged(index(i), index(i));
    }
}
QVariant Table::data(const QModelIndex &i, int role) const {
    if (!i.isValid() || i.row() >= m_rows.size()) return {};
    if (role == Qt::UserRole + 1) return m_rows[i.row()].key;
    QVariantMap m = m_rows[i.row()].at;
    m["depth"] = m_rows[i.row()].depth;
    return m;
}
void Table::toggle(const QString &key) { if (!key.contains(':')) return; if (!m_wish.open.remove(key)) m_wish.open << key; again(); }
int Table::indexOf(const QString &key) const { for (int i = 0; i < m_rows.size(); ++i) if (m_rows[i].key == key) return i; return -1; }
QVariantMap Table::at(const QString &key) const {
    const int i = indexOf(key);
    if (i < 0) return {};
    QVariantMap m = m_rows[i].at;
    m["danger"] = danger(m["owner"].toString(), m["kind"].toString());
    return m;
}

static QByteArray all(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
void Table::details(const QString &key, const QJSValue &done) {
    const QList<Process> l = of(key);
    if (l.isEmpty()) return;
    auto held = std::make_shared<QJSValue>(done);
    files::pool()->start([this, gone = m_gone, l, held] {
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
        QMetaObject::invokeMethod(qApp, [this, gone, held, out] { const QJSValue f = std::exchange(*held, {}); if (!*gone) f.call({qjsEngine(this)->toScriptValue(out)}); }, Qt::QueuedConnection);
    });
}
void Table::act(const QString &key, const QString &what, const QJSValue &done) {
    QString error;
    QList<Process> l = of(key);
    l.removeIf([](const Process &p) { return p.owner.kind == "kernel"; });
    std::sort(l.begin(), l.end(), [](const Process &a, const Process &b) { return a.stat.start < b.stat.start; });          // the first one closes the others in good order
    for (const Process &p : std::as_const(l)) {
        if (p.pid == int(QCoreApplication::applicationPid()) && what != "end") continue;          // not itself
        if (const QString e = monitor::act(p.pid, p.stat.start, what); error.isEmpty()) error = e;
    }
    done.call({error});
    QTimer::singleShot(250, this, &Table::ask);
}

}  // namespace monitor

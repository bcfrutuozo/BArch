// What /proc, the cgroups, ss and the desktop's entries say, read into numbers. Pure but for `Programs` (tests/test_monitor.cpp).
#pragma once
#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>

namespace monitor {

struct Stat { QString name; char state = '?'; int parent = 0; quint64 ticks = 0, start = 0; int nice = 0, threads = 0; };
bool parseStat(const QByteArray &text, Stat *out);          // /proc/<pid>/stat: the name may hold spaces and parentheses
struct Cpu { quint64 busy = 0, all = 0; };
QList<Cpu> parseCpu(const QByteArray &text);          // /proc/stat: the whole first, then each thread
QHash<QByteArray, quint64> parseMem(const QByteArray &text);          // /proc/meminfo, in bytes
struct Flow { quint64 in = 0, out = 0; };
Flow parseDisks(const QByteArray &text);          // /proc/diskstats: whole disks only, in bytes read and written
Flow parseNet(const QByteArray &text, const QStringList &cards);          // /proc/net/dev
struct Socket { QString id; QList<int> pids; Flow bytes; };
QList<Socket> parseSs(const QByteArray &text);          // ss -tinpH: bytes since each connection opened

// the program a process belongs to, by the cgroup the session gave it
struct Owner { QString id, kind, name = {}, icon = {}; };          // kind: app, service (the user's), session, system, kernel; its name and picture only where nothing else tells them (Windows)
Owner ownerOf(const QString &cgroup);

// Windows gives a process no program: it is the one that started it, until one that is a program of its own. Pure
struct Kin { int parent = 0; quint64 start = 0; uint session = 0; QString name, exe, game; bool window = false; };          // name: without .exe; game: Steam's id
int whose(const QHash<int, Kin> &all, int pid);          // the process at the top of its program
QString kindOf(const Kin &top, bool app);          // app: it has, or had, a window

struct Program { QString name, icon; };
class Programs {          // the .desktop entries: by their own name and by what they run
public:
    void read(const QStringList &dirs);
    void add(const QString &id, const QByteArray &entry);
    void games(const QString &steam);          // the names of Steam's games, from every library of it
    Program of(const QString &id) const;
    static QString picture(const QString &icon);          // its file, or nothing
private:
    QHash<QString, Program> m_all, m_runs;
};
QString acf(const QByteArray &text, const QString &key);          // a value of one of Steam's files, the first with that name
QString pretty(const QString &id);          // org.gnome.Loupe is Loupe, wl-paste stays

}  // namespace monitor

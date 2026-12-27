// BArch Monitor (src/monitor): what /proc and the cgroups say, the order of the list, and a process of our own ended.
#include "sampler.h"
#include "table.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QProcess>
#include <QThread>

#include <cstdio>
#include <unistd.h>

using namespace monitor;
static int failed = 0;
static void check(const char *what, bool ok) { if (!ok) { std::printf("%s\n", what); ++failed; } }
static void owner(const char *cgroup, const char *id, const char *kind) {
    const Owner o = ownerOf(QString("0::") + cgroup);
    if (o.id != id || o.kind != kind) { std::printf("%s: %s (%s)\n", cgroup, qPrintable(o.id), qPrintable(o.kind)); ++failed; }
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    Stat s;
    check("a name with everything in it", parseStat("12 (a) b (c) S 7 12 12 0 -1 4194304 1 0 0 0 100 50 0 0 20 5 9 0 777 1 2", &s) && s.name == "a) b (c" && s.parent == 7 && s.ticks == 150 && s.nice == 5 && s.threads == 9 && s.start == 777);
    check("half a line", !parseStat("12 (a) S 7", &s) && !parseStat("", &s));
    const auto cpu = parseCpu("cpu  10 0 10 70 10 0 0 0 5 0\ncpu0 1 0 1 7 1 0 0 0 0 0\nintr 5\n");
    check("processor", cpu.size() == 2 && cpu[0].busy == 20 && cpu[0].all == 100);
    check("memory", parseMem("MemTotal:       64 kB\nHugePages: 0\n")["MemTotal"] == 65536);
    const Flow d = parseDisks(" 259 0 nvme0n1 1 0 10 0 1 0 20 0 0 0 0\n 259 1 nvme0n1p1 1 0 10 0 1 0 20 0 0 0 0\n 253 0 dm-0 1 0 99 0 1 0 99 0 0 0 0\n");
    check("disks once", d.in == 5120 && d.out == 10240);
    check("network", parseNet("  lo: 9 0 0 0 0 0 0 0 9 0\n eth0: 100 1 0 0 0 0 0 0 200 1 0\n", {"eth0"}).out == 200);
    const auto k = parseSs("ESTAB 0 0 10.0.0.1:5 10.0.0.2:443 users:((\"a b\",pid=12,fd=3),(\"a b\",pid=13,fd=3))\n\t cubic bytes_sent:50 bytes_acked:51 bytes_received:70 x\nESTAB 0 0 1:1 2:2 \n\t cubic\n");
    check("connections", k.size() == 2 && k[0].pids == QList<int>{12, 13} && k[0].bytes.in == 70 && k[0].bytes.out == 50 && k[1].pids.isEmpty());

    const char *u = "/user.slice/user-1000.slice/user@1000.service/";
    const auto in = [&](const char *rest) { return QByteArray(u) + rest; };
    owner(in("app.slice/app-graphical.slice/app-Hyprland-foot-49183ab2.scope"), "foot", "app");
    owner(in("app.slice/app-graphical.slice/app-Hyprland-brave\\x2dorigin-d289af95.scope"), "brave-origin", "app");
    owner(in("app.slice/app-graphical.slice/app-Nextcloud@autostart.service"), "Nextcloud", "app");
    owner(in("app.slice/app-org.chromium.Chromium.slice/app-org.chromium.Chromium-578088.scope"), "org.chromium.Chromium", "app");
    owner(in("session.slice/wayland-wm@hyprland.desktop.service"), "Hyprland", "session");
    owner(in("session.slice/pipewire.service"), "pipewire", "session");
    owner(in("app.slice/barch-events.service"), "barch-events", "service");
    owner(in("app.slice/app-dbus\\x2d:1.2\\x2dorg.x.slice/dbus-:1.2-org.freedesktop.secrets@0.service"), "org.freedesktop.secrets", "service");
    owner(in("init.scope"), "systemd", "session");
    owner("/system.slice/sshd.service", "sshd", "system");
    owner("/", "kernel", "kernel");
    check("pretty", pretty("org.gnome.Loupe") == "Loupe" && pretty("wl-paste") == "wl-paste");

    Programs programs;
    programs.add("brave-origin", "[Desktop Entry]\nName=Brave Origin\nIcon=b\nExec=env A=1 /usr/bin/brave-origin %U\n[Desktop Action x]\nName=New Window\n");
    check("its name", programs.of("brave-origin").name == "Brave Origin");
    const auto p = [](int pid, const char *id, const char *kind, double cpu, double memory) { Process x; x.pid = pid; x.name = x.title = QString("p%1").arg(pid); x.owner = {id, kind}; x.use.cpu = cpu; x.use.memory = memory; return x; };
    const QList<Process> all{p(1, "brave-origin", "app", 5, 100), p(2, "foot", "app", 7, 10), p(3, "brave-origin", "app", 6, 100)};
    const auto keys = [&](const Wish &w) { QStringList l; for (const Row &r : arrange(all, programs, w)) l << (r.depth ? ">" : "") + r.key; return l.join(' '); };
    check("grouped", keys({}) == "app:brave-origin app:foot" && arrange(all, programs, {})[0].at["cpu"].toDouble() == 11 && arrange(all, programs, {})[0].at["name"] == "Brave Origin");
    check("opened", keys({.open = {"app:brave-origin"}}) == "app:brave-origin >3 >1 app:foot");
    check("flat", keys({.flat = true}) == "2 3 1" && keys({.sort = "memory", .flat = true}) == "1 3 2");
    check("found", keys({.filter = "origin"}) == "app:brave-origin" && keys({.filter = "brave p3"}) == "app:brave-origin" && keys({.filter = "zz"}).isEmpty());
    const auto pids = [&](const Wish &w, const char *key) { QStringList l; for (const Process &x : meant(all, programs, w, key)) l << QString::number(x.pid); return l.join(' '); };
    check("a row stands for what it shows", pids({}, "app:brave-origin") == "1 3" && pids({.filter = "p3"}, "app:brave-origin") == "3" && pids({.filter = "p3"}, "app:foot").isEmpty() && pids({}, "2") == "2");
    check("by name", keys({.sort = "name", .down = false}) == "app:brave-origin app:foot");

    // for real: a process that spins, found, stopped, let go and ended
    QProcess spin;
    spin.start("sh", {"-c", "while :; do :; done"});
    spin.waitForStarted();
    const int pid = int(spin.processId());
    Sampler sampler;
    sampler.look();
    QThread::msleep(500);
    QElapsedTimer t;
    t.start();
    const Look l = sampler.look();
    std::printf("a look: %lld ms, %d processes\n", t.elapsed(), int(l.all.size()));
    const auto it = std::find_if(l.all.cbegin(), l.all.cend(), [&](const Process &x) { return x.pid == pid; });
    check("it is there, using a thread", it != l.all.cend() && it->use.cpu > 50 && it->use.cpu < 130);
    check("the machine", l.machine.memoryAll > 1e9 && l.machine.memory > 0 && !l.machine.cores.isEmpty() && l.machine.cpu > 0);
    if (it != l.all.cend()) {
        check("another's number", act(pid, it->stat.start + 1, "kill").isEmpty() && !spin.waitForFinished(200));          // not the same process: left alone
        check("paused", act(pid, it->stat.start, "pause").isEmpty());
        QThread::msleep(100);
        const Look now = sampler.look();
        check("it says so", std::any_of(now.all.cbegin(), now.all.cend(), [&](const Process &x) { return x.pid == pid && x.stat.state == 'T'; }));
        act(pid, it->stat.start, "go");
        check("ended", act(pid, it->stat.start, "end").isEmpty() && spin.waitForFinished(2000));
    }
    if (!failed) std::printf("monitor: ok\n");
    return failed ? 1 : 0;
}

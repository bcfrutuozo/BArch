// What BArch Disks does to a disk, from a terminal: for tests/disks-vm.sh, inside its virtual machine.
//   list | parts <dev> | write <dev> <image> | format <dev> <fs> <name> [wipe] [pass=x] | table <dev> gpt|dos | add <dev> <start MiB> <MiB> <fs> <name> [pass=x]
//   on a partition, by its number: pformat <dev> <n> <fs> <name> [pass=x] | remove | resize <dev> <n> <MiB> | rebuild <dev> <n> <fs> <name> <MiB or 0> <folder> | label <dev> <n> <name> | repair | type <dev> <n> <kind> | room | surface <dev> | capacity <dev>
//   freed=1 anywhere: its encrypted parts may be lost
#include "change.h"
#include "probe.h"

#include <QCoreApplication>

#include <cstdio>
#include <unistd.h>

using namespace disks;
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QStringList a = app.arguments().mid(1);
    New n;
    bool freed = false;
    for (const QString &x : QStringList(a)) { if (x.startsWith("pass=")) { n.pass = x.mid(5); a.removeAll(x); } if (x == "wipe") { n.wipe = true; a.removeAll(x); } if (x == "freed=1") { freed = true; a.removeAll(x); } }
    const QString what = a.value(0);
    Disk d;
    d.path = a.value(1);          // one that is not there is refused too
    Rights r;
    if (freed) for (const Disk &x : now({})) r.freed << x.id();
    for (const Disk &x : now({}, r.freed)) { if (what == "list") std::printf("%s %s %.0f %s\n", qPrintable(x.path), qPrintable(x.model), x.size, x.guard.isEmpty() ? "(free)" : qPrintable(x.guard)); if (x.path == a.value(1)) d = x; }
    Part p;
    for (const Part &x : std::as_const(d.parts)) if (!x.free && x.path == d.path + a.value(2)) p = x;
    const std::atomic<bool> stop{false};
    QString stage;
    const Told told = [&](const QString &s, double, double) { if (s != stage) { stage = s; std::printf("  .. %s\n", qPrintable(s)); } };
    const auto MiB = [&](int i) { return a.value(i).toDouble() * 1048576; };
    const auto fs = [&](int i) { New m = n; m.fs = a.value(i); m.label = a.value(i + 1); return m; };
    QString e;
    if (what == "parts") for (const Part &x : std::as_const(d.parts)) std::printf("%s %.0f+%.0f %s %s\n", x.free ? "free" : qPrintable(x.path), x.start / 1048576, x.size / 1048576, qPrintable(x.fs), qPrintable(x.label));
    if (what == "format") e = formatDisk(d, r, fs(2));
    if (what == "write") e = writeDisk(d, r, a.value(2), told, stop);
    if (what == "table") e = newTable(d, r, a.value(2));
    if (what == "add") e = addPart(d, r, MiB(2), MiB(3), fs(4));
    if (what == "pformat") e = formatPart(d, r, p, fs(3));
    if (what == "remove") e = removePart(d, r, p);
    if (what == "resize") e = resizePart(d, r, p, MiB(3), told);
    if (what == "rebuild") e = rebuildPart(d, r, p, fs(3), MiB(5), a.value(6), told, stop);
    if (what == "label") e = labelPart(d, r, p, a.value(3));
    if (what == "repair") e = repairPart(d, r, p);
    if (what == "type") e = typePart(d, r, p, a.value(3));
    if (what == "room") { const double used = usedIn(p, &e); const Room o = room(d, p, used); std::printf("%.0f %.0f %.0f %s\n", used / 1048576, o.least / 1048576, o.most / 1048576, qPrintable(o.why)); }
    if (what == "surface" || what == "capacity") {
        const bool all = what == "capacity";
        if (all) e = take(d, r, 0, &d);
        const int fd = e.isEmpty() ? opened(d.path, all ? "rw" : "r", &e, all) : -1;
        if (fd >= 0) { if (all) e = tryAll(of(fd), d.size, true, told, stop); else { const Surface s = readAll(of(fd), d.size, told, stop); std::printf("%s\n", qPrintable(s.text)); if (s.bad) e = "bad"; } ::close(fd); }
    }
    if (!e.isEmpty()) std::printf("%s\n", qPrintable(e));
    return e.isEmpty() ? 0 : 1;
}

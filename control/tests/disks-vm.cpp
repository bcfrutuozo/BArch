// What BArch Disks does to a whole disk, from a terminal: for tests/disks-vm.sh, inside its virtual machine.
//   list | format <dev> <fs> <name> [wipe] | write <dev> <image> | save <dev> <image>
#include "raw.h"
#include "store.h"

#include <QCoreApplication>

#include <cstdio>

using namespace disks;
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const QStringList a = app.arguments().mid(1);
    Disk d;
    d.path = a.value(1);          // one that is not there is refused too
    for (const Disk &x : now({})) { if (a.value(0) == "list") std::printf("%s %s %.0f %s\n", qPrintable(x.path), qPrintable(x.model), x.size, x.guard.isEmpty() ? "(free)" : qPrintable(x.guard)); if (x.path == a.value(1)) d = x; }
    QString e;
    const std::atomic<bool> stop{false};
    if (a.value(0) == "format") e = formatDisk(d, {}, a.value(2), a.value(3), a.value(4) == "wipe");
    if (a.value(0) == "write") e = writeDisk(d, {}, a.value(2), [](const QString &, double, double) {}, stop);
    if (!e.isEmpty()) std::printf("%s\n", qPrintable(e));
    return e.isEmpty() ? 0 : 1;
}

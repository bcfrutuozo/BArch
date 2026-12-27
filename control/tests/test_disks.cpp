// BArch Disks (src/disks): which disks may never be written over, and the bytes of an image there and back on plain files.
#include "disk.h"
#include "raw.h"
#include "speed.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QProcess>
#include <QRandomGenerator>
#include <QTemporaryDir>

#include <cstdio>
#include <fcntl.h>
#include <unistd.h>

using namespace disks;
static int failed = 0;
static void check(const char *what, bool ok) { if (!ok) { std::printf("%s\n", what); ++failed; } }
static QByteArray get(const QString &p) { QFile f(p); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
static void put(const QString &p, const QByteArray &b) { QFile f(p); if (f.open(QIODevice::WriteOnly)) f.write(b); }

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    // the shape of a real machine: a stick in fstab, one with a safe in it, the system's, the games' and a stick of nobody's
    const QByteArray l = R"({"blockdevices":[
      {"name":"sda","path":"/dev/sda","type":"disk","size":8000000000,"model":"Hook Attache","serial":"A","tran":"usb","rm":true,"hotplug":true,"ro":false,"mountpoints":[null],"children":[
        {"name":"sda1","path":"/dev/sda1","type":"part","size":7990000000,"start":2048,"fstype":"vfat","label":"TOOLKIT","uuid":"1CDD-9F98","mountpoints":["/run/media/me/TOOLKIT"],"fsused":"100"}]},
      {"name":"sdb","path":"/dev/sdb","type":"disk","size":15000000000,"model":"Flash Disk","serial":"B","tran":"usb","rm":true,"hotplug":false,"ro":false,"mountpoints":[null],"children":[
        {"name":"sdb1","path":"/dev/sdb1","type":"part","size":14990000000,"start":2048,"fstype":"crypto_LUKS","label":"safe","uuid":"x","mountpoints":[null]}]},
      {"name":"sdc","path":"/dev/sdc","type":"disk","size":32000000000,"model":"Plain Stick","serial":"C","tran":"usb","rm":true,"hotplug":true,"ro":false,"mountpoints":[null],"children":[
        {"name":"sdc2","path":"/dev/sdc2","type":"part","size":8000000000,"start":31250000,"fstype":"ext4","label":"two","uuid":"c2","mountpoints":[null]},
        {"name":"sdc1","path":"/dev/sdc1","type":"part","size":8000000000,"start":2048,"fstype":"vfat","label":"ONE","uuid":"c1","mountpoints":["/run/media/me/ONE"],"fsused":5}]},
      {"name":"sdd","path":"/dev/sdd","type":"disk","size":32000000000,"model":"Used Stick","serial":"D","tran":"usb","rm":true,"hotplug":true,"ro":false,"mountpoints":["/srv/x"]},
      {"name":"loop0","path":"/dev/loop0","type":"loop","size":1000000000,"model":null,"serial":null,"tran":null,"rm":false,"hotplug":false,"ro":false,"mountpoints":[null]},
      {"name":"zram0","path":"/dev/zram0","type":"disk","size":1,"mountpoints":["[SWAP]"]},
      {"name":"nvme0n1","path":"/dev/nvme0n1","type":"disk","size":1000000000000,"model":"Games","serial":"N0","tran":"nvme","rm":false,"hotplug":false,"ro":false,"mountpoints":[null],"children":[
        {"name":"nvme0n1p1","path":"/dev/nvme0n1p1","type":"part","size":999000000000,"start":2048,"fstype":"ntfs","label":"Games","uuid":"G","mountpoints":[null]}]},
      {"name":"nvme1n1","path":"/dev/nvme1n1","type":"disk","size":2000000000000,"model":"System","serial":"N1","tran":"usb","rm":true,"hotplug":true,"ro":false,"mountpoints":[null],"children":[
        {"name":"nvme1n1p2","path":"/dev/nvme1n1p2","type":"part","size":1000000000000,"start":2048,"fstype":"crypto_LUKS","uuid":"L","mountpoints":[null],"children":[
          {"name":"cryptroot","path":"/dev/mapper/cryptroot","type":"crypt","size":1000000000000,"fstype":"btrfs","label":"root","uuid":"R","mountpoints":["/home","/"],"fsused":7}]}]}]})";
    const QByteArray fstab = "# comment UUID=c1 /no\nUUID=1CDD-9F98 /mnt/Toolkit vfat noatime 0 0\nLABEL= /bad x\n";
    const auto all = read(l, fstab, {});
    const auto of = [&](const QString &p) { for (const Disk &d : all) if (d.path == p) return d; return Disk{}; };
    check("seven disks, no zram", all.size() == 7);
    check("fstab's stick is kept, though mounted as any other", of("/dev/sda").guard.contains("/mnt/Toolkit"));
    check("the safe is kept", of("/dev/sdb").guard.contains("encrypted"));
    check("a plain stick may be written", of("/dev/sdc").guard.isEmpty());
    check("in use elsewhere", of("/dev/sdd").guard.contains("/srv/x"));
    check("a virtual one may be written", of("/dev/loop0").guard.isEmpty());
    check("inside the machine", of("/dev/nvme0n1").guard.contains("inside"));
    check("the system, even from a USB box", of("/dev/nvme1n1").guard.contains("runs from it"));
    check("protected by hand", !read(l, fstab, {of("/dev/sdc").id()})[1 + 0].path.isEmpty() && [&] { for (const Disk &d : read(l, fstab, {of("/dev/sdc").id()})) if (d.path == "/dev/sdc") return d.guard == "You protected it."; return false; }());
    const Disk c = of("/dev/sdc");
    check("in their places, with the room between", c.parts.size() == 4 && c.parts[0].path == "/dev/sdc1" && c.parts[1].free && c.parts[2].path == "/dev/sdc2" && c.parts[3].free && c.parts[0].used == 5);
    check("what is inside the safe", of("/dev/nvme1n1").parts.value(0).fs == "btrfs" && of("/dev/nvme1n1").parts[0].locked && of("/dev/nvme1n1").parts[0].mounts.size() == 2);
    Disk other = c;
    other.serial = "Z";
    check("another disk took its letter", !refuse(other, c, 0).isEmpty() && !refuse(Disk{}, c, 0).isEmpty());
    check("too big", !refuse(c, c, 64e9).isEmpty() && refuse(c, c, 1e9).isEmpty());
    check("nothing out of nothing", read("", "", {}).isEmpty());

    // ---- bytes: a file stands for the disk
    QTemporaryDir dir(QDir::homePath() + "/.cache/barch-test-XXXXXX");
    const QString image = dir.filePath("a.img"), disk = dir.filePath("disk");
    QByteArray data(9 * 1048576 + 777, 0);
    for (qsizetype i = 0; i + 4 <= data.size() / 2; i += 4) { const quint32 v = QRandomGenerator::global()->generate(); std::memcpy(data.data() + i, &v, 4); }
    data[510] = 0x55; data[511] = char(0xAA);
    put(image, data);
    const auto fresh = [&](qint64 size) { QFile f(disk); (void)f.open(QIODevice::WriteOnly | QIODevice::Truncate); f.resize(size); f.close(); return ::open(disk.toLocal8Bit(), O_RDWR | O_CLOEXEC); };
    std::atomic<bool> stop{false};
    QStringList stages;
    const Told told = [&](const QString &s, double, double) { if (stages.isEmpty() || stages.last() != s) stages << s; };
    int fd = fresh(16 << 20);
    Written w = writeImage(image, fd, 16 << 20, told, stop);
    ::close(fd);
    check("written and the same", w.error.isEmpty() && get(disk).left(data.size()) == data && get(disk).size() == 16 << 20 && stages == QStringList{"writing", "checking"});
    if (!w.error.isEmpty()) std::printf("  %s\n", qPrintable(w.error));
    check("its sum", w.sha256 == QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()));
    fd = fresh(4 << 20);
    check("one too small says so", !writeImage(image, fd, 4 << 20, told, stop).error.isEmpty());
    ::close(fd);
    for (const QStringList &t : {QStringList{"xz", "-k0"}, {"gzip", "-k1"}, {"zstd", "-kq"}}) {
        QProcess::execute(t[0], t.mid(1) + QStringList{image});
        const QString packed_ = image + (t[0] == "xz" ? ".xz" : t[0] == "gzip" ? ".gz" : ".zst");
        fd = fresh(16 << 20);
        w = writeImage(packed_, fd, 16 << 20, told, stop);
        ::close(fd);
        check(qPrintable("packed with " + t[0]), packed(packed_) && w.error.isEmpty() && get(disk).left(data.size()) == data);
    }
    check("the size inside an xz", plainSize(image + ".xz") == double(data.size()));
    QByteArray torn = get(image + ".xz");
    put(dir.filePath("torn.img.xz"), torn.left(torn.size() / 2));
    fd = fresh(16 << 20);
    check("a damaged one says so", writeImage(dir.filePath("torn.img.xz"), fd, 16 << 20, told, stop).error.contains("damaged"));
    ::close(fd);
    stop = true;
    fd = fresh(16 << 20);
    check("stopped", writeImage(image, fd, 16 << 20, told, stop).error.startsWith("Stopped"));
    stop = false;
    ::pwrite(fd, data.constData(), size_t(data.size()), 0);
    w = saveImage(fd, 16 << 20, dir.filePath("back.img"), told, stop);
    ::close(fd);
    check("saved, zeros and all", w.error.isEmpty() && get(dir.filePath("back.img")) == get(disk) && !QFile::exists(dir.filePath("back.img.part")));
    put(dir.filePath("SHA256SUMS"), QByteArray(64, 'a') + "  other.img\n" + QByteArray(64, 'B') + " *a.img\n");
    check("what it should be", promised(image) == QString(64, 'b') && promised(disk).isEmpty());
    check("it would start", kindOf(image).isEmpty() && !kindOf(disk + "x").isEmpty());
    check("its digest", digest(image, told, stop) == QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()));

    const Speed s = measure(dir.path(), [](const QString &, double, const Speed &) {}, stop, 0.15, 128 << 20);
    std::printf("here: %.0f MB/s read, %.0f written; %.0f and %.0f pieces read, %.0f and %.0f written%s\n", s.read / 1e6, s.write / 1e6, s.read1, s.readMany, s.write1, s.writeMany, qPrintable(s.error));
    check("measured, and nothing left", s.error.isEmpty() && s.read > 0 && s.writeMany > 0 && QDir(dir.path()).entryList({".barch*"}, QDir::Files | QDir::Hidden).isEmpty());
    check("not on ntfs", !unfit("ntfs3").isEmpty() && unfit("btrfs").isEmpty());
    if (!failed) std::printf("disks: ok\n");
    return failed ? 1 : 0;
}

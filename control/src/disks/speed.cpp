#include "speed.h"

#include <QCoreApplication>
#include <QStorageInfo>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <linux/fs.h>
#include <memory>
#include <random>
#include <sys/ioctl.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace disks {

QString unfit(const QString &fs) {
    // ntfs3 can lock up for good, until the computer restarts, when a compressed file is read by several at once
    if (fs.startsWith("ntfs")) return "Not measured on NTFS: its driver here may hang when a compressed folder is read by many at once. Windows measures it.";
    if (fs == "cifs" || fs == "nfs" || fs == "nfs4") return "It is on the network, not a disk of this machine.";
    return {};
}

using Clock = std::chrono::steady_clock;
static double since(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }
struct Free { void operator()(char *p) const { std::free(p); } };

Speed measure(const QString &folder, const std::function<void(const QString &, double, const Speed &)> &told, const std::atomic<bool> &stop, double seconds, double most) {
    Speed s;
    const QStorageInfo where(folder);
    if (s.error = unfit(QString::fromLatin1(where.fileSystemType())); !s.error.isEmpty()) return s;
    constexpr qint64 big = 1 << 20, small = 4096;
    const qint64 size = qint64(std::min(most, double(where.bytesAvailable()) / 4)) / big * big;
    if (size < 64 * big) { s.error = "There is not enough room left to measure it"; return s; }
    const QByteArray path = (folder + "/.barch-speed-" + QString::number(QCoreApplication::applicationPid())).toLocal8Bit();
    int fd = ::open(path, O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0) { s.error = QString::fromLocal8Bit(std::strerror(errno)); return s; }
    ::unlink(path);          // it goes by itself, whatever happens to this program
    int flags = 0;
    if (::ioctl(fd, FS_IOC_GETFLAGS, &flags) == 0) { flags |= FS_NOCOW_FL; ::ioctl(fd, FS_IOC_SETFLAGS, &flags); }          // btrfs: straight to the disk, neither compressed nor copied
    const int f = ::fcntl(fd, F_GETFL);
    const bool direct = ::fcntl(fd, F_SETFL, f | O_DIRECT) == 0;

    // each thread with its own piece of memory of noise: nothing can squeeze it
    const auto memory = [&](unsigned seed) { std::unique_ptr<char, Free> b(static_cast<char *>(std::aligned_alloc(4096, big))); std::mt19937_64 r(seed); for (qint64 i = 0; i < big; i += 8) { const uint64_t v = r(); std::memcpy(b.get() + i, &v, 8); } return b; };
    std::atomic<int> bad{0};
    // in a row: four at a time, each its next piece
    const auto row = [&](bool write) {
        std::atomic<qint64> next{0}, moved{0};
        const auto t = Clock::now();
        std::vector<std::thread> all;
        for (unsigned k = 0; k < 4; ++k) all.emplace_back([&, k] {
            const auto b = memory(k + 1);
            for (;;) {
                const qint64 at = next.fetch_add(big);
                if (stop || bad || (write ? at >= size : since(t) > seconds)) return;
                const ssize_t n = write ? ::pwrite(fd, b.get(), size_t(big), at) : ::pread(fd, b.get(), size_t(big), at % size);
                if (n != big) { bad = n < 0 ? errno : EIO; return; }
                moved += n;
            }
        });
        for (auto &x : all) x.join();
        if (write) ::fdatasync(fd);
        return double(moved) / std::max(1e-6, since(t));
    };
    // here and there
    const auto pieces = [&](bool write, unsigned many) {
        std::atomic<qint64> done{0};
        const auto t = Clock::now();
        std::vector<std::thread> all;
        for (unsigned k = 0; k < many; ++k) all.emplace_back([&, k] {
            const auto b = memory(k + 100);
            std::mt19937_64 r(k + 7);
            while (!stop && !bad && since(t) < seconds) {
                const qint64 at = qint64(r() % uint64_t(size / small)) * small;
                const ssize_t n = write ? ::pwrite(fd, b.get(), size_t(small), at) : ::pread(fd, b.get(), size_t(small), at);
                if (n != small) { bad = n < 0 ? errno : EIO; return; }
                ++done;
            }
        });
        for (auto &x : all) x.join();
        if (write) ::fdatasync(fd);
        return double(done) / std::max(1e-6, since(t));
    };
    const auto forget = [&] { ::fdatasync(fd); if (!direct) ::posix_fadvise(fd, 0, 0, POSIX_FADV_DONTNEED); };
    told("Writing in a row", 0, s); s.write = row(true); forget();
    if (!stop && !bad) { told("Reading in a row", 1 / 6.0, s); s.read = row(false); }
    if (!stop && !bad) { told("Reading pieces, one at a time", 2 / 6.0, s); s.read1 = pieces(false, 1); }
    if (!stop && !bad) { told("Reading pieces, 32 at a time", 3 / 6.0, s); s.readMany = pieces(false, 32); }
    if (!stop && !bad) { told("Writing pieces, one at a time", 4 / 6.0, s); s.write1 = pieces(true, 1); }
    if (!stop && !bad) { told("Writing pieces, 32 at a time", 5 / 6.0, s); s.writeMany = pieces(true, 32); }
    ::close(fd);
    if (stop) s.error = "Stopped"; else if (bad) s.error = QString::fromLocal8Bit(std::strerror(bad));
    return s;
}

}  // namespace disks

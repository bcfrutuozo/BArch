#include "raw.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <memory>
#include <unistd.h>

namespace disks {

static constexpr qint64 block = 4 << 20;
struct Free { void operator()(char *p) const { std::free(p); } };
using Room = std::unique_ptr<char, Free>;
static Room room() { return Room(static_cast<char *>(std::aligned_alloc(4096, block))); }
static QString last() { return QString::fromLocal8Bit(std::strerror(errno)); }

static QStringList opener(const QString &image) {
    const QString e = image.section('.', -1).toLower();
    if (e == "xz") return {"xz", "-dc", "--"};
    if (e == "gz") return {"gzip", "-dc", "--"};
    if (e == "bz2") return {"bzip2", "-dc", "--"};
    if (e == "zst") return {"zstd", "-dcq", "--"};
    return {};
}
bool packed(const QString &image) { return !opener(image).isEmpty(); }
double plainSize(const QString &image) {
    const QFileInfo f(image);
    if (!packed(image)) return double(f.size());
    if (f.suffix().toLower() != "xz") return 0;
    QProcess p;
    p.start("xz", {"--robot", "--list", "--", image});
    p.waitForFinished(5000);
    for (const QByteArray &l : p.readAllStandardOutput().split('\n')) if (l.startsWith("totals")) return l.split('\t').value(4).toDouble();
    return 0;
}

static bool writeAll(int fd, const char *b, qint64 n) {
    while (n > 0) { const ssize_t w = ::write(fd, b, size_t(n)); if (w < 0 && errno == EINTR) continue; if (w <= 0) { if (w == 0) errno = ENOSPC; return false; } b += w; n -= w; }
    return true;
}

Written writeImage(const QString &image, int disk, double space, const Told &told, const std::atomic<bool> &stop) {
    Written out;
    QFile file(image);
    QProcess p;
    const QStringList with = opener(image);
    if (with.isEmpty()) { if (!file.open(QIODevice::ReadOnly | QIODevice::Unbuffered)) { out.error = file.errorString(); return out; } }
    else {
        if (QStandardPaths::findExecutable(with[0]).isEmpty()) { out.error = with[0] + " is not installed"; return out; }
        p.start(with[0], with.mid(1) + QStringList{image}, QIODevice::ReadOnly);
        if (!p.waitForStarted()) { out.error = p.errorString(); return out; }
    }
    const double all = plainSize(image);
    const Room b = room();
    QCryptographicHash sum(QCryptographicHash::Sha256);
    if (::lseek(disk, 0, SEEK_SET) != 0) { out.error = last(); return out; }
    double done = 0, flushed = 0;
    for (;;) {
        if (stop) { p.kill(); p.waitForFinished(2000); out.error = "Stopped: the disk is half written, format it before using it"; return out; }
        qint64 n = 0;          // whole blocks: a pipe gives what it has
        while (n < block) {
            const qint64 r = with.isEmpty() ? file.read(b.get() + n, block - n) : p.read(b.get() + n, block - n);
            if (r > 0) { n += r; continue; }
            if (r < 0 && with.isEmpty()) { out.error = file.errorString(); return out; }
            if (with.isEmpty() || (!p.waitForReadyRead(-1) && p.bytesAvailable() == 0)) break;
        }
        if (n == 0) break;
        if (done + double(n) > space) { p.kill(); p.waitForFinished(2000); out.error = "It does not fit in this disk"; return out; }
        sum.addData(QByteArrayView(b.get(), n));
        // the end is filled up to a sector: some disks take nothing smaller
        const qint64 full = (n + 4095) / 4096 * 4096, take = done + double(full) <= space ? full : n;
        if (take > n) std::memset(b.get() + n, 0, size_t(take - n));
        if (!writeAll(disk, b.get(), take)) { out.error = last(); p.kill(); p.waitForFinished(2000); return out; }
        done += double(n);
        if (done - flushed >= 64 * 1048576) { ::fdatasync(disk); flushed = done; }          // the number on the screen is what the stick has, not what waits in memory
        told("writing", done, all);
        if (n < block) break;
    }
    if (!with.isEmpty()) { p.waitForFinished(-1); if (p.exitCode() != 0) { out.error = "The image is damaged: " + QString::fromUtf8(p.readAllStandardError()).trimmed(); return out; } }
    if (done == 0) { out.error = "The image is empty"; return out; }
    if (::fsync(disk) != 0) { out.error = last(); return out; }
    out.sha256 = QString::fromLatin1(sum.result().toHex());
    out.bytes = done;

    // ---- back from the disk itself, not from memory
    ::posix_fadvise(disk, 0, 0, POSIX_FADV_DONTNEED);
    if (const int f = ::fcntl(disk, F_GETFL); f >= 0) ::fcntl(disk, F_SETFL, f | O_DIRECT);          // where it cannot, the line above did what it could
    QCryptographicHash back(QCryptographicHash::Sha256);
    ::lseek(disk, 0, SEEK_SET);
    for (double at = 0; at < done;) {
        if (stop) { out.error = "Written, but the check was stopped"; return out; }
        const ssize_t r = ::read(disk, b.get(), block);
        if (r <= 0) { out.error = r < 0 ? "Written, but it cannot be read back: " + last() : "Written, but the disk ends before the image does"; return out; }
        const qint64 n = qint64(std::min(double(r), done - at));
        back.addData(QByteArrayView(b.get(), n));
        at += double(n);
        told("checking", at, done);
    }
    if (back.result() != sum.result()) out.error = "What the disk gives back is not what was written: it is failing, or it is smaller than it says";
    return out;
}

Written saveImage(int disk, double size, const QString &to, const Told &told, const std::atomic<bool> &stop) {
    Written out;
    const QString part = to + ".part";
    const int f = ::open(part.toLocal8Bit(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (f < 0) { out.error = last(); return out; }
    const Room b = room();
    QCryptographicHash sum(QCryptographicHash::Sha256);
    ::lseek(disk, 0, SEEK_SET);
    double at = 0;
    while (out.error.isEmpty() && at < size) {
        if (stop) { out.error = "Stopped"; break; }
        const ssize_t r = ::read(disk, b.get(), block);
        if (r <= 0) { out.error = r < 0 ? "The disk cannot be read at " + QString::number(at / 1e9, 'f', 2) + " GB: " + last() : QString("The disk ended early"); break; }
        sum.addData(QByteArrayView(b.get(), r));
        const bool zeros = b.get()[0] == 0 && std::memcmp(b.get(), b.get() + 1, size_t(r - 1)) == 0;
        if (zeros ? ::lseek(f, r, SEEK_CUR) < 0 : !writeAll(f, b.get(), r)) { out.error = last(); break; }
        at += double(r);
        told("reading", at, size);
    }
    if (out.error.isEmpty() && (::ftruncate(f, off_t(at)) != 0 || ::fsync(f) != 0)) out.error = last();
    ::close(f);
    if (out.error.isEmpty() && ::rename(part.toLocal8Bit(), to.toLocal8Bit()) != 0) out.error = last();
    if (!out.error.isEmpty()) { ::unlink(part.toLocal8Bit()); return out; }
    out.bytes = at;
    out.sha256 = QString::fromLatin1(sum.result().toHex());
    return out;
}

QString digest(const QString &file, const Told &told, const std::atomic<bool> &stop) {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Unbuffered)) return {};
    QCryptographicHash sum(QCryptographicHash::Sha256);
    const Room b = room();
    double at = 0;
    for (qint64 n; (n = f.read(b.get(), block)) > 0;) { if (stop) return {}; sum.addData(QByteArrayView(b.get(), n)); told("reading", at += double(n), double(f.size())); }
    return QString::fromLatin1(sum.result().toHex());
}
QString promised(const QString &file) {
    const QFileInfo f(file);
    static const QRegularExpression line("^([0-9a-fA-F]{64})\\s+[*]?(.+)$"), bsd("^SHA256 \\((.+)\\) = ([0-9a-fA-F]{64})$"), alone("^([0-9a-fA-F]{64})$");
    for (const QString &n : {f.fileName() + ".sha256", f.fileName() + ".sha256sum", f.fileName() + ".sha256.txt", f.fileName() + ".SHA256", QString("SHA256SUMS"), QString("SHA256SUMS.txt"), QString("sha256sums.txt"), QString("sha256sum.txt"), QString("CHECKSUM")}) {
        QFile s(f.path() + '/' + n);
        if (!s.open(QIODevice::ReadOnly)) continue;
        for (const QByteArray &raw : s.read(1 << 20).split('\n')) {
            const QString l = QString::fromUtf8(raw).trimmed();
            if (const auto m = line.match(l); m.hasMatch() && QFileInfo(m.captured(2)).fileName() == f.fileName()) return m.captured(1).toLower();
            if (const auto m = bsd.match(l); m.hasMatch() && m.captured(1) == f.fileName()) return m.captured(2).toLower();
            if (n.startsWith(f.fileName()) && alone.match(l).hasMatch()) return l.toLower();
        }
    }
    return {};
}
QString kindOf(const QString &image) {
    if (packed(image)) return {};
    QFile f(image);
    if (!f.open(QIODevice::ReadOnly)) return "It cannot be read";
    const QByteArray head = f.read(1024);
    if (head.size() < 512) return "It is too small to be a disk's image";
    if (uchar(head[510]) == 0x55 && uchar(head[511]) == 0xAA) return {};          // a boot sector or a table
    f.seek(32769);
    if (f.read(5) == "CD001" || f.fileName().endsWith(".iso", Qt::CaseInsensitive)) return "This is a CD's image that does not start from a stick (Windows' are so): copied like this it will not boot. `barch bootstick` or Ventoy are the way for those.";
    return "It does not look like a disk's image: no computer would start from it.";
}

}  // namespace disks

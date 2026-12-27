#include "probe.h"

#include <QElapsedTimer>
#include <QList>
#include <QRandomGenerator>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <memory>
#include <unistd.h>

namespace disks {

static constexpr qint64 block = 1 << 20;
struct Free { void operator()(char *p) const { std::free(p); } };
using Room = std::unique_ptr<char, Free>;
static Room room() { return Room(static_cast<char *>(std::aligned_alloc(4096, block))); }
static QString said(double b) { return b < 1e9 ? QString::number(b / 1e6, 'f', 0) + " MB" : QString::number(b / 1e9, 'f', 1) + " GB"; }

Io of(int fd) {
    if (const int f = ::fcntl(fd, F_GETFL); f >= 0) ::fcntl(fd, F_SETFL, f | O_DIRECT);          // the disk's own answer, not the memory's
    return {[fd](char *b, size_t n, off_t at) { return ::pread(fd, b, n, at); }, [fd](char *b, size_t n, off_t at) { return ::pwrite(fd, b, n, at); }, [fd] { ::fsync(fd); ::posix_fadvise(fd, 0, 0, POSIX_FADV_DONTNEED); }};
}
static qint64 again(const std::function<ssize_t(char *, size_t, off_t)> &f, char *b, qint64 n, qint64 at) {          // all of it, or how far it went
    qint64 done = 0;
    while (done < n) { const ssize_t r = f(b + done, size_t(n - done), off_t(at + done)); if (r < 0 && errno == EINTR) continue; if (r <= 0) break; done += r; }
    return done;
}

Surface readAll(const Io &io, double size, const Told &told, const std::atomic<bool> &stop) {
    Surface out;
    const Room b = room();
    const qint64 all = qint64(size);
    QElapsedTimer t;
    int slow = 0;
    double lastBad = 0;
    for (qint64 at = 0; at < all; at += block) {
        if (stop) { out.text = out.bad ? QString() : "Stopped at " + said(double(at)) + ": no bad place until there"; break; }
        const qint64 n = std::min(block, all - at);
        t.start();
        if (again(io.read, b.get(), n, at) < n) {
            // which part of it: the rest may still be good
            for (qint64 i = at; i < at + n; i += 4096) if (const qint64 m = std::min<qint64>(4096, at + n - i); again(io.read, b.get(), m, i) < m) { ++out.bad; if (out.at < 0) out.at = double(i); lastBad = double(i); }
            if (out.bad > 2000) break;          // it is gone, or pulled out
        } else if (t.elapsed() > 1500) ++slow;
        told("reading every block", double(at + n), size);
    }
    if (out.bad) out.text = QString("%1 places of 4 KB cannot be read%2, between %3 and %4: copy what matters from it, and stop using it").arg(out.bad > 2000 ? QString("More than 2000") : QString::number(out.bad), stop ? " so far" : "", said(out.at), said(lastBad));
    else if (out.text.isEmpty()) out.text = "All of it can be read" + (slow ? QString(", but %1 places took long to answer: it may be wearing out").arg(slow) : QString());
    return out;
}

static void fill(char *b, quint64 seed, qint64 n) {          // xorshift: each place has its own, so that one given back for another is seen
    quint64 x = seed * 0x9E3779B97F4A7C15ull | 1;
    auto *w = reinterpret_cast<quint64 *>(b);
    for (qint64 i = 0; i < n / 8; ++i) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; w[i] = x; }
}
QString tryAll(const Io &io, double size, bool whole, const Told &told, const std::atomic<bool> &stop) {
    const qint64 blocks = qint64(size) / block;
    if (blocks < 1) return "It is too small";
    QList<qint64> places;
    if (whole || blocks <= 400) for (qint64 i = 0; i < blocks; ++i) places << i;
    else { for (qint64 i = 0; i < 400; ++i) places << i * (blocks - 1) / 399; for (qint64 i = 1; i < blocks; i *= 2) places << i << i - 1; std::sort(places.begin(), places.end()); places.erase(std::unique(places.begin(), places.end()), places.end()); }
    const quint64 seed = QRandomGenerator::system()->generate64();
    const Room b = room(), want = room();
    const double all = double(places.size()) * double(block);
    qsizetype wrote = 0;
    for (const qint64 p : std::as_const(places)) {
        if (stop) return "Stopped: what was in it is lost already, format it before using it";
        fill(b.get(), seed + quint64(p), block);
        if (again(io.write, b.get(), block, p * block) < block) return "It takes nothing more after " + said(double(p) * double(block)) + ": it is failing, or it is smaller than it says";
        told("writing all along it", double(++wrote) * double(block), all);
        if (wrote % 64 == 0) io.flush();
    }
    io.flush();
    qsizetype good = 0, bad = 0;
    double first = -1;
    for (qsizetype i = 0; i < places.size(); ++i) {
        if (stop) return "Stopped: what was in it is lost already, format it before using it";
        fill(want.get(), seed + quint64(places[i]), block);
        const bool ok = again(io.read, b.get(), block, places[i] * block) == block && std::memcmp(b.get(), want.get(), size_t(block)) == 0;
        if (ok) ++good; else { ++bad; if (first < 0) first = double(places[i]) * double(block); }
        told("reading it back", double(i + 1) * double(block), all);
    }
    if (!bad) return {};
    // a false one keeps some part and loses all the rest; a failing one, a place here and there
    if (bad > places.size() / 5) return QString("It says it has %1 and gave back only about %2: it is a false one. Anything past that is lost without a word.").arg(said(size), said(double(good) / double(places.size()) * size));
    return QString("%1 of %2 places did not give back what was written, the first at %3: it is failing").arg(bad).arg(places.size()).arg(said(first));
}

}  // namespace disks

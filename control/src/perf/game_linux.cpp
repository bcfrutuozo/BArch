// Linux: the frames come from our own Vulkan layer (tools/vk-frames), a ring in shared memory; a game is a program that
// has one. Which program is in front is Hyprland's to say (its event socket), the game's use is /proc's.
#include "game.h"
#include "recorder.h"

#include "../../../tools/vk-frames/ring.h"
#include "programs_linux.h"

#include <QDebug>
#include <QDir>
#include <QLocalSocket>
#include <QRegularExpression>

#include <array>
#include <csignal>
#include <cstdio>
#include <ctime>
#include <fcntl.h>
#include <fstream>
#include <map>
#include <sstream>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>

namespace perf {

namespace {

uint64_t nanoseconds() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return static_cast<uint64_t>(t.tv_sec) * 1000000000u + static_cast<uint64_t>(t.tv_nsec);
}
std::string ringOf(qint64 pid) {
    char s[64];
    std::snprintf(s, sizeof s, BARCH_RING_PATH, static_cast<int>(pid));
    return s;
}
QByteArray proc(qint64 pid, const char *file) {
    QFile f(QStringLiteral("/proc/%1/%2").arg(pid).arg(QLatin1String(file)));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QString environmentOf(qint64 pid, const char *name) {
    const QByteArray start = QByteArray(name) + '=';
    for (const QByteArray &e : proc(pid, "environ").split('\0'))
        if (e.startsWith(start)) return QString::fromUtf8(e.mid(start.size()));
    return {};
}

// the game's file on this system: Wine's command line has a Windows path, whose drive is a link in the prefix
QString pathOf(qint64 pid) {
    const QByteArray line = proc(pid, "cmdline");
    const QString s = QString::fromUtf8(line.left(line.indexOf('\0') < 0 ? line.size() : line.indexOf('\0'))).replace('\\', '/');
    if (s.size() < 3 || s[1] != ':') return s;
    const QString drive = QFileInfo(environmentOf(pid, "WINEPREFIX") + "/dosdevices/" + s.left(2).toLower()).canonicalFilePath();
    return drive.isEmpty() ? s : QDir::cleanPath(drive + s.mid(2));
}

class LinuxGame : public Game {
public:
    LinuxGame(const Found &f, const barch_ring *ring) : m_found(f), m_ring(ring), m_began(nanoseconds()), m_read(ring->next.load()) {}
    ~LinuxGame() override {
        ::munmap(const_cast<barch_ring *>(m_ring), sizeof *m_ring);
        if (!alive()) ::unlink(ringOf(m_found.pid).c_str());          // one that was killed left it there
    }

    // a zombie waits for its parent, and is no game anymore
    bool alive() override {
        const QByteArray s = proc(m_found.pid, "stat");
        const qsizetype end = s.lastIndexOf(')');
        return end > 0 && s.mid(end + 2, 1) != "Z" && s.mid(end + 2, 1) != "X";
    }

    std::vector<double> frames() override {
        std::vector<double> out;
        const uint64_t next = m_ring->next.load(std::memory_order_acquire);
        if (next - m_read > BARCH_RING_FRAMES) m_read = next - BARCH_RING_FRAMES;          // nobody read for long
        for (; m_read < next; m_read++) {
            const uint64_t ns = m_ring->ns[m_read % BARCH_RING_FRAMES].load(std::memory_order_acquire);
            if (ns + 1000000000u < m_last) break;          // counted and not written yet, what is there is a lap old: next time
            if (ns >= m_began) out.push_back(static_cast<double>(ns - m_began) / 1e9);
            m_last = ns;
        }
        return out;
    }

    void read(Load &l) override {
        const uint64_t now = nanoseconds();
        const QByteArray s = proc(m_found.pid, "stat");
        const QList<QByteArray> f = s.mid(s.lastIndexOf(')') + 2).split(' ');          // from the third field on
        if (f.size() > 21) {
            const double used = (f[11].toDouble() + f[12].toDouble()) / static_cast<double>(::sysconf(_SC_CLK_TCK));          // utime, stime
            if (m_at && now > m_at) l.cpu = (used - m_used) / (static_cast<double>(now - m_at) / 1e9);
            m_used = used;
            l.ram = f[21].toDouble() * static_cast<double>(::sysconf(_SC_PAGESIZE)) / 1048576;
        }
        m_at = now;

        std::ifstream stat("/proc/stat");
        std::vector<std::pair<uint64_t, uint64_t>> cores;          // busy, all; the first is the whole processor
        for (std::string line; std::getline(stat, line) && line.rfind("cpu", 0) == 0;) {
            std::istringstream in(line);
            std::string name;
            std::array<uint64_t, 8> t{};          // user nice system idle iowait irq softirq steal
            in >> name;
            uint64_t all = 0;
            for (uint64_t &v : t) {
                in >> v;
                all += v;
            }
            cores.emplace_back(all - t[3] - t[4], all);
        }
        if (cores.size() == m_cores.size()) {
            const auto busy = [&](size_t i) {
                const auto all = static_cast<double>(cores[i].second - m_cores[i].second);
                return all > 0 ? std::clamp(100 * (static_cast<double>(cores[i].first) - static_cast<double>(m_cores[i].first)) / all, 0., 100.) : 0.;
            };
            for (size_t i = 0; i < cores.size(); i++) (i ? l.core : l.all) = i ? std::max(l.core, busy(i)) : busy(i);
        }
        m_cores = std::move(cores);
    }

    QJsonObject about() override {
        QJsonObject o;
        // the same number Windows gives: the fixed part of the program's version resource
        if (const QString v = version(m_found.path); !v.isEmpty()) o["version"] = v;
        for (const QJsonValue &c : programs::hyprland("clients").array()) {
            if (c["pid"].toInteger() != m_found.pid) continue;
            for (const QJsonValue &m : programs::hyprland("monitors").array()) {
                if (m["id"].toInt() != c["monitor"].toInt()) continue;
                const double scale = m["scale"].toDouble(1);
                o["width"] = std::min(qRound(c["size"][0].toDouble() * scale), m["width"].toInt());
                o["height"] = std::min(qRound(c["size"][1].toDouble() * scale), m["height"].toInt());
                o["hz"] = qRound(m["refreshRate"].toDouble());
                const QString preset = m["colorManagementPreset"].toString();
                if (!preset.isEmpty()) o["hdr"] = preset.startsWith("hdr");
            }
            break;
        }
        // Proton's own folder: PROTONPATH (umu), STEAM_COMPAT_TOOL_PATHS (Steam: the tool, then its runtime)
        for (const char *name : {"PROTONPATH", "STEAM_COMPAT_TOOL_PATHS"})
            if (const QString p = QFileInfo(environmentOf(m_found.pid, name).section(':', 0, 0)).fileName(); !p.isEmpty() && !o.contains("proton")) o["proton"] = p;
        return o;
    }

private:
    static QString version(const QString &path) {
        QFile f(path);
        if (!path.endsWith(".exe", Qt::CaseInsensitive) || !f.open(QIODevice::ReadOnly)) return {};
        const uchar *p = f.map(0, f.size());
        if (!p) return {};
        const QByteArray all = QByteArray::fromRawData(reinterpret_cast<const char *>(p), f.size());
        const qsizetype at = all.lastIndexOf(QByteArray::fromHex("bd04effe00000100"));          // VS_FIXEDFILEINFO's signature, its resource near the end
        QString v;
        if (at >= 0 && at + 16 <= all.size()) {
            const auto word = [&](qsizetype i) { return p[at + i] | p[at + i + 1] << 8; };
            v = QString("%1.%2.%3.%4").arg(word(10)).arg(word(8)).arg(word(14)).arg(word(12));
        }
        f.unmap(const_cast<uchar *>(p));
        return v;
    }

    Found m_found;
    const barch_ring *m_ring;
    uint64_t m_began, m_read, m_last = 0, m_at = 0;
    double m_used = 0;
    std::vector<std::pair<uint64_t, uint64_t>> m_cores;
};

class LinuxMachine : public Machine {
public:
    explicit LinuxMachine(std::function<void()> changed) : m_changed(std::move(changed)) {
        // left by a game that was killed: nobody else takes them away
        for (const QString &s : QDir("/dev/shm").entryList({"barch-frames-*"}, QDir::Files))
            if (!QFileInfo::exists("/proc/" + s.section('-', -1))) QFile::remove("/dev/shm/" + s);
        QObject::connect(&m_events, &QLocalSocket::readyRead, &m_events, [this] {
            m_text += m_events.readAll();
            bool other = false;
            for (qsizetype n; (n = m_text.indexOf('\n')) >= 0; m_text.remove(0, n + 1)) other = other || m_text.startsWith("activewindowv2>>");
            if (!other) return;
            m_front = programs::hyprland("activewindow").object()["pid"].toInteger();
            m_changed();
            m_later.start();          // a game that just opened has no ring yet
        });
        QObject::connect(&m_events, &QLocalSocket::disconnected, &m_again, qOverload<>(&QTimer::start));
        m_again.setSingleShot(true);
        m_again.setInterval(10000);
        QObject::connect(&m_again, &QTimer::timeout, &m_events, [this] { listen(); });
        m_later.setSingleShot(true);
        m_later.setInterval(20000);
        QObject::connect(&m_later, &QTimer::timeout, &m_events, [this] { m_changed(); });
        listen();
    }
    ~LinuxMachine() override { m_events.disconnect(); }

    Found front() override {
        if (!m_front || m_front == m_game.pid) return m_front ? m_game : Found{};
        if (!QFileInfo::exists(QString::fromStdString(ringOf(m_front)))) return {};
        Found f{m_front, programs::ofPid(m_front), pathOf(m_front)};
        if (!wanted(f.exe, f.path, true)) return {};
        return m_game = f;
    }

    std::unique_ptr<Game> open(const Found &f) override {
        const int fd = ::open(ringOf(f.pid).c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
        if (fd < 0) return nullptr;
        struct stat s{};
        void *p = ::fstat(fd, &s) == 0 && s.st_uid == ::getuid() && s.st_size == static_cast<off_t>(sizeof(barch_ring)) ? ::mmap(nullptr, sizeof(barch_ring), PROT_READ, MAP_SHARED, fd, 0) : MAP_FAILED;
        ::close(fd);
        if (p == MAP_FAILED) return nullptr;
        const auto *ring = static_cast<const barch_ring *>(p);
        if (ring->magic != BARCH_RING_MAGIC) {
            ::munmap(p, sizeof(barch_ring));
            return nullptr;
        }
        return std::make_unique<LinuxGame>(f, ring);
    }

    QJsonObject about() override {
        utsname u{};
        ::uname(&u);
        QString os = "Linux";
        std::ifstream release("/etc/os-release");
        for (std::string line; std::getline(release, line);)
            if (line.rfind("PRETTY_NAME=", 0) == 0) os = QString::fromStdString(line.substr(12)).remove('"');
        return {{"system", "linux"}, {"os", os}, {"kernel", u.release}};
    }

private:
    void listen() {
        const QString s = programs::socketPath();          // .socket.sock answers, .socket2.sock tells
        if (s.isEmpty()) return m_again.start();
        m_front = programs::hyprland("activewindow").object()["pid"].toInteger();
        m_events.connectToServer(QFileInfo(s).path() + "/.socket2.sock", QIODevice::ReadOnly);
        if (!m_events.waitForConnected(500)) m_again.start();
    }

    std::function<void()> m_changed;
    QLocalSocket m_events;
    QByteArray m_text;
    QTimer m_again, m_later;
    qint64 m_front = 0;
    Found m_game;
};

}  // namespace

std::unique_ptr<Machine> Machine::make(std::function<void()> changed) { return std::make_unique<LinuxMachine>(std::move(changed)); }

}  // namespace perf

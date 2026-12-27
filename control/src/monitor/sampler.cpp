#include "sampler.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>

#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace monitor {

static QByteArray slurp(const char *path) {          // small files of /proc, without QFile's weight: a few thousand of them each time
    const int f = ::open(path, O_RDONLY | O_CLOEXEC);
    if (f < 0) return {};
    QByteArray out;
    char b[8192];
    for (ssize_t n; (n = ::read(f, b, sizeof b)) > 0;) out.append(b, n);
    ::close(f);
    return out;
}

// NVIDIA's own library, loaded if it is there: the card, and who uses it
struct Sampler::Card {
    struct Sample { unsigned pid; unsigned long long at; unsigned sm, mem, enc, dec; };
    struct Info { unsigned pid; unsigned long long used; unsigned instance, compute; };
    void *lib = nullptr, *card = nullptr;
    unsigned long long last = 0;
    template <class F> F get(const char *name) const { return lib ? reinterpret_cast<F>(::dlsym(lib, name)) : nullptr; }
    Card() {
        lib = ::dlopen("libnvidia-ml.so.1", RTLD_NOW | RTLD_LOCAL);
        const auto init = get<int (*)()>("nvmlInit_v2");
        const auto handle = get<int (*)(unsigned, void **)>("nvmlDeviceGetHandleByIndex_v2");
        if (!init || !handle || init() != 0 || handle(0, &card) != 0) card = nullptr;
    }
    ~Card() { if (card) if (const auto f = get<int (*)()>("nvmlShutdown")) f(); if (lib) ::dlclose(lib); }
    void read(Machine &m, QHash<int, Use> &by) {
        if (!card) return;
        unsigned v = 0, rates[2]{};
        unsigned long long memory[3]{};
        if (const auto f = get<int (*)(void *, unsigned *)>("nvmlDeviceGetUtilizationRates"); f && f(card, rates) == 0) m.gpu = rates[0];
        if (const auto f = get<int (*)(void *, int, unsigned *)>("nvmlDeviceGetTemperature"); f && f(card, 0, &v) == 0) m.gpuTemp = v;
        if (const auto f = get<int (*)(void *, unsigned *)>("nvmlDeviceGetPowerUsage"); f && f(card, &v) == 0) m.watts = v / 1000.0;
        if (const auto f = get<int (*)(void *, unsigned long long *)>("nvmlDeviceGetMemoryInfo"); f && f(card, memory) == 0) { m.vramAll = double(memory[0]); m.vram = double(memory[2]); }
        char name[128]{};
        if (const auto f = get<int (*)(void *, char *, unsigned)>("nvmlDeviceGetName"); f && f(card, name, sizeof name) == 0) m.gpuName = name;
        for (const char *kind : {"nvmlDeviceGetGraphicsRunningProcesses_v3", "nvmlDeviceGetComputeRunningProcesses_v3"}) {
            Info l[256];
            unsigned n = 256;
            if (const auto f = get<int (*)(void *, unsigned *, Info *)>(kind); f && f(card, &n, l) == 0)
                for (unsigned i = 0; i < n; ++i) if (l[i].used != ~0ULL) by[int(l[i].pid)].vram = std::max(by[int(l[i].pid)].vram, double(l[i].used));
        }
        Sample s[512];
        unsigned n = 512;
        if (const auto f = get<int (*)(void *, Sample *, unsigned *, unsigned long long)>("nvmlDeviceGetProcessUtilization"); f && f(card, s, &n, last) == 0) {
            QHash<unsigned, QPair<double, int>> sum;
            for (unsigned i = 0; i < n; ++i) { if (s[i].sm > 100) continue; auto &p = sum[s[i].pid]; p.first += std::max({s[i].sm, s[i].enc, s[i].dec}); ++p.second; last = std::max(last, s[i].at); }
            for (auto i = sum.cbegin(); i != sum.cend(); ++i) by[int(i.key())].gpu = i->first / i->second;
        }
    }
};

Sampler::Sampler() : m_card(std::make_unique<Card>()) {
    for (const QString &n : QDir("/sys/class/net").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) if (QFileInfo::exists("/sys/class/net/" + n + "/device")) m_cards << n;
    for (const QString &h : QDir("/sys/class/hwmon").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QByteArray name = slurp(("/sys/class/hwmon/" + h + "/name").toLocal8Bit()).trimmed();
        if (name == "k10temp" || name == "coretemp") m_temp = "/sys/class/hwmon/" + h + "/temp1_input";
    }
    for (const QByteArray &l : slurp("/proc/cpuinfo").split('\n')) if (l.startsWith("model name")) { m_name = QString::fromUtf8(l.mid(l.indexOf(':') + 1).trimmed()); break; }
}
Sampler::~Sampler() = default;

Look Sampler::look() {
    Look out;
    Machine &m = out.machine;
    const double s = m_clock.isValid() ? std::max(0.05, double(m_clock.restart()) / 1000.0) : (m_clock.start(), 0.0);
    const auto rate = [s](quint64 now, quint64 was) { return s > 0 && now > was ? double(now - was) / s : 0.0; };
    static const double tick = double(::sysconf(_SC_CLK_TCK)), page = double(::sysconf(_SC_PAGESIZE));

    // ---- the machine
    const QList<Cpu> cpu = parseCpu(slurp("/proc/stat"));
    const auto busy = [&](int i) { const quint64 all = cpu[i].all - m_cpu.value(i).all; return m_cpu.size() == cpu.size() && all ? 100.0 * double(cpu[i].busy - m_cpu[i].busy) / double(all) : 0.0; };
    for (int i = 0; i < cpu.size(); ++i) { if (i == 0) m.cpu = busy(0); else m.cores << busy(i); }
    m_cpu = cpu;
    m.cpuName = m_name;
    if (!m_temp.isEmpty()) m.temp = slurp(m_temp.toLocal8Bit()).trimmed().toDouble() / 1000;
    const auto mem = parseMem(slurp("/proc/meminfo"));
    m.memoryAll = double(mem["MemTotal"]);
    m.memory = double(mem["MemTotal"] - mem["MemAvailable"]);
    m.cached = double(mem["Cached"] + mem["Buffers"]);
    m.swapAll = double(mem["SwapTotal"]);
    m.swap = double(mem["SwapTotal"] - mem["SwapFree"]);
    m.load = slurp("/proc/loadavg").split(' ').value(0).toDouble();
    m.up_ = slurp("/proc/uptime").split(' ').value(0).toDouble();
    const Flow disks = parseDisks(slurp("/proc/diskstats")), net = parseNet(slurp("/proc/net/dev"), m_cards);
    m.read = rate(disks.in, m_disks.in); m.write = rate(disks.out, m_disks.out);
    m.down = rate(net.in, m_net.in); m.up = rate(net.out, m_net.out);
    m_disks = disks;
    m_net = net;

    // ---- who uses the card and the network
    QHash<int, Use> extra;
    m_card->read(m, extra);
    QProcess ss;
    ss.start("ss", {"-tinpH"});
    ss.waitForFinished(1500);
    QHash<QString, Flow> sockets;
    for (const Socket &k : parseSs(ss.readAllStandardOutput())) {
        sockets[k.id] = k.bytes;
        if (k.pids.isEmpty()) continue;
        const bool known = m_sockets.contains(k.id);
        const Flow was = known ? m_sockets[k.id] : m_sockets.isEmpty() ? k.bytes : Flow{};          // a new connection counts whole; at the first look none does
        extra[k.pids.first()].down += rate(k.bytes.in, was.in);
        extra[k.pids.first()].up += rate(k.bytes.out, was.out);
    }
    m_sockets = sockets;

    // ---- each process
    QHash<int, Before> now;
    DIR *d = ::opendir("/proc");
    while (const dirent *e = d ? ::readdir(d) : nullptr) {
        const int pid = std::atoi(e->d_name);
        if (pid <= 0) continue;
        const QByteArray at = "/proc/" + QByteArray::number(pid) + '/';
        Process p;
        p.pid = pid;
        if (!parseStat(slurp(at + "stat"), &p.stat)) continue;
        p.parent = p.stat.parent;
        p.use = extra.value(pid);
        const QList<QByteArray> pages = slurp(at + "statm").split(' ');
        p.use.memory = std::max(0.0, pages.value(1).toDouble() - pages.value(2).toDouble()) * page;
        const auto was = m_before.constFind(pid);
        const bool same = was != m_before.cend() && was->start == p.stat.start;
        Before b;
        if (same) b = *was;
        if (!same || b.exe.isEmpty() || (pid + int(m_before.size())) % 8 == 0) {          // these seldom change
            struct stat st{};
            if (::stat(at, &st) == 0) b.user = st.st_uid;
            b.owner = p.parent == 2 || pid == 2 ? Owner{"kernel", "kernel"} : ownerOf(QString::fromUtf8(slurp(at + "cgroup")));
            b.exe = QFile::symLinkTarget(QString::fromLatin1(at + "exe"));
            if (b.owner.id == "org.chromium.Chromium" && b.exe.count('/') > 1) { b.owner.id = b.exe.section('/', -2, -2); if (b.owner.id.endsWith("-bin")) b.owner.id.chop(4); }          // every browser made from it says so of itself
            b.title = QString::fromUtf8(slurp(at + "cmdline").replace('\0', ' ')).trimmed();
        }
        Flow io;
        for (const QByteArray &l : slurp(at + "io").split('\n')) { if (l.startsWith("read_bytes: ")) io.in = l.mid(12).toULongLong(); else if (l.startsWith("write_bytes: ")) io.out = l.mid(13).toULongLong(); }
        if (same) {
            p.use.cpu = s > 0 ? 100.0 * rate(p.stat.ticks, b.ticks) / tick : 0;
            p.use.read = rate(io.in, b.io.in);
            p.use.write = rate(io.out, b.io.out);
        }
        b.start = p.stat.start;
        b.ticks = p.stat.ticks;
        b.io = io;
        now[pid] = b;
        p.user = b.user;
        p.owner = b.owner;
        p.exe = b.exe;
        p.title = b.title.isEmpty() ? p.stat.name : b.title;
        // the kernel cuts names at 15 letters: the rest is in the command
        const QString full = b.title.section(' ', 0, 0).section('/', -1);
        p.name = p.stat.name.size() == 15 && full.startsWith(p.stat.name) ? full : p.stat.name;
        out.all << p;
    }
    if (d) ::closedir(d);
    m_before = now;
    return out;
}

}  // namespace monitor

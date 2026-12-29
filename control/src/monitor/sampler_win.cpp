// Every process of Windows in one call, the graphics card by process from Windows' own counters, and the network by process from
// barch-lightsd (src/deep), which may listen to it. Nothing says which program a process belongs to: see whose().
#include "client.h"
#include "process_win.h"
#include "sampler.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QUrl>

#include <pdh.h>
#include <pdhmsg.h>

#include <algorithm>
#include <vector>

namespace monitor {

struct Sampler::Card {
    PDH_HQUERY query = nullptr;
    PDH_HCOUNTER engines = nullptr, memory = nullptr;
    QHash<quint32, deep::Traffic> traffic;
    bool listening = false;
    QSet<QString> apps;          // had a window once: a program that hides in the tray is still one
    QHash<QString, Program> steam;          // of each folder of steamapps\common: the id in `icon`
    QHash<int, QStringList> services;
    int looks = 0;

    Card() {
        if (PdhOpenQueryW(nullptr, 0, &query) != ERROR_SUCCESS) { query = nullptr; return; }
        PdhAddEnglishCounterW(query, L"\\GPU Engine(*)\\Utilization Percentage", 0, &engines);
        PdhAddEnglishCounterW(query, L"\\GPU Process Memory(*)\\Dedicated Usage", 0, &memory);
        PdhCollectQueryData(query);
    }
    ~Card() { if (query) PdhCloseQuery(query); }
    template <class F> static void each(PDH_HCOUNTER c, DWORD format, F f) {
        DWORD size = 0, n = 0;
        if (!c || PdhGetFormattedCounterArrayW(c, format, &size, &n, nullptr) != static_cast<PDH_STATUS>(PDH_MORE_DATA)) return;
        std::vector<BYTE> b(size);
        auto *l = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W *>(b.data());
        if (PdhGetFormattedCounterArrayW(c, format, &size, &n, l) != ERROR_SUCCESS) return;
        for (DWORD i = 0; i < n; ++i) if (l[i].FmtValue.CStatus == PDH_CSTATUS_VALID_DATA || l[i].FmtValue.CStatus == PDH_CSTATUS_NEW_DATA) f(QString::fromWCharArray(l[i].szName), l[i].FmtValue);
    }
    void read(QHash<int, Use> &by, double s) {
        if (query) {
            PdhCollectQueryData(query);
            // pid_8760_luid_0x0_0x12166_phys_0_eng_0_engtype_3D: the busiest kind of work, as the Task Manager says it
            QHash<int, QHash<QString, double>> kinds;
            each(engines, PDH_FMT_DOUBLE, [&](const QString &n, const PDH_FMT_COUNTERVALUE &v) { if (v.doubleValue > 0) kinds[n.section('_', 1, 1).toInt()][n.section("engtype_", 1)] += v.doubleValue; });
            for (auto i = kinds.cbegin(); i != kinds.cend(); ++i) for (const double v : i.value()) by[i.key()].gpu = std::max(by[i.key()].gpu, std::min(100.0, v));
            each(memory, PDH_FMT_LARGE, [&](const QString &n, const PDH_FMT_COUNTERVALUE &v) { by[n.section('_', 1, 1).toInt()].vram += double(v.largeValue); });
        }
        QHash<quint32, deep::Traffic> now;
        for (const deep::Traffic &t : deep::traffic()) {
            now[t.pid] = t;
            const deep::Traffic was = traffic.value(t.pid);
            if (!listening || s <= 0) continue;
            if (t.in > was.in) by[int(t.pid)].down = double(t.in - was.in) / s;
            if (t.out > was.out) by[int(t.pid)].up = double(t.out - was.out) / s;
        }
        listening = !now.isEmpty();          // the first answer has everything since the listening began
        traffic = now;
    }
    Program game(const QString &exe) {          // C:\Steam\steamapps\common\The Game\bin\game.exe
        const qsizetype at = exe.indexOf("\\steamapps\\common\\", 0, Qt::CaseInsensitive);
        if (at < 0) return {};
        const QString apps_ = exe.left(at + 10), folder = exe.mid(at + 18).section('\\', 0, 0), key = apps_ + folder;
        if (!steam.contains(key)) {
            Program p;
            for (const QFileInfo &f : QDir(apps_).entryInfoList({"appmanifest_*.acf"}, QDir::Files)) {
                QFile file(f.filePath());
                if (!file.open(QIODevice::ReadOnly)) continue;
                const QByteArray text = file.read(1 << 16);
                if (acf(text, "installdir").compare(folder, Qt::CaseInsensitive) == 0) { p = {acf(text, "name"), "steam-app" + acf(text, "appid")}; break; }
            }
            steam[key] = p;
        }
        return steam[key];
    }
};

Sampler::Sampler() : m_card(std::make_unique<Card>()) {}
Sampler::~Sampler() = default;

static QString nameOf(const QString &base, const QString &exe) {
    if (base == "svchost") return "Windows services";
    if (base.startsWith("barch-")) return "BArch " + base.mid(6, 1).toUpper() + base.mid(7);
    QString s = windows::said(exe).about;
    if (s.isEmpty() || s.size() > 60) s = base;
    return s.endsWith(".Root") ? s.chopped(5) : s;          // WhatsApp.Root
}

Look Sampler::look() {
    Look out;
    const double s = m_clock.isValid() ? std::max(0.05, double(m_clock.restart()) / 1000.0) : (m_clock.start(), 0.0);
    const auto rate = [s](quint64 now, quint64 was) { return s > 0 && now > was ? double(now - was) / s : 0.0; };
    out.load = -1;          // Windows has no such number
    out.up = double(GetTickCount64()) / 1000;
    QHash<int, Use> extra;
    m_card->read(extra, s);
    if (m_card->looks++ % 8 == 0) m_card->services = windows::services();
    static const DWORD session = [] { DWORD n = 0; ProcessIdToSessionId(GetCurrentProcessId(), &n); return n; }();

    QHash<int, Before> now;
    QHash<int, Kin> kin;
    windows::each(windows::everyone(), [&](const windows::Entry &e, const windows::Thread *threads) {
        const int pid = int(quintptr(e.pid));
        if (!pid) return;          // the time with nothing to do
        Process p;
        p.pid = pid;
        p.parent = int(quintptr(e.parent));
        p.stat.name = QString::fromWCharArray(e.name.Buffer, e.name.Length / 2);
        p.stat.parent = p.parent;
        p.stat.ticks = quint64(e.user.QuadPart + e.kernel.QuadPart);
        p.stat.start = quint64(e.made.QuadPart);
        p.stat.threads = int(e.threads);
        p.stat.nice = e.priority > 0 && e.priority < 8 ? 10 : e.priority > 8 ? -5 : 0;
        p.stat.state = e.threads && std::all_of(threads, threads + e.threads, [](const windows::Thread &t) { return t.state == 5 && t.why == 5; }) ? 'T' : 'S';          // waiting, because it was suspended
        p.use = extra.value(pid);
        p.use.memory = double(e.own.QuadPart);
        const auto was = m_before.constFind(pid);
        const bool same = was != m_before.cend() && was->start == p.stat.start;
        Before b;
        if (same) b = *was;
        else {          // these do not change
            b.exe = windows::pathOf(pid);
            if (const HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, DWORD(pid))) {
                b.title = windows::commandOf(h);
                b.user = e.session == session ? 1 : 0;
                CloseHandle(h);
            }
        }
        const Flow io{quint64(e.readBytes.QuadPart), quint64(e.writeBytes.QuadPart)};
        if (same) {
            p.use.cpu = 100.0 * rate(p.stat.ticks, b.ticks) / 1e7;          // of 100 nanoseconds
            p.use.read = rate(io.in, b.io.in);
            p.use.write = rate(io.out, b.io.out);
        }
        b.start = p.stat.start;
        b.ticks = p.stat.ticks;
        b.io = io;
        now[pid] = b;
        p.user = b.user;
        p.exe = b.exe;
        p.name = p.stat.name.endsWith(".exe", Qt::CaseInsensitive) ? p.stat.name.chopped(4) : p.stat.name;
        const QStringList runs = m_card->services.value(pid);
        p.title = !b.title.isEmpty() ? b.title : !b.exe.isEmpty() ? b.exe : p.stat.name;
        Kin k{p.parent, p.stat.start, e.session, p.name, p.exe, m_card->game(p.exe).icon};
        kin[pid] = k;
        if (p.name == "svchost" && !runs.isEmpty()) p.name = runs.join(", ");
        out.all << p;
    });
    for (const HWND w : windows::windowsOf()) { DWORD pid = 0; GetWindowThreadProcessId(w, &pid); if (const auto k = kin.find(int(pid)); k != kin.end()) k->window = true; }
    for (auto i = kin.cbegin(); i != kin.cend(); ++i) if (i->window) m_card->apps << kin[whose(kin, i.key())].name.toLower();
    for (Process &p : out.all) {
        const Kin &k = kin[whose(kin, p.pid)];
        p.owner.kind = kindOf(k, m_card->apps.contains(k.name.toLower()));
        if (p.owner.kind == "kernel") { p.owner.id = "kernel"; p.owner.name = "Windows"; continue; }
        const Program game = m_card->game(k.exe);
        p.owner.id = game.name.isEmpty() ? k.name : game.icon;
        p.owner.name = game.name.isEmpty() ? nameOf(k.name, k.exe) : game.name;
        if (k.name != "svchost" && !k.exe.isEmpty()) p.owner.icon = "image://program/" + QString::fromLatin1(QUrl::toPercentEncoding(QDir::fromNativeSeparators(k.exe)));
    }
    m_before = now;
    return out;
}

}  // namespace monitor

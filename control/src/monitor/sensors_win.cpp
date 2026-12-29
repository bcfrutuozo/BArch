// What Windows says of itself, with no administrator: its own counters, the disks' and the cards' (the rest, the same on both systems,
// is in sensors.cpp). The processor's and the memory's temperatures come from barch-lightsd (src/deep), which may read them.
#include "client.h"
#include "gpu.h"

#include <QRegularExpression>

#include <winsock2.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <psapi.h>
#include <winioctl.h>
#include <winternl.h>

#include <algorithm>
#include <vector>

namespace monitor {

namespace {
struct CoreTimes { LARGE_INTEGER idle, kernel, user, dpc, interrupt; ULONG interrupts; };          // SYSTEM_PROCESSOR_PERFORMANCE_INFORMATION; kernel has idle in it
struct PageFile { ULONG next, size, used, peak; UNICODE_STRING name; };          // SYSTEM_PAGEFILE_INFORMATION, in pages
using QuerySystem = NTSTATUS(NTAPI *)(int, void *, ULONG, ULONG *);

template <class F> void each(LOGICAL_PROCESSOR_RELATIONSHIP what, F f) {
    DWORD size = 0;
    GetLogicalProcessorInformationEx(what, nullptr, &size);
    std::vector<BYTE> b(size);
    if (!size || !GetLogicalProcessorInformationEx(what, reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX *>(b.data()), &size)) return;
    for (DWORD at = 0; at < size;) { const auto *i = reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX *>(b.data() + at); f(*i); at += i->Size; }
}
QList<QPair<QString, double>> counted(PDH_HCOUNTER c) {
    DWORD size = 0, n = 0;
    if (!c || PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &n, nullptr) != static_cast<PDH_STATUS>(PDH_MORE_DATA)) return {};
    std::vector<BYTE> b(size);
    auto *l = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W *>(b.data());
    if (PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &n, l) != ERROR_SUCCESS) return {};
    QList<QPair<QString, double>> out;
    for (DWORD i = 0; i < n; ++i) if (l[i].FmtValue.CStatus == PDH_CSTATUS_VALID_DATA || l[i].FmtValue.CStatus == PDH_CSTATUS_NEW_DATA) out << qMakePair(QString::fromWCharArray(l[i].szName), l[i].FmtValue.doubleValue);
    return out;
}
}  // namespace

struct Sources::System {
    struct Disk { HANDLE at = INVALID_HANDLE_VALUE; QString key; double high = NAN; };
    QuerySystem query = reinterpret_cast<QuerySystem>(reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQuerySystemInformation")));
    PDH_HQUERY counters = nullptr;
    PDH_HCOUNTER clocks = nullptr, energy = nullptr, switches = nullptr;
    std::vector<Disk> disks;
    std::optional<deep::Heat> heat;
    QElapsedTimer cold;          // since nobody answered
    double most = 0;          // the biggest third cache, in KB, and each chiplet's
    QList<double> caches;

    System() {
        if (PdhOpenQueryW(nullptr, 0, &counters) != ERROR_SUCCESS) { counters = nullptr; return; }
        PdhAddEnglishCounterW(counters, L"\\Processor Information(*)\\Actual Frequency", 0, &clocks);
        PdhAddEnglishCounterW(counters, L"\\Energy Meter(*)\\Power", 0, &energy);
        PdhAddEnglishCounterW(counters, L"\\System\\Context Switches/sec", 0, &switches);
        PdhCollectQueryData(counters);
    }
    ~System() { shut(); if (counters) PdhCloseQuery(counters); }
    void shut() { for (const Disk &d : disks) CloseHandle(d.at); disks.clear(); }
};

Sources::Sources() : m_gpu(std::make_unique<Gpu>()), m_system(std::make_unique<System>()) {
    QList<QPair<KAFFINITY, double>> thirds;
    each(RelationCache, [&](const auto &i) { if (i.Cache.Level == 3) thirds << qMakePair(i.Cache.GroupMask.Mask, double(i.Cache.CacheSize) / 1024); });
    for (const auto &t : std::as_const(thirds)) { m_system->caches << t.second; m_system->most = std::max(m_system->most, t.second); }
    each(RelationProcessorCore, [&](const auto &i) {
        const KAFFINITY mask = i.Processor.GroupMask[0].Mask;
        QList<int> threads;
        for (int t = 0; t < 64; ++t) if (mask >> t & 1) threads << t;
        for (int c = 0; c < thirds.size(); ++c) if (thirds[c].first & mask) m_ccd[int(m_cores.size())] = c;
        m_cores << threads;
    });
    find();
}

Sources::~Sources() = default;
void Sources::hwmon() {}

// what may come and go while the window is open: a stick, the graphics card's driver at the start
void Sources::find() {
    m_found.start();
    if (!m_gpu->card) m_gpu = std::make_unique<Gpu>();
    m_system->shut();
    m_disks.clear(); m_removable.clear();
    for (int i = 0; i < 32; ++i) {
        const QString key = QString::number(i);
        const HANDLE h = CreateFileW(reinterpret_cast<const wchar_t *>(QString("\\\\.\\PhysicalDrive" + key).utf16()), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);          // no right asked for: what it is, and its counters
        if (h == INVALID_HANDLE_VALUE) continue;
        STORAGE_PROPERTY_QUERY q{StorageDeviceProperty, PropertyStandardQuery, {}};
        std::vector<BYTE> b(1024);
        DWORD n = 0;
        if (!DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, b.data(), DWORD(b.size()), &n, nullptr)) { CloseHandle(h); continue; }
        const auto *d = reinterpret_cast<const STORAGE_DEVICE_DESCRIPTOR *>(b.data());
        const auto text = [&](DWORD at) { return at && at < n ? QString::fromLatin1(reinterpret_cast<const char *>(b.data()) + at).trimmed() : QString(); };
        const QString name = d->BusType == BusTypeUsb ? (text(d->VendorIdOffset) + ' ' + text(d->ProductIdOffset)).simplified() : text(d->ProductIdOffset);
        m_disks[key] = name.isEmpty() ? "Disk " + key : name;
        if (d->RemovableMedia || d->BusType == BusTypeUsb) m_removable << key;
        m_system->disks.push_back({h, key});
    }
    const QStringList models = m_disks.values();
    for (auto i = m_disks.begin(); i != m_disks.end(); ++i) if (models.count(i.value()) > 1) i.value() += " (" + i.key() + ')';          // two alike are two
}

void Sources::look(QList<Reading> *out, bool whole) {
    const auto since = [](QElapsedTimer &t) { return t.isValid() ? std::max(0.05, double(t.restart()) / 1000.0) : (t.start(), 0.0); };
    const double s = since(m_clock), slow = whole ? since(m_slow) : 0;
    const auto rate = [&](quint64 now, quint64 was) { return s > 0 && was && now > was ? double(now - was) / s : 0.0; };
    const auto say = [&](const QString &d, const QString &n, const char *kind, double v, double high = NAN) { if (!std::isnan(v)) out->append({d, n, kind, v, high}); };
    System &w = *m_system;
    if (whole && w.counters) PdhCollectQueryData(w.counters);

    // ---- the processor
    std::vector<CoreTimes> times(64);
    ULONG size = 0;
    if (!w.query || w.query(8, times.data(), ULONG(times.size() * sizeof(CoreTimes)), &size) < 0) size = 0;
    times.resize(size / sizeof(CoreTimes));
    QList<Cpu> cpu{Cpu{}};
    quint64 interrupts = 0;
    for (const CoreTimes &t : times) {
        Cpu c;
        c.all = quint64(t.kernel.QuadPart + t.user.QuadPart);
        c.busy = c.all - std::min(c.all, quint64(t.idle.QuadPart));
        cpu << c;
        cpu[0].all += c.all; cpu[0].busy += c.busy;
        interrupts += t.interrupts;
    }
    const auto busy = [&](int i) { const quint64 all = cpu[i].all - m_cpu.value(i).all; return m_cpu.size() == cpu.size() && all && cpu[i].busy > m_cpu[i].busy ? std::min(100.0, 100.0 * double(cpu[i].busy - m_cpu[i].busy) / double(all)) : 0.0; };
    say("Processor", "All of it", "load", busy(0));
    double top = 0;
    for (int i = 1; i < cpu.size(); ++i) top = std::max(top, busy(i));
    say("Processor", "Busiest thread", "load", top);
    if (whole && (!w.cold.isValid() || w.cold.elapsed() > 5000)) { w.heat = deep::heat(); if (w.heat) w.cold.invalidate(); else w.cold.start(); }
    if (whole && w.heat) {
        say("Processor", "Tctl, what the fans follow", "temp", w.heat->processor, 95);
        for (int i = 0; i < deep::kCcds; ++i) say("Processor", QString("CCD %1").arg(i + 1) + (w.caches.value(i) == w.most && w.most > 65536 ? " (3D cache)" : ""), "temp", w.heat->ccd[i], 95);
    }
    if (whole) {
        for (const auto &[n, v] : counted(w.energy)) if (n.endsWith("_PKG", Qt::CaseInsensitive) && v > 0) say("Processor", "Power", "watt", v / 1000);
        QHash<int, double> of;
        for (const auto &[n, v] : counted(w.clocks)) if (!n.contains("_Total")) of[n.section(',', 0, 0).toInt() * 64 + n.section(',', 1).toInt()] = v;
        QList<double> clocks;
        double sum = 0, most = 0;
        for (const auto &c : std::as_const(m_cores)) {
            double best = 0;
            for (const int t : c) best = std::max(best, of.value(t));
            clocks << best; sum += best; most = std::max(most, best);
        }
        if (most > 0) { say("Processor", "Fastest core", "clock", most); say("Processor", "Average of the cores", "clock", sum / double(clocks.size())); }
        PDH_FMT_COUNTERVALUE v{};
        if (w.switches && PdhGetFormattedCounterValue(w.switches, PDH_FMT_DOUBLE, nullptr, &v) == ERROR_SUCCESS) say("Processor", "Context switches a second", "count", v.doubleValue);
        say("Processor", "Interrupts a second", "count", slow > 0 && m_interrupts && interrupts > m_interrupts ? double(interrupts - m_interrupts) / slow : 0);
        m_interrupts = interrupts;
        if (most > 0) for (int i = 0; i < clocks.size(); ++i) say("Cores", QString("Core %1, CCD %2").arg(i).arg(m_ccd[i] + 1), "clock", clocks[i]);
        for (int i = 1; i < cpu.size(); ++i) say("Threads", QString("Thread %1").arg(i - 1), "load", busy(i));
    }
    m_cpu = cpu;

    // ---- memory
    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof mem;
    PERFORMANCE_INFORMATION sys{};
    sys.cb = sizeof sys;
    if (GlobalMemoryStatusEx(&mem)) say("Memory", "Used", "data", double(mem.ullTotalPhys - mem.ullAvailPhys), double(mem.ullTotalPhys));
    if (GetPerformanceInfo(&sys, sizeof sys)) {
        const double page = double(sys.PageSize);
        if (whole) {
            say("Memory", "Files kept in it", "data", double(sys.SystemCache) * page);
            say("Memory", "Promised to programs", "data", double(sys.CommitTotal) * page, double(sys.CommitLimit) * page);          // past its limit they are refused more
        }
        std::vector<BYTE> b(4096);
        if (w.query && w.query(18, b.data(), ULONG(b.size()), &size) >= 0 && size >= sizeof(PageFile)) {
            double used = 0, all = 0;
            for (ULONG at = 0;;) { const auto *f = reinterpret_cast<const PageFile *>(b.data() + at); used += f->used; all += f->size; if (!f->next) break; at += f->next; }
            say("Memory", "Swap used", "data", used * page, all * page);
        }
    }
    if (whole && w.heat) for (int i = 0; i < deep::kSticks; ++i) say("Memory", QString("Module %1").arg(i + 1), "temp", w.heat->stick[i], 85);

    m_gpu->read(out, whole);

    // ---- disks and network
    QHash<QString, Tick> ticks;
    for (const System::Disk &d : w.disks) {
        DISK_PERFORMANCE p{};
        DWORD n = 0;
        if (!DeviceIoControl(d.at, IOCTL_DISK_PERFORMANCE, nullptr, 0, &p, sizeof p, &n, nullptr)) continue;
        const Tick t{quint64(p.BytesRead.QuadPart), quint64(p.BytesWritten.QuadPart), quint64(std::max<qint64>(0, p.QueryTime.QuadPart - p.IdleTime.QuadPart)) / 10000}, was = m_ticks.value(d.key);
        ticks[d.key] = t;
        if (m_removable.contains(d.key) && !m_used.contains(d.key)) {          // a card reader or a stick in its port: once something is read or written
            if (!m_sticks.contains(d.key)) m_sticks[d.key] = t;
            if (t.read + t.write < m_sticks[d.key].read + m_sticks[d.key].write + (1 << 20)) continue;
            m_used << d.key;
        }
        const QString device = m_disks[d.key];
        if (whole) {
            STORAGE_PROPERTY_QUERY q{StorageDeviceTemperatureProperty, PropertyStandardQuery, {}};
            BYTE b[512]{};
            const auto *l = reinterpret_cast<const STORAGE_TEMPERATURE_DATA_DESCRIPTOR *>(b);
            if (DeviceIoControl(d.at, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, b, sizeof b, &n, nullptr) && n >= sizeof(STORAGE_TEMPERATURE_DATA_DESCRIPTOR))
                for (int i = 0; i < l->InfoCount && FIELD_OFFSET(STORAGE_TEMPERATURE_DATA_DESCRIPTOR, TemperatureInfo) + (i + 1) * sizeof(STORAGE_TEMPERATURE_INFO) <= n; ++i)
                    if (const SHORT v = l->TemperatureInfo[i].Temperature; v > 0 && v < 150) say(device, i ? QString("Sensor %1").arg(i) : "Temperature", "temp", v, l->WarningTemperature > 0 && l->WarningTemperature < 150 ? double(l->WarningTemperature) : NAN);
        }
        say(device, "Read", "rate", rate(t.read, was.read));
        say(device, "Written", "rate", rate(t.write, was.write));
        // since the machine began: Windows counts the time with nothing to do
        say(device, "Time with work", "load", s > 0 && was.busy && t.busy >= was.busy ? std::min(100.0, double(t.busy - was.busy) / s / 10) : 0);
    }
    m_ticks = ticks;
    m_cards.clear();
    MIB_IF_TABLE2 *table = nullptr;
    if (GetIfTable2(&table) == NO_ERROR) {
        for (ULONG i = 0; i < table->NumEntries; ++i) {
            const MIB_IF_ROW2 &r = table->Table[i];
            if (!r.InterfaceAndOperStatusFlags.HardwareInterface || r.InterfaceAndOperStatusFlags.FilterInterface || r.OperStatus != IfOperStatusUp || r.MediaConnectState != MediaConnectStateConnected) continue;
            const QString key = QString::number(r.InterfaceIndex), device = "Network " + QString::fromWCharArray(r.Alias);
            const Flow f{r.InOctets, r.OutOctets}, was = m_net.value(key);
            m_cards[key] = device;
            const auto link = [](ULONG64 bits) { return bits && bits != ~0ULL ? double(bits) / 8 : NAN; };
            say(device, "Received", "rate", rate(f.in, was.in), link(r.ReceiveLinkSpeed));
            say(device, "Sent", "rate", rate(f.out, was.out), link(r.TransmitLinkSpeed));
            m_net[key] = f;
        }
        FreeMibTable(table);
    }
}

}  // namespace monitor

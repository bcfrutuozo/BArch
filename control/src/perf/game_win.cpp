// Windows: the frames come from the system's own tracing (ETW), asked for one thing only: the "Present" of this one
// process, filtered where it is written, so nothing else on the machine costs anything. Two providers know it: DXGI
// (Direct3D 10 to 12, and Vulkan when the driver presents through it) and Direct3D 9; a game that says nothing there in
// its first seconds is asked of the kernel's graphics provider, which sees every API. Windows hands the events over once
// a second. It takes an Administrator, which barch-lightsd is. A game is what Windows itself recognized as one (the Game
// Bar's list, in the registry), or what is in a Steam library.
#include "game.h"
#include "recorder.h"

#include <QFileInfo>
#include <QDebug>
#include <QSettings>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#define INITGUID
#include <evntrace.h>
#include <evntcons.h>
#include <psapi.h>
#include <winternl.h>

#include <atomic>
#include <mutex>
#include <thread>

namespace perf {

namespace {

// {CA11C036-0102-4A2D-A6AD-F03CFED5D3C9} Microsoft-Windows-DXGI: 42 Present, 55 PresentMultiplaneOverlay (their start)
constexpr GUID kDxgi = {0xca11c036, 0x0102, 0x4a2d, {0xa6, 0xad, 0xf0, 0x3c, 0xfe, 0xd5, 0xd3, 0xc9}};
// {783ACA0A-790E-4D7F-8451-AA850511C6B9} Microsoft-Windows-D3D9: 1 Present (its start)
constexpr GUID kD3d9 = {0x783aca0a, 0x790e, 0x4d7f, {0x84, 0x51, 0xaa, 0x85, 0x05, 0x11, 0xc6, 0xb9}};
// {802EC45A-1E99-4B83-9920-87C98277BA9D} Microsoft-Windows-DxgKrnl: 184 Present
constexpr GUID kKernel = {0x802ec45a, 0x1e99, 0x4b83, {0x99, 0x20, 0x87, 0xc9, 0x82, 0x77, 0xba, 0x9d}};
constexpr ULONGLONG kKernelPresent = 0x8000000;
constexpr USHORT kPresent = 42, kPresentOverlay = 55, kPresent9 = 1, kPresentKernel = 184;
constexpr ULONG kPresentTest = 1;          // DXGI_PRESENT_TEST: nothing is shown
constexpr wchar_t kSession[] = L"BArch Performance";
constexpr double kPatience = 8;            // seconds in front without a frame before the kernel is asked

int64_t ticks() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}
int64_t perSecond() {
    LARGE_INTEGER t;
    QueryPerformanceFrequency(&t);
    return t.QuadPart;
}
double seconds(const FILETIME &f) { return (static_cast<double>(f.dwHighDateTime) * 4294967296. + f.dwLowDateTime) / 1e7; }

class Trace {
public:
    explicit Trace(DWORD pid) : m_pid(pid), m_began(ticks()), m_rate(perSecond()) {
        close();          // one left behind by a crash: it is the system's, not the process's
        Properties p;
        if (const ULONG r = StartTraceW(&m_session, kSession, &p.head); r != ERROR_SUCCESS) {
            qWarning() << "performance: Windows did not start the tracing:" << r;
            m_session = 0;
            return;
        }
        enable(kDxgi, 0, {kPresent, kPresentOverlay}, true);
        enable(kD3d9, 0, {kPresent9}, true);
        EVENT_TRACE_LOGFILEW log{};
        log.LoggerName = const_cast<wchar_t *>(kSession);
        log.ProcessTraceMode = PROCESS_TRACE_MODE_REAL_TIME | PROCESS_TRACE_MODE_EVENT_RECORD | PROCESS_TRACE_MODE_RAW_TIMESTAMP;
        log.EventRecordCallback = [](EVENT_RECORD *e) { static_cast<Trace *>(e->UserContext)->event(*e); };
        log.Context = this;
        m_reading = OpenTraceW(&log);
        if (m_reading == INVALID_PROCESSTRACE_HANDLE) {
            close();
            m_session = 0;
            return;
        }
        m_thread = std::thread([this] {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
            ProcessTrace(&m_reading, 1, nullptr, nullptr);
        });
    }
    ~Trace() {
        if (m_session) close();          // which ends ProcessTrace, after what was pending
        if (m_thread.joinable()) m_thread.join();
        if (m_reading != INVALID_PROCESSTRACE_HANDLE) CloseTrace(m_reading);
    }
    Trace(const Trace &) = delete;
    Trace &operator=(const Trace &) = delete;

    bool ok() const { return m_session != 0; }
    std::vector<double> take() {
        std::vector<double> out;
        {
            const std::lock_guard g(m_lock);
            out.swap(m_frames);
        }
        if (!out.empty()) m_any = true;
        else if (!m_any && !m_kernel && static_cast<double>(ticks() - m_began) / static_cast<double>(m_rate) > kPatience) {
            m_kernel = true;
            enable(kKernel, kKernelPresent, {kPresentKernel}, false);          // drivers are not filtered by process there: event() does it
        }
        return out;
    }

private:
    struct Properties {
        EVENT_TRACE_PROPERTIES head{};
        wchar_t name[64]{};
        Properties() {
            head.Wnode.BufferSize = sizeof *this;
            head.Wnode.Flags = WNODE_FLAG_TRACED_GUID;
            head.Wnode.ClientContext = 1;          // the performance counter
            head.LogFileMode = EVENT_TRACE_REAL_TIME_MODE;
            head.BufferSize = 8;                   // KB: a frame's event is about a hundred bytes
            head.FlushTimer = 1;
            head.LoggerNameOffset = offsetof(Properties, name);
        }
    };
    static void close() {
        Properties p;
        ControlTraceW(0, kSession, &p.head, EVENT_TRACE_CONTROL_STOP);
    }

    void enable(const GUID &provider, ULONGLONG keyword, const std::vector<USHORT> &ids, bool filterPid) {
        std::vector<UCHAR> list(offsetof(EVENT_FILTER_EVENT_ID, Events) + sizeof(USHORT) * ids.size());          // to the byte, or it is refused
        auto *events = reinterpret_cast<EVENT_FILTER_EVENT_ID *>(list.data());
        events->FilterIn = TRUE;
        events->Count = static_cast<USHORT>(ids.size());
        std::copy(ids.begin(), ids.end(), events->Events);
        EVENT_FILTER_DESCRIPTOR filters[2]{};
        filters[0].Ptr = reinterpret_cast<ULONGLONG>(list.data());
        filters[0].Size = static_cast<ULONG>(list.size());
        filters[0].Type = EVENT_FILTER_TYPE_EVENT_ID;
        filters[1].Ptr = reinterpret_cast<ULONGLONG>(&m_pid);
        filters[1].Size = sizeof m_pid;
        filters[1].Type = EVENT_FILTER_TYPE_PID;
        ENABLE_TRACE_PARAMETERS p{};
        p.Version = ENABLE_TRACE_PARAMETERS_VERSION_2;
        p.EnableFilterDesc = filters;
        p.FilterDescCount = filterPid ? 2 : 1;
        if (const ULONG r = EnableTraceEx2(m_session, &provider, EVENT_CONTROL_CODE_ENABLE_PROVIDER, TRACE_LEVEL_VERBOSE, keyword, 0, 0, &p); r != ERROR_SUCCESS)
            qWarning() << "performance: a provider of frames was refused:" << r;
    }

    void event(const EVENT_RECORD &e) {
        if (e.EventHeader.ProcessId != m_pid) return;
        const USHORT id = e.EventHeader.EventDescriptor.Id;
        const GUID &from = e.EventHeader.ProviderId;
        const bool dxgi = IsEqualGUID(from, kDxgi) && (id == kPresent || id == kPresentOverlay);
        if (!dxgi && !(IsEqualGUID(from, kD3d9) && id == kPresent9) && !(IsEqualGUID(from, kKernel) && id == kPresentKernel)) return;
        const USHORT pointer = e.EventHeader.Flags & EVENT_HEADER_FLAG_32_BIT_HEADER ? 4 : 8;
        if (dxgi && e.UserDataLength >= pointer + sizeof(ULONG) && *reinterpret_cast<const UNALIGNED ULONG *>(static_cast<const UCHAR *>(e.UserData) + pointer) & kPresentTest) return;
        const double at = static_cast<double>(e.EventHeader.TimeStamp.QuadPart - m_began) / static_cast<double>(m_rate);
        const std::lock_guard g(m_lock);
        m_frames.push_back(at);
    }

    DWORD m_pid;
    int64_t m_began, m_rate;
    TRACEHANDLE m_session = 0, m_reading = INVALID_PROCESSTRACE_HANDLE;
    std::thread m_thread;
    std::mutex m_lock;
    std::vector<double> m_frames;
    bool m_any = false, m_kernel = false;
};

using QuerySystem = NTSTATUS(NTAPI *)(int, void *, ULONG, ULONG *);
struct CoreTimes { LARGE_INTEGER idle, kernel, user, dpc, interrupt; ULONG interrupts; };          // SYSTEM_PROCESSOR_PERFORMANCE_INFORMATION; kernel has idle in it

BOOL CALLBACK largest(HWND w, LPARAM out) {
    auto &[pid, best, area] = *reinterpret_cast<std::tuple<DWORD, HWND, LONG> *>(out);
    DWORD owner = 0;
    GetWindowThreadProcessId(w, &owner);
    RECT r{};
    if (owner == pid && IsWindowVisible(w) && GetClientRect(w, &r) && r.right * r.bottom > area) {
        best = w;
        area = r.right * r.bottom;
    }
    return TRUE;
}

// HDR on the monitor a device name stands for ("\\.\DISPLAY1")
bool hdrOn(const wchar_t *device) {
    UINT32 paths = 0, modes = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &paths, &modes) != ERROR_SUCCESS) return false;
    std::vector<DISPLAYCONFIG_PATH_INFO> p(paths);
    std::vector<DISPLAYCONFIG_MODE_INFO> m(modes);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &paths, p.data(), &modes, m.data(), nullptr) != ERROR_SUCCESS) return false;
    for (UINT32 i = 0; i < paths; i++) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME name{};
        name.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof name, p[i].sourceInfo.adapterId, p[i].sourceInfo.id};
        if (DisplayConfigGetDeviceInfo(&name.header) != ERROR_SUCCESS || wcscmp(name.viewGdiDeviceName, device) != 0) continue;
        DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO color{};
        color.header = {DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO, sizeof color, p[i].targetInfo.adapterId, p[i].targetInfo.id};
        return DisplayConfigGetDeviceInfo(&color.header) == ERROR_SUCCESS && color.advancedColorEnabled;
    }
    return false;
}

QString fileVersion(const QString &path) {
    const auto *file = reinterpret_cast<const wchar_t *>(path.utf16());
    DWORD none = 0;
    std::vector<BYTE> data(GetFileVersionInfoSizeW(file, &none));
    VS_FIXEDFILEINFO *v = nullptr;
    UINT size = 0;
    if (data.empty() || !GetFileVersionInfoW(file, 0, static_cast<DWORD>(data.size()), data.data()) || !VerQueryValueW(data.data(), L"\\", reinterpret_cast<void **>(&v), &size) || !size) return {};
    return QString("%1.%2.%3.%4").arg(HIWORD(v->dwFileVersionMS)).arg(LOWORD(v->dwFileVersionMS)).arg(HIWORD(v->dwFileVersionLS)).arg(LOWORD(v->dwFileVersionLS));
}

class WinGame : public Game {
public:
    WinGame(const Found &f, HANDLE process) : m_found(f), m_process(process), m_trace(static_cast<DWORD>(f.pid)) {
        m_query = reinterpret_cast<QuerySystem>(reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQuerySystemInformation")));
    }
    ~WinGame() override { CloseHandle(m_process); }
    bool ok() const { return m_trace.ok(); }
    bool alive() override {
        DWORD code = 0;
        return GetExitCodeProcess(m_process, &code) && code == STILL_ACTIVE;
    }
    std::vector<double> frames() override { return m_trace.take(); }

    void read(Load &l) override {
        const int64_t now = ticks();
        const double passed = static_cast<double>(now - m_at) / static_cast<double>(perSecond());
        FILETIME made, ended, kernel, user;
        if (GetProcessTimes(m_process, &made, &ended, &kernel, &user)) {
            const double used = seconds(kernel) + seconds(user);
            if (m_at && passed > 0) l.cpu = (used - m_used) / passed;
            m_used = used;
        }
        PROCESS_MEMORY_COUNTERS memory{};
        if (GetProcessMemoryInfo(m_process, &memory, sizeof memory)) l.ram = static_cast<double>(memory.WorkingSetSize >> 20);
        std::vector<CoreTimes> cores(64);
        ULONG size = 0;
        constexpr int kProcessorPerformance = 8;
        if (m_query && m_query(kProcessorPerformance, cores.data(), static_cast<ULONG>(cores.size() * sizeof(CoreTimes)), &size) >= 0) {
            cores.resize(size / sizeof(CoreTimes));
            if (m_cores.size() == cores.size() && !cores.empty()) {
                double busy = 0, total = 0, top = 0;
                for (size_t i = 0; i < cores.size(); i++) {
                    const auto all = static_cast<double>(cores[i].kernel.QuadPart - m_cores[i].kernel.QuadPart + cores[i].user.QuadPart - m_cores[i].user.QuadPart);
                    const double b = std::max(0., all - static_cast<double>(cores[i].idle.QuadPart - m_cores[i].idle.QuadPart));
                    if (all <= 0) continue;
                    busy += b;
                    total += all;
                    top = std::max(top, 100 * b / all);
                }
                if (total > 0) {
                    l.all = 100 * busy / total;
                    l.core = top;
                }
            }
            m_cores = std::move(cores);
        }
        m_at = now;
    }

    QJsonObject about() override {
        QJsonObject o;
        if (const QString v = fileVersion(m_found.path); !v.isEmpty()) o["version"] = v;
        const auto was = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);          // real pixels
        std::tuple<DWORD, HWND, LONG> found{static_cast<DWORD>(m_found.pid), nullptr, 0};
        EnumWindows(largest, reinterpret_cast<LPARAM>(&found));
        if (const HWND w = std::get<1>(found)) {
            RECT r{};
            GetClientRect(w, &r);
            o["width"] = static_cast<int>(r.right);
            o["height"] = static_cast<int>(r.bottom);
            MONITORINFOEXW screen{};
            screen.cbSize = sizeof screen;
            DEVMODEW mode{};
            mode.dmSize = sizeof mode;
            if (GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &screen)) {
                if (EnumDisplaySettingsW(screen.szDevice, ENUM_CURRENT_SETTINGS, &mode)) o["hz"] = static_cast<int>(mode.dmDisplayFrequency);
                o["hdr"] = hdrOn(screen.szDevice);
            }
        }
        SetThreadDpiAwarenessContext(was);
        return o;
    }

private:
    Found m_found;
    HANDLE m_process;
    Trace m_trace;
    QuerySystem m_query = nullptr;
    std::vector<CoreTimes> m_cores;
    int64_t m_at = 0;
    double m_used = 0;
};

class WinMachine : public Machine {
public:
    explicit WinMachine(std::function<void()> changed) {
        t_changed = std::move(changed);
        m_hook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                                 [](HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) { if (t_changed) t_changed(); }, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
        if (!m_hook) qWarning() << "performance: Windows will not say which program is in front:" << GetLastError();
    }
    ~WinMachine() override {
        if (m_hook) UnhookWinEvent(m_hook);
        t_changed = {};
    }

    Found front() override {
        DWORD pid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        if (!pid) return {};
        if (pid == m_game.pid) return m_game;          // asked every second while it is open
        const HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!p) return {};
        wchar_t path[1024];
        DWORD size = 1024;
        const bool named = QueryFullProcessImageNameW(p, 0, path, &size);
        CloseHandle(p);
        if (!named) return {};
        Found f{pid, {}, QString::fromWCharArray(path, static_cast<qsizetype>(size))};
        f.exe = f.path.section('\\', -1).toLower();
        if (!wanted(f.exe, f.path, isGame(f.path))) return {};
        return m_game = f;
    }

    std::unique_ptr<Game> open(const Found &f) override {
        const HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(f.pid));
        if (!p) return nullptr;
        auto g = std::make_unique<WinGame>(f, p);
        return g->ok() ? std::move(g) : nullptr;
    }

    QJsonObject about() override {
        const QSettings v(R"(HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Windows NT\CurrentVersion)", QSettings::NativeFormat);
        const QString build = v.value("CurrentBuild").toString();
        return {{"system", "windows"}, {"os", QString(build.toInt() >= 22000 ? "Windows 11 %1" : "Windows 10 %1").arg(v.value("DisplayVersion").toString())},
                {"kernel", build + "." + v.value("UBR").toString()}};
    }

private:
    static bool isGame(const QString &path) {
        if (path.contains("\\steamapps\\common\\", Qt::CaseInsensitive)) return true;
        const QSettings games(R"(HKEY_CURRENT_USER\System\GameConfigStore\Children)", QSettings::NativeFormat);
        for (const QString &g : games.childGroups())
            if (games.value(g + "/MatchedExeFullPath").toString().compare(path, Qt::CaseInsensitive) == 0) return true;
        return false;
    }
    static thread_local std::function<void()> t_changed;          // the hook calls back in the thread that set it
    HWINEVENTHOOK m_hook = nullptr;
    Found m_game;
};
thread_local std::function<void()> WinMachine::t_changed;

}  // namespace

std::unique_ptr<Machine> Machine::make(std::function<void()> changed) { return std::make_unique<WinMachine>(std::move(changed)); }

}  // namespace perf

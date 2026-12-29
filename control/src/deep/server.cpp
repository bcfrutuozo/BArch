#include "server.h"
#include "deep.h"
#include "smbus.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#define INITGUID
#include <evntrace.h>
#include <evntcons.h>
#include <sddl.h>

#include <array>
#include <cstddef>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace deep {
namespace {

// ---- the processor, through PawnIO and its signed module: only its "read" is ever called
class Processor {
public:
    Processor() {
        wchar_t path[MAX_PATH]{};
        ExpandEnvironmentStringsW(L"%ProgramFiles%\\PawnIO\\PawnIOLib.dll", path, MAX_PATH);
        m_lib = LoadLibraryW(path);
        if (!m_lib) return;
        const auto open = get<HRESULT(__stdcall *)(HANDLE *)>("pawnio_open");
        const auto load = get<HRESULT(__stdcall *)(HANDLE, const UCHAR *, SIZE_T)>("pawnio_load");
        m_execute = get<Execute>("pawnio_execute");
        m_close = get<HRESULT(__stdcall *)(HANDLE)>("pawnio_close");
        const auto module = beside(L"AMDFamily17.bin");
        if (!open || !load || !m_execute || !m_close || module.empty() || open(&m_handle) != S_OK) { m_handle = nullptr; return; }
        m_ok = load(m_handle, module.data(), module.size()) == S_OK;
        m_mutex = CreateMutexW(nullptr, FALSE, L"Global\\Access_PCI");          // the lock the hardware monitors take around it
    }
    ~Processor() {
        if (m_mutex) CloseHandle(m_mutex);
        if (m_handle) m_close(m_handle);
        if (m_lib) FreeLibrary(m_lib);
    }
    Processor(const Processor &) = delete;
    Processor &operator=(const Processor &) = delete;

    void read(Memory *m) { for (int i = 0; i < kUmcs; ++i) if (!smn(kUmc[i], &m->umc[i])) m->umc[i] = 0; }
    void read(Heat *h) {
        uint32_t v = 0;
        if (smn(0x59800, &v) && v) h->processor = tctl(v);
        for (int i = 0; i < kCcds; ++i) if (smn(0x59B08 + 4 * static_cast<uint32_t>(i), &v)) h->ccd[i] = ccd(v);          // where Zen 4 and 5 for the desk have them
    }

private:
    using Execute = HRESULT(__stdcall *)(HANDLE, PCSTR, const ULONG64 *, SIZE_T, ULONG64 *, SIZE_T, SIZE_T *);
    template <class F> F get(const char *name) const { return reinterpret_cast<F>(reinterpret_cast<void *>(GetProcAddress(m_lib, name))); }
    static std::vector<UCHAR> beside(const wchar_t *name) {
        wchar_t me[MAX_PATH]{};
        GetModuleFileNameW(nullptr, me, MAX_PATH);
        std::wstring path(me);
        path = path.substr(0, path.find_last_of(L"\\/") + 1) + name;
        const HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (f == INVALID_HANDLE_VALUE) return {};
        std::vector<UCHAR> data(1 << 20);
        DWORD got = 0;
        if (!ReadFile(f, data.data(), static_cast<DWORD>(data.size()), &got, nullptr)) got = 0;
        CloseHandle(f);
        data.resize(got);
        return data;
    }
    bool smn(uint32_t at, uint32_t *v) {
        if (!m_ok) return false;
        if (m_mutex) { const DWORD w = WaitForSingleObject(m_mutex, 100); if (w != WAIT_OBJECT_0 && w != WAIT_ABANDONED) return false; }
        const ULONG64 in = at;
        ULONG64 out = 0;
        SIZE_T n = 0;
        const HRESULT r = m_execute(m_handle, "ioctl_read_smn", &in, 1, &out, 1, &n);
        if (m_mutex) ReleaseMutex(m_mutex);
        *v = static_cast<uint32_t>(out);
        return r == S_OK;
    }
    HMODULE m_lib = nullptr;
    HANDLE m_handle = nullptr, m_mutex = nullptr;
    Execute m_execute = nullptr;
    HRESULT(__stdcall *m_close)(HANDLE) = nullptr;
    bool m_ok = false;
};

// ---- the memory sticks, on the bus their lights are on. Only reads, but for one register that is lost with the power: a stick
// shows its 1024 bytes in eight pages, and MR11 says which. The kernel's own driver does the same (spd5118.c)
class Sticks {
public:
    Sticks() {
        try {
            m_bus = smbus::dimms();
            for (uint8_t i = 0; i < kSticks; ++i) if (m_bus->present(static_cast<uint8_t>(0x50 + i)) && is(static_cast<uint8_t>(0x50 + i))) m_there.push_back(i);
        } catch (...) { m_bus.reset(); }
    }
    void read(Heat *h) {
        for (const uint8_t i : m_there) try {
            const auto at = static_cast<uint8_t>(0x50 + i);
            h->stick[i] = stick(m_bus->read(at, 0x31), m_bus->read(at, 0x32));
        } catch (...) {}          // busy this time
    }

    void read(Memory *m) {
        for (const uint8_t i : m_there) {
            const auto at = static_cast<uint8_t>(0x50 + i);
            bool all = true;
            try {
                for (uint8_t page = 0; page < 8; ++page) {
                    show(at, page);
                    for (int b = 0; b < 128; ++b) m->spd[i][page * 128 + b] = m_bus->read(at, static_cast<uint8_t>(0x80 + b));
                    if ((m_bus->read(at, kPage) & 7) != page) throw smbus::Error("someone else turned the page");
                }
            } catch (...) { all = false; }
            try { show(at, 0); } catch (...) {}          // as it was found
            std::memset(m->spd[i] + 517, 0, 4);          // the serial number: nobody here needs it
            if (all) m->there |= 1u << i;
        }
    }

private:
    static constexpr uint8_t kPage = 0x0B;
    void show(uint8_t at, uint8_t page) {
        if (at < 0x50 || at > 0x57 || page > 7) throw smbus::Error("not a page of a stick");
        const std::array<uint8_t, 1> p{page};
        m_bus->write(at, kPage, p);
    }
    bool is(uint8_t at) { try { return m_bus->read(at, 0x00) == 0x51 && m_bus->read(at, 0x01) == 0x18; } catch (...) { return false; } }
    std::unique_ptr<smbus::Bus> m_bus;
    std::vector<uint8_t> m_there;
};

// ---- what each program sends and receives: the kernel's own tracing of TCP and UDP
// {7DD42A49-5329-4832-8DFD-43D979153A88} Microsoft-Windows-Kernel-Network
constexpr GUID kNetwork = {0x7dd42a49, 0x5329, 0x4832, {0x8d, 0xfd, 0x43, 0xd9, 0x79, 0x15, 0x3a, 0x88}};
constexpr wchar_t kSession[] = L"BArch Network";
constexpr USHORT kEvents[] = {10, 11, 26, 27, 42, 43, 58, 59};          // sent and received: TCP, TCP over IPv6, UDP, UDP over IPv6

class Listener {
public:
    Listener() {
        stop();          // one left behind by a crash: it is the system's, not the process's
        Properties p;
        if (StartTraceW(&m_session, kSession, &p.head) != ERROR_SUCCESS) { m_session = 0; return; }
        std::vector<UCHAR> list(offsetof(EVENT_FILTER_EVENT_ID, Events) + sizeof kEvents);
        auto *ids = reinterpret_cast<EVENT_FILTER_EVENT_ID *>(list.data());
        ids->FilterIn = TRUE;
        ids->Count = static_cast<USHORT>(std::size(kEvents));
        std::memcpy(ids->Events, kEvents, sizeof kEvents);
        EVENT_FILTER_DESCRIPTOR filter{reinterpret_cast<ULONGLONG>(list.data()), static_cast<ULONG>(list.size()), EVENT_FILTER_TYPE_EVENT_ID};
        ENABLE_TRACE_PARAMETERS how{};
        how.Version = ENABLE_TRACE_PARAMETERS_VERSION_2;
        how.EnableFilterDesc = &filter;
        how.FilterDescCount = 1;
        EnableTraceEx2(m_session, &kNetwork, EVENT_CONTROL_CODE_ENABLE_PROVIDER, TRACE_LEVEL_INFORMATION, 0x30, 0, 0, &how);
        EVENT_TRACE_LOGFILEW log{};
        log.LoggerName = const_cast<wchar_t *>(kSession);
        log.ProcessTraceMode = PROCESS_TRACE_MODE_REAL_TIME | PROCESS_TRACE_MODE_EVENT_RECORD;
        log.EventRecordCallback = [](EVENT_RECORD *e) { static_cast<Listener *>(e->UserContext)->event(*e); };
        log.Context = this;
        m_reading = OpenTraceW(&log);
        if (m_reading == INVALID_PROCESSTRACE_HANDLE) return;
        m_thread = std::thread([this] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); ProcessTrace(&m_reading, 1, nullptr, nullptr); });
    }
    ~Listener() {
        if (m_session) stop();          // which ends ProcessTrace
        if (m_thread.joinable()) m_thread.join();
        if (m_reading != INVALID_PROCESSTRACE_HANDLE) CloseTrace(m_reading);
    }
    Listener(const Listener &) = delete;
    Listener &operator=(const Listener &) = delete;
    std::vector<Traffic> all() {
        const std::lock_guard g(m_lock);
        std::vector<Traffic> out;
        for (const auto &[pid, t] : m_by) if (out.size() < kMost) out.push_back(t);
        return out;
    }

private:
    struct Properties {
        EVENT_TRACE_PROPERTIES head{};
        wchar_t name[64]{};
        Properties() {
            head.Wnode.BufferSize = sizeof *this;
            head.Wnode.Flags = WNODE_FLAG_TRACED_GUID;
            head.Wnode.ClientContext = 1;
            head.LogFileMode = EVENT_TRACE_REAL_TIME_MODE;
            head.BufferSize = 64;
            head.FlushTimer = 1;
            head.LoggerNameOffset = offsetof(Properties, name);
        }
    };
    static void stop() { Properties p; ControlTraceW(0, kSession, &p.head, EVENT_TRACE_CONTROL_STOP); }
    void event(const EVENT_RECORD &e) {
        if (!IsEqualGUID(e.EventHeader.ProviderId, kNetwork)) return;
        const USHORT id = e.EventHeader.EventDescriptor.Id;
        const bool six = id == 26 || id == 27 || id == 58 || id == 59, sent = id == 10 || id == 26 || id == 42 || id == 58;
        if (e.UserDataLength < (six ? 24 : 12)) return;
        const auto *d = static_cast<const UCHAR *>(e.UserData);          // whose it is, how much, and to where
        uint32_t pid = 0, size = 0;
        std::memcpy(&pid, d, 4);
        std::memcpy(&size, d + 4, 4);
        static constexpr UCHAR self[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
        if (six ? std::memcmp(d + 8, self, 16) == 0 : d[8] == 127) return;          // to itself: it goes through no card
        const std::lock_guard g(m_lock);
        Traffic &t = m_by[pid];
        t.pid = pid;
        (sent ? t.out : t.in) += size;
    }
    TRACEHANDLE m_session = 0, m_reading = INVALID_PROCESSTRACE_HANDLE;
    std::thread m_thread;
    std::mutex m_lock;
    std::unordered_map<uint32_t, Traffic> m_by;
};

constexpr ULONGLONG kIdle = 10000;          // milliseconds without a question before all of it is put away

}  // namespace

struct Server::Inside {
    HANDLE stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::thread thread;

    // what an overlapped call brought, or 0: too late, or it is time to leave
    DWORD wait(HANDLE pipe, OVERLAPPED *o, DWORD ms, bool *late = nullptr) const {
        const HANDLE both[] = {o->hEvent, stop};
        const DWORD r = WaitForMultipleObjects(2, both, FALSE, ms);
        DWORD n = 0;
        if (r == WAIT_OBJECT_0 && GetOverlappedResult(pipe, o, &n, FALSE)) return n;
        if (late) *late = r == WAIT_TIMEOUT;
        if (r != WAIT_OBJECT_0) { CancelIoEx(pipe, o); GetOverlappedResult(pipe, o, &n, TRUE); }
        return 0;
    }
    void run() {
        // the system, the Administrators, and whoever is at the machine: from the network nobody
        SECURITY_ATTRIBUTES who{sizeof who, nullptr, FALSE};
        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:(A;;GA;;;SY)(A;;GA;;;BA)(A;;GRGW;;;IU)", SDDL_REVISION_1, &who.lpSecurityDescriptor, nullptr)) return;
        const HANDLE pipe = CreateNamedPipeW(kPipe, PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE | FILE_FLAG_OVERLAPPED, PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_REJECT_REMOTE_CLIENTS, 1, kMost * sizeof(Traffic), 64, 0, &who);
        LocalFree(who.lpSecurityDescriptor);
        if (pipe == INVALID_HANDLE_VALUE) return;
        const HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        std::unique_ptr<Processor> processor;
        std::unique_ptr<Sticks> sticks;
        std::unique_ptr<Listener> listener;
        ULONGLONG heatAt = 0, trafficAt = 0, sticksAt = 0;
        std::unique_ptr<Memory> memory;          // what is written in the sticks: read once
        Heat slow;          // the sticks', which change slowly and share a bus with the lights
        while (WaitForSingleObject(stop, 0) != WAIT_OBJECT_0) {
            OVERLAPPED o{};
            o.hEvent = event;
            ResetEvent(event);
            bool late = false, here = ConnectNamedPipe(pipe, &o) != FALSE;
            if (!here) {
                const DWORD e = GetLastError();
                if (e == ERROR_PIPE_CONNECTED) here = true;
                else if (e == ERROR_IO_PENDING) {
                    DWORD n = 0;
                    wait(pipe, &o, processor || listener ? static_cast<DWORD>(kIdle) : INFINITE, &late);
                    here = !late && GetOverlappedResult(pipe, &o, &n, FALSE);
                } else { DisconnectNamedPipe(pipe); if (WaitForSingleObject(stop, 200) == WAIT_OBJECT_0) break; }
            }
            const ULONGLONG now = GetTickCount64();
            if (now - trafficAt >= kIdle) listener.reset();
            if (now - heatAt >= kIdle) { processor.reset(); sticks.reset(); sticksAt = 0; }
            if (!here) { DisconnectNamedPipe(pipe); continue; }
            char ask = 0;
            ResetEvent(event);
            if ((ReadFile(pipe, &ask, 1, nullptr, &o) || GetLastError() == ERROR_IO_PENDING) && wait(pipe, &o, 500) == 1) {
                Heat heat;
                std::vector<Traffic> traffic;
                const void *say = &heat;
                DWORD size = sizeof heat;
                if (ask == kHeat) {
                    heatAt = now;
                    if (!processor) processor = std::make_unique<Processor>();
                    if (!sticks) sticks = std::make_unique<Sticks>();
                    if (!sticksAt || now - sticksAt >= 5000) { sticksAt = now; slow = {}; sticks->read(&slow); }
                    heat = slow;
                    processor->read(&heat);
                } else if (ask == kMemory) {
                    heatAt = now;
                    if (!processor) processor = std::make_unique<Processor>();
                    if (!sticks) sticks = std::make_unique<Sticks>();
                    if (!memory || !memory->there) { memory = std::make_unique<Memory>(); sticks->read(memory.get()); }
                    processor->read(memory.get());
                    say = memory.get();
                    size = sizeof *memory;
                } else if (ask == kTraffic) {
                    trafficAt = now;
                    if (!listener) listener = std::make_unique<Listener>();
                    traffic = listener->all();
                    say = traffic.data();
                    size = static_cast<DWORD>(traffic.size() * sizeof(Traffic));
                }
                static constexpr Traffic none;          // an empty message is no answer
                if (!size) { say = &none; size = sizeof none; }
                ResetEvent(event);
                if (WriteFile(pipe, say, size, nullptr, &o) || GetLastError() == ERROR_IO_PENDING) wait(pipe, &o, 500);
                // until it was read, but never for long: FlushFileBuffers would wait for ever
                char end = 0;
                ResetEvent(event);
                if (ReadFile(pipe, &end, 1, nullptr, &o) || GetLastError() == ERROR_IO_PENDING) wait(pipe, &o, 500);
            }
            DisconnectNamedPipe(pipe);
        }
        CloseHandle(event);
        CloseHandle(pipe);
    }
};

Server::Server() : m(std::make_unique<Inside>()) { m->thread = std::thread([this] { m->run(); }); }
Server::~Server() { SetEvent(m->stop); m->thread.join(); CloseHandle(m->stop); }

}  // namespace deep

#include "gpusample.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winevt.h>

namespace {

// NVML, loaded at run time (the NVIDIA driver installs it in System32); the signatures of nvml.h
using Init = int (*)();
using Handle = int (*)(unsigned, void **);
using Clock = int (*)(void *, int, unsigned *);           // nvmlDeviceGetClockInfo: 0 graphics, 2 memory
using Power = int (*)(void *, unsigned *);                // mW
using Temperature = int (*)(void *, int, unsigned *);     // 0 = the GPU die
using Utilization = int (*)(void *, unsigned *);          // nvmlUtilization_t: gpu, memory
struct Memory { unsigned long long total, free, used; };
using MemoryInfo = int (*)(void *, Memory *);
using PState = int (*)(void *, int *);                    // 0 (P0) .. 15, 32 unknown

enum { kInit, kHandle, kClock, kPower, kTemp, kUtil, kMem, kPState };
constexpr const char *kNames[] = {"nvmlInit_v2", "nvmlDeviceGetHandleByIndex_v2", "nvmlDeviceGetClockInfo",
                                  "nvmlDeviceGetPowerUsage", "nvmlDeviceGetTemperature", "nvmlDeviceGetUtilizationRates",
                                  "nvmlDeviceGetMemoryInfo", "nvmlDeviceGetPerformanceState"};
constexpr int kReopenAfter = 10;

// the driver's errors and its recoveries, as Event Viewer shows them
constexpr const wchar_t *kQuery =
    L"*[System[(Provider[@Name='nvlddmkm'] and (Level=1 or Level=2)) or (Provider[@Name='Display'] and EventID=4101)]]";

DWORD WINAPI onEvent(EVT_SUBSCRIBE_NOTIFY_ACTION action, PVOID context, EVT_HANDLE) {
    if (action == EvtSubscribeActionDeliver) static_cast<GpuSample *>(context)->pendingErrors++;
    return ERROR_SUCCESS;
}

}  // namespace

GpuSample::GpuSample() {
    m_subscription = EvtSubscribe(nullptr, nullptr, L"System", kQuery, nullptr, this, onEvent, EvtSubscribeToFutureEvents);
    open();
}

GpuSample::~GpuSample() {
    if (m_subscription) EvtClose(static_cast<EVT_HANDLE>(m_subscription));
    if (!m_lib) return;
    if (const auto shutdown = reinterpret_cast<Init>(GetProcAddress(static_cast<HMODULE>(m_lib), "nvmlShutdown"))) shutdown();
    FreeLibrary(static_cast<HMODULE>(m_lib));
}

bool GpuSample::open() {
    if (!m_lib) {
        const HMODULE lib = LoadLibraryExW(L"nvml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!lib) return false;
        for (int i = 0; i < 8; i++)
            if (!(m_fn[i] = reinterpret_cast<void *>(GetProcAddress(lib, kNames[i])))) {
                FreeLibrary(lib);
                return false;
            }
        m_lib = lib;
    }
    m_device = nullptr;
    if (reinterpret_cast<Init>(m_fn[kInit])() != 0) return false;
    if (reinterpret_cast<Handle>(m_fn[kHandle])(0, &m_device) != 0) m_device = nullptr;
    return m_device != nullptr;
}

std::vector<std::pair<std::string, double>> GpuSample::sample() {
    std::vector<std::pair<std::string, double>> rows{{"gpu.errors", static_cast<double>(pendingErrors.exchange(0))}};
    if (!m_device && (m_failures++ % kReopenAfter != 0 || !open())) return rows;
    int ok = 0;
    auto add = [&](const char *name, double value) {
        rows.emplace_back(name, value);
        ok++;
    };
    // each call before its value is read: an argument list has no order
    unsigned v = 0;
    if (reinterpret_cast<Clock>(m_fn[kClock])(m_device, 0, &v) == 0) add("gpu.clock", v);
    if (reinterpret_cast<Clock>(m_fn[kClock])(m_device, 2, &v) == 0) add("gpu.mem_clock", v);
    if (reinterpret_cast<Power>(m_fn[kPower])(m_device, &v) == 0) add("gpu.power", v / 1000.0);
    if (reinterpret_cast<Temperature>(m_fn[kTemp])(m_device, 0, &v) == 0) add("gpu.temp", v);
    unsigned rates[2]{};
    if (reinterpret_cast<Utilization>(m_fn[kUtil])(m_device, rates) == 0) add("gpu.util", rates[0]);
    Memory mem{};
    if (reinterpret_cast<MemoryInfo>(m_fn[kMem])(m_device, &mem) == 0 && mem.total)
        add("gpu.vram_pct", 100.0 * static_cast<double>(mem.used) / static_cast<double>(mem.total));
    int ps = 32;
    if (reinterpret_cast<PState>(m_fn[kPState])(m_device, &ps) == 0 && ps >= 0 && ps <= 15) add("gpu.pstate", ps);
    if (ok) {
        m_failures = 0;
    } else if (++m_failures >= kReopenAfter) {          // a driver reset leaves the handle dead: ask again
        m_device = nullptr;
        m_failures = 0;
    }
    return rows;
}

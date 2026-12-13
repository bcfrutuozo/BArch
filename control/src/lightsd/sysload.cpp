#include "sysload.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>

namespace {

uint64_t ticks(const FILETIME &f) { return static_cast<uint64_t>(f.dwHighDateTime) << 32 | f.dwLowDateTime; }

using NvmlInit = int(__stdcall *)();
using NvmlHandle = int(__stdcall *)(unsigned, void **);
using NvmlUtilization = int(__stdcall *)(void *, unsigned *);          // nvmlUtilization_t: gpu, memory

}  // namespace

SysLoad::SysLoad() {
    const HMODULE lib = LoadLibraryExW(L"nvml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!lib) return;
    const auto init = reinterpret_cast<NvmlInit>(GetProcAddress(lib, "nvmlInit_v2"));
    const auto handle = reinterpret_cast<NvmlHandle>(GetProcAddress(lib, "nvmlDeviceGetHandleByIndex_v2"));
    const auto utilization = reinterpret_cast<NvmlUtilization>(GetProcAddress(lib, "nvmlDeviceGetUtilizationRates"));
    if (!init || !handle || !utilization || init() != 0 || handle(0, &m_gpu) != 0) {
        FreeLibrary(lib);
        m_gpu = nullptr;
        return;
    }
    m_nvml = lib;
    m_utilization = reinterpret_cast<int (*)(void *, unsigned *)>(utilization);
}

SysLoad::~SysLoad() {
    if (!m_nvml) return;
    if (const auto shutdown = reinterpret_cast<NvmlInit>(GetProcAddress(static_cast<HMODULE>(m_nvml), "nvmlShutdown"))) shutdown();
    FreeLibrary(static_cast<HMODULE>(m_nvml));
}

dashboard::Usage SysLoad::sample() {
    dashboard::Usage u;
    FILETIME idle{}, kernel{}, user{};
    if (GetSystemTimes(&idle, &kernel, &user)) {          // kernel time includes the idle time
        const uint64_t i = ticks(idle), t = ticks(kernel) + ticks(user);
        if (m_total && t > m_total) u.cpu = static_cast<int>(100 - (i - m_idle) * 100 / (t - m_total));
        m_idle = i;
        m_total = t;
    }
    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof mem;
    if (GlobalMemoryStatusEx(&mem)) u.ram = static_cast<int>(mem.dwMemoryLoad);
    if (m_utilization) {
        unsigned rates[2]{};
        if (reinterpret_cast<NvmlUtilization>(m_utilization)(m_gpu, rates) == 0) u.gpu = static_cast<int>(rates[0]);
    }
    u.cpu = std::clamp(u.cpu, 0, 100);
    return u;
}

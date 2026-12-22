// Linux: CPU from /proc/stat, RAM from /proc/meminfo (what is not available, as free tells it), the card from NVML.
#include "sysload.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <dlfcn.h>
#include <fstream>
#include <string>

namespace {
using NvmlInit = int (*)();
using NvmlHandle = int (*)(unsigned, void **);
using NvmlUtilization = int (*)(void *, unsigned *);          // nvmlUtilization_t: gpu, memory
}  // namespace

SysLoad::SysLoad() {
    void *lib = ::dlopen("libnvidia-ml.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!lib) return;
    const auto init = reinterpret_cast<NvmlInit>(::dlsym(lib, "nvmlInit_v2"));
    const auto handle = reinterpret_cast<NvmlHandle>(::dlsym(lib, "nvmlDeviceGetHandleByIndex_v2"));
    const auto utilization = reinterpret_cast<NvmlUtilization>(::dlsym(lib, "nvmlDeviceGetUtilizationRates"));
    if (!init || !handle || !utilization || init() != 0 || handle(0, &m_gpu) != 0) {
        ::dlclose(lib);
        m_gpu = nullptr;
        return;
    }
    m_nvml = lib;
    m_utilization = utilization;
}

SysLoad::~SysLoad() {
    if (!m_nvml) return;
    if (const auto shutdown = reinterpret_cast<NvmlInit>(::dlsym(m_nvml, "nvmlShutdown"))) shutdown();
    ::dlclose(m_nvml);
}

dashboard::Usage SysLoad::sample() {
    dashboard::Usage u;
    std::ifstream stat("/proc/stat");
    std::string cpu;
    std::array<uint64_t, 8> t{};          // user nice system idle iowait irq softirq steal
    if (stat >> cpu >> t[0] >> t[1] >> t[2] >> t[3] >> t[4] >> t[5] >> t[6] >> t[7]) {
        uint64_t total = 0;
        for (const uint64_t v : t) total += v;
        const uint64_t idle = t[3] + t[4];
        if (m_total && total > m_total) u.cpu = 100 - static_cast<int>((std::max(idle, m_idle) - m_idle) * 100 / (total - m_total));
        m_idle = idle;
        m_total = total;
    }
    std::ifstream mem("/proc/meminfo");
    uint64_t all = 0, available = 0;
    for (std::string line; std::getline(mem, line) && !(all && available);) {
        unsigned long long kb = 0;
        if (std::sscanf(line.c_str(), "MemTotal: %llu", &kb) == 1) all = kb;
        else if (std::sscanf(line.c_str(), "MemAvailable: %llu", &kb) == 1) available = kb;
    }
    if (all) u.ram = static_cast<int>((all - available) * 100 / all);
    if (m_utilization) {
        unsigned rates[2]{};
        if (m_utilization(m_gpu, rates) == 0) u.gpu = static_cast<int>(rates[0]);
    }
    u.cpu = std::clamp(u.cpu, 0, 100);
    return u;
}

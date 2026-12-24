// The graphics card as the driver tells it (NVML, loaded at run time on both systems): a few calls that only read.
#pragma once
#include "session.h"

#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace perf {

class Nvml {
public:
    Nvml() {
#ifdef _WIN32
        m_lib = LoadLibraryExW(L"nvml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
#else
        m_lib = ::dlopen("libnvidia-ml.so.1", RTLD_NOW | RTLD_LOCAL);
#endif
        const auto init = get<int (*)()>("nvmlInit_v2");
        const auto handle = get<int (*)(unsigned, void **)>("nvmlDeviceGetHandleByIndex_v2");
        m_clock = get<int (*)(void *, int, unsigned *)>("nvmlDeviceGetClockInfo");
        m_power = get<int (*)(void *, unsigned *)>("nvmlDeviceGetPowerUsage");
        m_temp = get<int (*)(void *, int, unsigned *)>("nvmlDeviceGetTemperature");
        m_util = get<int (*)(void *, unsigned *)>("nvmlDeviceGetUtilizationRates");
        m_memory = get<int (*)(void *, unsigned long long *)>("nvmlDeviceGetMemoryInfo");
        if (!init || !handle || init() != 0) return;
        m_up = true;
        if (handle(0, &m_card) != 0) m_card = nullptr;
    }
    ~Nvml() {
        if (const auto shutdown = m_up ? get<int (*)()>("nvmlShutdown") : nullptr) shutdown();
        if (!m_lib) return;
#ifdef _WIN32
        FreeLibrary(m_lib);
#else
        ::dlclose(m_lib);
#endif
    }
    Nvml(const Nvml &) = delete;
    Nvml &operator=(const Nvml &) = delete;

    void read(Load &l) const {
        if (!m_card) return;
        unsigned v = 0, rates[2]{};
        unsigned long long memory[3]{};          // total, free, used
        if (m_util && m_util(m_card, rates) == 0) l.gpu = rates[0];
        if (m_clock && m_clock(m_card, 0, &v) == 0) l.mhz = v;
        if (m_power && m_power(m_card, &v) == 0) l.watts = v / 1000.0;
        if (m_temp && m_temp(m_card, 0, &v) == 0) l.temp = v;
        if (m_memory && m_memory(m_card, memory) == 0) l.vram = static_cast<double>(memory[2] >> 20);
    }
    std::string driver() const {
        char s[96]{};
        const auto f = get<int (*)(char *, unsigned)>("nvmlSystemGetDriverVersion");
        return m_up && f && f(s, sizeof s) == 0 ? s : "";
    }
    std::string name() const {
        char s[128]{};
        const auto f = get<int (*)(void *, char *, unsigned)>("nvmlDeviceGetName");
        return m_card && f && f(m_card, s, sizeof s) == 0 ? s : "";
    }

private:
    template <class F> F get(const char *name) const {
        if (!m_lib) return nullptr;
#ifdef _WIN32
        return reinterpret_cast<F>(reinterpret_cast<void *>(GetProcAddress(m_lib, name)));
#else
        return reinterpret_cast<F>(::dlsym(m_lib, name));
#endif
    }
#ifdef _WIN32
    HMODULE m_lib = nullptr;
#else
    void *m_lib = nullptr;
#endif
    void *m_card = nullptr;
    bool m_up = false;
    int (*m_clock)(void *, int, unsigned *) = nullptr;
    int (*m_power)(void *, unsigned *) = nullptr;
    int (*m_temp)(void *, int, unsigned *) = nullptr;
    int (*m_util)(void *, unsigned *) = nullptr;
    int (*m_memory)(void *, unsigned long long *) = nullptr;
};

}  // namespace perf

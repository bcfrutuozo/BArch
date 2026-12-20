#pragma once
// The graphics card, for barch-reportd: what NVML says every second (clock, memory clock, power, temperature, use,
// VRAM, performance state) and how many errors its driver has logged since the last look (nvlddmkm errors and
// "Display 4101", the driver that stopped and came back), so a crash can be read against the clock it ran at.
// Without the NVIDIA driver it says nothing; while it does not answer (in the middle of a reset) it skips that second.
#include <atomic>
#include <string>
#include <utility>
#include <vector>

class GpuSample {
public:
    GpuSample();
    ~GpuSample();
    GpuSample(const GpuSample &) = delete;
    GpuSample &operator=(const GpuSample &) = delete;

    // gpu.clock, gpu.mem_clock (MHz), gpu.power (W), gpu.temp (°C), gpu.util, gpu.vram_pct (%), gpu.pstate,
    // gpu.errors (driver errors since the previous call, also when NVML does not answer)
    std::vector<std::pair<std::string, double>> sample();

    std::atomic<int> pendingErrors{0};          // the event log's callback adds here

private:
    bool open();

    void *m_lib = nullptr;          // nvml.dll
    void *m_device = nullptr;
    void *m_subscription = nullptr; // EVT_HANDLE of the System log subscription
    int m_failures = 0;             // NVML calls failed in a row: reopened after a few
    void *m_fn[8]{};
};

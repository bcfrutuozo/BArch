// How busy the machine is, for the board's screen (Windows): CPU from the system's idle and busy times since the last
// look, RAM from the memory load, the graphics card from NVML's utilization (what nvidia-smi shows, kept by the driver
// for any brand of card). Each look is a few cheap calls: asked once a second, nothing runs in between.
#pragma once
#include "dashboard.h"

#include <cstdint>

class SysLoad {
public:
    SysLoad();
    ~SysLoad();
    SysLoad(const SysLoad &) = delete;
    SysLoad &operator=(const SysLoad &) = delete;
    dashboard::Usage sample();

private:
    uint64_t m_idle = 0, m_total = 0;
    void *m_nvml = nullptr;          // nvml.dll, while it answers
    void *m_gpu = nullptr;
    int (*m_utilization)(void *, unsigned *) = nullptr;
};

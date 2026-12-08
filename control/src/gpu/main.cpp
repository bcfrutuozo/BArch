// barch-gpu: the graphics card's clock offsets and clock limit, with nothing left running. The settings do not live
// on the card: the driver forgets them at every boot and driver reset, so a boot task runs `apply` (control/README.md).
//
//   barch-gpu status                                     the offsets now
//   barch-gpu apply --core 350 --mem 2500 --max 3000     needs Administrator (root on Linux)
//   barch-gpu reset                                      offsets to 0 and the clock limit off
//
// --core and --mem are in Afterburner's units (+2500 on the memory: 13801 MHz in nvidia-smi becomes 16301).
// On Windows the offsets go through NVAPI's performance states (P0's deltas, what Afterburner sets: the card derives
// the other states from P0) and the limit through NVML (nvidia-smi -lgc 0,<max>). It is the same setting NVML's
// offsets write (status reads it back through NVML on every state); NVAPI is the path measured by score on Windows.
// On Linux, with no NVAPI, both go through NVML (as LACT does), its memory offset in twice the unit.
// Exit: 0 done, 1 the driver refused, 2 usage.
#include "gpuargs.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <tuple>
#include <type_traits>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define NVML_CALL __stdcall
#else
#include <dlfcn.h>
#define NVML_CALL
#endif

namespace {

std::string logFile;

void say(const std::string &line) {
    std::printf("%s\n", line.c_str());
    if (logFile.empty()) return;
    std::error_code e;
    std::filesystem::create_directories(std::filesystem::path(logFile).parent_path(), e);
    const std::time_t t = std::time(nullptr);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S ", std::localtime(&t));
    std::ofstream(logFile, std::ios::app) << stamp << line << '\n';
}

std::string signedMHz(int v) { return (v > 0 ? "+" : "") + std::to_string(v); }

void *library(const char *name) {
#ifdef _WIN32
    const std::wstring w(name, name + std::strlen(name));
    return LoadLibraryExW(w.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
#else
    return dlopen(name, RTLD_NOW);
#endif
}

void *symbol(void *lib, const char *name) {
#ifdef _WIN32
    return reinterpret_cast<void *>(GetProcAddress(static_cast<HMODULE>(lib), name));
#else
    return dlsym(lib, name);
#endif
}

// ---------------------------------------------------------------- NVML: the clock limit (and the offsets on Linux)

struct ClockOffset {             // nvmlClockOffset_v1
    unsigned version;
    int type;
    int pstate;
    int offset;
    int minOffset;
    int maxOffset;
};
constexpr unsigned kClockOffsetV1 = sizeof(ClockOffset) | (1u << 24);

struct Nvml {
    using Ret = int;
    using Device = void *;
    static constexpr int kGraphics = 0, kMem = 2, kPstateUnknown = 32;
    Ret(NVML_CALL *init)() = nullptr;
    Ret(NVML_CALL *shutdown)() = nullptr;
    const char *(NVML_CALL *error)(Ret) = nullptr;
    Ret(NVML_CALL *handle)(unsigned, Device *) = nullptr;
    Ret(NVML_CALL *name)(Device, char *, unsigned) = nullptr;
    Ret(NVML_CALL *pstates)(Device, int *, unsigned) = nullptr;
    Ret(NVML_CALL *getOffsets)(Device, ClockOffset *) = nullptr;
    Ret(NVML_CALL *setOffsets)(Device, ClockOffset *) = nullptr;
    Ret(NVML_CALL *lock)(Device, unsigned, unsigned) = nullptr;
    Ret(NVML_CALL *unlock)(Device) = nullptr;
    Device device = nullptr;

    bool load(std::string &why) {
#ifdef _WIN32
        void *lib = library("nvml.dll");
#else
        void *lib = library("libnvidia-ml.so.1");
#endif
        if (!lib) {
            why = "the NVIDIA driver's NVML library is not installed";
            return false;
        }
        std::string missing;
        auto get = [&](auto &fn, const char *n) {
            fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(symbol(lib, n));
            if (!fn) missing += std::string(missing.empty() ? "" : ", ") + n;
        };
        get(init, "nvmlInit_v2");
        get(shutdown, "nvmlShutdown");
        get(error, "nvmlErrorString");
        get(handle, "nvmlDeviceGetHandleByIndex_v2");
        get(name, "nvmlDeviceGetName");
        get(pstates, "nvmlDeviceGetSupportedPerformanceStates");
        get(getOffsets, "nvmlDeviceGetClockOffsets");
        get(setOffsets, "nvmlDeviceSetClockOffsets");
        get(lock, "nvmlDeviceSetGpuLockedClocks");
        get(unlock, "nvmlDeviceResetGpuLockedClocks");
        if (!missing.empty()) {
            why = "the driver's NVML lacks " + missing + " (driver too old)";
            return false;
        }
        // at boot the driver may not be up yet: try for a minute
        Ret r = init();
        for (int i = 0; r != 0 && i < 30; ++i) {
            std::this_thread::sleep_for(std::chrono::seconds(2));
            r = init();
        }
        if (r == 0) r = handle(0, &device);
        if (r != 0) why = std::string("NVML: ") + error(r);
        return r == 0;
    }

    std::vector<int> states() const {
        int ps[16];
        std::fill(std::begin(ps), std::end(ps), kPstateUnknown);
        std::vector<int> out;
        if (pstates(device, ps, 16) != 0) return {0};
        for (int p : ps)   // the list ends in padding (unknown, or repeats): each state once
            if (p != kPstateUnknown && p >= 0 && p < 16 && std::find(out.begin(), out.end(), p) == out.end()) out.push_back(p);
        return out.empty() ? std::vector<int>{0} : out;
    }
};

// ---------------------------------------------------------------- the offsets, one way per system

struct Offsets {
    virtual ~Offsets() = default;
    virtual bool load(std::string &why) = 0;
    virtual void status() = 0;
    virtual int set(int core, int mem) = 0;       // Afterburner's units; returns the steps refused
};

#ifdef _WIN32
// NVAPI's NV_GPU_PERF_PSTATES20_INFO (v2 layout, version 3), from the public nvapi.h
struct P20Delta { int32_t value, min, max; };
struct P20Clock {
    uint32_t domainId, typeId, editable;
    P20Delta freqDelta_kHz;
    uint32_t data[5];
};
struct P20Volt { uint32_t domainId, editable, volt_uV; P20Delta voltDelta_uV; };
struct P20State { uint32_t pstateId, editable; P20Clock clocks[8]; P20Volt baseVoltages[4]; };
struct P20Info {
    uint32_t version, editable, numPstates, numClocks, numBaseVoltages;
    P20State pstates[16];
    struct { uint32_t numVoltages; P20Volt voltages[4]; } ov;
};
static_assert(sizeof(P20Clock) == 44 && sizeof(P20Volt) == 24 && sizeof(P20Info) == 7416, "NVAPI layout");
constexpr uint32_t kP20Version = sizeof(P20Info) | (3u << 16);
constexpr uint32_t kDomainGraphics = 0, kDomainMemory = 4;

struct NvapiOffsets final : Offsets {
    int(__cdecl *init)() = nullptr;
    int(__cdecl *enumGpus)(void **, uint32_t *) = nullptr;
    int(__cdecl *getP20)(void *, P20Info *) = nullptr;
    int(__cdecl *setP20)(void *, P20Info *) = nullptr;
    int(__cdecl *message)(int, char *) = nullptr;
    void *gpu = nullptr;

    std::string error(int r) {
        char text[64] = {};
        if (message) message(r, text);
        return text[0] ? text : "NVAPI error " + std::to_string(r);
    }

    bool load(std::string &why) override {
        void *lib = library("nvapi64.dll");
        if (!lib) {
            why = "the NVIDIA driver's NVAPI library is not installed";
            return false;
        }
        const auto qi = reinterpret_cast<void *(__cdecl *)(uint32_t)>(symbol(lib, "nvapi_QueryInterface"));
        if (!qi) {
            why = "nvapi64.dll has no nvapi_QueryInterface";
            return false;
        }
        init = reinterpret_cast<decltype(init)>(qi(0x0150E828));
        enumGpus = reinterpret_cast<decltype(enumGpus)>(qi(0xE5AC921F));
        getP20 = reinterpret_cast<decltype(getP20)>(qi(0x6FF81213));
        setP20 = reinterpret_cast<decltype(setP20)>(qi(0x0F4DAE6B));
        message = reinterpret_cast<decltype(message)>(qi(0x6C2D048C));
        if (!init || !enumGpus || !getP20 || !setP20) {
            why = "NVAPI lacks the performance state calls";
            return false;
        }
        if (const int r = init(); r != 0) {
            why = "NVAPI: " + error(r);
            return false;
        }
        void *gpus[64] = {};
        uint32_t n = 0;
        if (enumGpus(gpus, &n) == 0 && n > 0) gpu = gpus[0];   // none listed: NVAPI's default GPU (nullptr)
        return true;
    }

    // P0's graphics and memory entries: their delta and range, in MHz
    bool read(P20Delta &core, P20Delta &mem, std::string &why) {
        auto info = std::make_unique<P20Info>();
        std::memset(info.get(), 0, sizeof(P20Info));
        info->version = kP20Version;
        if (const int r = getP20(gpu, info.get()); r != 0) {
            why = error(r);
            return false;
        }
        bool hasCore = false, hasMem = false;
        for (uint32_t p = 0; p < info->numPstates; ++p) {
            if (info->pstates[p].pstateId != 0) continue;
            for (uint32_t c = 0; c < info->numClocks && c < 8; ++c) {
                const P20Clock &clk = info->pstates[p].clocks[c];
                const P20Delta d{clk.freqDelta_kHz.value / 1000, clk.freqDelta_kHz.min / 1000, clk.freqDelta_kHz.max / 1000};
                if (clk.domainId == kDomainGraphics) core = d, hasCore = true;
                if (clk.domainId == kDomainMemory) mem = d, hasMem = true;
            }
        }
        if (!hasCore || !hasMem) why = "P0 has no editable graphics and memory clocks";
        return hasCore && hasMem;
    }

    void status() override {
        P20Delta core{}, mem{};
        std::string why;
        if (!read(core, mem, why)) {
            say("NVAPI: " + why);
            return;
        }
        say("core " + signedMHz(core.value) + " (" + std::to_string(core.min) + ".." + std::to_string(core.max) + "), mem " +
            signedMHz(mem.value) + " (" + std::to_string(mem.min) + ".." + std::to_string(mem.max) + ") [NVAPI, P0]");
    }

    int set(int core, int mem) override {
        P20Delta c{}, m{};
        std::string why;
        if (!read(c, m, why)) {
            say("NVAPI: " + why);
            return 1;
        }
        int refused = 0;
        if (core < c.min || core > c.max) say("core " + std::to_string(core) + " is outside " + std::to_string(c.min) + ".." + std::to_string(c.max)), ++refused;
        if (mem < m.min || mem > m.max) say("mem " + std::to_string(mem) + " is outside " + std::to_string(m.min) + ".." + std::to_string(m.max)), ++refused;
        if (refused) return refused;
        auto info = std::make_unique<P20Info>();
        std::memset(info.get(), 0, sizeof(P20Info));
        info->version = kP20Version;
        info->numPstates = 1;
        info->numClocks = 2;
        info->pstates[0].pstateId = 0;
        info->pstates[0].clocks[0].domainId = kDomainGraphics;
        info->pstates[0].clocks[0].freqDelta_kHz.value = core * 1000;
        info->pstates[0].clocks[1].domainId = kDomainMemory;
        info->pstates[0].clocks[1].freqDelta_kHz.value = mem * 1000;
        if (const int r = setP20(gpu, info.get()); r != 0) {
            say("NVAPI offsets: " + error(r));
            return 1;
        }
        return 0;
    }
};
#endif

struct NvmlOffsets final : Offsets {
    Nvml &nvml;
    explicit NvmlOffsets(Nvml &n) : nvml(n) {}
    bool load(std::string &) override { return true; }

    void status() override {
        for (int p : nvml.states()) {
            std::string line = "P" + std::to_string(p) + ":";
            for (const auto &[type, label, scale] : {std::tuple{Nvml::kGraphics, " core ", 1}, std::tuple{Nvml::kMem, " mem ", 2}}) {
                ClockOffset o{kClockOffsetV1, type, p, 0, 0, 0};
                const int r = nvml.getOffsets(nvml.device, &o);
                line += label + (r == 0 ? signedMHz(o.offset / scale) + " (" + std::to_string(o.minOffset / scale) + ".." +
                                              std::to_string(o.maxOffset / scale) + ")"
                                        : std::string(nvml.error(r)));
            }
            say(line + " [NVML]");
        }
    }

    int set(int core, int mem) override {
        int refused = 0;
        for (int p : nvml.states()) {
            for (const auto &[type, value, label] : {std::tuple{Nvml::kGraphics, core, "core"}, std::tuple{Nvml::kMem, mem * 2, "mem"}}) {
                ClockOffset o{kClockOffsetV1, type, p, value, 0, 0};
                if (const int r = nvml.setOffsets(nvml.device, &o); r != 0) {
                    say("P" + std::to_string(p) + " " + label + ": " + nvml.error(r));
                    ++refused;
                }
            }
        }
        return refused;
    }
};

}  // namespace

int main(int argc, char **argv) {
    std::vector<std::string> args(argv + 1, argv + argc);
    std::string error;
    const auto a = gpuargs::parse(args, error);
    if (!a) {
        std::fprintf(stderr, "barch-gpu: %s\nusage: barch-gpu status | apply --core <MHz> --mem <MHz> [--max <MHz>] [--log <file>] | reset\n",
                     error.c_str());
        return 2;
    }
    logFile = a->log;
    Nvml nvml;
    if (!nvml.load(error)) {
        say("barch-gpu: " + error);
        return 1;
    }
#ifdef _WIN32
    std::unique_ptr<Offsets> offsets = std::make_unique<NvapiOffsets>();
#else
    std::unique_ptr<Offsets> offsets = std::make_unique<NvmlOffsets>(nvml);
#endif
    if (!offsets->load(error)) {
        say("barch-gpu: " + error);
        nvml.shutdown();
        return 1;
    }
    int refused = 0;
    if (a->command == gpuargs::Command::Status) {
        char name[96] = {};
        nvml.name(nvml.device, name, sizeof name);
        say(name);
        offsets->status();
#ifdef _WIN32
        NvmlOffsets(nvml).status();   // NVML's own offsets, unused here: they must stay 0 not to add up
#endif
    } else if (a->command == gpuargs::Command::Apply) {
#ifdef _WIN32
        refused += NvmlOffsets(nvml).set(0, 0);   // anything left from NVML offsets would add up
#endif
        refused += offsets->set(a->core, a->mem);
        if (a->max)
            if (const int r = nvml.lock(nvml.device, 0, static_cast<unsigned>(a->max)); r != 0) say(std::string("clock limit: ") + nvml.error(r)), ++refused;
        const std::string done = "applied: core " + signedMHz(a->core) + ", mem " + signedMHz(a->mem) +
                                 (a->max ? ", clock limit " + std::to_string(a->max) + " MHz" : "");
        say(refused ? done + " (" + std::to_string(refused) + " step(s) refused)" : done);
    } else {
        refused += offsets->set(0, 0);
#ifdef _WIN32
        refused += NvmlOffsets(nvml).set(0, 0);
#endif
        if (const int r = nvml.unlock(nvml.device); r != 0) say(std::string("clock limit off: ") + nvml.error(r)), ++refused;
        say(refused ? "reset (" + std::to_string(refused) + " step(s) refused)" : "reset: offsets 0, clock limit off");
    }
    nvml.shutdown();
    return refused ? 1 : 0;
}

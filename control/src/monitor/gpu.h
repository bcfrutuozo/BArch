// NVIDIA's own library, for the sensors: loaded if it is there, and only read
#pragma once
#include "library.h"
#include "sensors.h"

namespace monitor {

struct Sources::Gpu {
    struct Field { unsigned id, scope; long long at, latency; int type, status; union { double d; unsigned u; unsigned long l; unsigned long long ll; } value; };
    void *lib = nullptr, *card = nullptr;
    QString name;
    double limit = NAN;
    template <class F> F get(const char *n) const { return lib ? reinterpret_cast<F>(library::symbol(lib, n)) : nullptr; }
    Gpu() {
        lib = library::nvml();
        const auto init = get<int (*)()>("nvmlInit_v2");
        const auto handle = get<int (*)(unsigned, void **)>("nvmlDeviceGetHandleByIndex_v2");
        if (!init || !handle || init() != 0 || handle(0, &card) != 0) { card = nullptr; return; }
        char n[128]{};
        if (const auto f = get<int (*)(void *, char *, unsigned)>("nvmlDeviceGetName"); f && f(card, n, sizeof n) == 0) name = QString::fromUtf8(n).remove("NVIDIA ");
    }
    ~Gpu() { if (card) if (const auto f = get<int (*)()>("nvmlShutdown")) f(); if (lib) library::close(lib); }
    bool one(const char *n, unsigned *v) const { const auto f = get<int (*)(void *, unsigned *)>(n); return f && f(card, v) == 0; }
    bool of(const char *n, int what, unsigned *v) const { const auto f = get<int (*)(void *, int, unsigned *)>(n); return f && f(card, what, v) == 0; }
    QString slowed() const { unsigned long long r = 0; const auto f = get<int (*)(void *, unsigned long long *)>("nvmlDeviceGetCurrentClocksEventReasons"); return card && f && f(card, &r) == 0 ? throttled(r) : QString(); }
    void read(QList<Reading> *out, bool all) {
        if (!card) return;
        const auto say = [&](const char *n, const char *kind, double v, double high = NAN) { out->append({name, n, kind, v, high}); };
        unsigned v = 0, w = 0, two[2]{};
        // this generation tells how far it is from its limit instead of the limit
        struct { unsigned version; int left; } margin{sizeof margin | 1u << 24, 0};
        const auto left = get<int (*)(void *, void *)>("nvmlDeviceGetMarginTemperature");
        const bool known = left && left(card, &margin) == 0;
        if (of("nvmlDeviceGetTemperature", 0, &v)) say("Temperature", "temp", v, known ? double(v) + margin.left : of("nvmlDeviceGetTemperatureThreshold", 3, &w) && w ? double(w) : NAN);
        Field f[2]{};
        f[0].id = 82; f[1].id = 186;          // the memory's temperature; the power now, not its average
        if (const auto g = get<int (*)(void *, int, Field *)>("nvmlDeviceGetFieldValues"); g && g(card, 2, f) == 0) if (f[0].status == 0 && f[0].value.u) say("Memory temperature", "temp", f[0].value.u);
        if (one("nvmlDeviceGetEnforcedPowerLimit", &v)) limit = v / 1000.0;
        if (f[1].status == 0 && f[1].value.u) say("Power", "watt", f[1].value.u / 1000.0, limit);
        else if (one("nvmlDeviceGetPowerUsage", &v)) say("Power", "watt", v / 1000.0, limit);
        if (one("nvmlDeviceGetUtilizationRates", two)) say("Core", "load", two[0]);
        unsigned long long memory[3]{};
        if (const auto g = get<int (*)(void *, unsigned long long *)>("nvmlDeviceGetMemoryInfo"); g && g(card, memory) == 0) say("Memory used", "data", double(memory[2]), double(memory[0]));
        if (of("nvmlDeviceGetClockInfo", 0, &v)) say("Core clock", "clock", v);
        if (!all) return;
        say("Memory controller", "load", two[1]);
        if (one("nvmlDeviceGetNumFans", &w)) for (unsigned i = 0; i < w; ++i) {
            struct { unsigned version, fan, rpm; } rpm{sizeof rpm | 1u << 24, i, 0};
            const QByteArray n = w > 1 ? "Fan " + QByteArray::number(i + 1) : QByteArray("Fan");
            if (const auto g = get<int (*)(void *, void *)>("nvmlDeviceGetFanSpeedRPM"); g && g(card, &rpm) == 0) say(n, "fan", rpm.rpm);
            if (const auto g = get<int (*)(void *, unsigned, unsigned *)>("nvmlDeviceGetFanSpeed_v2"); g && g(card, i, &v) == 0) say(n, "load", v);
        }
        for (const auto &[i, n] : {std::pair{2, "Memory clock"}, std::pair{3, "Video clock"}}) if (of("nvmlDeviceGetClockInfo", i, &v)) say(n, "clock", v);
        for (const auto &[what, n] : {std::pair{"nvmlDeviceGetEncoderUtilization", "Video encoder"}, std::pair{"nvmlDeviceGetDecoderUtilization", "Video decoder"}})
            if (const auto g = get<int (*)(void *, unsigned *, unsigned *)>(what); g && g(card, &v, &w) == 0) say(n, "load", v);
        if (of("nvmlDeviceGetPcieThroughput", 1, &v)) say("PCIe received", "rate", v * 1024.0);
        if (of("nvmlDeviceGetPcieThroughput", 0, &v)) say("PCIe sent", "rate", v * 1024.0);
    }
};

}  // namespace monitor

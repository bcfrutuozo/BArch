// What Windows tells only an Administrator, for the Monitor: the processor's own temperature, the memory sticks' and what
// is written in them, the timings the memory runs at, and what each program sends and receives. barch-lightsd is one already, so it answers these over a pipe; with nobody asking
// it reads nothing. A question is one letter, an answer is only numbers: nothing can be told to do anything.
#pragma once
#include <cmath>
#include <cstdint>

namespace deep {

inline constexpr wchar_t kPipe[] = L"\\\\.\\pipe\\barch-deep";
inline constexpr char kHeat = 'h', kTraffic = 't', kMemory = 'm';
inline constexpr int kCcds = 2, kSticks = 8;

struct Heat {          // Celsius; NAN: it does not say
    uint32_t version = 1;
    float processor = NAN, ccd[kCcds] = {NAN, NAN}, stick[kSticks] = {NAN, NAN, NAN, NAN, NAN, NAN, NAN, NAN};
};
struct Traffic { uint32_t pid = 0, none = 0; uint64_t in = 0, out = 0; };          // bytes since the listening began; the answer is a list of them
inline constexpr uint32_t kMost = 4096;          // programs in one answer

// the memory controller's registers, one channel's: they say the timings it runs at now
inline constexpr uint32_t kUmc[] = {0x50200, 0x50204, 0x50208, 0x5020C, 0x50210, 0x50214, 0x50218, 0x50228, 0x50230, 0x50260, 0x50264, 0x50268, 0x5026C};
inline constexpr int kUmcs = static_cast<int>(sizeof kUmc / sizeof *kUmc), kSpd = 1024;
struct Memory {
    uint32_t version = 1, there = 0;          // a bit for each stick
    uint32_t umc[kUmcs]{};
    uint8_t spd[kSticks][kSpd]{};          // its serial number erased
};

// ---- pure (tests/test_deep.cpp)
struct Timings { int mhz = 0, cl = 0, rcd = 0, rcdWrite = 0, rp = 0, ras = 0, rc = 0, rrdS = 0, rrdL = 0, faw = 0, rtp = 0, wtrS = 0, wtrL = 0, cwl = 0, wr = 0, rdwr = 0, wrrd = 0, refi = 0, rfc = 0; bool gear = false, two = false; };
inline Timings timings(const uint32_t *r) {          // DDR5 on Zen 4 and 5, in the order of kUmc; nothing where the numbers make no sense
    const auto bits = [&](int i, int at, int n) { return static_cast<int>(r[i] >> at & ((1u << n) - 1)); };
    Timings t;
    if (bits(0, 0, 16) < 1000 || bits(0, 0, 16) > 6000 || !bits(1, 0, 6)) return t;
    t.mhz = bits(0, 0, 16); t.two = bits(0, 17, 1); t.gear = bits(0, 18, 1);
    t.cl = bits(1, 0, 6); t.ras = bits(1, 8, 7); t.rcd = bits(1, 16, 6); t.rcdWrite = bits(1, 24, 6);
    t.rc = bits(2, 0, 8); t.rp = bits(2, 16, 6);
    t.rrdS = bits(3, 0, 5); t.rrdL = bits(3, 8, 5); t.rtp = bits(3, 24, 5);
    t.faw = bits(4, 0, 8);
    t.cwl = bits(5, 0, 6); t.wtrS = bits(5, 8, 5); t.wtrL = bits(5, 16, 7);
    t.wr = bits(6, 0, 8);
    t.wrrd = bits(7, 0, 4); t.rdwr = bits(7, 8, 6);
    t.refi = bits(8, 0, 16);
    for (int i = 9; i < kUmcs && !t.rfc; ++i) if (r[i] != 0x00C00138) t.rfc = bits(i, 0, 11);          // the ones not in use keep the chip's own
    return t;
}
// AMD's Tctl from SMN 0x59800, as k10temp reads it: eighths of a degree, 49 lower on the wide scale
inline float tctl(uint32_t v) { const float t = static_cast<float>(v >> 21) * 0.125f; return (v & 0x80000) || (v & 0x30000) == 0x30000 ? t - 49 : t; }
inline float ccd(uint32_t v) { return v & 0x800 ? static_cast<float>(v & 0x7FF) * 0.125f - 49 : NAN; }          // a chiplet that is not there does not set the bit
inline float stick(uint8_t low, uint8_t high) {          // the DDR5 hub (SPD5118), registers 0x31 and 0x32: 13 bits, quarters of a degree
    int v = (high << 8 | low) & 0x1FFC;
    if (v & 0x1000) v -= 0x2000;
    return static_cast<float>(v) / 16.0f;
}

}  // namespace deep

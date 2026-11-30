// The hours of bin/.local/bin/theme-auto (DAY_START, NIGHT_START), for the Windows tray. Pure: covered by tests.
#pragma once
#include <cstdint>

namespace schedule {

inline constexpr int kDayStart = 8, kNightStart = 18;

inline bool light(int hour) { return hour >= kDayStart && hour < kNightStart; }

// milliseconds until the next change of mode, from a local time
inline uint32_t untilChange(int hour, int minute, int second) {
    constexpr int kDay = 24 * 3600;
    const int now = hour * 3600 + minute * 60 + second;
    const int next = light(hour) ? kNightStart : kDayStart;
    const int left = (next * 3600 - now + kDay) % kDay;
    return static_cast<uint32_t>(left) * 1000;
}

}  // namespace schedule

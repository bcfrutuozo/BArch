// What the lights show, for every device: one color held, or the rainbow each device runs by itself (its firmware, in
// its RAM: nothing for this PC to do until the look changes). Nothing is played by the host: a breathing or a wave
// played from here costs CPU all the time (the memory's SMBus alone took a sixth of a core at five frames a second),
// and the devices' own versions run on clocks of their own and drift apart. rgb.json's effect, color, speed, brightness.
#pragma once
#include <cmath>
#include <cstdint>
#include <optional>
#include <string_view>

namespace effect {

enum class Kind : uint8_t {
    Static,          // the color
    Rainbow,         // the spectrum moving along the LEDs (the keyboard's is the one it powers up in; the mouse holds the color)
};

struct Rgb {
    uint8_t r = 0, g = 0, b = 0;
    bool operator==(const Rgb &) const = default;
};

struct Look {
    Kind kind = Kind::Static;
    Rgb a;                     // already scaled by the brightness
    int speed = 1;             // 1 (slowest) .. 5
    int brightness = 100;      // the rainbow's, whose colors are the device's own
    Rgb hand;                  // the keyboard's and the mouse's: the same tone at a brightness of their own (toned())
    bool operator==(const Look &) const = default;
};

inline constexpr std::string_view kNames[] = {"static", "rainbow"};

inline std::optional<Kind> parse(std::string_view name) {
    for (size_t i = 0; i < std::size(kNames); i++)
        if (kNames[i] == name) return static_cast<Kind>(i);
    return std::nullopt;
}

inline Look held(Rgb c) { return {Kind::Static, c}; }

// the color's tone as bright as it goes, then scaled to pct: a dim color (#000011) stays the same blue, only brighter.
// Black stays black
inline Rgb toned(Rgb c, int pct) {
    const int top = c.r > c.g ? (c.r > c.b ? c.r : c.b) : (c.g > c.b ? c.g : c.b);
    if (!top) return {};
    const int p = pct < 0 ? 0 : pct > 100 ? 100 : pct;
    const auto f = [&](uint8_t v) { return static_cast<uint8_t>((v * 255 * p + top * 50) / (top * 100)); };
    return {f(c.r), f(c.g), f(c.b)};
}

// a screen's color as an LED must be told it. A screen shows #ff5555 as red because its gamma leaves 9 % of the green and
// the blue; an LED takes the numbers as they are, lights a third of both and looks pink. Only the tone is corrected: the
// strongest of the three stays, so the brightness set, and a dim color (#000011), are what they were
inline Rgb lit(Rgb c) {
    const int top = c.r > c.g ? (c.r > c.b ? c.r : c.b) : (c.g > c.b ? c.g : c.b);
    if (!top) return {};
    const auto f = [&](uint8_t v) { return static_cast<uint8_t>(std::lround(top * std::pow(static_cast<double>(v) / top, 2.2))); };
    return {f(c.r), f(c.g), f(c.b)};
}

}  // namespace effect

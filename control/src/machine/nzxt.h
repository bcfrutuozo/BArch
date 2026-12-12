// The lights of the NZXT Function 2 keyboard over USB, without NZXT CAM: every key in one color.
// The protocol is the one the community's SignalRGB plugin for the Function 2 uses, checked on this keyboard (ANSI,
// 1e71:2130). Only the lighting frame exists here (allowed()): the commands that change the keyboard's own lighting
// slots (Fn + F1...F4), which it keeps, are not known well enough, and nothing gives the lights back to it either: the
// keyboard keeps the last frame until it is unplugged or its own lighting keys are used.
#pragma once
#include "hid.h"

#include <array>
#include <cstdint>
#include <memory>

namespace nzxt {

inline constexpr uint16_t kVendor = 0x1E71;
inline constexpr std::array<uint16_t, 2> kKeyboards{0x2130, 0x2131};          // Function 2 ANSI, ISO
inline constexpr uint32_t kUsage = 0xFFCA0001;
inline constexpr uint8_t kReportId = 0x43;

struct Rgb {
    uint8_t r = 0, g = 0, b = 0;
};

using Report = std::array<uint8_t, hid::kReport>;          // the report number first

bool allowed(const Report &r);
void send(hid::Device &dev, const Report &r);

std::unique_ptr<hid::Device> open();      // nullptr: not plugged in
void paint(hid::Device &dev, Rgb c);      // every key; it answers, unasked for, and nothing waits for it

}  // namespace nzxt

// The lights of the NZXT Function 2 keyboard over USB, without NZXT CAM: every key in one color.
// The protocol is the one the community's SignalRGB plugin for the Function 2 uses, checked on this keyboard (ANSI,
// 1e71:2130). Only the lighting frame exists here (allowed()): the commands that change the keyboard's own lighting
// slots (Fn + F1...F4), which it keeps, are not known well enough, and nothing known gives the lights back to it from here: the
// keyboard keeps the last frame until it is unplugged or those keys are used (Fn + F1 is its rainbow). Tried on 2026-12-25:
// a frame that holds no key only turns it dark, 39 01 alone changes nothing, and neither does cycling its USB port; the
// keys only say 09 04 00 (MI_02 COL03), with no slot in it.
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
// every key. It answers each frame with an echo and then a "done", in about 2 ms (up to 40 when frames pile up), and both are
// taken before the device is closed. false: it said nothing, which is its lights stuck (2026-12-27: the keys worked, every
// frame was accepted and none shown) until it is unplugged
bool paint(hid::Device &dev, Rgb c);

}  // namespace nzxt

// The lights of the Corsair K95 RGB Platinum and Scimitar RGB Elite over USB, without another program.
// The protocol is as ckb-next and OpenRGB document it. Only commands the device forgets when it is
// unplugged exist here (allowed()): nothing that writes its memory, profiles or firmware.
#pragma once
#include "hid.h"

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>

namespace corsair {

inline constexpr uint16_t kVendor = 0x1B1C;
inline constexpr uint16_t kKeyboard = 0x1B2D;         // K95 RGB Platinum
inline constexpr uint16_t kMouse = 0x1B8B;            // Scimitar RGB Elite
inline constexpr uint32_t kUsage = 0xFFC20004;        // the collection that takes commands
inline constexpr uint32_t kKeysUsage = 0xFFC00002;    // the one that reports keys
inline constexpr int kLightKey = 71;

struct Rgb {
    uint8_t r = 0, g = 0, b = 0;
};

struct Info {
    uint16_t vendor = 0, product = 0;
    std::string firmware;
    uint8_t type = 0;             // 0xC0 keyboard, 0xC1 mouse
    uint8_t layout = 0;           // keyboards: 0 ANSI, 1 ISO, 2 ABNT, 3 JIS
};

using Report = std::array<uint8_t, hid::kReport>;

bool allowed(const Report &r);
void send(hid::Device &dev, const Report &r);

std::unique_ptr<hid::Device> open(uint16_t product);      // nullptr: not plugged in
std::unique_ptr<hid::Listener> listenKeys();              // the keyboard's reports to software; nullptr: not plugged in
bool lightKeyDown(std::span<const uint8_t> report);
Info info(hid::Device &dev);

// the keyboard leaves its own light profile. Every key types as always and reports nothing to software, but the
// light key, which only reports: what is typed never reaches this program
void keyboardSoftware(hid::Device &dev);
void keyboardPaint(hid::Device &dev, Rgb c);
// the mouse leaves its own profile, buttons included (they give HID events)
void mouseSoftware(hid::Device &dev);
void mousePaint(hid::Device &dev, Rgb c);
void hardware(hid::Device &dev);          // back to the device's own profile

}  // namespace corsair

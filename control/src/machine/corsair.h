// The lights, and the keys that can be bound, of the Corsair K95 RGB Platinum and Scimitar RGB Elite over USB, without
// another program.
// The protocol is as ckb-next and OpenRGB document it. Only commands the device forgets when it is
// unplugged exist here (allowed()): nothing that writes its memory, profiles or firmware.
#pragma once
#include "hid.h"

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace corsair {

inline constexpr uint16_t kVendor = 0x1B1C;
inline constexpr uint16_t kKeyboard = 0x1B2D;         // K95 RGB Platinum
inline constexpr uint16_t kMouse = 0x1B8B;            // Scimitar RGB Elite
inline constexpr uint32_t kUsage = 0xFFC20004;        // the collection that takes commands
inline constexpr uint32_t kKeysUsage = 0xFFC00002;    // the one that reports keys: the keyboard's
inline constexpr uint32_t kButtonsUsage = 0xFFC10002; // and the mouse's
inline constexpr int kLightKey = 71;

struct Rgb {
    uint8_t r = 0, g = 0, b = 0;
};

// what can be bound: keys with nothing of their own to type. The names are ckb-next's
struct Button {
    const char *name;
    const char *label;
    uint16_t product;
    uint8_t bit;                  // in the device's report
};
inline constexpr std::array<Button, 23> kButtons{{
    {"thumb1", "Side 1", kMouse, 8}, {"thumb2", "Side 2", kMouse, 9}, {"thumb3", "Side 3", kMouse, 10}, {"thumb4", "Side 4", kMouse, 11},
    {"thumb5", "Side 5", kMouse, 12}, {"thumb6", "Side 6", kMouse, 13}, {"thumb7", "Side 7", kMouse, 14}, {"thumb8", "Side 8", kMouse, 15},
    {"thumb9", "Side 9", kMouse, 16}, {"thumb10", "Side 10", kMouse, 17}, {"thumb11", "Side 11", kMouse, 18}, {"thumb12", "Side 12", kMouse, 19},
    {"mouse3", "Wheel click", kMouse, 2}, {"dpiup", "Top front", kMouse, 5}, {"dpidn", "Top back", kMouse, 6},
    {"g1", "G1", kKeyboard, 120}, {"g2", "G2", kKeyboard, 121}, {"g3", "G3", kKeyboard, 122},
    {"g4", "G4", kKeyboard, 123}, {"g5", "G5", kKeyboard, 124}, {"g6", "G6", kKeyboard, 125},
    {"profswitch", "Profile key", kKeyboard, 70}, {"lock", "Lock key", kKeyboard, 96},
}};
int button(std::string_view name);      // an index of kButtons, -1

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
// the reports of a device to software; nullptr: not plugged in, or Linux
std::unique_ptr<hid::Listener> listenKeys(uint16_t product);
bool keyDown(std::span<const uint8_t> report, int bit);
Info info(hid::Device &dev);

// the keyboard leaves its own light profile. Every key types as always and reports nothing to software, but the
// light key and the ones of kButtons, which only report: what is typed never reaches this program
void keyboardSoftware(hid::Device &dev);
void keyboardPaint(hid::Device &dev, Rgb c);
// the mouse leaves its own profile: the side and top buttons only report (they give nothing by themselves in this
// mode), the others click as always, the wheel's too unless it is bound
void mouseSoftware(hid::Device &dev, bool wheelBound = false);
void mousePaint(hid::Device &dev, Rgb c);
void hardware(hid::Device &dev);          // back to the device's own profile

}  // namespace corsair

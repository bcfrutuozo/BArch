#include "keynames.h"

#include <array>
#include <cctype>
#include <string>
#include <utility>

namespace keynames {
namespace {

using enum Kind;

constexpr int kModifiers = 8;          // the first ones

constexpr auto kKeys = std::to_array<Key>({
    {"lctrl", "Ctrl", Board, 0x1D}, {"lshift", "Shift", Board, 0x2A}, {"lalt", "Alt", Board, 0x38}, {"lwin", "Win", Board, 0xE05B},
    {"rctrl", "Right Ctrl", Board, 0xE01D}, {"rshift", "Right Shift", Board, 0x36}, {"ralt", "AltGr", Board, 0xE038}, {"rwin", "Right Win", Board, 0xE05C},
    {"a", "", Board, 0x1E}, {"b", "", Board, 0x30}, {"c", "", Board, 0x2E}, {"d", "", Board, 0x20}, {"e", "", Board, 0x12}, {"f", "", Board, 0x21},
    {"g", "", Board, 0x22}, {"h", "", Board, 0x23}, {"i", "", Board, 0x17}, {"j", "", Board, 0x24}, {"k", "", Board, 0x25}, {"l", "", Board, 0x26},
    {"m", "", Board, 0x32}, {"n", "", Board, 0x31}, {"o", "", Board, 0x18}, {"p", "", Board, 0x19}, {"q", "", Board, 0x10}, {"r", "", Board, 0x13},
    {"s", "", Board, 0x1F}, {"t", "", Board, 0x14}, {"u", "", Board, 0x16}, {"v", "", Board, 0x2F}, {"w", "", Board, 0x11}, {"x", "", Board, 0x2D},
    {"y", "", Board, 0x15}, {"z", "", Board, 0x2C},
    {"1", "", Board, 0x02}, {"2", "", Board, 0x03}, {"3", "", Board, 0x04}, {"4", "", Board, 0x05}, {"5", "", Board, 0x06}, {"6", "", Board, 0x07},
    {"7", "", Board, 0x08}, {"8", "", Board, 0x09}, {"9", "", Board, 0x0A}, {"0", "", Board, 0x0B}, {"minus", "", Board, 0x0C}, {"equal", "", Board, 0x0D},
    {"grave", "", Board, 0x29}, {"lbrace", "", Board, 0x1A}, {"rbrace", "", Board, 0x1B}, {"colon", "", Board, 0x27}, {"quote", "", Board, 0x28},
    {"bslash", "", Board, 0x2B}, {"bslash_iso", "", Board, 0x56}, {"comma", "", Board, 0x33}, {"dot", "", Board, 0x34}, {"slash", "", Board, 0x35}, {"ro", "", Board, 0x73},
    {"f1", "F1", Board, 0x3B}, {"f2", "F2", Board, 0x3C}, {"f3", "F3", Board, 0x3D}, {"f4", "F4", Board, 0x3E}, {"f5", "F5", Board, 0x3F}, {"f6", "F6", Board, 0x40},
    {"f7", "F7", Board, 0x41}, {"f8", "F8", Board, 0x42}, {"f9", "F9", Board, 0x43}, {"f10", "F10", Board, 0x44}, {"f11", "F11", Board, 0x57}, {"f12", "F12", Board, 0x58},
    {"f13", "F13", Board, 0x64}, {"f14", "F14", Board, 0x65}, {"f15", "F15", Board, 0x66}, {"f16", "F16", Board, 0x67}, {"f17", "F17", Board, 0x68}, {"f18", "F18", Board, 0x69},
    {"f19", "F19", Board, 0x6A}, {"f20", "F20", Board, 0x6B}, {"f21", "F21", Board, 0x6C}, {"f22", "F22", Board, 0x6D}, {"f23", "F23", Board, 0x6E}, {"f24", "F24", Board, 0x76},
    {"esc", "Esc", Board, 0x01}, {"tab", "Tab", Board, 0x0F}, {"caps", "Caps Lock", Board, 0x3A}, {"space", "Space", Board, 0x39}, {"enter", "Enter", Board, 0x1C}, {"bspace", "Backspace", Board, 0x0E},
    {"ins", "Insert", Board, 0xE052}, {"del", "Delete", Board, 0xE053}, {"home", "Home", Board, 0xE047}, {"end", "End", Board, 0xE04F}, {"pgup", "Page Up", Board, 0xE049}, {"pgdn", "Page Down", Board, 0xE051},
    {"up", "Up", Board, 0xE048}, {"down", "Down", Board, 0xE050}, {"left", "Left", Board, 0xE04B}, {"right", "Right", Board, 0xE04D},
    {"prtscn", "Print Screen", Board, 0xE037}, {"scroll", "Scroll Lock", Board, 0x46}, {"pause", "Pause", Media, 0x45, 0x13}, {"rmenu", "Menu", Board, 0xE05D},
    {"numlock", "Num Lock", Media, 0xE045, 0x90}, {"numslash", "Num /", Board, 0xE035}, {"numstar", "Num *", Board, 0x37}, {"numminus", "Num -", Board, 0x4A}, {"numplus", "Num +", Board, 0x4E}, {"numenter", "Num Enter", Board, 0xE01C},
    {"num0", "Num 0", Board, 0x52}, {"num1", "Num 1", Board, 0x4F}, {"num2", "Num 2", Board, 0x50}, {"num3", "Num 3", Board, 0x51}, {"num4", "Num 4", Board, 0x4B}, {"num5", "Num 5", Board, 0x4C},
    {"num6", "Num 6", Board, 0x4D}, {"num7", "Num 7", Board, 0x47}, {"num8", "Num 8", Board, 0x48}, {"num9", "Num 9", Board, 0x49}, {"numdot", "Num .", Board, 0x53},
    {"volup", "Volume up", Media, 0xE030, 0xAF}, {"voldn", "Volume down", Media, 0xE02E, 0xAE}, {"mute", "Mute", Media, 0xE020, 0xAD}, {"play", "Play / pause", Media, 0xE022, 0xB3},
    {"next", "Next track", Media, 0xE019, 0xB0}, {"prev", "Previous track", Media, 0xE010, 0xB1}, {"stop", "Stop", Media, 0xE024, 0xB2},
    {"mouse1", "Left click", Button, 1}, {"mouse2", "Right click", Button, 2}, {"mouse3", "Middle click", Button, 3}, {"mouse4", "Mouse back", Button, 4}, {"mouse5", "Mouse forward", Button, 5},
    {"wheelup", "Wheel up", Wheel, 1}, {"wheeldn", "Wheel down", Wheel, 2},
});

constexpr auto kAliases = std::to_array<std::pair<std::string_view, std::string_view>>({
    {"ctrl", "lctrl"}, {"shift", "lshift"}, {"alt", "lalt"}, {"win", "lwin"}, {"super", "lwin"}, {"altgr", "ralt"}, {"escape", "esc"}, {"return", "enter"},
    {"backspace", "bspace"}, {"delete", "del"}, {"insert", "ins"}, {"pageup", "pgup"}, {"pagedown", "pgdn"}, {"printscreen", "prtscn"}, {"menu", "rmenu"},
});

}  // namespace

std::span<const Key> all() { return kKeys; }

int find(std::string_view name) {
    std::string n;
    for (const char c : name) n += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (const auto &[alias, real] : kAliases)
        if (n == alias) {
            n = real;
            break;
        }
    for (size_t i = 0; i < kKeys.size(); i++)
        if (n == kKeys[i].name) return static_cast<int>(i);
    return -1;
}

int fromScan(uint16_t scan) {
    for (size_t i = 0; scan && i < kKeys.size(); i++)
        if ((kKeys[i].kind == Board || kKeys[i].kind == Media) && kKeys[i].scan == scan) return static_cast<int>(i);
    return -1;
}

// Linux numbers the plain set 1 keys as set 1 does, up to F12; the rest by hand
int evdev(const Key &k) {
    if (k.kind == Button) return 0x110 + (k.scan == 2 ? 1 : k.scan == 3 ? 2 : k.scan == 4 ? 3 : k.scan == 5 ? 4 : 0);          // BTN_LEFT, RIGHT, MIDDLE, SIDE, EXTRA
    if (k.kind == Wheel) return 0;
    if (std::string_view(k.name) == "pause") return 119;          // its scan is Num Lock's without the prefix
    if (k.scan <= 0x58) return k.scan;
    if (k.scan >= 0x64 && k.scan <= 0x6E) return 183 + (k.scan - 0x64);          // F13 .. F23
    switch (k.scan) {
    case 0x73: return 89;           // Ro
    case 0x76: return 194;          // F24
    case 0xE010: return 165;        // previous track
    case 0xE019: return 163;        // next track
    case 0xE01C: return 96;         // Num Enter
    case 0xE01D: return 97;         // right Ctrl
    case 0xE020: return 113;        // mute
    case 0xE022: return 164;        // play / pause
    case 0xE024: return 166;        // stop
    case 0xE02E: return 114;        // volume down
    case 0xE030: return 115;        // volume up
    case 0xE035: return 98;         // Num /
    case 0xE037: return 99;         // Print Screen
    case 0xE038: return 100;        // AltGr
    case 0xE045: return 69;         // Num Lock
    case 0xE047: return 102;        // Home
    case 0xE048: return 103;        // Up
    case 0xE049: return 104;        // Page Up
    case 0xE04B: return 105;        // Left
    case 0xE04D: return 106;        // Right
    case 0xE04F: return 107;        // End
    case 0xE050: return 108;        // Down
    case 0xE051: return 109;        // Page Down
    case 0xE052: return 110;        // Insert
    case 0xE053: return 111;        // Delete
    case 0xE05B: return 125;        // left Super
    case 0xE05C: return 126;        // right Super
    case 0xE05D: return 127;        // Menu
    default: return 0;
    }
}

int fromEvdev(int code) {
    for (size_t i = 0; code > 0 && i < kKeys.size(); i++)
        if (evdev(kKeys[i]) == code) return static_cast<int>(i);
    return -1;
}

bool modifier(int key) { return key >= 0 && key < kModifiers; }

}  // namespace keynames

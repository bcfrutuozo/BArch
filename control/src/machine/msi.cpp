#include "msi.h"

#include <algorithm>
#include <chrono>
#include <thread>

namespace msi {
namespace {

constexpr uint8_t kWave = 0x01, kStatic = 0x02;
// option byte: bit 7 (sync) kept as it was, bit 6 direction, bit 5 the row's colors (off: the board's spectrum),
// bits 2-4 brightness 0..5, bits 0-1 speed 0..2 (0 slowest)
constexpr uint8_t kUserColors = 0x20, kKeep = 0x80, kMaxBright = 5, kMaxSpeed = 2;
constexpr uint8_t kMaxLeds = 240;

constexpr uint8_t kHubId = 0x09;
constexpr uint8_t kEffect = 0x01, kColors = 0x03;
constexpr uint8_t kAll = 0xFF;
constexpr uint8_t kSwitch = 0x00, kArgbSwitch = 0x61, kTachoSwitch = 0x62, kResetFrame = 0x63;
constexpr uint8_t kHubStatic = 0x01;
constexpr uint8_t kHubSpeed = 0x04, kHubFull = 0x0A, kHubWhite = 0x07;


HubReport hub(std::initializer_list<uint8_t> bytes) {
    HubReport r{};
    std::copy(bytes.begin(), bytes.end(), r.begin());
    return r;
}

bool zeroFrom(const HubReport &r, size_t i) { return std::all_of(r.begin() + static_cast<long>(i), r.end(), [](uint8_t b) { return b == 0; }); }

}  // namespace

// ---------------------------------------------------------------- board

// the setup report only, never saved, every row off, static or the wave (not the modes that want the host to feed
// them, music and direct)
bool boardAllowed(std::span<const uint8_t> r) {
    if (r.size() != kSetup || r[0] != kSetupId || r[kSave] != 0) return false;
    for (size_t i = 0; i < kRows; i++) {
        const auto row = r.subspan(1 + i * kRow, kRow);
        const uint8_t mode = row[0];
        if (mode != 0 && mode != kStatic && mode != kWave) return false;
        if (row[13] > 3 || ((row[14] >> 2) & 7) > kMaxBright || (row[14] & 3) > kMaxSpeed || row[15] > kMaxLeds) return false;
    }
    return true;
}

std::vector<uint8_t> boardLook(std::span<const uint8_t> current, const effect::Look &look) {
    if (current.size() < kSetup || current[0] != kSetupId) throw hid::Error("not the board's setup report");
    std::vector<uint8_t> out(current.begin(), current.begin() + kSetup);
    out[kSave] = 0;
    for (size_t i = 0; i < kRows; i++) {
        uint8_t *row = out.data() + 1 + i * kRow;
        if (std::all_of(row, row + kRow, [](uint8_t b) { return b == 0; })) continue;          // not in use
        const bool rainbow = look.kind == effect::Kind::Rainbow;
        row[0] = rainbow ? kWave : kStatic;
        for (int k = 0; k < 4; k++) {
            row[1 + 3 * k] = look.a.r;
            row[2 + 3 * k] = look.a.g;
            row[3 + 3 * k] = look.a.b;
        }
        row[13] = 0;          // one color
        // the color is already dimmed; the spectrum's brightness is the board's
        const int bright = rainbow ? (std::clamp(look.brightness, 0, 100) * kMaxBright + 50) / 100 : kMaxBright;
        static constexpr uint8_t kSpeeds[] = {0, 0, 1, 1, 2};          // 1..5 to the board's three
        const uint8_t speed = rainbow ? kSpeeds[std::clamp(look.speed, 1, 5) - 1] : 0;
        row[14] = static_cast<uint8_t>((row[14] & kKeep) | (rainbow ? 0 : kUserColors) | bright << 2 | speed);
        row[15] = std::min(row[15], kMaxLeds);
    }
    return out;
}

std::unique_ptr<hid::Features> openBoard() {
    const std::array<uint16_t, 1> ids{kBoard};
    const auto found = hid::find(kVendor, ids, kBoardUsage);
    return found ? hid::features(found->path) : nullptr;
}

void paintBoard(hid::Features &dev, const effect::Look &look) {
    const auto report = boardLook(dev.get(kSetupId, kSetup), look);
    if (!boardAllowed(report)) throw hid::Error("not an allowed command");
    dev.set(report);
}

// ---------------------------------------------------------------- fan hub

bool hubAllowed(const HubReport &r) {
    if (r[0] != kHubId) return false;
    if (r[1] == kEffect && r[2] == kSwitch) {
        if (r[3] == kArgbSwitch) return r[4] <= 1 && zeroFrom(r, 5);          // the lights: the hub's (0) or the board's header's (1)
        if (r[3] == kTachoSwitch) return r[4] == 0xFF && zeroFrom(r, 5);          // the speed to the board
        if (r[3] == kResetFrame) return zeroFrom(r, 4);
        return false;
    }
    if (r[1] == kEffect && r[2] == kAll) {          // every LED: static
        if (r[3] == kHubStatic) return r[4] == kHubSpeed && r[5] == 0 && r[6] <= kHubFull && r[7] == 1 && zeroFrom(r, 8);
        return false;
    }
    if (r[1] == kColors && r[2] == kAll) return zeroFrom(r, 15);
    return false;          // 09 08 saves; the fans' own speed, regions, reads: not here
}

void sendHub(hid::Features &dev, const HubReport &r) {
    if (!hubAllowed(r)) throw hid::Error("not an allowed command");
    dev.set(r);
    std::this_thread::sleep_for(std::chrono::milliseconds(40));          // MSI's DLL waits as long after each
}

// MSI caps a static white's brightness when the hub carries many fans: the same cap here, whatever their number.
// The rainbow is the board's: the hub hands its lights to the board's ARGB header it hangs on (MSI's ARGBSwitch(1)),
// so the fans are part of the board's wave, on its clock, instead of a wave of their own drifting apart from it.
std::vector<HubReport> hubLook(const effect::Look &look, bool fansToBoard) {
    const Rgb c = look.a;
    const bool rainbow = look.kind == effect::Kind::Rainbow;
    std::vector<HubReport> out{hub({kHubId, kEffect, kSwitch, kArgbSwitch, static_cast<uint8_t>(rainbow ? 1 : 0)})};
    if (fansToBoard) out.push_back(hub({kHubId, kEffect, kSwitch, kTachoSwitch, 0xFF}));
    if (rainbow) return out;
    const bool white = c.r >= 190 && c.g >= 190 && c.b >= 190;
    out.push_back(hub({kHubId, kColors, kAll, c.r, c.g, c.b, c.r, c.g, c.b, c.r, c.g, c.b, c.r, c.g, c.b}));
    out.push_back(hub({kHubId, kEffect, kAll, kHubStatic, kHubSpeed, 0, white ? kHubWhite : kHubFull, 1}));
    out.push_back(hub({kHubId, kEffect, kSwitch, kResetFrame}));
    return out;
}

std::unique_ptr<hid::Features> openHub() {
    const std::array<uint16_t, 1> ids{kHub};
    const auto found = hid::find(kVendor, ids, kHubUsage);
    return found ? hid::features(found->path) : nullptr;
}

void paintHub(hid::Features &dev, const effect::Look &look, bool fansToBoard) {
    for (const auto &r : hubLook(look, fansToBoard)) sendHub(dev, r);
}

}  // namespace msi

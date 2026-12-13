#include "msi.h"

#include <algorithm>
#include <chrono>
#include <thread>

namespace msi {
namespace {

constexpr uint8_t kStatic = 0x02;
constexpr uint8_t kUserColors = 0x20, kBrightest = 5 << 2, kKeep = 0x80;          // option byte: bit 7 kept as it was
constexpr uint8_t kMaxLeds = 240;

constexpr uint8_t kHubId = 0x09;
constexpr uint8_t kEffect = 0x01, kColors = 0x03;
constexpr uint8_t kAll = 0xFF;
constexpr uint8_t kSwitch = 0x00, kArgbSwitch = 0x61, kTachoSwitch = 0x62, kResetFrame = 0x63;
constexpr uint8_t kHubStatic = 0x01, kHubSpeed = 0x04, kHubFull = 0x0A, kHubWhite = 0x07;

HubReport hub(std::initializer_list<uint8_t> bytes) {
    HubReport r{};
    std::copy(bytes.begin(), bytes.end(), r.begin());
    return r;
}

bool zeroFrom(const HubReport &r, size_t i) { return std::all_of(r.begin() + static_cast<long>(i), r.end(), [](uint8_t b) { return b == 0; }); }

}  // namespace

// ---------------------------------------------------------------- board

// the setup report only, never saved, every row off or static
bool boardAllowed(std::span<const uint8_t> r) {
    if (r.size() != kSetup || r[0] != kSetupId || r[kSave] != 0) return false;
    for (size_t i = 0; i < kRows; i++) {
        const auto row = r.subspan(1 + i * kRow, kRow);
        if ((row[0] != 0 && row[0] != kStatic) || row[15] > kMaxLeds) return false;
    }
    return true;
}

std::vector<uint8_t> boardStatic(std::span<const uint8_t> current, Rgb c) {
    if (current.size() < kSetup || current[0] != kSetupId) throw hid::Error("not the board's setup report");
    std::vector<uint8_t> out(current.begin(), current.begin() + kSetup);
    out[kSave] = 0;
    for (size_t i = 0; i < kRows; i++) {
        uint8_t *row = out.data() + 1 + i * kRow;
        if (std::all_of(row, row + kRow, [](uint8_t b) { return b == 0; })) continue;          // not in use
        row[0] = kStatic;
        for (int k = 0; k < 4; k++) {
            row[1 + 3 * k] = c.r;
            row[2 + 3 * k] = c.g;
            row[3 + 3 * k] = c.b;
        }
        row[13] = 0;          // one color
        row[14] = static_cast<uint8_t>((row[14] & kKeep) | kUserColors | kBrightest);
        row[15] = std::min(row[15], kMaxLeds);
    }
    return out;
}

std::unique_ptr<hid::Features> openBoard() {
    const std::array<uint16_t, 1> ids{kBoard};
    const auto found = hid::find(kVendor, ids, kBoardUsage);
    return found ? hid::features(found->path) : nullptr;
}

void paintBoard(hid::Features &dev, Rgb c) {
    const auto report = boardStatic(dev.get(kSetupId, kSetup), c);
    if (!boardAllowed(report)) throw hid::Error("not an allowed command");
    dev.set(report);
}

// ---------------------------------------------------------------- fan hub

bool hubAllowed(const HubReport &r) {
    if (r[0] != kHubId) return false;
    if (r[1] == kEffect && r[2] == kSwitch) {
        if (r[3] == kArgbSwitch) return r[4] == 0 && zeroFrom(r, 5);          // the hub's lights are the hub's
        if (r[3] == kTachoSwitch) return r[4] == 0xFF && zeroFrom(r, 5);          // the speed to the board
        if (r[3] == kResetFrame) return zeroFrom(r, 4);
        return false;
    }
    if (r[1] == kEffect && r[2] == kAll)          // static, every LED
        return r[3] == kHubStatic && r[4] == kHubSpeed && r[5] == 0 && r[6] <= kHubFull && r[7] == 1 && zeroFrom(r, 8);
    if (r[1] == kColors && r[2] == kAll) return zeroFrom(r, 15);
    return false;          // 09 08 saves; the fans' own speed, regions, reads: not here
}

void sendHub(hid::Features &dev, const HubReport &r) {
    if (!hubAllowed(r)) throw hid::Error("not an allowed command");
    dev.set(r);
    std::this_thread::sleep_for(std::chrono::milliseconds(40));          // MSI's DLL waits as long after each
}

// MSI caps a static white's brightness when the hub carries many fans: the same cap here, whatever their number
std::vector<HubReport> hubStatic(Rgb c, bool fansToBoard) {
    const bool white = c.r >= 190 && c.g >= 190 && c.b >= 190;
    std::vector<HubReport> out{hub({kHubId, kEffect, kSwitch, kArgbSwitch, 0})};
    if (fansToBoard) out.push_back(hub({kHubId, kEffect, kSwitch, kTachoSwitch, 0xFF}));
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

void paintHub(hid::Features &dev, Rgb c, bool fansToBoard) {
    for (const auto &r : hubStatic(c, fansToBoard)) sendHub(dev, r);
}

}  // namespace msi

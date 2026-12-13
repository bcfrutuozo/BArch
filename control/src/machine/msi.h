// The MSI lights over USB, without MSI Center: the board's Mystic Light controller (MEG X870E GODLIKE, 0db0:0076,
// which also drives what hangs on its JARGB/JAF headers: the CPU cooler, the bottom fans) and the MPG EZ120 ARGB fan
// hub (0db0:1f1e). Both speak in feature reports; nothing here is ever saved to their flash (allowed()), so after a
// power cycle they show their own profile until the service paints them again.
//
// Board: report 0x50 is the whole setup, 18 rows of 16 bytes (JARGB1-3, JAF, JPIPE1-5, JRGB1-2, onboard 1-6, all) and
// byte 289, the save flag. Row: mode, four colors, color count, speed|brightness|flags, LED count. The board's own
// answer to a 0x50 read is the profile in its flash, not what was last sent: the rows in use and their LED counts
// come from it. Layout from OpenRGB's MSIMotherboard761Controller, checked on this board (2026-12-12).
// Hub: 32-byte reports 09 <command>, read from MSI's own MPG_EZ120_x86.dll and checked on this hub; 09 08 saves.
// The hub also drives the fans' speed: it is handed to the board (the BIOS's curve), as Cube Fan's "MB control" does.
#pragma once
#include "hid.h"

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace msi {

inline constexpr uint16_t kVendor = 0x0DB0;
inline constexpr uint16_t kBoard = 0x0076;
inline constexpr uint32_t kBoardUsage = 0xFF000001;
inline constexpr uint16_t kHub = 0x1F1E;
inline constexpr uint32_t kHubUsage = 0xFF7200A1;

struct Rgb {
    uint8_t r = 0, g = 0, b = 0;
};

// ---- board
inline constexpr uint8_t kSetupId = 0x50;
inline constexpr size_t kSetup = 290;          // id, 18 rows, the save flag
inline constexpr size_t kRows = 18, kRow = 16, kSave = 289;

bool boardAllowed(std::span<const uint8_t> report);
// what to send for one static color, from the board's own 0x50 (the rows it has in use, their LED counts)
std::vector<uint8_t> boardStatic(std::span<const uint8_t> current, Rgb c);
std::unique_ptr<hid::Features> openBoard();          // nullptr: not this board
void paintBoard(hid::Features &dev, Rgb c);

// ---- fan hub
using HubReport = std::array<uint8_t, 32>;          // 09 first
bool hubAllowed(const HubReport &r);
void sendHub(hid::Features &dev, const HubReport &r);
std::vector<HubReport> hubStatic(Rgb c, bool fansToBoard);          // the reports, in order
std::unique_ptr<hid::Features> openHub();
void paintHub(hid::Features &dev, Rgb c, bool fansToBoard);          // fansToBoard: the speed back to the board too

}  // namespace msi

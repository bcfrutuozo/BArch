// The MEG X870E GODLIKE's own screen, the "DYNAMIC DASHBOARD III" (0db0:84df, 400x864, portrait), without MSI Center.
// Commands are 64-byte output reports sent through the control pipe: 01 6B 5A <cmd> 00 <length, u32 LE> <params>; the
// ones that ask answer on an input report (6B 5A <cmd+1> 00 <length> <params>). A file goes as output reports in a row,
// 02 + 1023 bytes each, between a node (its size and name), a start and an end.
// What the screen shows is chosen by mode: its own clocks, animations and monitoring pages live in its firmware (the
// temperatures, fans and voltages it reads from the board itself; the host gives CPU, GPU and RAM use and the FPS,
// once a second). A video or image of ours is a file in its storage: only uploaded when Bruno sends a new one, never
// at start. Saving files, deleting them, resetting the screen, its settings files and its firmware are refused
// (allowed()). Protocol read from MSI Center's API_DYNAMIC DASHBOARD.dll, checked on this board (2026-12-12).
#pragma once
#include "hid.h"

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace dashboard {

inline constexpr uint16_t kVendor = 0x0DB0;
inline constexpr uint16_t kScreen = 0x84DF;
inline constexpr uint32_t kUsage = 0xFF0A000A;
inline constexpr int kWidth = 400, kHeight = 864;
inline constexpr size_t kMaxFile = 6 * 1024 * 1024;          // MSI caps videos at 5.8 MB
inline constexpr const char *kVideo = "M1-S7-V-R0.mp4";       // the user's slot

// what a monitoring page can show; the first 21 the screen reads by itself
enum Item : uint8_t {
    CpuTemp = 0, SystemTemp, MosTemp, ChipsetA, ChipsetB, TSensor1, TSensor2, CpuFan, Pump1, Pump2,
    SysFan1, SysFan2, SysFan3, SysFan4, SysFan5, SysFan6, SysFan7, EzConnFan, WaterFlow, CpuVoltage, DdrVoltage,
    CpuUsage, GpuUsage, RamUsage, Fps,
};
inline constexpr uint8_t kItems = 25;
inline constexpr size_t kPerPage = 6, kPages = 5;

using Command = std::array<uint8_t, 64>;

Command command(uint8_t cmd, std::span<const uint8_t> params, uint32_t length);
Command command(uint8_t cmd, std::span<const uint8_t> params);          // length = the params'
bool allowed(const Command &c);

struct Info {
    uint32_t firmware = 0, backlight = 0, orientation = 0, status = 0;
};

struct Usage {
    int cpu = 0, gpu = 0, ram = 0, fps = 0;          // percent; frames per second
};

// the commands of each step, in order (pure: what the functions below send)
std::vector<Command> brightness(int percent);
std::vector<Command> clock(int style, bool hours24, int64_t localSeconds);           // style 0..9
std::vector<Command> clockTime(bool hours24, int64_t localSeconds);                   // again every minute
std::vector<Command> animation(int slot);                                              // its own, 0..5
std::vector<Command> monitor(int style, std::span<const uint8_t> items);              // style 1..3, up to 30 items
std::vector<Command> feed(const Usage &u);
std::vector<Command> media();                                                          // what was uploaded

std::unique_ptr<hid::Features> open();          // nullptr: not this board
Info info(hid::Features &dev);
void send(hid::Features &dev, const std::vector<Command> &commands);
// the user's video (H.264 mp4, kWidth x kHeight) into its slot, then shown: a write to the screen's storage
void upload(hid::Features &dev, std::span<const uint8_t> mp4);

}  // namespace dashboard

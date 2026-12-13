#include "ene.h"

#include <algorithm>
#include <array>
#include <string_view>

namespace ene {
namespace {

constexpr uint8_t kSelect = 0x00, kWrite = 0x01, kRead = 0x81;
constexpr uint16_t kVersion = 0x1000, kConfig = 0x1C00;
constexpr size_t kVersionSize = 16;
constexpr uint16_t kDirect = 0x8020, kMode = 0x8021, kSpeed = 0x8022, kDirection = 0x8023, kApply = 0x80A0;
constexpr uint8_t kStaticMode = 1, kRainbow = 5, kApplyNow = 1;
constexpr uint8_t kSlowest = 4;
constexpr uint16_t kColorsV2 = 0x8160;
constexpr int kMaxLeds = 32;

// the versions that keep their LED count in the config's fourth byte instead of the third (OpenRGB's list)
constexpr std::array<std::string_view, 7> kCountInFourth{"AUMA0-E6K5-0107", "AUMA0-E6K5-1110", "AUMA0-E6K5-1111", "AUMA0-E6K5-1107",
                                                         "AUMA0-E6K5-0008", "AUMA0-E6K5-1113", "AUMA0-E6K5-1114"};

void select(smbus::Bus &bus, uint8_t addr, uint16_t reg) {
    const std::array<uint8_t, 2> word{static_cast<uint8_t>(reg >> 8), static_cast<uint8_t>(reg)};
    bus.write(addr, kSelect, word);
}

uint8_t readReg(smbus::Bus &bus, uint8_t addr, uint16_t reg) {
    select(bus, addr, reg);
    return bus.read(addr, kRead);
}

void writeReg(smbus::Bus &bus, const Controller &c, uint16_t reg, uint8_t v) {
    if (!writeAllowed(c, reg, v)) throw smbus::Error("not an allowed register write");
    select(bus, c.addr, reg);
    const std::array<uint8_t, 1> b{v};
    bus.write(c.addr, kWrite, b);
}

}  // namespace

bool writeAllowed(const Controller &c, uint16_t reg, uint8_t v) {
    if (c.leds <= 0 || c.leds > kMaxLeds || c.colors != kColorsV2) return false;
    if (reg >= c.colors && reg < c.colors + 3 * c.leds) return true;
    switch (reg) {
    case kDirect: return v == 0;
    case kMode: return v == kStaticMode || v == kRainbow;
    case kSpeed: return v <= kSlowest;
    case kDirection: return v == 0;
    case kApply: return v == kApplyNow;          // never 0xAA: that one saves
    default: return false;
    }
}

std::optional<Controller> probe(smbus::Bus &bus, uint8_t addr) {
    if (!bus.present(addr)) return std::nullopt;
    for (uint8_t i = 0; i < 16; i++)          // a plain byte read of 0xA0..0xAF gives 0..15 on these controllers
        if (bus.read(addr, static_cast<uint8_t>(0xA0 + i)) != i) return std::nullopt;
    Controller c{addr};
    for (size_t i = 0; i < kVersionSize; i++) {
        const uint8_t ch = readReg(bus, addr, static_cast<uint16_t>(kVersion + i));
        if (!ch) break;
        c.version.push_back(static_cast<char>(ch));
    }
    const std::string_view v = c.version;
    if (!v.starts_with("AUMA0-E6K5-") && !v.starts_with("AUDA0-E6K5-")) return std::nullopt;          // not one seen here
    std::array<uint8_t, 4> config{};          // the start of the config table: the LED count
    for (size_t i = 0; i < config.size(); i++) config[i] = readReg(bus, addr, static_cast<uint16_t>(kConfig + i));
    bool fourth = false;
    for (const auto &name : kCountInFourth) fourth = fourth || v == name;
    c.leds = fourth ? config[3] : config[2];
    c.colors = kColorsV2;
    if (c.leds <= 0 || c.leds > kMaxLeds) return std::nullopt;
    return c;
}

void paint(smbus::Bus &bus, const Controller &c, const effect::Look &look) {
    const bool rainbow = look.kind == effect::Kind::Rainbow;
    writeReg(bus, c, kMode, rainbow ? kRainbow : kStaticMode);
    writeReg(bus, c, kSpeed, rainbow ? static_cast<uint8_t>(5 - std::clamp(look.speed, 1, 5)) : 0);
    writeReg(bus, c, kDirection, 0);
    writeReg(bus, c, kApply, kApplyNow);
    writeReg(bus, c, kDirect, 0);
    writeReg(bus, c, kApply, kApplyNow);
    for (int i = 0; i < c.leds; i++) {
        const Rgb &color = look.a;
        const auto base = static_cast<uint16_t>(c.colors + 3 * i);
        writeReg(bus, c, base, color.r);
        writeReg(bus, c, static_cast<uint16_t>(base + 1), color.b);
        writeReg(bus, c, static_cast<uint16_t>(base + 2), color.g);
    }
    writeReg(bus, c, kApply, kApplyNow);
}

}  // namespace ene

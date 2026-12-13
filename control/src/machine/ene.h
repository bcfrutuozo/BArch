// The ENE RGB controllers on SMBus (the ASUS TUF RTX 5090 at 0x67, each G.Skill Trident Z5 RGB stick at 0x70-0x77):
// 16-bit registers, selected by writing the register (high byte first) as a word to command 0x00, then a byte written
// to command 0x01 or read from 0x81. Static color: mode 0x8021 = 1, apply (0x80A0 = 1), direct mode off (0x8020 = 0),
// apply, the colors (R, B, G per LED) from the effect register, apply. 0x80A0 = 0xAA would save them to the
// controller's flash: never (writeAllowed). Protocol from OpenRGB's ENESMBusController, checked on this card and these
// sticks (2026-12-12): only the versions seen here are taken, an unknown one is left alone.
#pragma once
#include "effect.h"
#include "smbus.h"

#include <cstdint>
#include <optional>
#include <string>

namespace ene {

inline constexpr uint8_t kGpuAddress = 0x67;
inline constexpr uint8_t kFirstDimm = 0x70, kLastDimm = 0x77;

using Rgb = effect::Rgb;

struct Controller {
    uint8_t addr = 0;
    std::string version;          // e.g. AUMA0-E6K5-1107
    int leds = 0;
    uint16_t colors = 0;          // the effect colors' first register
};

// The rainbow (effect.h) is the controller's own mode 5, in its RAM, at speed 4 (slowest) .. 0; there is no brightness
// register, so it is at full light.
// what writes may go out: static or the rainbow, its speed and the colors' registers only
bool writeAllowed(const Controller &c, uint16_t reg, uint8_t value);

std::optional<Controller> probe(smbus::Bus &bus, uint8_t addr);
void paint(smbus::Bus &bus, const Controller &c, const effect::Look &look);


}  // namespace ene

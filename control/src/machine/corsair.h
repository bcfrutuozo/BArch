// The lights and the bindable buttons of the Corsair Scimitar Elite Wireless SE over USB, without another program:
// through its Slipstream receiver, or its cable.
// The protocol is Corsair's "Bragi", as OpenLinkHub and SignalRGB's plugin document it, checked on this mouse. Only
// commands the mouse forgets exist here (allowed()): the mode, the lighting and buttons endpoints, pings and reads.
// Nothing that writes its memory (brightness, DPI, polling rate, sleep timers, pairing) or firmware.
#pragma once
#include "hid.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

namespace corsair {

inline constexpr uint16_t kVendor = 0x1B1C;
inline constexpr uint16_t kReceiver = 0x2B00;          // Slipstream receiver
inline constexpr uint16_t kWired = 0x2B22;             // the mouse on its cable
inline constexpr uint32_t kUsage = 0xFF420001;         // the collection that takes commands
inline constexpr uint32_t kEventsUsage = 0xFF420002;   // the one that reports buttons and connections

struct Rgb {
    uint8_t r = 0, g = 0, b = 0;
};

// what can be bound: buttons with nothing of their own to type. The names are ckb-next's
struct Button {
    const char *name;
    const char *label;
    uint8_t bit;                  // in the buttons event
};
inline constexpr std::array<Button, 14> kButtons{{
    {"thumb1", "Side 1", 5}, {"thumb2", "Side 2", 6}, {"thumb3", "Side 3", 7}, {"thumb4", "Side 4", 8},
    {"thumb5", "Side 5", 9}, {"thumb6", "Side 6", 10}, {"thumb7", "Side 7", 11}, {"thumb8", "Side 8", 12},
    {"thumb9", "Side 9", 13}, {"thumb10", "Side 10", 14}, {"thumb11", "Side 11", 15}, {"thumb12", "Side 12", 16},
    {"mouse3", "Wheel click", 2}, {"dpiup", "DPI button", 3},
}};
int button(std::string_view name);      // an index of kButtons, -1
inline constexpr uint32_t kSideBits = 0x1FFE0;          // bits 5-16: always ours in software mode
inline constexpr uint32_t kBindableClicks = 1u << 2 | 1u << 3;          // the wheel's and the DPI button: ours while bound

using Report = std::array<uint8_t, hid::kReport>;          // [0] whom (0x08 the receiver or the mouse on its cable, 0x09 the mouse through the receiver), [1] command

bool allowed(const Report &r);
void send(hid::Device &dev, const Report &r);

// the mouse, through whichever way it is plugged in
struct Link {
    std::unique_ptr<hid::Device> dev;
    uint16_t product = 0;
    uint8_t mouse = 0;            // its address; 0: the receiver is there, the mouse is off or asleep
    bool receiver() const { return product == kReceiver; }
};
std::optional<Link> open();       // nothing: neither the cable nor the receiver is plugged in

// the mouse leaves its own profile: the side buttons only report (they give nothing by themselves in this mode),
// the DPI button and the wheel's click too while they are bound (bound: a mask of kButtons' bits), the others click
// its own effect plays only in its own profile: in software mode with the lights untouched it holds white (2026-12-25)
void software(Link &l, uint32_t bound = 0);
void paint(Link &l, Rgb c);
bool inSoftware(Link &l);         // false: it went back to its own profile (woke up, plugged again)
int battery(Link &l);             // percent
int batteryTenths(Link &l);       // as the mouse says it: tenths of a percent, -1 when short
void hardware(Link &l);           // back to its own profile, the receiver too

// the events of the receiver or the cable (with the report number first); nullptr: not plugged in
std::unique_ptr<hid::Listener> listen();
std::optional<uint32_t> buttons(std::span<const uint8_t> event);      // the buttons held, a bit each
bool connection(std::span<const uint8_t> event);                     // the mouse came or went

}  // namespace corsair

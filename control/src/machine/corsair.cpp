#include "corsair.h"

#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

namespace corsair {
namespace {

constexpr uint8_t kReceiverAddress = 0x08;
constexpr uint8_t kSetProperty = 0x01, kGetProperty = 0x02, kClose = 0x05, kWrite = 0x06, kOpen = 0x0D, kPing = 0x12;
constexpr uint8_t kMode = 0x03, kBattery = 0x0F, kPaired = 0x36;
constexpr uint8_t kHardwareMode = 0x01, kSoftwareMode = 0x02;
constexpr uint8_t kLightsHandle = 0, kButtonsHandle = 1;
constexpr uint8_t kLightsEndpoint = 0x01, kButtonsEndpoint = 0x02;
constexpr int kZones = 4;               // logo, side keypad, DPI light, and one more both projects leave alone
constexpr int kButtonSlots = 17;        // a byte each: 1 does what it does by itself, 0 only reports
constexpr uint8_t kEventButtons = 0x02, kEventNotice = 0x01;

Report report(std::initializer_list<uint8_t> head) {
    Report r{};
    std::copy(head.begin(), head.end(), r.begin());
    return r;
}

uint32_t le32(std::span<const uint8_t> b, size_t at) {
    return static_cast<uint32_t>(b[at]) | static_cast<uint32_t>(b[at + 1]) << 8 | static_cast<uint32_t>(b[at + 2]) << 16 |
        static_cast<uint32_t>(b[at + 3]) << 24;
}

// a command and its answer: [0] who answers (the address's low bits), [1] the command, [2] 0 or an error, [3...] the value
std::vector<uint8_t> ask(hid::Device &dev, const Report &r) {
    dev.drain();
    send(dev, r);
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
    while (std::chrono::steady_clock::now() < until) {
        const auto a = dev.read(100);
        if (!a || a->size() < 3 || (*a)[0] != (r[0] & 0x07) || (*a)[1] != r[1]) continue;
        if ((*a)[2] != 0) throw hid::Error("the mouse refused command " + std::to_string(r[1]) + " (error " + std::to_string((*a)[2]) + ")");
        return *a;
    }
    throw hid::Error("the mouse did not answer");
}

// a handle left open by an earlier run (or another program) would refuse to open again
void reopen(Link &l, uint8_t handle, uint8_t endpoint) {
    try {
        ask(*l.dev, report({l.mouse, kClose, 0x01, handle}));
    } catch (const hid::Error &) {          // it was not open
    }
    ask(*l.dev, report({l.mouse, kOpen, handle, endpoint}));
}

void need(const Link &l) {
    if (!l.mouse) throw hid::Error("the mouse is off or asleep");
}

}  // namespace

bool allowed(const Report &r) {
    if (r[0] < 0x08 || r[0] > 0x0F) return false;
    switch (r[1]) {
    case kPing:
    case kGetProperty: return true;
    case kSetProperty: return r[2] == kMode && r[3] == 0 && (r[4] == kHardwareMode || r[4] == kSoftwareMode);
    case kOpen: return (r[2] == kLightsHandle && r[3] == kLightsEndpoint) || (r[2] == kButtonsHandle && r[3] == kButtonsEndpoint);
    case kClose: return r[2] == 0x01 && (r[3] == kLightsHandle || r[3] == kButtonsHandle);
    case kWrite: {
        const uint32_t size = le32(r, 3);
        return (r[2] == kLightsHandle && size == kZones * 3) || (r[2] == kButtonsHandle && size == kButtonSlots);
    }
    default: return false;
    }
}

void send(hid::Device &dev, const Report &r) {
    if (!allowed(r)) throw hid::Error("not an allowed command");
    dev.write(r);
}

int button(std::string_view name) {
    for (size_t i = 0; i < kButtons.size(); i++)
        if (name == kButtons[i].name) return static_cast<int>(i);
    return -1;
}

std::optional<Link> open() {
    // the cable first: plugged in to charge, the mouse talks through it
    for (const uint16_t product : {kWired, kReceiver}) {
        const std::array<uint16_t, 1> products{product};
        const auto found = hid::find(kVendor, products, kUsage);
        if (!found) continue;
        Link l{hid::open(found->path), product, 0};
        if (product == kWired) {
            l.mouse = kReceiverAddress;
            return l;
        }
        // which of the receiver's places the mouse holds: a bit each, while it is awake
        const auto a = ask(*l.dev, report({kReceiverAddress, kGetProperty, kPaired, 0}));
        const uint8_t paired = a.size() > 3 ? a[3] : 0;
        for (uint8_t n = 1; n < 8; n++)
            if (paired >> n & 1) {
                l.mouse = static_cast<uint8_t>(kReceiverAddress | n);
                break;
            }
        return l;
    }
    return std::nullopt;
}

void software(Link &l, uint32_t bound) {
    need(l);
    if (l.receiver()) ask(*l.dev, report({kReceiverAddress, kSetProperty, kMode, 0, kSoftwareMode}));          // or it keeps the events
    ask(*l.dev, report({l.mouse, kSetProperty, kMode, 0, kSoftwareMode}));
    Report keys = report({l.mouse, kWrite, kButtonsHandle, kButtonSlots, 0, 0, 0});
    for (int bit = 0; bit < kButtonSlots; bit++) {
        const bool reports = ((kSideBits | (bound & kBindableClicks)) >> bit & 1) != 0;
        keys[7 + bit] = reports ? 0 : 1;
    }
    reopen(l, kButtonsHandle, kButtonsEndpoint);
    ask(*l.dev, keys);
    ask(*l.dev, report({l.mouse, kClose, 0x01, kButtonsHandle}));
    reopen(l, kLightsHandle, kLightsEndpoint);
}

// every red, every green, every blue
void paint(Link &l, Rgb c) {
    need(l);
    Report r = report({l.mouse, kWrite, kLightsHandle, kZones * 3, 0, 0, 0});
    const std::array<uint8_t, 3> channels{c.r, c.g, c.b};
    for (int ch = 0; ch < 3; ch++) std::fill_n(r.begin() + 7 + ch * kZones, kZones, channels[static_cast<size_t>(ch)]);
    ask(*l.dev, r);
}

bool inSoftware(Link &l) {
    need(l);
    const auto a = ask(*l.dev, report({l.mouse, kGetProperty, kMode, 0}));
    return a.size() > 3 && a[3] == kSoftwareMode;
}

int batteryTenths(Link &l) {
    need(l);
    const auto a = ask(*l.dev, report({l.mouse, kGetProperty, kBattery, 0}));
    return a.size() > 4 ? a[3] | a[4] << 8 : -1;
}

int battery(Link &l) {
    const int t = batteryTenths(l);
    return t < 0 ? -1 : t / 10;
}

void hardware(Link &l) {
    if (l.mouse) {
        try {
            ask(*l.dev, report({l.mouse, kClose, 0x01, kLightsHandle}));
        } catch (const hid::Error &) {
        }
        ask(*l.dev, report({l.mouse, kSetProperty, kMode, 0, kHardwareMode}));
    }
    if (l.receiver()) ask(*l.dev, report({kReceiverAddress, kSetProperty, kMode, 0, kHardwareMode}));
}

std::unique_ptr<hid::Listener> listen() {
    for (const uint16_t product : {kWired, kReceiver}) {
        const std::array<uint16_t, 1> products{product};
        if (const auto found = hid::find(kVendor, products, kEventsUsage)) return hid::listen(found->path);
    }
    return nullptr;
}

// [0] the report number, [1] whose, [2] what
std::optional<uint32_t> buttons(std::span<const uint8_t> e) {
    if (e.size() < 7 || e[2] != kEventButtons) return std::nullopt;
    return le32(e, 3);
}

bool connection(std::span<const uint8_t> e) { return e.size() > 3 && e[2] == kEventNotice && e[3] == kPaired; }

}  // namespace corsair

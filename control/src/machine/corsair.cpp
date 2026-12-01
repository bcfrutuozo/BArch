#include "corsair.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <thread>

namespace corsair {
namespace {

constexpr uint8_t kSet = 0x07, kGet = 0x0E, kStream = 0x7F;
constexpr uint8_t kIdent = 0x01, kSpecial = 0x04, kLighting = 0x05, kMouseColor = 0x22, kKeyColor = 0x28, kKeyInput = 0x40;
constexpr uint8_t kHardware = 0x01, kSoftware = 0x02;
constexpr uint8_t kInHid = 0x80, kInCorsair = 0x40;
constexpr int kKeys = 152, kLeds = 168, kMouseZones = 6, kMouseButtons = 20;
constexpr int kWheelId = 3, kFirstExtraId = 6;          // the mouse's buttons count from 1, its report from 0

void settle() { std::this_thread::sleep_for(std::chrono::milliseconds(30)); }

Report report(std::initializer_list<uint8_t> head) {
    Report r{};
    std::copy(head.begin(), head.end(), r.begin());
    return r;
}

// which events every key or button gives, 30 to a report
template <typename Mode>
void keyInput(hid::Device &dev, int first, int count, Mode mode) {
    for (int k = 0; k < count;) {
        Report r = report({kSet, kKeyInput});
        int pair = 0;
        for (; pair < 30 && k < count; pair++, k++) {
            r[4 + pair * 2] = static_cast<uint8_t>(first + k);
            r[5 + pair * 2] = mode(first + k);
        }
        r[2] = static_cast<uint8_t>(pair);
        send(dev, r);
    }
}

}  // namespace

bool allowed(const Report &r) {
    if (r[0] == kStream) return r[1] >= 1 && r[1] <= 3 && r[2] <= 60;
    if (r[0] == kGet) return r[1] == kIdent;
    if (r[0] != kSet) return false;
    switch (r[1]) {
    case kSpecial: return r[2] == kHardware || r[2] == kSoftware;
    case kLighting: return r[2] == kHardware || r[2] == kSoftware;
    case kMouseColor: return r[2] <= kMouseZones && r[3] == 1;
    case kKeyColor: return r[2] >= 1 && r[2] <= 3;
    case kKeyInput: return r[2] <= 30;
    default: return false;
    }
}

void send(hid::Device &dev, const Report &r) {
    if (!allowed(r)) throw hid::Error("not an allowed command");
    dev.write(r);
}

std::unique_ptr<hid::Device> open(uint16_t product) {
    const std::array<uint16_t, 1> products{product};
    const auto found = hid::find(kVendor, products, kUsage);
    return found ? hid::open(found->path) : nullptr;
}

int button(std::string_view name) {
    for (size_t i = 0; i < kButtons.size(); i++)
        if (name == kButtons[i].name) return static_cast<int>(i);
    return -1;
}

std::unique_ptr<hid::Listener> listenKeys(uint16_t product) {
    const std::array<uint16_t, 1> products{product};
    const auto found = hid::find(kVendor, products, product == kMouse ? kButtonsUsage : kKeysUsage);
    return found ? hid::listen(found->path) : nullptr;
}

// report 3: a bit per key
bool keyDown(std::span<const uint8_t> r, int bit) {
    const size_t at = 1 + static_cast<size_t>(bit) / 8;
    return r.size() > at && r[0] == 0x03 && (r[at] >> (bit % 8) & 1);
}

Info info(hid::Device &dev) {
    const Report ask = report({kGet, kIdent});
    if (!allowed(ask)) throw hid::Error("not an allowed command");
    const auto r = dev.feature(ask);
    if (r.size() < 24 || r[0] != kGet || r[1] != kIdent) throw hid::Error("unexpected answer");
    const auto word = [&](size_t i) { return static_cast<uint16_t>(r[i] | r[i + 1] << 8); };
    char fw[16];
    std::snprintf(fw, sizeof fw, "%x.%02x", r[9], r[8]);
    return {word(12), word(14), fw, r[20], r[23]};
}

void keyboardSoftware(hid::Device &dev) {
    send(dev, report({kSet, kSpecial, kSoftware}));
    settle();
    keyInput(dev, 0, kKeys, [](int k) {
        const bool bindable = std::any_of(kButtons.begin(), kButtons.end(), [k](const Button &b) { return b.product == kKeyboard && b.bit == k; });
        return k == kLightKey || bindable ? kInCorsair : kInHid;
    });
    send(dev, report({kSet, kLighting, kSoftware, 0, 3}));          // commits the input; 3: full brightness
    settle();
}

void keyboardPaint(hid::Device &dev, Rgb c) {
    const std::array<uint8_t, 3> channels{c.r, c.g, c.b};
    for (uint8_t ch = 0; ch < 3; ch++) {
        for (uint8_t n = 0; n < 3; n++) {
            const uint8_t size = n < 2 ? 60 : kLeds - 120;
            Report r = report({kStream, static_cast<uint8_t>(n + 1), size});
            std::fill_n(r.begin() + 4, size, channels[ch]);
            send(dev, r);
        }
        send(dev, report({kSet, kKeyColor, static_cast<uint8_t>(ch + 1), 3, static_cast<uint8_t>(ch == 2 ? 2 : 1)}));
    }
}

// the whole mouse: with only its lights taken, its own effect draws over the color at once
void mouseSoftware(hid::Device &dev, bool wheelBound) {
    send(dev, report({kSet, kSpecial, kSoftware}));
    settle();
    keyInput(dev, 1, kMouseButtons, [wheelBound](int id) { return id >= kFirstExtraId || (id == kWheelId && wheelBound) ? kInCorsair : kInHid; });
    send(dev, report({kSet, kLighting, kSoftware, 0, 1}));
    // as agent/rgb.py: the colors that come too soon after it are lost
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
}

void mousePaint(hid::Device &dev, Rgb c) {
    Report r = report({kSet, kMouseColor, kMouseZones, 1});
    for (int z = 0; z < kMouseZones; z++) {
        r[4 + z * 4] = static_cast<uint8_t>(z + 1);
        r[5 + z * 4] = c.r;
        r[6 + z * 4] = c.g;
        r[7 + z * 4] = c.b;
    }
    send(dev, r);
}

// twice: once is not always enough (ckb-next)
void hardware(hid::Device &dev) {
    for (int i = 0; i < 2; i++) {
        send(dev, report({kSet, kSpecial, kHardware}));
        settle();
    }
    send(dev, report({kSet, kLighting, kHardware}));
    settle();
}

}  // namespace corsair

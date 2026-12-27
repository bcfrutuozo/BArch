#include "nzxt.h"

#include <algorithm>

namespace nzxt {
namespace {

// 0x80 | the bytes after the third; no frames follow; 0x10 a lighting frame; one group: 01, a mask of 144 keys, R G B
constexpr uint8_t kFrame = 0x10, kGroup = 0x01;
constexpr size_t kMask = 18, kGroupSize = 1 + kMask + 3;
constexpr uint8_t kLength = 0x80 | (1 + kGroupSize);

}  // namespace

bool allowed(const Report &r) {
    if (r[0] != kReportId || r[1] != kLength || r[2] != 0 || r[3] != kFrame || r[4] != kGroup) return false;
    return std::all_of(r.begin() + 5 + kMask + 3, r.end(), [](uint8_t b) { return b == 0; });
}

void send(hid::Device &dev, const Report &r) {
    if (!allowed(r)) throw hid::Error("not an allowed command");
    dev.write(r);
}

std::unique_ptr<hid::Device> open() {
    const auto found = hid::find(kVendor, kKeyboards, kUsage);
    return found ? hid::open(found->path, true) : nullptr;
}

bool paint(hid::Device &dev, Rgb c) {
    Report r{kReportId, kLength, 0, kFrame, kGroup};
    std::fill_n(r.begin() + 5, kMask, 0xFF);
    r[5 + kMask] = c.r;
    r[6 + kMask] = c.g;
    r[7 + kMask] = c.b;
    dev.drain();          // what it said that nobody read
    send(dev, r);
    bool heard = false;
    for (int i = 0; i < 4; i++) {
        const auto a = dev.read(150);
        if (!a) break;
        heard = true;
        if (a->size() > 3 && (*a)[1] == 0x81 && (*a)[3] == 0x01) break;          // done: nothing comes after it
    }
    return heard;
}

}  // namespace nzxt

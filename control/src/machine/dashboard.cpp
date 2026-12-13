#include "dashboard.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <string_view>
#include <thread>

namespace dashboard {
namespace {

constexpr uint8_t kReportId = 0x01, kDataId = 0x02;
constexpr uint8_t kMagic1 = 0x6B, kMagic2 = 0x5A;
constexpr size_t kHeader = 9, kChunk = 1023;

constexpr uint8_t kGetId = 0x10, kGetInfo = 0x14, kBacklight = 0x18, kNode = 0x20, kStart = 0x22, kEnd = 0x26;
constexpr uint8_t kHostCpu = 0x30, kTime = 0x36, kMessage = 0x3A, kHostGpu = 0x3C, kMode = 0x50;
constexpr size_t kMessageSize = 55, kDataSize = 32, kModeSize = 19, kTimeSize = 12;

constexpr uint8_t kModeImage = 1, kModeClock = 5, kModeMulti = 27;
constexpr uint8_t kNeutralSlot = 6, kUserSlot = 7, kRefresh = 18, kEmpty = 255;

uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24; }

void put32(std::vector<uint8_t> &v, uint32_t x) {
    for (int i = 0; i < 4; i++) v.push_back(static_cast<uint8_t>(x >> (8 * i)));
}

bool digits(std::string_view s) { return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; }); }

int number(std::string_view s) {
    int n = 0;
    for (char c : s) n = n * 10 + (c - '0');
    return n;
}

// the host messages that only choose units and monitoring pages
bool messageAllowed(std::string_view m) {
    constexpr std::string_view head = "55AA", tail = "5AA5";
    if (m.size() < head.size() + tail.size() || !m.starts_with(head) || !m.ends_with(tail)) return false;
    const auto body = m.substr(head.size(), m.size() - head.size() - tail.size());
    if (body == "SETTEMP0" || body == "SETTEMP1") return true;
    if (body.starts_with("MODESTATUS27_")) {
        const auto n = body.substr(13);
        return n.size() == 1 && digits(n) && number(n) >= 1 && number(n) <= static_cast<int>(kPerPage);
    }
    if (body.starts_with("SCREENSTATUS27_") && body.size() == 15 + 2 + 1 + 3 && body[17] == '_') {
        const auto slot = body.substr(15, 2), item = body.substr(18, 3);
        if (!digits(slot) || !digits(item) || number(slot) >= static_cast<int>(kPerPage * kPages)) return false;
        return number(item) < kItems || number(item) == kEmpty;
    }
    return false;
}

Command message(const std::string &text) {
    std::vector<uint8_t> p(text.begin(), text.end());
    p.resize(kMessageSize);
    return command(kMessage, p);
}

Command mode(uint8_t m, uint8_t refresh, uint8_t count, std::span<const uint8_t> screen) {
    std::vector<uint8_t> p{m, refresh, count};
    p.insert(p.end(), screen.begin(), screen.end());
    p.resize(kModeSize);
    return command(kMode, p);
}

Command oneOf(uint8_t m, int slot) {
    std::array<uint8_t, 16> screen{};
    screen[static_cast<size_t>(slot)] = 1;
    return mode(m, 0, 10, std::span<const uint8_t>(screen).first(10));
}

Command time(bool hours24, int64_t local) {
    std::vector<uint8_t> p;
    put32(p, hours24 ? 1 : 0);
    put32(p, 0);          // a float 0.0: the time zone, already in the local seconds
    put32(p, static_cast<uint32_t>(local));
    return command(kTime, p);
}

std::string twoDigits(size_t n) { return std::string(1, static_cast<char>('0' + n / 10)) + static_cast<char>('0' + n % 10); }
std::string threeDigits(int n) { return std::to_string(n / 100) + std::to_string(n / 10 % 10) + std::to_string(n % 10); }

void pause(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

}  // namespace

Command command(uint8_t cmd, std::span<const uint8_t> params, uint32_t length) {
    if (params.size() > 64 - kHeader) throw hid::Error("parameters too long");
    Command c{kReportId, kMagic1, kMagic2, cmd, 0,
              static_cast<uint8_t>(length), static_cast<uint8_t>(length >> 8), static_cast<uint8_t>(length >> 16), static_cast<uint8_t>(length >> 24)};
    std::copy(params.begin(), params.end(), c.begin() + kHeader);
    return c;
}

Command command(uint8_t cmd, std::span<const uint8_t> params) { return command(cmd, params, static_cast<uint32_t>(params.size())); }

bool allowed(const Command &c) {
    if (c[0] != kReportId || c[1] != kMagic1 || c[2] != kMagic2 || c[4] != 0) return false;
    const uint32_t length = le32(&c[5]);
    const auto params = std::span<const uint8_t>(c).subspan(kHeader);
    const auto zeroFrom = [&](size_t i) { return std::all_of(params.begin() + static_cast<long>(i), params.end(), [](uint8_t b) { return b == 0; }); };
    switch (c[3]) {
    case kGetId:
    case kGetInfo: return length == 4 && zeroFrom(0);
    case kBacklight: return length == 4 && le32(params.data()) <= 100 && zeroFrom(4);
    case kTime: return length == kTimeSize && le32(params.data()) <= 1 && zeroFrom(kTimeSize);
    case kHostCpu:
    case kHostGpu: return length == kDataSize && zeroFrom(kDataSize);
    case kMessage: {
        if (length != kMessageSize) return false;
        const char *text = reinterpret_cast<const char *>(params.data());
        const size_t n = strnlen(text, kMessageSize);
        return zeroFrom(n) && messageAllowed(std::string_view(text, n));
    }
    case kMode: {
        const uint8_t m = params[0];
        return length == kModeSize && (m == 0 || m == kModeImage || m == 2 || m == kModeClock || m == 7 || m == kModeMulti) && zeroFrom(kModeSize);
    }
    case kNode: {          // the size, then the user's video's name: no other file
        const std::string_view name = kVideo;
        const auto size = le32(params.data());
        return length == 4 + name.size() && size > 0 && size <= kMaxFile &&
               std::equal(name.begin(), name.end(), params.begin() + 4) && zeroFrom(4 + name.size());
    }
    case kStart: return length > 0 && length <= kMaxFile && zeroFrom(0);
    case kEnd: return length == 0 && zeroFrom(0);
    default: return false;          // saving or deleting files, resetting the screen, anything else
    }
}

std::vector<Command> brightness(int percent) {
    std::vector<uint8_t> p;
    put32(p, static_cast<uint32_t>(std::clamp(percent, 0, 100)));
    return {command(kBacklight, p)};
}

std::vector<Command> clock(int style, bool hours24, int64_t local) {
    return {time(hours24, local), oneOf(kModeClock, std::clamp(style, 0, 9))};
}

std::vector<Command> clockTime(bool hours24, int64_t local) { return {time(hours24, local)}; }

std::vector<Command> animation(int slot) { return {oneOf(kModeImage, std::clamp(slot, 0, 5))}; }

std::vector<Command> media() { return {oneOf(kModeImage, kUserSlot)}; }

// pages of up to six items each, all in one style; the screen turns them every few seconds
std::vector<Command> monitor(int style, std::span<const uint8_t> items) {
    std::vector<uint8_t> list;
    for (uint8_t i : items)
        if (i < kItems && list.size() < kPerPage * kPages) list.push_back(i);
    if (list.empty()) list.push_back(CpuTemp);
    const size_t perPage = std::min(kPerPage, list.size());
    const size_t pages = (list.size() + perPage - 1) / perPage;
    std::vector<Command> out{message("55AASETTEMP05AA5"), message("55AAMODESTATUS27_" + std::to_string(perPage) + "5AA5")};
    for (size_t p = 0; p < pages; p++)
        for (size_t k = 0; k < perPage; k++) {
            const size_t i = p * perPage + k;
            const int item = i < list.size() ? list[i] : kEmpty;
            out.push_back(message("55AASCREENSTATUS27_" + twoDigits(p * kPerPage + k) + "_" + threeDigits(item) + "5AA5"));
        }
    std::array<uint8_t, kPages> screen{};
    for (size_t p = 0; p < pages; p++) screen[p] = static_cast<uint8_t>(std::clamp(style, 1, 3));
    out.push_back(mode(kModeMulti, kRefresh, static_cast<uint8_t>(kPages), screen));
    return out;
}

std::vector<Command> feed(const Usage &u) {
    std::vector<uint8_t> gpu(kDataSize);
    const int values[4] = {u.cpu, u.gpu, u.ram, u.fps};
    for (int i = 0; i < 4; i++) {          // items 21..24, after 16..20 the screen reads itself
        const int v = std::clamp(values[i], 0, 0xFFFF);
        gpu[static_cast<size_t>(10 + 2 * i)] = static_cast<uint8_t>(v);
        gpu[static_cast<size_t>(11 + 2 * i)] = static_cast<uint8_t>(v >> 8);
    }
    return {command(kHostCpu, std::vector<uint8_t>(kDataSize)), command(kHostGpu, gpu)};
}

std::unique_ptr<hid::Features> open() {
    const std::array<uint16_t, 1> ids{kScreen};
    const auto found = hid::find(kVendor, ids, kUsage);
    return found ? hid::features(found->path) : nullptr;
}

void send(hid::Features &dev, const std::vector<Command> &commands) {
    for (const auto &c : commands) {
        if (!allowed(c)) throw hid::Error("not an allowed command");
        dev.output(c);
    }
}

Info info(hid::Features &dev) {
    send(dev, {command(kGetInfo, std::vector<uint8_t>(4))});
    for (int i = 0; i < 10; i++) {
        const auto r = dev.input(kReportId, 64);
        if (r.size() >= 24 && r[0] == kMagic1 && r[1] == kMagic2 && r[2] == kGetInfo + 1)
            return {le32(&r[8]), le32(&r[12]), le32(&r[16]), le32(&r[20])};
    }
    throw hid::Error("the screen did not answer");
}

void upload(hid::Features &dev, std::span<const uint8_t> mp4) {
    if (mp4.empty() || mp4.size() > kMaxFile) throw hid::Error("the video is empty or too large for the screen");
    const auto size = static_cast<uint32_t>(mp4.size());
    std::vector<uint8_t> node;
    put32(node, size);
    node.insert(node.end(), kVideo, kVideo + std::strlen(kVideo));
    send(dev, {oneOf(kModeImage, kNeutralSlot)});          // nothing of the slot on screen while it is written
    pause(500);
    send(dev, {command(kNode, node), command(kStart, {}, size)});
    std::array<uint8_t, kChunk + 1> chunk{};
    for (size_t at = 0; at < mp4.size(); at += kChunk) {
        chunk.fill(0);
        chunk[0] = kDataId;
        const size_t n = std::min(kChunk, mp4.size() - at);
        std::copy_n(mp4.begin() + static_cast<long>(at), n, chunk.begin() + 1);
        dev.write(chunk);
    }
    send(dev, {command(kEnd, {}, 0)});
    pause(1000);
    send(dev, media());
}

}  // namespace dashboard

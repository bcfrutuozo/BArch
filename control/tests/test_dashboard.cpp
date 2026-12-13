// The board's screen: what goes out, in which order, and what never may (files saved or deleted, resets, firmware).
#include "dashboard.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(x) \
    do { if (!(x)) { failures++; std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)

struct Fake : hid::Features {
    std::vector<std::vector<uint8_t>> out, written;
    void set(std::span<const uint8_t>) override {}
    std::vector<uint8_t> get(uint8_t, size_t) override { return {}; }
    void output(std::span<const uint8_t> r) override { out.emplace_back(r.begin(), r.end()); }
    void write(std::span<const uint8_t> r) override { written.emplace_back(r.begin(), r.end()); }
};

static std::string text(const dashboard::Command &c) { return std::string(reinterpret_cast<const char *>(&c[9]), strnlen(reinterpret_cast<const char *>(&c[9]), 55)); }

static dashboard::Command raw(uint8_t cmd, std::vector<uint8_t> params, uint32_t length) { return dashboard::command(cmd, params, length); }

static dashboard::Command msg(const char *t) {
    std::vector<uint8_t> p(t, t + std::strlen(t));
    p.resize(55);
    return dashboard::command(0x3A, p);
}

int main() {
    {   // the header: report 1, the magic, the command, its length
        const auto c = dashboard::brightness(30)[0];
        CHECK(c[0] == 0x01 && c[1] == 0x6B && c[2] == 0x5A && c[3] == 0x18 && c[4] == 0 && c[5] == 4 && c[9] == 30);
        CHECK(dashboard::allowed(c));
        CHECK(dashboard::brightness(250)[0][9] == 100);
    }
    {   // monitoring: units, items per page, each slot, then the mode (as checked on the board)
        const std::vector<uint8_t> items{0, 1, 7, 21, 22, 23};
        const auto m = dashboard::monitor(1, items);
        CHECK(m.size() == 2 + 6 + 1);
        CHECK(text(m[0]) == "55AASETTEMP05AA5" && text(m[1]) == "55AAMODESTATUS27_65AA5");
        CHECK(text(m[2]) == "55AASCREENSTATUS27_00_0005AA5" && text(m[4]) == "55AASCREENSTATUS27_02_0075AA5");
        CHECK(text(m[7]) == "55AASCREENSTATUS27_05_0235AA5");
        const auto &mode = m.back();
        CHECK(mode[3] == 0x50 && mode[5] == 19 && mode[9] == 27 && mode[10] == 18 && mode[11] == 5 && mode[12] == 1 && mode[13] == 0);
        for (const auto &c : m) CHECK(dashboard::allowed(c));
    }
    {   // eight items: two pages of six, the last four slots empty
        const std::vector<uint8_t> items{0, 1, 2, 3, 4, 5, 6, 7};
        const auto m = dashboard::monitor(2, items);
        CHECK(m.size() == 2 + 12 + 1 && text(m[13]) == "55AASCREENSTATUS27_11_2555AA5");
        CHECK(m.back()[12] == 2 && m.back()[13] == 2 && m.back()[14] == 0);
    }
    {   // the data: CPU, GPU, RAM and FPS at items 21..24 of the second report
        const auto f = dashboard::feed({12, 34, 56, 144});
        CHECK(f.size() == 2 && f[0][3] == 0x30 && f[1][3] == 0x3C && f[1][5] == 32);
        CHECK(f[1][9 + 10] == 12 && f[1][9 + 12] == 34 && f[1][9 + 14] == 56 && f[1][9 + 16] == 144);
    }
    {   // the clock: the time, then clock style 3
        const auto c = dashboard::clock(3, true, 1000);
        CHECK(c.size() == 2 && c[0][3] == 0x36 && c[0][9] == 1 && c[0][17] == 0xE8 && c[0][18] == 0x03);
        CHECK(c[1][9] == 5 && c[1][11] == 10 && c[1][12 + 3] == 1);
    }
    {   // a video: the neutral slot, node, start, 1023-byte pieces, end, then the user's slot
        Fake f;
        std::vector<uint8_t> mp4(3000, 0xAB);
        dashboard::upload(f, mp4);
        CHECK(f.out.size() == 5);
        CHECK(f.out[0][3] == 0x50 && f.out[0][12 + 6] == 1);
        CHECK(f.out[1][3] == 0x20 && f.out[1][9] == 0xB8 && f.out[1][10] == 0x0B && std::memcmp(&f.out[1][13], "M1-S7-V-R0.mp4", 14) == 0);
        CHECK(f.out[2][3] == 0x22 && f.out[2][5] == 0xB8 && f.out[2][6] == 0x0B);
        CHECK(f.out[3][3] == 0x26 && f.out[4][12 + 7] == 1);
        CHECK(f.written.size() == 3 && f.written[0].size() == 1024 && f.written[0][0] == 0x02 && f.written[2][1 + 3000 - 2046 - 1] == 0xAB && f.written[2][1 + 3000 - 2046] == 0);
    }
    // save or delete a file, reset the screen, another file name (its settings, its firmware), the factory tests,
    // rescue, sync, a brightness over 100: refused
    std::vector<uint8_t> node{0x10, 0, 0, 0};
    const auto named = [&](const char *name) {
        auto p = node;
        p.insert(p.end(), name, name + std::strlen(name));
        return raw(0x20, p, static_cast<uint32_t>(p.size()));
    };
    for (const auto &bad : {raw(0x28, {}, 0), raw(0x2A, {'M', '1'}, 2), raw(0x1C, {1, 0, 0, 0}, 4), named("conprog.bin"), named("HMI_FW_Setting.ini"),
                            named("HMI_FW_Mode.ini"), named("M1-S7-O-R0.png"), raw(0x50, {3}, 19), raw(0x50, {4}, 19), raw(0x50, {23}, 19),
                            msg("55AAMRESCUE5AA5"), msg("55AASETSYNCMODE015AA5"), msg("55AAMODESTATUS27_75AA5"), msg("55AASCREENSTATUS27_30_0005AA5"),
                            msg("55AASCREENSTATUS27_00_0305AA5"), raw(0x18, {101}, 4), raw(0x22, {}, 7 * 1024 * 1024), raw(0x40, {}, 42)}) {
        CHECK(!dashboard::allowed(bad));
        Fake f;
        bool threw = false;
        try { dashboard::send(f, {bad}); } catch (const hid::Error &) { threw = true; }
        CHECK(threw && f.out.empty());
    }
    CHECK(dashboard::allowed(named("M1-S7-V-R0.mp4")));
    std::printf("%s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}

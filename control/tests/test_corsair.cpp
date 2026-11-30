// The Corsair lights: what goes out, and what never may.
#include "corsair.h"

#include <cstdio>
#include <deque>
#include <set>
#include <vector>

static int failures = 0;
#define CHECK(x) \
    do { if (!(x)) { failures++; std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)

struct Fake : hid::Device {
    std::vector<corsair::Report> sent;
    std::deque<std::vector<uint8_t>> replies;
    void write(std::span<const uint8_t, hid::kReport> r) override {
        corsair::Report c;
        std::copy(r.begin(), r.end(), c.begin());
        sent.push_back(c);
    }
    std::optional<std::vector<uint8_t>> read(int) override {
        if (replies.empty()) return std::nullopt;
        auto b = replies.front();
        replies.pop_front();
        return b;
    }
    void drain() override {}
    std::vector<uint8_t> feature(std::span<const uint8_t, hid::kReport> r) override {
        write(r);
        return replies.front();
    }
};

static corsair::Report rep(std::initializer_list<uint8_t> h) {
    corsair::Report r{};
    std::copy(h.begin(), h.end(), r.begin());
    return r;
}

int main() {
    // reset, poll rate, mouse memory, profile and file writes, firmware: refused, nothing sent
    for (const auto &bad : {rep({0x07, 0x02, 1}), rep({0x07, 0x0A, 0, 0, 1}), rep({0x07, 0x13, 0x10, 1}), rep({0x07, 0x14, 1}), rep({0x07, 0x16, 1}),
                            rep({0x07, 0x17, 5}), rep({0x07, 0x17, 8}), rep({0x07, 0x0C, 1}), rep({0x0E, 0x13}), rep({0x07, 0x05, 8}), rep({0x07, 0x04, 3}), rep({0x7F, 4, 60}), rep({})}) {
        Fake f;
        bool threw = false;
        try { corsair::send(f, bad); } catch (const hid::Error &) { threw = true; }
        CHECK(threw && f.sent.empty());
    }
    {   // the keyboard: every key mapped once, HID kept on, committed
        Fake f;
        corsair::keyboardSoftware(f);
        CHECK(f.sent.front() == rep({0x07, 0x04, 0x02}));
        CHECK(f.sent.back() == rep({0x07, 0x05, 0x02, 0, 3}));
        std::multiset<int> keys;
        for (const auto &r : f.sent)
            if (r[1] == 0x40)
                for (int i = 0; i < r[2]; i++) {
                    keys.insert(r[4 + i * 2]);
                    CHECK(r[5 + i * 2] == (r[4 + i * 2] == 71 ? 0x40 : 0x80));          // only the light key tells software
                }
        CHECK(keys.size() == 152 && std::set<int>(keys.begin(), keys.end()).size() == 152);
    }
    {   // the light key, and only it
        std::vector<uint8_t> r(64);
        r[0] = 3;
        CHECK(!corsair::lightKeyDown(r));
        r[9] = 0x80;
        CHECK(corsair::lightKeyDown(r));
        r[0] = 1;
        CHECK(!corsair::lightKeyDown(r));
        r[0] = 3;
        r[9] = 0x7F;
        CHECK(!corsair::lightKeyDown(r) && !corsair::lightKeyDown(std::span<const uint8_t>(r).first(5)));
    }
    {   // its colors: three streams and a submit per channel
        Fake f;
        corsair::keyboardPaint(f, {1, 2, 3});
        CHECK(f.sent.size() == 12);
        CHECK(f.sent[0][0] == 0x7F && f.sent[0][1] == 1 && f.sent[0][2] == 60 && f.sent[0][4] == 1 && f.sent[0][63] == 1);
        CHECK(f.sent[2][2] == 48 && f.sent[2][51] == 1 && f.sent[2][52] == 0);
        CHECK(f.sent[3] == rep({0x07, 0x28, 1, 3, 1}) && f.sent[7] == rep({0x07, 0x28, 2, 3, 1}) && f.sent[11] == rep({0x07, 0x28, 3, 3, 2}));
        CHECK(f.sent[4][4] == 2 && f.sent[8][4] == 3);
    }
    {   // the mouse: every button given HID events, then the lights
        Fake f;
        corsair::mouseSoftware(f);
        CHECK(f.sent.size() == 3 && f.sent[0] == rep({0x07, 0x04, 0x02}) && f.sent[2] == rep({0x07, 0x05, 0x02, 0, 1}));
        CHECK(f.sent[1][1] == 0x40 && f.sent[1][2] == 20);
        for (int i = 0; i < 20; i++) CHECK(f.sent[1][4 + i * 2] == i + 1 && f.sent[1][5 + i * 2] == 0x80);
        corsair::mousePaint(f, {9, 8, 7});
        const auto &p = f.sent[3];
        CHECK(p[1] == 0x22 && p[2] == 6 && p[4] == 1 && p[5] == 9 && p[24] == 6 && p[27] == 7);
    }
    {   // back to hardware
        Fake f;
        corsair::hardware(f);
        CHECK(f.sent.size() == 3 && f.sent[0] == rep({0x07, 0x04, 0x01}) && f.sent[1] == f.sent[0] && f.sent[2] == rep({0x07, 0x05, 0x01}));
    }
    {   // identification
        Fake f;
        std::vector<uint8_t> id(64);
        id[0] = 0x0E; id[1] = 0x01; id[8] = 0x24; id[9] = 0x03; id[12] = 0x1C; id[13] = 0x1B; id[14] = 0x2D; id[15] = 0x1B; id[20] = 0xC0; id[23] = 2;
        f.replies = {id};
        const auto i = corsair::info(f);
        CHECK(i.vendor == 0x1B1C && i.product == 0x1B2D && i.firmware == "3.24" && i.type == 0xC0 && i.layout == 2);
        CHECK(f.sent.size() == 1 && f.sent[0] == rep({0x0E, 0x01}));
    }
    std::printf("%s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}

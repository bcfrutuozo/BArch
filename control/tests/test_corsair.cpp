// The Corsair mouse's lights and bindable buttons: what goes out, and what never may.
#include "corsair.h"

#include <cstdio>
#include <deque>
#include <set>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(x) \
    do { if (!(x)) { failures++; std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)

// answers as the mouse did through its receiver: [0] who, [1] the command, [2] 0, [3...] the value
struct Fake : hid::Device {
    std::vector<corsair::Report> sent;
    std::deque<std::vector<uint8_t>> replies;
    uint8_t paired = 0x02, mode = 0x02;
    uint8_t refuse = 0;          // a command answered with an error
    void write(std::span<const uint8_t, hid::kReport> r) override {
        corsair::Report c;
        std::copy(r.begin(), r.end(), c.begin());
        sent.push_back(c);
        std::vector<uint8_t> a(64);
        a[0] = c[0] & 0x07;
        a[1] = c[1];
        a[2] = c[1] == refuse ? 3 : 0;
        if (c[1] == 0x02 && c[2] == 0x36) a[3] = paired;
        if (c[1] == 0x02 && c[2] == 0x03) a[3] = mode;
        if (c[1] == 0x02 && c[2] == 0x0F) { a[3] = 0xE8; a[4] = 0x03; }
        replies.push_back(a);
    }
    std::optional<std::vector<uint8_t>> read(int) override {
        if (replies.empty()) return std::nullopt;
        auto b = replies.front();
        replies.pop_front();
        return b;
    }
    void drain() override { replies.clear(); }
    std::vector<uint8_t> feature(std::span<const uint8_t, hid::kReport>) override { return {}; }
};

static corsair::Report rep(std::initializer_list<uint8_t> h) {
    corsair::Report r{};
    std::copy(h.begin(), h.end(), r.begin());
    return r;
}

static corsair::Link link(Fake *&f, uint8_t mouse = 0x09) {
    auto dev = std::make_unique<Fake>();
    f = dev.get();
    return corsair::Link{std::move(dev), corsair::kReceiver, mouse};
}

int main() {
    // brightness, angle snapping, polling rate, DPI, lift height, sleep timers, the receiver's reset, the sleep mode,
    // other handles and endpoints, odd sizes, other addresses: refused, nothing sent
    for (const auto &bad : {rep({0x09, 0x01, 0x02, 0, 0xE8, 0x03}), rep({0x09, 0x01, 0x07, 0, 1}), rep({0x09, 0x01, 0x01, 0, 1}),
                            rep({0x09, 0x01, 0x21, 0, 0x20}), rep({0x09, 0x01, 0x06, 0, 1}), rep({0x09, 0x01, 0x0D, 0, 1}),
                            rep({0x08, 0x17}), rep({0x09, 0x01, 0x03, 0, 0x04}), rep({0x09, 0x0D, 0x02, 0x01}),
                            rep({0x09, 0x0D, 0x00, 0x02}), rep({0x09, 0x06, 0x00, 13}), rep({0x09, 0x06, 0x01, 12}),
                            rep({0x09, 0x06, 0x02, 12}), rep({0x09, 0x07, 0x00}), rep({0x00, 0x12}), rep({0x10, 0x12}), rep({})}) {
        Fake f;
        bool threw = false;
        try { corsair::send(f, bad); } catch (const hid::Error &) { threw = true; }
        CHECK(threw && f.sent.empty());
    }
    {   // into software mode: the receiver, the mouse, the buttons (left, right, the rest but the side ones act), the lights
        Fake *f;
        auto l = link(f);
        corsair::software(l);
        CHECK(f->sent[0] == rep({0x08, 0x01, 0x03, 0, 0x02}));
        CHECK(f->sent[1] == rep({0x09, 0x01, 0x03, 0, 0x02}));
        CHECK(f->sent[2] == rep({0x09, 0x05, 0x01, 0x01}) && f->sent[3] == rep({0x09, 0x0D, 0x01, 0x02}));
        const auto &keys = f->sent[4];
        CHECK(keys[1] == 0x06 && keys[2] == 0x01 && keys[3] == 17 && keys[4] == 0);
        for (int bit = 0; bit < 17; bit++) CHECK(keys[7 + bit] == (bit >= 5 ? 0 : 1));
        CHECK(keys[24] == 0);
        CHECK(f->sent[5] == rep({0x09, 0x05, 0x01, 0x01}));
        CHECK(f->sent[6] == rep({0x09, 0x05, 0x01, 0x00}) && f->sent[7] == rep({0x09, 0x0D, 0x00, 0x01}) && f->sent.size() == 8);
    }
    {   // the wheel's click and the DPI button, bound: they report; left and right never do
        Fake *f;
        auto l = link(f);
        corsair::software(l, 0xFFFFFFFF);
        const auto &keys = f->sent[4];
        CHECK(keys[7] == 1 && keys[8] == 1 && keys[9] == 0 && keys[10] == 0 && keys[11] == 1);
    }
    {   // a refused command stops it
        Fake *f;
        auto l = link(f);
        f->refuse = 0x01;
        bool threw = false;
        try { corsair::software(l); } catch (const hid::Error &) { threw = true; }
        CHECK(threw && f->sent.size() == 1);
    }
    {   // on its cable: no receiver to tell
        Fake *f;
        auto l = link(f, 0x08);
        l.product = corsair::kWired;
        corsair::software(l);
        CHECK(f->sent[0] == rep({0x08, 0x01, 0x03, 0, 0x02}) && f->sent[1][1] == 0x05);
    }
    {   // its colors: four zones, every red, every green, every blue
        Fake *f;
        auto l = link(f);
        corsair::paint(l, {9, 8, 7});
        CHECK(f->sent.size() == 1 && f->sent[0] == rep({0x09, 0x06, 0x00, 12, 0, 0, 0, 9, 9, 9, 9, 8, 8, 8, 8, 7, 7, 7, 7}));
    }
    {   // asleep: nothing is sent
        Fake *f;
        auto l = link(f, 0);
        bool threw = false;
        try { corsair::paint(l, {1, 2, 3}); } catch (const hid::Error &) { threw = true; }
        CHECK(threw && f->sent.empty());
    }
    {   // still ours? the battery
        Fake *f;
        auto l = link(f);
        CHECK(corsair::inSoftware(l));
        f->mode = 0x01;
        CHECK(!corsair::inSoftware(l));
        CHECK(corsair::battery(l) == 100);
        CHECK(f->sent[0] == rep({0x09, 0x02, 0x03, 0}) && f->sent[2] == rep({0x09, 0x02, 0x0F, 0}));
    }
    {   // back to its own profile, the receiver too
        Fake *f;
        auto l = link(f);
        corsair::hardware(l);
        CHECK(f->sent.size() == 3 && f->sent[0] == rep({0x09, 0x05, 0x01, 0x00}) && f->sent[1] == rep({0x09, 0x01, 0x03, 0, 0x01}) &&
              f->sent[2] == rep({0x08, 0x01, 0x03, 0, 0x01}));
    }
    {   // the events, the report number first: the buttons held, and the mouse coming and going
        std::vector<uint8_t> e(65);
        e[1] = 1;
        e[2] = 0x02;
        e[3] = 0x20;          // side 1
        e[5] = 0x01;          // side 12
        const auto b = corsair::buttons(e);
        CHECK(b && *b == (1u << 5 | 1u << 16));
        CHECK(!corsair::connection(e));
        e[2] = 0x01;
        e[3] = 0x36;
        CHECK(!corsair::buttons(e) && corsair::connection(e));
        CHECK(!corsair::buttons(std::span<const uint8_t>(e).first(5)));
    }
    {   // the bindable buttons: all different, the side ones always reporting
        std::set<int> bits;
        std::set<std::string> names;
        for (const auto &b : corsair::kButtons) {
            bits.insert(b.bit);
            names.insert(b.name);
            CHECK(((corsair::kSideBits | corsair::kBindableClicks) >> b.bit & 1) == 1);
        }
        CHECK(bits.size() == corsair::kButtons.size() && names.size() == corsair::kButtons.size());
        CHECK(corsair::button("thumb12") == 11 && corsair::button("dpiup") == 13 && corsair::button("mouse1") == -1 && corsair::button("g1") == -1);
    }
    std::printf("%s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}

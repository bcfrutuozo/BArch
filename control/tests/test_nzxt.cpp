// The NZXT keyboard's lights: what goes out, and what never may.
#include "nzxt.h"

#include <cstdio>
#include <vector>

static int failures = 0;
#define CHECK(x) \
    do { if (!(x)) { failures++; std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)

struct Fake : hid::Device {
    std::vector<nzxt::Report> sent;
    int drained = 0, reads = 0;
    std::vector<std::vector<uint8_t>> says;          // what it answers, in turn
    void write(std::span<const uint8_t, hid::kReport> r) override {
        nzxt::Report c;
        std::copy(r.begin(), r.end(), c.begin());
        sent.push_back(c);
    }
    std::optional<std::vector<uint8_t>> read(int) override {
        reads++;
        if (says.empty()) return std::nullopt;
        auto a = says.front();
        says.erase(says.begin());
        return a;
    }
    void drain() override { drained++; }
    std::vector<uint8_t> feature(std::span<const uint8_t, hid::kReport>) override { return {}; }
};

static nzxt::Report rep(std::initializer_list<uint8_t> h) {
    nzxt::Report r{};
    std::copy(h.begin(), h.end(), r.begin());
    return r;
}

int main() {
    // the lighting slots' commands (solid, base off, reactive), brightness, the unknown ones of the plugin's start,
    // a frame of two groups, another report: refused, nothing sent
    for (const auto &bad : {rep({0x43, 0x83, 0, 0x30, 0}), rep({0x43, 0x82, 0, 0x32, 0}), rep({0x43, 0x82, 0, 0x37, 0}), rep({0x43, 0x82, 0, 0x41, 0x64}),
                            rep({0x43, 0x81, 0, 0x84}), rep({0x43, 0x81, 0, 0x86}), rep({0x43, 0xAD, 0, 0x10, 0x01}), rep({0x43, 0x97, 1, 0x10, 0x01}),
                            rep({0x42, 0x97, 0, 0x10, 0x01}), rep({})}) {
        Fake f;
        bool threw = false;
        try { nzxt::send(f, bad); } catch (const hid::Error &) { threw = true; }
        CHECK(threw && f.sent.empty());
    }
    {   // a trailing byte after the color makes it another command
        nzxt::Report r = rep({0x43, 0x97, 0, 0x10, 0x01});
        r[30] = 1;
        CHECK(!nzxt::allowed(r));
    }
    {   // every key in one color: the frame the keyboard took
        Fake f;
        CHECK(!nzxt::paint(f, {1, 2, 3}));          // it says nothing: stuck
        CHECK(f.sent.size() == 1 && f.drained == 1);
        const auto &r = f.sent[0];
        CHECK(r[0] == 0x43 && r[1] == 0x97 && r[2] == 0 && r[3] == 0x10 && r[4] == 0x01);
        for (int i = 5; i < 23; i++) CHECK(r[i] == 0xFF);
        CHECK(r[23] == 1 && r[24] == 2 && r[25] == 3 && r[26] == 0 && r[63] == 0);
    }
    {   // the echo and the "done" are both taken, and nothing is waited for after them
        Fake f;
        f.says = {{0x43, 0xE5, 0, 0x10, 1}, {0x43, 0x81, 0, 1, 1}, {0x43, 0, 0, 0}};
        CHECK(nzxt::paint(f, {1, 2, 3}) && f.reads == 2);
    }
    std::printf("%s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}

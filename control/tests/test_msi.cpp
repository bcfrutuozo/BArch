// The MSI board's and fan hub's lights: what goes out, and what never may (a save above all).
#include "msi.h"

#include <cstdio>
#include <vector>

static int failures = 0;
#define CHECK(x) \
    do { if (!(x)) { failures++; std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)

struct Fake : hid::Features {
    std::vector<uint8_t> setup;          // what the board answers to a 0x50 read
    std::vector<std::vector<uint8_t>> sent;
    void set(std::span<const uint8_t> r) override { sent.emplace_back(r.begin(), r.end()); }
    std::vector<uint8_t> get(uint8_t id, size_t size) override {
        std::vector<uint8_t> out(setup);
        out.resize(size);
        out[0] = id;
        return out;
    }
};

// the Godlike's answer (2026-12-12): MSI Center's color wave on JARGB1-3 and JAF (30 LEDs), and rows with no LEDs
static std::vector<uint8_t> godlike() {
    std::vector<uint8_t> r(761);
    r[0] = 0x50;
    const uint8_t row[16] = {0x01, 0xFF, 0, 0, 0, 0xFF, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0x03, 0x95, 0x1E};
    for (const size_t i : {0, 1, 2, 3, 4, 5, 6, 9, 17}) {
        std::copy(row, row + 16, r.begin() + static_cast<long>(1 + 16 * i));
        if (i > 3) r[16 + 16 * i] = 0;
    }
    return r;
}

static msi::HubReport hub(std::initializer_list<uint8_t> b) {
    msi::HubReport r{};
    std::copy(b.begin(), b.end(), r.begin());
    return r;
}

int main() {
    {   // the board: every row in use turns static in the color, LED counts and the flags' top bit kept, never saved
        Fake f;
        f.setup = godlike();
        msi::paintBoard(f, {1, 2, 3});
        CHECK(f.sent.size() == 1);
        const auto &r = f.sent[0];
        CHECK(r.size() == msi::kSetup && r[0] == 0x50 && r[msi::kSave] == 0);
        for (const size_t i : {0, 1, 2, 3, 4, 5, 6, 9, 17}) {
            const uint8_t *row = r.data() + 1 + 16 * i;
            CHECK(row[0] == 0x02);
            for (int k = 0; k < 4; k++) CHECK(row[1 + 3 * k] == 1 && row[2 + 3 * k] == 2 && row[3 + 3 * k] == 3);
            CHECK(row[13] == 0 && row[14] == (0x80 | 0x20 | 5 << 2));
            CHECK(row[15] == (i < 4 ? 0x1E : 0));
        }
        for (const size_t i : {7, 8, 10, 11, 16}) CHECK(r[1 + 16 * i] == 0 && r[16 + 16 * i] == 0);          // not in use: left alone
    }
    {   // a save, another report, an effect, a short report: refused
        auto ok = msi::boardStatic(godlike(), {9, 9, 9});
        CHECK(msi::boardAllowed(ok));
        auto save = ok;
        save[msi::kSave] = 1;
        CHECK(!msi::boardAllowed(save));
        auto other = ok;
        other[0] = 0x51;
        CHECK(!msi::boardAllowed(other));
        auto wave = ok;
        wave[1] = 0x01;
        CHECK(!msi::boardAllowed(wave));
        auto direct = ok;
        direct[1] = 0x09;
        CHECK(!msi::boardAllowed(direct));
        CHECK(!msi::boardAllowed(std::span<const uint8_t>(ok).first(100)));
    }
    {   // the board's answer is not the setup report: nothing to build from
        bool threw = false;
        try { msi::boardStatic(std::vector<uint8_t>{0x52, 1, 2}, {1, 2, 3}); } catch (const hid::Error &) { threw = true; }
        CHECK(threw);
    }
    {   // the hub: its lights taken from the board's header, the fans' speed given to it, the color, static, the frame
        Fake f;
        msi::paintHub(f, {10, 20, 30}, true);
        CHECK(f.sent.size() == 5);
        const std::vector<std::vector<uint8_t>> want = {
            {0x09, 0x01, 0x00, 0x61, 0x00},
            {0x09, 0x01, 0x00, 0x62, 0xFF},
            {0x09, 0x03, 0xFF, 10, 20, 30, 10, 20, 30, 10, 20, 30, 10, 20, 30},
            {0x09, 0x01, 0xFF, 0x01, 0x04, 0x00, 0x0A, 0x01},
            {0x09, 0x01, 0x00, 0x63}};
        for (size_t i = 0; i < want.size() && i < f.sent.size(); i++) {
            CHECK(f.sent[i].size() == 32);
            for (size_t k = 0; k < 32; k++) CHECK(f.sent[i][k] == (k < want[i].size() ? want[i][k] : 0));
        }
    }
    {   // without the fans: four reports; white is dimmed as MSI does
        const auto r = msi::hubStatic({255, 255, 255}, false);
        CHECK(r.size() == 4 && r[2][6] == 0x07);
        CHECK(msi::hubStatic({255, 0, 0}, false)[2][6] == 0x0A);
    }
    // the save, the fans' own speed, the hub's lights back to the board, the fans' speed back to the hub, a region,
    // a read, another report id, a trailing byte: refused, nothing sent
    for (const auto &bad : {hub({0x09, 0x08}), hub({0x09, 0x02, 0x0F, 50, 50, 50, 50}), hub({0x09, 0x01, 0x00, 0x61, 0x01}),
                            hub({0x09, 0x01, 0x00, 0x62, 0xF0}), hub({0x09, 0x09, 0xFF, 0xFF, 0xFF}), hub({0x09, 0x05, 0x01}),
                            hub({0x0A, 0x01, 0x00, 0x63}), hub({0x09, 0x01, 0xFF, 0x02, 0x04, 0x00, 0x0A, 0x01}),
                            hub({0x09, 0x01, 0xFF, 0x01, 0x04, 0x00, 0x0B, 0x01}), hub({0x09, 0x01, 0x00, 0x63, 0x01}), hub({})}) {
        Fake f;
        bool threw = false;
        try { msi::sendHub(f, bad); } catch (const hid::Error &) { threw = true; }
        CHECK(threw && f.sent.empty());
    }
    {
        auto colors = hub({0x09, 0x03, 0xFF, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3});
        CHECK(msi::hubAllowed(colors));
        colors[15] = 0x0F;          // the region form's trailer: not this command
        CHECK(!msi::hubAllowed(colors));
    }
    std::printf("%s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}

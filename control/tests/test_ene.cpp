// The ENE controllers of the graphics card and the memory: how they are recognized, what is written, what never is.
#include "ene.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <utility>
#include <vector>

static int failures = 0;
#define CHECK(x) \
    do { if (!(x)) { failures++; std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)

// registers behind a pointer, as the chip has them; every register write recorded
struct Fake : smbus::Bus {
    std::set<uint8_t> here;
    std::map<uint8_t, std::map<uint16_t, uint8_t>> regs;
    std::map<uint8_t, uint16_t> pointer;
    std::vector<std::pair<uint16_t, uint8_t>> writes;
    bool plainBytesOk = true;

    void chip(uint8_t addr, const char *version, uint8_t third, uint8_t fourth) {
        here.insert(addr);
        for (size_t i = 0; i <= std::strlen(version); i++) regs[addr][static_cast<uint16_t>(0x1000 + i)] = static_cast<uint8_t>(version[i]);
        regs[addr][0x1C02] = third;
        regs[addr][0x1C03] = fourth;
    }
    void write(uint8_t addr, uint8_t cmd, std::span<const uint8_t> d) override {
        if (cmd == 0x00 && d.size() == 2) pointer[addr] = static_cast<uint16_t>(d[0] << 8 | d[1]);
        else if (cmd == 0x01 && d.size() == 1) {
            regs[addr][pointer[addr]] = d[0];
            writes.emplace_back(pointer[addr], d[0]);
        } else throw smbus::Error("unexpected transfer");
    }
    uint8_t read(uint8_t addr, uint8_t cmd) override {
        if (cmd == 0x81) return regs[addr][pointer[addr]];
        if (cmd >= 0xA0 && cmd <= 0xAF) return plainBytesOk ? static_cast<uint8_t>(cmd - 0xA0) : 0xFF;
        throw smbus::Error("unexpected read");
    }
    bool present(uint8_t addr) override { return here.count(addr) > 0; }
};

int main() {
    {   // the TUF 5090's controller: its LED count in the fourth byte; the sticks': in the third
        Fake f;
        f.chip(0x67, "AUMA0-E6K5-1107", 0x01, 0x04);
        f.chip(0x71, "AUDA0-E6K5-0101", 0x08, 0x08);
        const auto gpu = ene::probe(f, 0x67);
        CHECK(gpu && gpu->leds == 4 && gpu->version == "AUMA0-E6K5-1107" && gpu->colors == 0x8160);
        const auto dimm = ene::probe(f, 0x71);
        CHECK(dimm && dimm->leds == 8);
        CHECK(!ene::probe(f, 0x72));          // nobody there
        CHECK(f.writes.empty());              // recognizing writes nothing but the register pointer
    }
    {   // another chip, or a version not seen here: left alone
        Fake f;
        f.chip(0x70, "DIMM_LED-0103", 0x05, 0x05);
        CHECK(!ene::probe(f, 0x70));
        Fake g;
        g.chip(0x70, "AUDA0-E6K5-0101", 0x08, 0x08);
        g.plainBytesOk = false;
        CHECK(!ene::probe(g, 0x70));
        Fake h;
        h.chip(0x70, "AUDA0-E6K5-0101", 0x00, 0x00);          // no LEDs
        CHECK(!ene::probe(h, 0x70));
    }
    {   // static: mode, apply, direct off, apply, R B G per LED, apply; never a save
        Fake f;
        f.chip(0x67, "AUMA0-E6K5-1107", 0x01, 0x04);
        const auto c = ene::probe(f, 0x67);
        ene::paint(f, *c, effect::held({0x11, 0x22, 0x33}));
        std::vector<std::pair<uint16_t, uint8_t>> want = {{0x8021, 1}, {0x8022, 0}, {0x8023, 0}, {0x80A0, 1}, {0x8020, 0}, {0x80A0, 1}};
        for (uint16_t i = 0; i < 4; i++) {
            want.emplace_back(0x8160 + 3 * i, 0x11);
            want.emplace_back(0x8161 + 3 * i, 0x33);
            want.emplace_back(0x8162 + 3 * i, 0x22);
        }
        want.emplace_back(0x80A0, 1);
        CHECK(f.writes == want);
    }
    {   // the rainbow: mode 5, slowest
        Fake f;
        f.chip(0x67, "AUMA0-E6K5-1107", 0x01, 0x04);
        const auto c = ene::probe(f, 0x67);
        ene::paint(f, *c, {effect::Kind::Rainbow, {1, 2, 3}, 1, 100});
        const std::pair<uint16_t, uint8_t> mode{0x8021, 5}, speed{0x8022, 4};
        CHECK(f.writes.size() == 6 + 12 + 1 && f.writes[0] == mode && f.writes[1] == speed);
    }
    {   // a save, the address remap, another mode, direct mode, past the LEDs: refused
        ene::Controller c{0x67, "AUMA0-E6K5-1107", 4, 0x8160};
        CHECK(ene::writeAllowed(c, 0x80A0, 1));
        CHECK(!ene::writeAllowed(c, 0x80A0, 0xAA));
        CHECK(!ene::writeAllowed(c, 0x80F8, 0));
        CHECK(!ene::writeAllowed(c, 0x80F9, 0x70 << 1));
        CHECK(!ene::writeAllowed(c, 0x8021, 3));
        CHECK(!ene::writeAllowed(c, 0x8021, 15));
        CHECK(ene::writeAllowed(c, 0x8021, 5));
        CHECK(!ene::writeAllowed(c, 0x8021, 2));
        CHECK(!ene::writeAllowed(c, 0x8021, 7));
        CHECK(ene::writeAllowed(c, 0x8022, 4));
        CHECK(!ene::writeAllowed(c, 0x8022, 5));
        CHECK(!ene::writeAllowed(c, 0x8023, 1));
        CHECK(!ene::writeAllowed(c, 0x8020, 1));
        CHECK(ene::writeAllowed(c, 0x816B, 0xFF));
        CHECK(!ene::writeAllowed(c, 0x816C, 0xFF));
        CHECK(!ene::writeAllowed(c, 0x8100, 0xFF));
        CHECK(!ene::writeAllowed(c, 0x1000, 0));
        ene::Controller unknown{0x67, "AUMA0-E6K5-1107", 0, 0x8160};
        CHECK(!ene::writeAllowed(unknown, 0x8160, 0));
    }
    std::printf("%s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}

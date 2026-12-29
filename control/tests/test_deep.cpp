// What barch-lightsd reads for the Monitor on Windows (src/deep): the numbers, and a question over the pipe with BARCH_LOOK
#include "client.h"

#include <cstdio>
#include <cstdlib>

static int failed = 0;
static void check(const char *what, bool ok) { if (!ok) { std::printf("FAILED: %s\n", what); ++failed; } }

int main() {
    check("the processor's", deep::tctl(480u << 21) == 60 && deep::tctl(872u << 21 | 0x80000) == 60 && deep::tctl(872u << 21 | 0x30000) == 60);
    check("a chiplet's", deep::ccd(0x800 | 872) == 60 && std::isnan(deep::ccd(872)));
    check("a stick's", deep::stick(0x80, 0x02) == 40 && deep::stick(0x84, 0x02) == 40.25f && deep::stick(0xF0, 0x1F) == -1);
    const uint32_t now[deep::kUmcs] = {0x80050bb8, 0x24241e1e, 0x00240042, 0x17000808, 0x20, 0x001e081c, 0x30, 0x1608, 0x00c0ffff, 0x00c00138, 0x00c00138, 0x01e001f4, 0x01e001f4}, none[deep::kUmcs]{};
    const deep::Timings t = deep::timings(now);
    check("the memory's timings", t.mhz == 3000 && t.cl == 30 && t.rcd == 36 && t.rp == 36 && t.ras == 30 && t.rc == 66 && t.rtp == 23 && t.faw == 32 && t.wtrL == 30 && t.wr == 48 && t.rdwr == 22 && t.wrrd == 8 && t.refi == 65535 && t.rfc == 500 && t.gear && !t.two);
    check("no timings", deep::timings(none).cl == 0);
    if (std::getenv("BARCH_LOOK")) {
        const auto h = deep::heat();
        if (!h) std::printf("nobody answers\n");
        else { std::printf("processor %.1f, chiplets %.1f %.1f, sticks", h->processor, h->ccd[0], h->ccd[1]); for (const float s : h->stick) std::printf(" %.2f", s); std::printf("\n"); }
        deep::traffic();
        Sleep(3000);
        for (const auto &t : deep::traffic()) std::printf("pid %u: %llu in, %llu out\n", t.pid, t.in, t.out);
    }
    if (!failed) std::printf("deep: ok\n");
    return failed ? 1 : 0;
}

// barch-rgb: the lights from the terminal: the NZXT keyboard, the Corsair mouse, the MSI board and fan hub, the ASUS
// graphics card and the G.Skill memory.
//
//   barch-rgb info                  what answers (asks only; the memory needs Administrator)
//   barch-rgb test keyboard|mouse|board|hub|gpu|memory [rrggbb] [seconds]
//                                   paint it; the mouse goes back to its own profile after some seconds, also on
//                                   Ctrl+C. The rest keeps the color: the keyboard until unplugged, the others until
//                                   the machine is powered off (nothing is saved to them)
//   barch-rgb restore               the mouse back to its own profile
//   barch-rgb listen keyboard [s]   what the keyboard reports by itself (read only)
#include "corsair.h"
#include "ene.h"
#include "msi.h"
#include "nzxt.h"
#include "smbus.h"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

static std::atomic<bool> stop = false;

static int usage() {
    std::fputs("barch-rgb info | test keyboard|mouse|board|hub|gpu|memory [rrggbb] [seconds] | restore\n"
               "          effect board|hub|gpu|memory static|rainbow rrggbb [speed 1-5] | listen keyboard [seconds]\n", stderr);
    return 2;
}

static int show() {
    int seen = 0;
    try {
        if (nzxt::open()) {
            std::puts("NZXT Function 2: found");
            seen++;
        } else std::puts("NZXT Function 2: not found");
    } catch (const std::exception &e) {
        std::printf("NZXT Function 2: %s\n", e.what());
    }
    try {
        auto l = corsair::open();
        if (!l) std::puts("Scimitar Elite Wireless SE: not found");
        else if (!l->mouse) std::puts("Scimitar Elite Wireless SE: receiver found, the mouse is off or asleep");
        else {
            const int tenths = corsair::batteryTenths(*l);
            std::printf("Scimitar Elite Wireless SE: %s, battery %d.%d%%, %s\n", l->receiver() ? "through the receiver" : "on its cable",
                        tenths / 10, tenths % 10, corsair::inSoftware(*l) ? "software mode" : "its own profile");
            seen++;
        }
    } catch (const std::exception &e) {
        std::printf("Scimitar Elite Wireless SE: %s\n", e.what());
    }
    try {
        if (const auto board = msi::openBoard()) {
            const auto setup = board->get(msi::kSetupId, msi::kSetup);
            int rows = 0;
            for (size_t i = 0; i < msi::kRows; i++) rows += setup[1 + i * msi::kRow] || setup[16 + i * msi::kRow];
            std::printf("MSI Mystic Light (board): found, %d rows in use\n", rows);
            seen++;
        } else std::puts("MSI Mystic Light (board): not found");
    } catch (const std::exception &e) {
        std::printf("MSI Mystic Light (board): %s\n", e.what());
    }
    try {
        if (msi::openHub()) {
            std::puts("MSI MPG EZ120 ARGB (fan hub): found");
            seen++;
        } else std::puts("MSI MPG EZ120 ARGB (fan hub): not found");
    } catch (const std::exception &e) {
        std::printf("MSI MPG EZ120 ARGB (fan hub): %s\n", e.what());
    }
    try {
        const auto gpu = smbus::asusGpu();
        const auto c = gpu ? ene::probe(*gpu, ene::kGpuAddress) : std::nullopt;
        if (c) {
            std::printf("ASUS graphics card: %s, %d LEDs\n", c->version.c_str(), c->leds);
            seen++;
        } else std::puts(gpu ? "ASUS graphics card: no RGB controller at 0x67" : "ASUS graphics card: not found");
    } catch (const std::exception &e) {
        std::printf("ASUS graphics card: %s\n", e.what());
    }
    try {
        int sticks = 0;
        if (const auto bus = smbus::dimms())
            for (uint8_t a = ene::kFirstDimm; a <= ene::kLastDimm; a++)
                if (const auto c = ene::probe(*bus, a)) {
                    std::printf("memory at 0x%02x: %s, %d LEDs\n", a, c->version.c_str(), c->leds);
                    sticks++;
                }
        if (!sticks) std::puts("memory: no RGB controller found");
        else seen++;
    } catch (const std::exception &e) {
        std::printf("memory: %s\n", e.what());
    }
    return seen == 6 ? 0 : 1;
}

static int restore() {
    if (auto l = corsair::open()) corsair::hardware(*l);
    std::puts("the mouse is back to its own profile");
    return 0;
}

static int test(const std::string &what, const std::string &hex, int seconds) {
    const bool keyboard = what == "keyboard";
    if (!keyboard && what != "mouse" && what != "board" && what != "hub" && what != "gpu" && what != "memory") return usage();
    char *end = nullptr;
    const unsigned long v = std::strtoul(hex.c_str(), &end, 16);
    if (hex.size() != 6 || *end || seconds < 1 || seconds > 60) return usage();
    const uint8_t r = static_cast<uint8_t>(v >> 16), g = static_cast<uint8_t>(v >> 8), b = static_cast<uint8_t>(v);
    if (what == "board" || what == "hub") {
        const auto dev = what == "board" ? msi::openBoard() : msi::openHub();
        if (!dev) {
            std::fputs("not found\n", stderr);
            return 1;
        }
        if (what == "board") msi::paintBoard(*dev, effect::held({r, g, b}));
        else msi::paintHub(*dev, effect::held({r, g, b}), true);
        std::printf("%s painted %s\n", what.c_str(), hex.c_str());
        return 0;
    }
    if (what == "gpu" || what == "memory") {
        const auto bus = what == "gpu" ? smbus::asusGpu() : smbus::dimms();
        int painted = 0;
        for (uint8_t a = what == "gpu" ? ene::kGpuAddress : ene::kFirstDimm; bus && a <= (what == "gpu" ? ene::kGpuAddress : ene::kLastDimm); a++)
            if (const auto c = ene::probe(*bus, a)) {
                ene::paint(*bus, *c, effect::held({r, g, b}));
                painted++;
            }
        if (!painted) {
            std::fputs("not found\n", stderr);
            return 1;
        }
        std::printf("%s painted %s (%d controller%s)\n", what.c_str(), hex.c_str(), painted, painted == 1 ? "" : "s");
        return 0;
    }
    if (keyboard) {
        const auto dev = nzxt::open();
        if (!dev) {
            std::fputs("not found\n", stderr);
            return 1;
        }
        if (!nzxt::paint(*dev, {r, g, b})) {
            std::fputs("the keyboard does not answer: its lights are stuck, unplug it and plug it in again\n", stderr);
            return 1;
        }
        std::printf("keyboard painted %s (it keeps it)\n", hex.c_str());
        return 0;
    }
    auto l = corsair::open();
    if (!l || !l->mouse) {
        std::fputs(l ? "the mouse is off or asleep\n" : "not found\n", stderr);
        return 1;
    }
    struct Back {
        corsair::Link &l;
        ~Back() {
            try {
                corsair::hardware(l);
                std::puts("back to its own profile");
            } catch (const std::exception &e) {
                std::fprintf(stderr, "could not restore (%s): turn the mouse off and on\n", e.what());
            }
        }
    } back{*l};
    corsair::software(*l);
    corsair::paint(*l, {r, g, b});
    std::printf("mouse painted %s for %d s\n", hex.c_str(), seconds);
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (!stop && std::chrono::steady_clock::now() < until) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    return 0;
}

// one of the devices' own effects, left running (what barch-lightsd would set; nothing saved)
static int effectTest(int argc, char **argv) {
    if (argc < 5) return usage();
    const std::string what = argv[2];
    const auto kind = effect::parse(argv[3]);
    const auto color = [](const char *hex, effect::Rgb &out) {
        char *end = nullptr;
        const unsigned long v = std::strtoul(hex, &end, 16);
        if (std::strlen(hex) != 6 || *end) return false;
        out = {static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v)};
        return true;
    };
    effect::Look look;
    if (!kind || !color(argv[4], look.a)) return usage();
    look.kind = *kind;
    look.speed = argc > 5 ? std::atoi(argv[5]) : 1;
    if (look.speed < 1 || look.speed > 5) return usage();
    int painted = 0;
    if (what == "board" || what == "hub") {
        if (const auto dev = what == "board" ? msi::openBoard() : msi::openHub()) {
            if (what == "board") msi::paintBoard(*dev, look);
            else msi::paintHub(*dev, look, true);
            painted = 1;
        }
    } else if (what == "gpu" || what == "memory") {
        const auto bus = what == "gpu" ? smbus::asusGpu() : smbus::dimms();
        for (uint8_t a = what == "gpu" ? ene::kGpuAddress : ene::kFirstDimm; bus && a <= (what == "gpu" ? ene::kGpuAddress : ene::kLastDimm); a++)
            if (const auto c = ene::probe(*bus, a)) {
                ene::paint(*bus, *c, look);
                painted++;
            }
    } else return usage();
    if (!painted) {
        std::fputs("not found\n", stderr);
        return 1;
    }
    std::printf("%s: %s, speed %d\n", what.c_str(), argv[3], look.speed);
    return 0;
}

int main(int argc, char **argv) {
    std::signal(SIGINT, [](int) { stop = true; });
    std::signal(SIGTERM, [](int) { stop = true; });
    const std::string cmd = argc > 1 ? argv[1] : "";
    try {
        if (cmd == "info") return show();
        if (cmd == "restore") return restore();
        if (cmd == "effect") return effectTest(argc, argv);
        if (cmd == "listen" && argc > 2 && std::strcmp(argv[2], "keyboard") == 0) {          // what it says unasked
            const auto dev = nzxt::open();
            if (!dev) {
                std::fputs("not found\n", stderr);
                return 1;
            }
            const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(argc > 3 ? std::atoi(argv[3]) : 30);
            while (!stop && std::chrono::steady_clock::now() < end)
                if (const auto r = dev->read(200)) {
                    for (size_t i = 0; i < r->size() && i < 24; i++) std::printf("%02x ", (*r)[i]);
                    std::puts("");
                    std::fflush(stdout);
                }
            return 0;
        }
        if (cmd == "test" && argc > 2) return test(argv[2], argc > 3 ? argv[3] : "bd93f9", argc > 4 ? std::atoi(argv[4]) : 8);
    } catch (const std::exception &e) {
        std::fprintf(stderr, "rgb: %s\n", e.what());
        return 1;
    }
    return usage();
}

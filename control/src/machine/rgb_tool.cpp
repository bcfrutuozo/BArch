// barch-rgb: the NZXT keyboard and the Corsair mouse from the terminal.
//
//   barch-rgb info                  what answers (asks only)
//   barch-rgb test keyboard|mouse [rrggbb] [seconds]
//                                   paint it for some seconds; the mouse goes back to its own profile, also on Ctrl+C
//                                   (the keyboard keeps the color: it has no way back but unplugging it)
//   barch-rgb restore               the mouse back to its own profile
#include "corsair.h"
#include "nzxt.h"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

static std::atomic<bool> stop = false;

static int usage() {
    std::fputs("barch-rgb info | test keyboard|mouse [rrggbb] [seconds] | restore\n", stderr);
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
            std::printf("Scimitar Elite Wireless SE: %s, battery %d%%, %s\n", l->receiver() ? "through the receiver" : "on its cable",
                        corsair::battery(*l), corsair::inSoftware(*l) ? "software mode" : "its own profile");
            seen++;
        }
    } catch (const std::exception &e) {
        std::printf("Scimitar Elite Wireless SE: %s\n", e.what());
    }
    return seen == 2 ? 0 : 1;
}

static int restore() {
    if (auto l = corsair::open()) corsair::hardware(*l);
    std::puts("the mouse is back to its own profile");
    return 0;
}

static int test(const std::string &what, const std::string &hex, int seconds) {
    const bool keyboard = what == "keyboard";
    if (!keyboard && what != "mouse") return usage();
    char *end = nullptr;
    const unsigned long v = std::strtoul(hex.c_str(), &end, 16);
    if (hex.size() != 6 || *end || seconds < 1 || seconds > 60) return usage();
    const uint8_t r = static_cast<uint8_t>(v >> 16), g = static_cast<uint8_t>(v >> 8), b = static_cast<uint8_t>(v);
    if (keyboard) {
        const auto dev = nzxt::open();
        if (!dev) {
            std::fputs("not found\n", stderr);
            return 1;
        }
        nzxt::paint(*dev, {r, g, b});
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

int main(int argc, char **argv) {
    std::signal(SIGINT, [](int) { stop = true; });
    std::signal(SIGTERM, [](int) { stop = true; });
    const std::string cmd = argc > 1 ? argv[1] : "";
    try {
        if (cmd == "info") return show();
        if (cmd == "restore") return restore();
        if (cmd == "test" && argc > 2) return test(argv[2], argc > 3 ? argv[3] : "bd93f9", argc > 4 ? std::atoi(argv[4]) : 8);
    } catch (const std::exception &e) {
        std::fprintf(stderr, "rgb: %s\n", e.what());
        return 1;
    }
    return usage();
}

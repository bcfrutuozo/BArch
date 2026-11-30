// barch-rgb: the Corsair keyboard and mouse from the terminal.
//
//   barch-rgb info                  what answers (asks only)
//   barch-rgb test keyboard|mouse [rrggbb] [seconds]
//                                   paint it for some seconds, then back to its own profile, also on Ctrl+C
//   barch-rgb restore               both back to their own profile
#include "corsair.h"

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
    for (const uint16_t product : {corsair::kKeyboard, corsair::kMouse}) {
        const char *name = product == corsair::kKeyboard ? "K95 RGB Platinum" : "Scimitar RGB Elite";
        try {
            const auto dev = corsair::open(product);
            if (!dev) {
                std::printf("%s: not found\n", name);
                continue;
            }
            const auto i = corsair::info(*dev);
            std::printf("%s: %04x:%04x firmware %s type %02x layout %u\n", name, i.vendor, i.product, i.firmware.c_str(), i.type, i.layout);
            seen++;
        } catch (const std::exception &e) {
            std::printf("%s: %s\n", name, e.what());
        }
    }
    return seen == 2 ? 0 : 1;
}

static int restore() {
    for (const uint16_t product : {corsair::kKeyboard, corsair::kMouse})
        if (const auto dev = corsair::open(product)) corsair::hardware(*dev);
    std::puts("both back to their own profile");
    return 0;
}

static int test(const std::string &what, const std::string &hex, int seconds) {
    const bool keyboard = what == "keyboard";
    if (!keyboard && what != "mouse") return usage();
    char *end = nullptr;
    const unsigned long v = std::strtoul(hex.c_str(), &end, 16);
    if (hex.size() != 6 || *end || seconds < 1 || seconds > 60) return usage();
    const corsair::Rgb c{static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v)};
    const auto dev = corsair::open(keyboard ? corsair::kKeyboard : corsair::kMouse);
    if (!dev) {
        std::fputs("not found\n", stderr);
        return 1;
    }
    struct Back {
        hid::Device &dev;
        ~Back() {
            try {
                corsair::hardware(dev);
                std::puts("back to its own profile");
            } catch (const std::exception &e) {
                std::fprintf(stderr, "could not restore (%s): unplug it and plug it back\n", e.what());
            }
        }
    } back{*dev};
    if (keyboard) corsair::keyboardSoftware(*dev);
    else corsair::mouseSoftware(*dev);
    std::printf("%s painted %s for %d s\n", what.c_str(), hex.c_str(), seconds);
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    const auto stream = std::chrono::steady_clock::now() + std::chrono::seconds(1);
    while (!stop && std::chrono::steady_clock::now() < until) {
        if (std::chrono::steady_clock::now() < stream) {           // the side keypad only takes a color that keeps arriving
            if (keyboard) corsair::keyboardPaint(*dev, c);
            else corsair::mousePaint(*dev, c);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(33));
    }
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

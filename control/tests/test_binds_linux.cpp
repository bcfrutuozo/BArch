// The bound keys on Linux: the kernel's code of each key, and the program a window belongs to.
#include "bindsettings.h"
#include "keynames.h"
#include "programs_linux.h"

#include <cstdio>
#include <linux/input-event-codes.h>
#include <utility>

static int failures = 0;
#define CHECK(x) \
    do { if (!(x)) { failures++; std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)

int main() {
    {   // what Linux calls each key: the kernel's own names, every key one of its own
        const std::pair<const char *, int> known[] = {{"a", KEY_A}, {"1", KEY_1}, {"f12", KEY_F12}, {"f13", KEY_F13}, {"f24", KEY_F24}, {"pause", KEY_PAUSE},
            {"numlock", KEY_NUMLOCK}, {"scroll", KEY_SCROLLLOCK}, {"up", KEY_UP}, {"pgdn", KEY_PAGEDOWN}, {"lwin", KEY_LEFTMETA}, {"ralt", KEY_RIGHTALT},
            {"rctrl", KEY_RIGHTCTRL}, {"numenter", KEY_KPENTER}, {"numslash", KEY_KPSLASH}, {"bslash_iso", KEY_102ND}, {"mouse1", BTN_LEFT},
            {"mouse2", BTN_RIGHT}, {"mouse3", BTN_MIDDLE}, {"mouse4", BTN_SIDE}, {"mouse5", BTN_EXTRA}};
        for (const auto &[name, code] : known) {
            const int i = keynames::find(name);
            CHECK(i >= 0 && keynames::evdev(keynames::all()[static_cast<size_t>(i)]) == code);
            if (i < 0 || keynames::evdev(keynames::all()[static_cast<size_t>(i)]) != code) std::printf("  %s\n", name);
        }
        for (size_t i = 0; i < keynames::all().size(); i++) {
            const auto &k = keynames::all()[i];
            if (k.kind == keynames::Kind::Wheel) continue;
            CHECK(keynames::evdev(k) > 0 && keynames::fromEvdev(keynames::evdev(k)) == static_cast<int>(i));
            if (keynames::fromEvdev(keynames::evdev(k)) != static_cast<int>(i)) std::printf("  %s %d\n", k.name, keynames::evdev(k));
        }
        CHECK(programs::nameOf(QByteArray("Z:\\Games\\World of Warcraft\\_retail_\\Wow.exe\0-x", 45), "/usr/bin/wine64-preloader") == "wow.exe");
        CHECK(programs::nameOf(QByteArray("/usr/bin/foot\0--server", 22), "/usr/bin/foot") == "foot");
        CHECK(programs::nameOf(QByteArray("discord"), "/opt/discord/Discord") == "discord");
    }
    CHECK(bindsettings::sameProgram("discord.exe", "discord") && bindsettings::sameProgram("wow.exe", "wow.exe") && !bindsettings::sameProgram("wow.exe", "wowt.exe"));
    std::printf("%s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}

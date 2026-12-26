// Which wallpaper a mode shows, the rule of quickshell/wallpaper/pick.js: the choice of the mode in wallpaper.json
// ({"desktop": {"dark": "ember", "light": "rotate"}, "lock": the same}) when it is one of its photos, else ("rotate", or
// nothing chosen) all of the mode's photos in turn (without those with `turn: false`), `minutes` each, by the clock: Linux and Windows, the desktop and the
// lock screen show the same one. The catalog is ~/Pictures/Wallpapers/scenes.json. Pure: covered by tests/test_scenepick.cpp.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "palette.h"

namespace scenepick {

struct Catalog {
    int minutes = 30;
    std::vector<std::pair<std::string, std::string>> scenes;        // id, side ("dark" | "light")
    std::vector<std::string> out;                                   // the ids that do not take turns
};

inline Catalog parse(const std::string &json) {
    Catalog c;
    std::string id, side;
    bool turn = true;
    int depth = 0;
    for (size_t i = 0; i < json.size();) {
        const char ch = json[i];
        if (ch == '"') {
            const std::string key = palette::detail::str(json, i);
            palette::detail::space(json, i);
            if (i >= json.size() || json[i] != ':') continue;
            palette::detail::space(json, ++i);
            if (depth == 1 && key == "minutes") c.minutes = std::max(1, std::atoi(json.c_str() + i));
            if (depth == 3 && key == "turn") turn = json.compare(i, 5, "false") != 0;
            if (depth == 3 && i < json.size() && json[i] == '"') {
                const std::string v = palette::detail::str(json, i);
                if (key == "id") id = v;
                if (key == "side") side = v;
            }
            continue;
        }
        if (ch == '{' || ch == '[') ++depth;
        else if (ch == '}' || ch == ']') {
            if (depth == 3 && !id.empty() && !side.empty()) {
                c.scenes.emplace_back(id, side);
                if (!turn) c.out.push_back(id);
            }
            if (depth == 3) {
                id = side = {};
                turn = true;
            }
            --depth;
        }
        ++i;
    }
    return c;
}

// target: "desktop" | "lock"; seconds: since 1970; "" with no photo of that mode
inline std::string scene(const Catalog &c, const std::string &choices, const char *target, bool dark, int64_t seconds) {
    const std::string side = dark ? "dark" : "light";
    std::vector<std::string> own;
    for (const auto &s : c.scenes) if (s.second == side) own.push_back(s.first);
    if (own.empty()) return {};
    const auto chosen = palette::member(choices, target);
    const auto it = chosen.find(side);
    if (it != chosen.end() && std::find(own.begin(), own.end(), it->second) != own.end()) return it->second;
    std::vector<std::string> turns;
    for (const auto &id : own) if (std::find(c.out.begin(), c.out.end(), id) == c.out.end()) turns.push_back(id);
    if (turns.empty()) turns = own;
    return turns[size_t(seconds / 60 / c.minutes) % turns.size()];
}

// milliseconds until the next one in turn
inline uint32_t untilNext(const Catalog &c, int64_t seconds) {
    const int64_t each = int64_t(c.minutes) * 60;
    return uint32_t((each - seconds % each) * 1000);
}

}  // namespace scenepick

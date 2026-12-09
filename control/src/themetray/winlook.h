// What Windows takes from a palette (barch-theme): the accent with its eight shades (the DWM and Explorer\Accent
// values Settings writes), and Windows Terminal's color schemes, sixteen colors as palette/palette.js derives them
// (the palette's official "ansi" when it has them). Pure: covered by tests/test_winlook.cpp.
#pragma once
#include "palette.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace winlook {

struct Rgb { int r = 0, g = 0, b = 0; };

inline Rgb parse(const std::string &hex) {
    Rgb c;
    if (hex.size() == 7 && hex[0] == '#') std::sscanf(hex.c_str() + 1, "%02x%02x%02x", &c.r, &c.g, &c.b);
    return c;
}

inline std::string hex(Rgb c) {
    char s[8];
    std::snprintf(s, sizeof s, "#%02x%02x%02x", c.r, c.g, c.b);
    return s;
}

inline double lightness(Rgb c) { return (std::max({c.r, c.g, c.b}) + std::min({c.r, c.g, c.b})) / 510.0; }
inline bool isDark(const std::string &base) { return lightness(parse(base)) < 0.5; }   // palette.js's isDark

// Qt.tint(a, b at alpha t)
inline Rgb mix(Rgb a, Rgb b, double t) {
    auto m = [t](int x, int y) { return int(std::lround(x + (y - x) * t)); };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b)};
}

namespace detail {
struct Hsv { double h, s, v; };
inline Hsv hsv(Rgb c) {
    const double r = c.r / 255.0, g = c.g / 255.0, b = c.b / 255.0;
    const double mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn;
    double h = 0;
    if (d > 0) h = mx == r ? std::fmod((g - b) / d, 6.0) : mx == g ? (b - r) / d + 2 : (r - g) / d + 4;
    return {h < 0 ? h + 6 : h, mx > 0 ? d / mx : 0, mx};
}
inline Rgb rgb(Hsv x) {
    const double c = x.v * x.s, k = c * (1 - std::fabs(std::fmod(x.h, 2.0) - 1)), m = x.v - c;
    double r = 0, g = 0, b = 0;
    switch (int(x.h) % 6) {
    case 0: r = c; g = k; break;
    case 1: r = k; g = c; break;
    case 2: g = c; b = k; break;
    case 3: g = k; b = c; break;
    case 4: r = k; b = c; break;
    default: r = c; b = k;
    }
    auto q = [m](double v) { return int(std::lround(std::clamp(v + m, 0.0, 1.0) * 255)); };
    return {q(r), q(g), q(b)};
}
inline Rgb fromHsl(double h, double s, double l) {     // h in 0..6
    const double v = l + s * std::min(l, 1 - l);
    return rgb({h, v > 0 ? 2 * (1 - l / v) : 0, v});
}
}  // namespace detail

// QColor::lighter / darker: the HSV value times the factor; past the top, the saturation gives way
inline Rgb lighter(Rgb c, double f) {
    auto x = detail::hsv(c);
    x.v *= f;
    if (x.v > 1) { x.s = std::max(0.0, x.s - (x.v - 1)); x.v = 1; }
    return detail::rgb(x);
}
inline Rgb darker(Rgb c, double f) {
    auto x = detail::hsv(c);
    x.v /= f;
    return detail::rgb(x);
}

// the accent's shades, light to dark: Explorer\Accent's AccentPalette order (Light3, Light2, Light1, the accent,
// Dark1, Dark2, Dark3, and Dark3 again in the last slot), lightness moved in HSL keeping hue and saturation
inline std::array<Rgb, 8> shades(Rgb accent) {
    const auto x = detail::hsv(accent);
    const double l = lightness(accent);
    const double mx = x.v, mn = x.v * (1 - x.s);
    const double s = (mx - mn) == 0 ? 0 : (mx - mn) / (1 - std::fabs(mx + mn - 1));
    auto at = [&](double nl) { return detail::fromHsl(x.h, s, std::clamp(nl, 0.0, 1.0)); };
    const Rgb d3 = at(l * 0.40);
    return {at(l + (1 - l) * 0.60), at(l + (1 - l) * 0.40), at(l + (1 - l) * 0.20), accent,
            at(l * 0.80), at(l * 0.60), d3, d3};
}

// what barch-theme writes: in Dark mode the dark half of the shades is the palette's background (crust), so the taskbar
// and Start (which Windows paints with those shades once "accent color on Start and taskbar" is on) take the palette's
// background like the bar on Linux, while the apps' accents use the light half; Light mode keeps the plain shades
inline std::array<Rgb, 8> windowsShades(Rgb accent, Rgb crust, bool dark) {
    auto s = shades(accent);
    if (dark) for (int i = 4; i < 8; ++i) s[i] = crust;
    return s;
}

// a color as the registry holds it: AccentPalette's bytes are R, G, B, A (a DWORD 0xAABBGGRR), and so are DWM's
// AccentColor and the menus' colors; ColorizationColor is 0xAARRGGBB
inline uint32_t abgr(Rgb c, uint32_t alpha = 0xff) { return alpha << 24 | uint32_t(c.b) << 16 | uint32_t(c.g) << 8 | uint32_t(c.r); }
inline uint32_t argb(Rgb c, uint32_t alpha = 0xc4) { return alpha << 24 | uint32_t(c.r) << 16 | uint32_t(c.g) << 8 | uint32_t(c.b); }

struct Terminal {
    std::string fg, bg, selBg;
    std::array<std::string, 8> regular, bright;
};

namespace detail {
// the raw text of the object a key at the top level of `json` holds ("" when it is not there or not an object)
inline std::string object(const std::string &json, const std::string &key) {
    int depth = 0;
    for (size_t i = 0; i < json.size();) {
        const char c = json[i];
        if (c == '"') {
            const std::string s = palette::detail::str(json, i);
            palette::detail::space(json, i);
            if (depth == 1 && s == key && i < json.size() && json[i] == ':') {
                ++i;
                palette::detail::space(json, i);
                if (i >= json.size() || json[i] != '{') return {};
                const size_t start = i;
                int d = 0;
                while (i < json.size()) {
                    if (json[i] == '"') { palette::detail::str(json, i); continue; }
                    if (json[i] == '{' || json[i] == '[') ++d;
                    else if ((json[i] == '}' || json[i] == ']') && --d == 0) return json.substr(start, i - start + 1);
                    ++i;
                }
                return {};
            }
            continue;
        }
        if (c == '{' || c == '[') ++depth;
        else if (c == '}' || c == ']') --depth;
        ++i;
    }
    return {};
}
// the strings of an array at the top level of an object
inline std::vector<std::string> strings(const std::string &obj, const std::string &key) {
    std::vector<std::string> out;
    const std::string k = "\"" + key + "\"";
    size_t i = obj.find(k);
    if (i == std::string::npos) return out;
    i = obj.find('[', i);
    if (i == std::string::npos) return out;
    while (++i < obj.size() && obj[i] != ']') {
        if (obj[i] == '"') { out.push_back(palette::detail::str(obj, i)); --i; }
    }
    return out;
}
}  // namespace detail

// palette.js's terminal(): the official sixteen when the palette has them, else derived from the ten tones
inline Terminal terminal(const std::string &palettes, const std::string &name) {
    auto p = palette::member(palettes, name);
    Terminal t;
    const std::string ansi = detail::object(detail::object(palettes, name), "ansi");
    const auto reg = detail::strings(ansi, "regular"), bri = detail::strings(ansi, "bright");
    const bool dark = isDark(p["base"]);
    if (reg.size() == 8 && bri.size() == 8) {
        t.fg = palette::value(ansi, "fg");
        t.bg = palette::value(ansi, "bg");
        if (t.fg.empty()) t.fg = p["text"];
        if (t.bg.empty()) t.bg = p["base"];
        std::copy(reg.begin(), reg.end(), t.regular.begin());
        std::copy(bri.begin(), bri.end(), t.bright.begin());
        t.selBg = p["overlay"];
        return t;
    }
    const Rgb red = parse(p["red"]), green = parse(p["green"]), accent = parse(p["accent"]);
    const Rgb magenta = mix(red, accent, 0.5), cyan = mix(green, accent, 0.5);
    auto adj = [dark](Rgb c) { return hex(dark ? lighter(c, 1.15) : darker(c, 1.15)); };
    t.fg = p["text"];
    t.bg = p["base"];
    t.regular = {dark ? p["surface"] : p["text"], p["red"], p["green"], p["yellow"], p["accent"], hex(magenta), hex(cyan),
                 dark ? p["subtext"] : p["overlay"]};
    t.bright = {dark ? p["overlay"] : p["subtext"], adj(red), adj(green), adj(parse(p["yellow"])), adj(accent), adj(magenta),
                adj(cyan), dark ? p["text"] : p["surface"]};
    t.selBg = dark ? p["overlay"] : p["surface"];
    return t;
}

// one scheme of Windows Terminal's settings
inline std::string scheme(const std::string &name, const Terminal &t, const std::string &cursor) {
    static const char *kNames[] = {"black", "red", "green", "yellow", "blue", "purple", "cyan", "white"};
    std::string out = "    {\n      \"name\": \"" + name + "\",\n      \"background\": \"" + t.bg + "\",\n      \"foreground\": \"" +
                      t.fg + "\",\n      \"cursorColor\": \"" + cursor + "\",\n      \"selectionBackground\": \"" + t.selBg + "\"";
    for (int i = 0; i < 8; ++i) {
        std::string bright = kNames[i];
        bright[0] = char(std::toupper(bright[0]));
        out += ",\n      \"" + std::string(kNames[i]) + "\": \"" + t.regular[i] + "\"";
        out += ",\n      \"bright" + bright + "\": \"" + t.bright[i] + "\"";
    }
    return out + "\n    }";
}

// the fragment barch-theme keeps in Windows Terminal's Fragments folder: "BArch Dark" and "BArch Light", the
// pinned palettes of each side; the profiles' colorScheme {"dark": ..., "light": ...} follows the Windows mode
inline std::string fragment(const std::string &palettes, const std::string &flavors) {
    std::string out = "{\n  \"schemes\": [\n";
    bool first = true;
    for (bool dark : {true, false}) {
        const std::string name = palette::flavor(palettes, flavors, dark);
        const auto p = palette::member(palettes, name);
        const auto it = p.find("accent");
        out += std::string(first ? "" : ",\n") + scheme(dark ? "BArch Dark" : "BArch Light", terminal(palettes, name),
                                                       it == p.end() ? "#ffffff" : it->second);
        first = false;
    }
    return out + "\n  ]\n}\n";
}

}  // namespace winlook

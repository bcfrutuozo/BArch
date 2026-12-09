#include "winlook.h"

#include <cstdio>

static int failed = 0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); ++failed; } } while (0)

int main() {
    using namespace winlook;
    CHECK(hex(parse("#bd93f9")) == "#bd93f9");
    CHECK(isDark("#282a36") && !isDark("#eff1f5"));
    CHECK(hex(mix(parse("#000000"), parse("#ffffff"), 0.5)) == "#808080");

    // QColor::lighter(150) of #808080 is #c0c0c0; darker(200) is #404040
    CHECK(hex(lighter(parse("#808080"), 1.5)) == "#c0c0c0");
    CHECK(hex(darker(parse("#808080"), 2.0)) == "#404040");
    // past the top the saturation gives way: pure red lighter goes toward pink, never above 255
    const Rgb pink = lighter(parse("#ff0000"), 1.5);
    CHECK(pink.r == 255 && pink.g > 0 && pink.g == pink.b);

    // the shades go from light to dark around the accent itself, same hue
    const Rgb a = parse("#bd93f9");
    const auto s = shades(a);
    CHECK(hex(s[3]) == "#bd93f9");
    for (int i = 0; i < 6; ++i) CHECK(lightness(s[i]) >= lightness(s[i + 1]));
    CHECK(hex(s[6]) == hex(s[7]));
    CHECK(s[0].b >= s[0].r && s[6].b >= s[6].r);                // still violet at both ends

    const auto dk = windowsShades(a, parse("#21222c"), true), lt = windowsShades(a, parse("#21222c"), false);
    CHECK(hex(dk[3]) == "#bd93f9" && hex(dk[2]) == hex(s[2]));        // the accent and its light side untouched
    for (int i = 4; i < 8; ++i) CHECK(hex(dk[i]) == "#21222c");         // the dark side is the background
    CHECK(hex(lt[4]) == hex(s[4]));                                     // Light mode: the plain shades

    CHECK(abgr(parse("#112233")) == 0xff332211u);
    CHECK(argb(parse("#112233")) == 0xc4112233u);

    const std::string palettes = R"({
  "dracula": { "label": "Dracula", "crust": "#21222c", "base": "#282a36", "surface": "#44475a", "overlay": "#6272a4",
    "subtext": "#9ea8c7", "text": "#f8f8f2", "accent": "#bd93f9", "green": "#50fa7b", "yellow": "#f1fa8c", "red": "#ff5555",
    "ansi": { "fg": "#f8f8f2", "bg": "#282a36",
      "regular": ["#21222c", "#ff5555", "#50fa7b", "#f1fa8c", "#bd93f9", "#ff79c6", "#8be9fd", "#f8f8f2"],
      "bright": ["#6272a4", "#ff6e6e", "#69ff94", "#ffffa5", "#d6acff", "#ff92df", "#a4ffff", "#ffffff"] } },
  "snow": { "label": "Snow", "crust": "#d8dee6", "base": "#f4f6f8", "surface": "#e4e8ee", "overlay": "#c4ccd6",
    "subtext": "#5c6670", "text": "#1c2430", "accent": "#2f6fd0", "green": "#2e8540", "yellow": "#9a6b00", "red": "#c8323c" }
})";
    // official colors when the palette has them
    const Terminal d = terminal(palettes, "dracula");
    CHECK(d.regular[5] == "#ff79c6" && d.bright[7] == "#ffffff" && d.fg == "#f8f8f2" && d.selBg == "#6272a4");
    // derived otherwise, as palette.js does: a light palette's black is its text, its bright colors darker
    const Terminal w = terminal(palettes, "snow");
    CHECK(w.bg == "#f4f6f8" && w.regular[0] == "#1c2430" && w.regular[4] == "#2f6fd0" && w.regular[7] == "#c4ccd6");
    CHECK(w.bright[0] == "#5c6670" && w.bright[7] == "#e4e8ee");
    CHECK(lightness(parse(w.bright[1])) < lightness(parse(w.regular[1])));
    CHECK(w.regular[5] == hex(mix(parse("#c8323c"), parse("#2f6fd0"), 0.5)));

    const std::string f = fragment(palettes, R"({"dark": "dracula", "light": "snow"})");
    CHECK(f.find("\"name\": \"BArch Dark\"") != std::string::npos && f.find("\"name\": \"BArch Light\"") != std::string::npos);
    CHECK(f.find("\"brightPurple\": \"#ff92df\"") != std::string::npos);
    CHECK(f.find("\"cursorColor\": \"#2f6fd0\"") != std::string::npos);
    // no choice saved: Dracula and Latte, and Latte is missing here, so its scheme falls back to empty colors only
    CHECK(fragment(palettes, "").find("BArch Dark") != std::string::npos);

    if (failed) std::printf("%d failed\n", failed);
    else std::printf("all passed\n");
    return failed ? 1 : 0;
}

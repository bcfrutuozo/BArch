#include "palette.h"

#include <cstdio>
#include <fstream>
#include <sstream>

static int failed = 0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); ++failed; } } while (0)

int main(int argc, char **argv) {
    const std::string palettes = R"({
  "dracula": {
    "label": "Dracula",
    "base": "#282a36",
    "text": "#f8f8f2",
    "ansi": { "fg": "#ffffff", "regular": ["#21222c", "#ff5555"] },
    "red": "#ff5555"
  },
  "latte": { "label": "Latte \"light\"", "base": "#eff1f5", "red": "#d20f39" },
  "solar": { "base": "#fdf6e3" }
})";
    auto d = palette::member(palettes, "dracula");
    CHECK(d["base"] == "#282a36" && d["red"] == "#ff5555" && d["text"] == "#f8f8f2");
    CHECK(!d.count("fg") && !d.count("ansi"));                  // the nested object is not the palette's
    CHECK(palette::member(palettes, "latte")["label"] == "Latte \"light\"");
    CHECK(palette::member(palettes, "nope").empty());
    CHECK(palette::member(palettes, "base").empty());            // a key further down is not a palette

    CHECK(palette::flavor(palettes, "", true) == "dracula");
    CHECK(palette::flavor(palettes, "", false) == "latte");
    CHECK(palette::flavor(palettes, R"({"dark": "dracula", "light": "solar"})", false) == "solar");
    CHECK(palette::flavor(palettes, R"({"dark": "gone", "light": "latte"})", true) == "dracula");

    const std::string t = palette::themeJson(palettes, "", false);
    CHECK(t.find("\"flavor\": \"latte\"") != std::string::npos);
    CHECK(t.find("\"dark\": false") != std::string::npos);
    CHECK(t.find("\"base\": \"#eff1f5\"") != std::string::npos && t.find("\"red\": \"#d20f39\"") != std::string::npos);
    CHECK(t.find("label") == std::string::npos);

    // the repo's own file, when given: both defaults are there with all ten colors
    if (argc > 1) {
        std::ifstream f(argv[1]);
        std::stringstream s;
        s << f.rdbuf();
        for (const char *name : {"dracula", "latte"}) {
            const auto p = palette::member(s.str(), name);
            for (const char *k : palette::kColors) CHECK(p.count(k) && p.at(k).size() == 7 && p.at(k)[0] == '#');
        }
    }
    return failed ? 1 : 0;
}

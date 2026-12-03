// The theme state of the BArch apps on Windows: ~/.local/state/quickshell/theme.json, the file the bar's Theme.qml
// writes on Linux and every Ui.qml follows (BArch Control, barch-claude's panel). barch-theme writes it here from the
// repo's palettes.json, with the palette of the mode: flavors.json's choice when there is one, else Dracula at night
// and Latte by day (Theme.qml's defaults). Pure: covered by tests/test_palette.cpp.
#pragma once
#include <cctype>
#include <map>
#include <string>

namespace palette {

inline constexpr const char *kColors[] = {"crust", "base", "surface", "overlay", "subtext", "text", "accent", "green", "yellow", "red"};

namespace detail {

// a JSON string at i (on its opening quote); i ends past the closing one
inline std::string str(const std::string &s, size_t &i) {
    std::string out;
    for (++i; i < s.size() && s[i] != '"'; ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) ++i;
        out += s[i];
    }
    ++i;
    return out;
}

inline void space(const std::string &s, size_t &i) {
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
}

}  // namespace detail

// the string members of a top-level object's member object: palettes.json's "dracula": {"base": "#282a36", ...}
// (nested objects and arrays, such as "ansi", are skipped); empty when there is no such member
inline std::map<std::string, std::string> member(const std::string &json, const std::string &name) {
    std::map<std::string, std::string> out;
    int depth = 0;
    bool inside = false;
    for (size_t i = 0; i < json.size();) {
        const char c = json[i];
        if (c == '"') {
            const std::string s = detail::str(json, i);
            detail::space(json, i);
            if (i < json.size() && json[i] == ':') {          // a key
                ++i;
                detail::space(json, i);
                if (depth == 1 && i < json.size() && json[i] == '{') inside = s == name;
                if (inside && depth == 2 && i < json.size() && json[i] == '"') {
                    size_t j = i;
                    out[s] = detail::str(json, j);
                    i = j;
                }
            }
            continue;
        }
        if (c == '{' || c == '[') ++depth;
        else if (c == '}' || c == ']') {
            --depth;
            if (inside && depth == 1) return out;
        }
        ++i;
    }
    return inside ? out : std::map<std::string, std::string>{};
}

// the top-level string member of a small object: flavors.json's "dark" / "light"
inline std::string value(const std::string &json, const std::string &name) {
    int depth = 0;
    for (size_t i = 0; i < json.size();) {
        const char c = json[i];
        if (c == '"') {
            const std::string s = detail::str(json, i);
            detail::space(json, i);
            if (depth == 1 && i < json.size() && json[i] == ':') {
                ++i;
                detail::space(json, i);
                if (s == name && i < json.size() && json[i] == '"') return detail::str(json, i);
            }
            continue;
        }
        if (c == '{' || c == '[') ++depth;
        else if (c == '}' || c == ']') --depth;
        ++i;
    }
    return {};
}

// the palette for a mode: the choice in flavors.json when palettes.json has it, else the default
inline std::string flavor(const std::string &palettes, const std::string &flavors, bool dark) {
    const std::string chosen = value(flavors, dark ? "dark" : "light");
    if (!chosen.empty() && !member(palettes, chosen).empty()) return chosen;
    return dark ? "dracula" : "latte";
}

// theme.json as Theme.qml writes it (font and iconFont left to Ui.qml's defaults)
inline std::string themeJson(const std::string &palettes, const std::string &flavors, bool dark) {
    const std::string name = flavor(palettes, flavors, dark);
    const auto p = member(palettes, name);
    std::string out = "{\n  \"flavor\": \"" + name + "\",\n  \"dark\": " + (dark ? "true" : "false") + ",\n  \"colors\": {";
    bool first = true;
    for (const char *k : kColors) {
        const auto it = p.find(k);
        if (it == p.end()) continue;
        out += std::string(first ? "\n" : ",\n") + "    \"" + k + "\": \"" + it->second + "\"";
        first = false;
    }
    return out + "\n  }\n}\n";
}

}  // namespace palette

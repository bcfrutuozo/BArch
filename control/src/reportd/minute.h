// A minute of readings as the collector takes it: average, minimum, maximum and how many. Pure: covered by tests.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace report {

struct Value {
    double sum = 0, min = 0, max = 0;
    int n = 0;
    void add(double v) {
        min = n ? std::min(min, v) : v;
        max = n ? std::max(max, v) : v;
        sum += v;
        n++;
    }
    double avg() const { return std::clamp(sum / n, min, max); }          // rounding must not leave it outside
};

struct Minute {
    int64_t ts = 0;          // where it begins; 0: none yet
    std::map<std::string, Value> values;

    void add(const std::vector<std::pair<std::string, double>> &readings) {
        for (const auto &[name, v] : readings)
            if (std::isfinite(v)) values[name].add(v);
    }
};

inline int64_t minuteOf(int64_t now) { return now - now % 60; }

// a name the collector takes: [a-z0-9][a-z0-9-]{0,31}
inline std::string hostName(const std::string &machine) {
    std::string s;
    for (char c : machine) {
        if (c == '.') break;          // without the domain
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        if (ok) s += c;
        else if (!s.empty()) s += '-';
    }
    s = s.substr(0, 32);
    return s.empty() || s == "nas" || s == "fw" ? "pc" : s;
}

}  // namespace report

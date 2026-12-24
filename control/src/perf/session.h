// A game's session as it is kept: seconds of readings, closed into one line of JSON a minute. The frames themselves are
// not kept: their times go into bins 1% wide, which give any percentile within half a percent, and only the long ones
// are written down with their moment. Pure: covered by tests/test_perf.cpp; agent/perf.py reads it back.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace perf {

constexpr double kFirstBin = 0.5;          // ms, where the first bin begins
constexpr double kBinRatio = 1.01;
constexpr double kPause = 1000;            // ms: longer than this is a loading screen, not a frame
constexpr double kLongFrame = 25;          // ms, and 2.5 times the usual one: a hitch
constexpr size_t kMostHitches = 40;        // a minute, the longest

inline int binOf(double ms) { return ms <= kFirstBin ? 0 : static_cast<int>(std::log(ms / kFirstBin) / std::log(kBinRatio)); }

// what the machine was doing during a second; negative: not known
struct Load {
    double cpu = -1;            // the game's, in cores (2.5: two and a half)
    double all = -1;            // the whole processor, %
    double core = -1;           // its busiest core, %
    double ram = -1;            // the game's, MiB
    double gpu = -1, mhz = -1, watts = -1, temp = -1, vram = -1;          // %, MHz, W, °C, MiB (the card's whole)
    bool front = true;          // the game had the focus
};

class Session {
public:
    // a frame handed over at `at`, in seconds since the session began; in order
    void frame(double at) {
        if (m_last >= 0 && at > m_last) {
            Second &s = m_seconds[static_cast<int64_t>(at)];
            const double ms = (at - m_last) * 1000;
            s.frames++;
            if (ms < kPause) s.times.push_back(static_cast<float>(ms));
            s.worst = std::max(s.worst, ms);
        }
        if (at > m_last) m_last = at;
    }
    void load(int64_t second, const Load &l) { m_seconds[second].load = l; }

    // the seconds before `until` as one line, empty when there is none; the ones without a reading of the machine are
    // the hole of a sleep and are left out
    std::string take(int64_t until) {
        std::vector<std::pair<int64_t, Second>> rows;
        while (!m_seconds.empty() && m_seconds.begin()->first < until) {
            auto n = m_seconds.extract(m_seconds.begin());
            if (n.mapped().load.all >= 0) rows.emplace_back(n.key(), std::move(n.mapped()));
        }
        if (rows.empty()) return {};

        std::vector<float> all;
        for (const auto &[at, s] : rows)
            if (s.load.front) all.insert(all.end(), s.times.begin(), s.times.end());
        double usual = 0, sum = 0;
        if (!all.empty()) {
            std::nth_element(all.begin(), all.begin() + static_cast<std::ptrdiff_t>(all.size() / 2), all.end());
            usual = all[all.size() / 2];
        }
        std::map<int, int> bins;
        for (const float ms : all) {
            bins[binOf(ms)]++;
            sum += ms;
        }
        std::vector<std::pair<double, int64_t>> hitches;
        for (const auto &[at, s] : rows)
            if (s.load.front)
                for (const float ms : s.times)
                    if (ms > std::max(kLongFrame, 2.5 * usual)) hitches.emplace_back(ms, at);
        std::sort(hitches.rbegin(), hitches.rend());
        const size_t hitched = hitches.size();
        if (hitches.size() > kMostHitches) hitches.resize(kMostHitches);

        std::string out = "{\"at\":[";
        list(out, rows, [](int64_t at, const Second &) { return static_cast<double>(at); }, 0);
        out += "],\"frames\":" + std::to_string(all.size()) + ",\"ms\":" + number(sum, 1) + ",\"bins\":{";
        bool first = true;
        for (const auto &[bin, n] : bins) {
            out += (first ? "\"" : ",\"") + std::to_string(bin) + "\":" + std::to_string(n);
            first = false;
        }
        out += "},\"hitched\":" + std::to_string(hitched) + ",\"hitches\":[";
        for (size_t i = 0; i < hitches.size(); i++) out += (i ? ",[" : "[") + std::to_string(hitches[i].second) + "," + number(hitches[i].first, 0) + "]";
        out += "]";
        column(out, "fps", rows, [](int64_t, const Second &s) { return static_cast<double>(s.frames); }, 0);
        column(out, "worst", rows, [](int64_t, const Second &s) { return s.worst; }, 1);
        column(out, "cpu", rows, [](int64_t, const Second &s) { return s.load.cpu; }, 2);
        column(out, "all", rows, [](int64_t, const Second &s) { return s.load.all; }, 0);
        column(out, "core", rows, [](int64_t, const Second &s) { return s.load.core; }, 0);
        column(out, "ram", rows, [](int64_t, const Second &s) { return s.load.ram; }, 0);
        column(out, "gpu", rows, [](int64_t, const Second &s) { return s.load.gpu; }, 0);
        column(out, "mhz", rows, [](int64_t, const Second &s) { return s.load.mhz; }, 0);
        column(out, "watts", rows, [](int64_t, const Second &s) { return s.load.watts; }, 0);
        column(out, "temp", rows, [](int64_t, const Second &s) { return s.load.temp; }, 0);
        column(out, "vram", rows, [](int64_t, const Second &s) { return s.load.vram; }, 0);
        column(out, "front", rows, [](int64_t, const Second &s) { return s.load.front ? 1. : 0.; }, 0);
        return out + "}";
    }

    // JSON has no comma for decimals, whatever the language of the system
    static std::string number(double v, int decimals) {
        if (!std::isfinite(v)) return "null";
        const double scale = std::pow(10, decimals);
        const auto n = static_cast<long long>(std::llround(std::abs(v) * scale));
        const auto whole = static_cast<long long>(scale);
        std::string s = (v < 0 && n ? "-" : "") + std::to_string(n / whole);
        if (long long rest = n % whole; rest) {
            std::string d = std::to_string(rest);
            d.insert(0, static_cast<size_t>(decimals) - d.size(), '0');
            while (d.back() == '0') d.pop_back();
            s += "." + d;
        }
        return s;
    }

private:
    struct Second {
        int frames = 0;
        double worst = 0;
        std::vector<float> times;
        Load load{-1, -1, -1, -1, -1, -1, -1, -1, -1, true};
    };
    template <class F> static void list(std::string &out, const std::vector<std::pair<int64_t, Second>> &rows, F f, int decimals) {
        for (size_t i = 0; i < rows.size(); i++) {
            const double v = f(rows[i].first, rows[i].second);
            if (i) out += ",";
            out += v < 0 ? "null" : number(v, decimals);
        }
    }
    // left out when nobody knows it
    template <class F> static void column(std::string &out, const char *name, const std::vector<std::pair<int64_t, Second>> &rows, F f, int decimals) {
        if (std::none_of(rows.begin(), rows.end(), [&](const auto &r) { return f(r.first, r.second) >= 0; })) return;
        out += std::string(",\"") + name + "\":[";
        list(out, rows, f, decimals);
        out += "]";
    }

    std::map<int64_t, Second> m_seconds;
    double m_last = -1;
};

}  // namespace perf

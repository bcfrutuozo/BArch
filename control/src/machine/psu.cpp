#include "psu.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <numeric>

#ifdef __linux__
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include <thread>
#endif

namespace psu {
namespace {

using Clock = std::chrono::steady_clock;

constexpr uint16_t kVendor = 0x0DB0;
constexpr std::array<uint16_t, 2> kProducts{0xAA6F, 0x808C};

std::string fmt(const char *f, auto... v) {
    char buf[256];
    std::snprintf(buf, sizeof buf, f, v...);
    return buf;
}

double round(double v, int digits) {
    const double p = std::pow(10.0, digits);
    return std::round(v * p) / p;
}

std::string hex(const Request &r) { return fmt("%02X %02X", r.a, r.b); }

std::string safeguardText(int code) {
    switch (code) {
    case 1: return "a wire over its limit";
    case 2: return "uneven wires";
    case 3: return "a wire over 18 A";
    default: return "status " + std::to_string(code);
    }
}

std::vector<std::string> flagNames() {
    std::vector<std::string> n{"OCP 12 V", "OCP 5 V", "OCP 3.3 V"};
    for (int c = 1; c <= 2; c++)
        for (int w = 1; w <= 6; w++) n.push_back(fmt("OCP connector %d wire %d", c, w));
    n.insert(n.end(), {"over power", "over temperature", "fan failure"});
    return n;
}

// flock shared with psutop and agent/psu.py, best effort: a stuck holder never stops the reading
class Lock {
public:
    Lock() {
#ifdef __linux__
        m_fd = ::open("/run/lock/msi-psu.lock", O_WRONLY | O_CREAT | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC, 0666);
        if (m_fd < 0) return;
        struct stat st {};
        if (::fstat(m_fd, &st) != 0 || !S_ISREG(st.st_mode)) {
            ::close(m_fd);
            m_fd = -1;
            return;
        }
        const auto end = Clock::now() + std::chrono::seconds(1);
        while (::flock(m_fd, LOCK_EX | LOCK_NB) != 0 && Clock::now() < end) std::this_thread::sleep_for(std::chrono::milliseconds(10));
#endif
    }
    ~Lock() {
#ifdef __linux__
        if (m_fd >= 0) ::close(m_fd);
#endif
    }
    Lock(const Lock &) = delete;
    Lock &operator=(const Lock &) = delete;

private:
    [[maybe_unused]] int m_fd = -1;
};

}  // namespace

// PMBus LINEAR11, little endian, as MSI uses it: signed 5-bit exponent, unsigned mantissa
double lin11(std::span<const uint8_t> data, size_t at) {
    const int w = data[at] | data[at + 1] << 8;
    const int exp = w >> 11;
    return std::ldexp(w & 0x7FF, exp > 15 ? exp - 32 : exp);
}

// the reply to `req` (from the register's data on), nothing when the report answers something else
// (another program's request reaches every reader). Throws on a refusal or a short reply.
std::optional<std::vector<uint8_t>> accept(const Request &req, std::span<const uint8_t> raw) {
    if (raw.size() < 2 || raw[0] != req.a || raw[1] != req.b) return std::nullopt;
    if (raw.size() < req.shortest) throw Error("short reply to " + hex(req));
    const bool rest = std::any_of(raw.begin() + 3, raw.end(), [](uint8_t b) { return b != 0; });
    if (raw[2] == 0xFE && (req == kHandshake || !rest)) throw Error("the PSU refused " + hex(req));
    return std::vector<uint8_t>(raw.begin() + 2, raw.end());
}

std::vector<uint8_t> request(hid::Device &dev, const Request &req, int timeoutMs) {
    if (std::find(kRequests.begin(), kRequests.end(), req) == kRequests.end()) throw Error("not an allowed request");
    dev.drain();
    std::array<uint8_t, hid::kReport> out{};
    out[0] = req.a;
    out[1] = req.b;
    dev.write(out);
    const auto end = Clock::now() + std::chrono::milliseconds(timeoutMs);
    for (;;) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - Clock::now()).count();
        if (left <= 0) break;
        const auto raw = dev.read(static_cast<int>(left));
        if (!raw) continue;
        if (auto data = accept(req, *raw)) return *data;
    }
    throw Error("no reply to " + hex(req));
}

Raw read(bool config) {
    const auto found = hid::find(kVendor, kProducts);
    if (!found) throw Error("no supported PSU on USB (its cable goes to JUSB1)");
    try {
        const auto dev = hid::open(found->path);
        const Lock lock;
        request(*dev, kHandshake);
        Raw raw;
        raw.model = found->product == 0xAA6F ? "MPG Ai1300TS" : "MPG Ai1600TS";
        raw.telemetry = request(*dev, kTelemetry);
        const auto optional = [&](const Request &r) -> std::vector<uint8_t> {
            try {
                return request(*dev, r);
            } catch (const Error &) {
                return {};           // the telemetry is worth having without it
            }
        };
        raw.safeguard = optional(kSafeguard);
        raw.flags = optional(kFlags);
        if (config) raw.config = optional(kConfig);
        return raw;
    } catch (const hid::Error &e) {
        throw Error(e.what());
    }
}

Snapshot summarize(const Raw &raw) {
    const std::span<const uint8_t> d = raw.telemetry;
    if (d.size() < 44) throw Error(fmt("short telemetry (%zu bytes)", d.size()));
    std::array<double, 22> v{};
    for (size_t i = 0; i < v.size(); i++) v[i] = lin11(d, i * 2);
    if (v[19] < 10 || v[19] > 14) throw Error(fmt("implausible telemetry (12 V rail at %.2f V)", v[19]));

    Snapshot s;
    s.model = raw.model;
    s.v12 = {round(v[19], 3), round(v[0], 2)};
    s.v5 = {round(v[20], 3), round(v[1], 2)};
    s.v33 = {round(v[21], 3), round(v[2], 2)};
    s.outW = round(v[15], 1);
    s.eff = round(v[16], 2);
    s.temp = round(v[17], 1);
    s.fan = static_cast<int>(v[18]);
    if (s.eff > 30 && s.eff <= 100) s.inW = round(s.outW * 100 / s.eff, 1);

    for (size_t i = 0; i < 2; i++) {
        Connector &c = s.connectors[i];
        c.n = static_cast<int>(i) + 1;
        std::array<double, 6> pins{};
        std::copy_n(v.begin() + 3 + static_cast<long>(i) * 6, 6, pins.begin());
        const auto hot = std::max_element(pins.begin(), pins.end());
        const double sum = std::accumulate(pins.begin(), pins.end(), 0.0);
        const double avg = sum / 6;
        c.hot = static_cast<int>(hot - pins.begin()) + 1;
        c.avg = round(avg, 2);
        c.max = round(*hot, 2);
        c.spread = round(*hot - *std::min_element(pins.begin(), pins.end()), 2);
        c.watts = round(sum * v[19], 1);
        c.inUse = sum > 0;
        for (size_t k = 0; k < 6; k++) c.pins[k] = round(pins[k], 3);
        if (raw.safeguard.size() >= 22) c.safeguard = raw.safeguard[i * 21];
        if (*hot >= kPinRatingA) s.problems.push_back(fmt("connector %d: wire %d carries %.1f A (rated %.1f A)", c.n, c.hot, c.max, kPinRatingA));
        if (avg >= kUnevenMinAvgA && c.spread >= kUnevenA)
            s.problems.push_back(fmt("connector %d: %.1f A between the hottest wire (%d) and the coolest", c.n, c.spread, c.hot));
        if (c.safeguard.value_or(0) != 0)
            s.problems.push_back(fmt("connector %d: the PSU's Safeguard+ reports ", c.n) + safeguardText(*c.safeguard));
    }

    const auto names = flagNames();
    for (size_t i = 0; i < std::min(names.size(), raw.flags.size()); i++)
        if (raw.flags[i]) {
            s.flags.push_back(names[i]);
            s.problems.push_back("protection: " + names[i]);
        }
    if (s.temp >= kHotC) s.problems.push_back(fmt("the PSU is at %.0f °C", s.temp));
    if (raw.config.size() >= 8) {
        const auto &g = raw.config;
        s.config = Config{g[0] == 1, lin11(g, 1), lin11(g, 3), g[5], g[6], g[7]};
        if (!s.config->enabled) s.problems.push_back("the PSU's Safeguard+ protection is off");
    }
    return s;
}

std::vector<std::pair<std::string, double>> metrics(const Snapshot &s) {
    std::vector<std::pair<std::string, double>> rows{{"psu.out_w", s.outW}, {"psu.eff", s.eff}, {"psu.temp", s.temp}, {"psu.fan", s.fan}};
    if (s.inW) rows.emplace_back("psu.in_w", *s.inW);
    for (const auto &[name, r] : {std::pair<const char *, Rail>{"12v", s.v12}, {"5v", s.v5}, {"3v3", s.v33}}) {
        rows.emplace_back(std::string("psu.") + name + ".v", r.volts);
        rows.emplace_back(std::string("psu.") + name + ".a", r.amps);
    }
    for (const auto &c : s.connectors) {
        if (!c.inUse) continue;
        const std::string p = "psu.c" + std::to_string(c.n) + ".";
        rows.insert(rows.end(), {{p + "max", c.max}, {p + "spread", c.spread}, {p + "avg", c.avg}, {p + "watts", c.watts}});
        for (size_t i = 0; i < c.pins.size(); i++) rows.emplace_back(p + "p" + std::to_string(i + 1), c.pins[i]);
    }
    return rows;
}

std::string text(const Snapshot &s) {
    std::string t = s.model + fmt(": %.0f W out", s.outW);
    if (s.inW) t += fmt(", %.0f W from the wall", *s.inW);
    t += fmt(", %.1f%% efficient, %.0f C, fan ", s.eff, s.temp) + (s.fan ? fmt("%d rpm", s.fan) : "stopped");
    t += fmt("\nrails: 12V %.2f V %.1f A, 5V %.2f V %.1f A, 3.3V %.2f V %.1f A", s.v12.volts, s.v12.amps, s.v5.volts, s.v5.amps, s.v33.volts, s.v33.amps);
    for (const auto &c : s.connectors) {
        t += fmt("\n12V-2x6 #%d: ", c.n);
        if (!c.inUse) {
            t += "no current";
            continue;
        }
        t += fmt("%.0f W, wires", c.watts);
        for (double p : c.pins) t += fmt(" %.2f", p);
        t += fmt(" A, spread %.2f A (hottest: %d)", c.spread, c.hot);
    }
    if (s.config)
        t += fmt("\nSafeguard+: %s, wire %.1f A for %d s, uneven %.1f A for %d s, cuts after %d s", s.config->enabled ? "on" : "OFF",
                 s.config->wireA, s.config->wireS, s.config->unevenA, s.config->unevenS, s.config->cutoffS);
    t += "\nproblems: ";
    if (s.problems.empty()) t += "none";
    for (size_t i = 0; i < s.problems.size(); i++) t += (i ? "; " : "") + s.problems[i];
    return t;
}

// ---------------------------------------------------------------- alerts

std::vector<Alert> Watch::sample(const Snapshot &s) {
    std::vector<Alert> out;
    if (fails >= kDownMisses) out.push_back({"Power supply answers again", s.model + " is read over USB again."});
    fails = 0;
    constexpr const char *kReseat = " Stop the load, power off and reseat the GPU's connector.";
    for (size_t i = 0; i < connectors.size(); i++) {
        const Connector &c = s.connectors[i];
        Wires &w = connectors[i];
        const std::map<std::string, std::pair<bool, bool>> conds{          // on, cleared
            {"alarm", {c.max >= kPinAlarmA, c.max < kPinRatingA}},
            {"over", {c.max >= kPinRatingA, c.max < kPinRatingA - 0.5}},
            {"uneven", {c.avg >= kUnevenMinAvgA && c.spread >= kUnevenA, c.avg >= kUnevenMinAvgA && c.spread < kUnevenClearA}}};
        for (const auto &[reason, state] : conds) {
            int &n = w.count[reason];
            n = state.first ? n + 1 : 0;
            if (state.second) w.said.erase(reason);
            if (n < kConfirm || w.said.count(reason)) continue;
            w.said.insert(reason);
            if (reason == "alarm") w.said.insert("over");          // the louder one says it
            const std::string body = reason == "uneven"
                ? fmt("Uneven current: %.1f A between wire %d (%.1f A) and the coolest.", c.spread, c.hot, c.max)
                : fmt("Wire %d carries %.1f A (the contact is rated %.1f A).", c.hot, c.max, kPinRatingA);
            out.push_back({fmt("GPU power connector %d", c.n), body + kReseat, true});
        }
        if (c.safeguard) {
            if (*c.safeguard && *c.safeguard != w.safeguard) {          // its buzzer sounds; it cuts the power after the warning time
                const int cutoff = s.config ? s.config->cutoffS : 180;
                out.push_back({"Power supply protection",
                               fmt("The PSU reports a problem on 12V-2x6 connector %d: ", c.n) + safeguardText(*c.safeguard) +
                                   fmt(". It beeps and powers the PC off in about %d s: reduce the GPU load now, then power off and reseat the cable.", cutoff),
                               true});
            }
            w.safeguard = *c.safeguard;
        }
    }
    std::vector<std::string> fresh;
    for (const auto &f : s.flags)
        if (std::find(flags.begin(), flags.end(), f) == flags.end()) fresh.push_back(f);
    if (!fresh.empty()) {
        std::string names;
        for (const auto &f : fresh) names += (names.empty() ? "" : ", ") + f;
        out.push_back({"Power supply protection triggered", names + ".", true});
    }
    flags = s.flags;
    if (s.temp >= kHotC && !hot) out.push_back({fmt("Power supply at %.0f °C", s.temp), "Above 70 °C: check its fan and the air around it."});
    if (s.temp >= kHotC) hot = true;
    else if (s.temp < kHotClearC) hot = false;
    return out;
}

std::optional<Alert> Watch::missed(const std::string &error) {
    if (fails < 0 || ++fails != kDownMisses) return std::nullopt;
    return Alert{"Power supply stopped answering", "The GPU's wires are not being watched: " + error};
}

}  // namespace psu

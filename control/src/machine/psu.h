// The power supply (MSI MPG Ai1300TS / Ai1600TS) over its USB cable, read only: agent/psu.py in C++, the
// same protocol, limits and words. Writes exist in that protocol (fan, OCP limits, the protection
// itself) and none is here: request() refuses anything outside kRequests.
#pragma once
#include "hid.h"

#include <array>
#include <map>
#include <set>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace psu {

struct Error : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct Request {
    uint8_t a, b;
    size_t shortest;          // shortest valid reply
    bool operator==(const Request &o) const { return a == o.a && b == o.b; }
};
inline constexpr Request kHandshake{0xFA, 0x51, 3};       // after a cold boot it answers nothing before it
inline constexpr Request kTelemetry{0x51, 0xE0, 46};
inline constexpr Request kSafeguard{0x51, 0xC1, 44};      // 12V-2x6 protection: status of each connector
inline constexpr Request kFlags{0x51, 0xE1, 20};          // protection flags
inline constexpr Request kConfig{0x51, 0xC0, 10};         // the PSU's own per-wire limits
inline constexpr std::array kRequests{kHandshake, kTelemetry, kSafeguard, kFlags, kConfig};

// physics of the 12V-2x6 contact (psutop's MeltAlarm), the same for any GPU
inline constexpr double kPinRatingA = 9.5;
inline constexpr double kPinAlarmA = 10.5;
inline constexpr double kUnevenA = 3.0;             // hottest minus coolest wire of a connector...
inline constexpr double kUnevenMinAvgA = 3.0;       // ...while the average wire carries at least this
inline constexpr double kHotC = 70;
inline constexpr double kHotClearC = 60;
inline constexpr double kUnevenClearA = 2.5;
inline constexpr int kConfirm = 2;                  // samples in a row before a wire is reported (one is a load step)
inline constexpr int kDownMisses = 3;

struct Raw {
    std::string model;
    std::vector<uint8_t> telemetry, safeguard, flags, config;       // from the register's data on; empty: no answer
};

struct Connector {
    int n = 0;
    std::array<double, 6> pins{};
    double avg = 0, max = 0, spread = 0, watts = 0;
    int hot = 0;                        // the wire that carries the most, from 1
    bool inUse = false;
    std::optional<int> safeguard;       // the PSU's own verdict, 0 = fine; nothing: it did not say
};

struct Config {
    bool enabled = false;
    double wireA = 0, unevenA = 0;
    int wireS = 0, unevenS = 0, cutoffS = 0;
};

struct Rail {
    double volts = 0, amps = 0;
};

struct Snapshot {
    std::string model;
    double outW = 0, eff = 0, temp = 0;
    int fan = 0;
    std::optional<double> inW;
    Rail v12, v5, v33;
    std::array<Connector, 2> connectors;
    std::vector<std::string> flags, problems;
    std::optional<Config> config;
};

struct Alert {
    std::string title, body;
    bool urgent = false;          // the GPU's cable or the PSU's own protection: through Do Not Disturb
    bool operator==(const Alert &) const = default;
};

// What was already said, kept between samples: agent/psu.py's changes() plus events.py's psu.down/psu.up and the
// psu-hot rule, as notifications (barch-reportd). A wire is said after kConfirm samples in a row and again only once it
// cleared; a Safeguard+ status or a protection flag when it appears; the PSU's silence after kDownMisses misses, once.
struct Watch {
    struct Wires {
        std::map<std::string, int> count;
        std::set<std::string> said;
        int safeguard = 0;
    };
    std::array<Wires, 2> connectors;
    std::vector<std::string> flags;
    bool hot = false;
    int fails = -1;          // -1: it never answered (a PC without one is silent)

    std::vector<Alert> sample(const Snapshot &s);
    std::optional<Alert> missed(const std::string &error);
};

// pure
double lin11(std::span<const uint8_t> data, size_t at);
std::optional<std::vector<uint8_t>> accept(const Request &req, std::span<const uint8_t> raw);
Snapshot summarize(const Raw &raw);
std::string text(const Snapshot &s);
std::vector<std::pair<std::string, double>> metrics(const Snapshot &s);          // the names of agent/psu.py

// I/O
std::vector<uint8_t> request(hid::Device &dev, const Request &req, int timeoutMs = 500);
Raw read(bool config);

}  // namespace psu

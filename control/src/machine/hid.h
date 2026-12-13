// A vendor HID device by its ids: 64-byte reports, without a report number or (numbered) with it as their first byte.
// hid_linux.cpp / hid_win.cpp.
#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace hid {

inline constexpr size_t kReport = 64;

struct Error : std::runtime_error {
    using std::runtime_error::runtime_error;
};

class Device {
public:
    virtual ~Device() = default;
    virtual void write(std::span<const uint8_t, kReport> report) = 0;
    // the next report, or nothing when none came in time
    virtual std::optional<std::vector<uint8_t>> read(int timeoutMs) = 0;
    // forget what arrived before now (other programs' replies reach every reader)
    virtual void drain() = 0;
    // a question asked and answered by feature report (the control pipe)
    virtual std::vector<uint8_t> feature(std::span<const uint8_t, kReport> report) = 0;
};

// reports as they come, asleep in between; with the report number first
class Listener {
public:
    virtual ~Listener() = default;
    virtual std::optional<std::vector<uint8_t>> next() = 0;      // nothing: stopped. Throws when the device is gone
    virtual void stop() = 0;                                     // from any thread
};

// a device spoken to report by report, each of its own length (the MSI controllers, the board's screen), the report
// number first. Feature reports, or output and input reports asked for one at a time (the screen's commands, which
// answer on the control pipe), or output reports written in a row (the screen's files, in 1024-byte pieces)
class Features {
public:
    virtual ~Features() = default;
    virtual void set(std::span<const uint8_t> report) = 0;             // padded with zeros to the device's length
    virtual std::vector<uint8_t> get(uint8_t id, size_t size) = 0;     // the report number first
    virtual void output(std::span<const uint8_t> report) { (void)report; throw Error("no output reports"); }
    virtual std::vector<uint8_t> input(uint8_t id, size_t size) {
        (void)id, (void)size;
        throw Error("no input reports");
    }
    virtual void write(std::span<const uint8_t> report) { (void)report; throw Error("no output reports"); }
};

struct Found {
    std::string path;
    uint16_t product = 0;
};

// usage picks one of a device's several collections: usage page << 16 | usage (0: whichever comes first)
std::optional<Found> find(uint16_t vendor, std::span<const uint16_t> products, uint32_t usage = 0);
// numbered: the device numbers its reports, and the report number is the first of the 64 bytes written and read
std::unique_ptr<Device> open(const std::string &path, bool numbered = false);
std::unique_ptr<Features> features(const std::string &path);
std::unique_ptr<Listener> listen(const std::string &path);      // Windows only

}  // namespace hid

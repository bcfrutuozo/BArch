#include "hid.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <poll.h>
#include <linux/hidraw.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace hid {
namespace {

// a vendor collection's report descriptor opens with its usage page and usage: 06 <low> <high> 09 <usage>
uint32_t usageOf(const std::filesystem::path &sysfs) {
    std::ifstream f(sysfs / "device/report_descriptor", std::ios::binary);
    std::array<uint8_t, 5> b{};
    f.read(reinterpret_cast<char *>(b.data()), b.size());
    if (f.gcount() != 5 || b[0] != 0x06 || b[3] != 0x09) return 0;
    return (static_cast<uint32_t>(b[1]) | static_cast<uint32_t>(b[2]) << 8) << 16 | b[4];
}

class HidRaw final : public Device {
public:
    HidRaw(int fd, bool numbered) : m_fd(fd), m_skip(numbered ? 0 : 1) {}
    ~HidRaw() override { ::close(m_fd); }
    HidRaw(const HidRaw &) = delete;
    HidRaw &operator=(const HidRaw &) = delete;

    void write(std::span<const uint8_t, kReport> report) override {
        std::array<uint8_t, kReport + 1> buf{};          // report id 0 (none), then the report; or the report as it is
        std::copy(report.begin(), report.end(), buf.begin() + m_skip);
        if (::write(m_fd, buf.data(), kReport + m_skip) < 0) throw Error(std::strerror(errno));
    }

    std::optional<std::vector<uint8_t>> read(int timeoutMs) override {
        pollfd p{m_fd, POLLIN, 0};
        if (::poll(&p, 1, timeoutMs) <= 0) return std::nullopt;
        std::vector<uint8_t> buf(kReport);
        const ssize_t n = ::read(m_fd, buf.data(), buf.size());
        if (n < 0) {
            if (errno == EAGAIN || errno == EINTR) return std::nullopt;
            throw Error(std::strerror(errno));
        }
        buf.resize(static_cast<size_t>(n));
        return buf;
    }

    void drain() override {
        while (read(0)) {
        }
    }

    std::vector<uint8_t> feature(std::span<const uint8_t, kReport> report) override {
        std::array<uint8_t, kReport + 1> buf{};
        std::copy(report.begin(), report.end(), buf.begin() + 1);
        if (::ioctl(m_fd, HIDIOCSFEATURE(buf.size()), buf.data()) < 0) throw Error(std::strerror(errno));
        buf.fill(0);
        if (::ioctl(m_fd, HIDIOCGFEATURE(buf.size()), buf.data()) < 0) throw Error(std::strerror(errno));
        return {buf.begin() + 1, buf.end()};
    }

private:
    int m_fd;
    const size_t m_skip;
};

// hidraw sends a feature report at the length given, which the device takes
class HidRawFeatures final : public Features {
public:
    explicit HidRawFeatures(int fd) : m_fd(fd) {}
    ~HidRawFeatures() override { ::close(m_fd); }
    HidRawFeatures(const HidRawFeatures &) = delete;
    HidRawFeatures &operator=(const HidRawFeatures &) = delete;

    void set(std::span<const uint8_t> report) override {
        std::vector<uint8_t> buf(report.begin(), report.end());
        if (::ioctl(m_fd, HIDIOCSFEATURE(buf.size()), buf.data()) < 0) throw Error(std::strerror(errno));
    }

    std::vector<uint8_t> get(uint8_t id, size_t size) override {
        std::vector<uint8_t> buf(size);
        buf[0] = id;
        const int n = ::ioctl(m_fd, HIDIOCGFEATURE(buf.size()), buf.data());
        if (n < 0) throw Error(std::strerror(errno));
        return buf;
    }

    void output(std::span<const uint8_t> report) override {
        std::vector<uint8_t> buf(report.begin(), report.end());
        if (::ioctl(m_fd, HIDIOCSOUTPUT(buf.size()), buf.data()) < 0) throw Error(std::strerror(errno));
    }

    std::vector<uint8_t> input(uint8_t id, size_t size) override {
        std::vector<uint8_t> buf(size);
        buf[0] = id;
        if (::ioctl(m_fd, HIDIOCGINPUT(buf.size()), buf.data()) < 0) throw Error(std::strerror(errno));
        return buf;
    }

    void write(std::span<const uint8_t> report) override {
        if (::write(m_fd, report.data(), report.size()) < 0) throw Error(std::strerror(errno));
    }

private:
    int m_fd;
};

int openRaw(const std::string &path) {
    const int fd = ::open(path.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        if (errno == EACCES) throw Error("no permission to open " + path + " (its udev rule is missing)");
        throw Error(path + ": " + std::strerror(errno));
    }
    return fd;
}

}  // namespace

std::optional<Found> find(uint16_t vendor, std::span<const uint16_t> products, uint32_t usage) {
    std::error_code ec;
    for (const auto &e : std::filesystem::directory_iterator("/sys/class/hidraw", ec)) {
        std::ifstream uevent(e.path() / "device/uevent");
        for (std::string line; std::getline(uevent, line);) {
            unsigned bus = 0, vid = 0, pid = 0;
            if (std::sscanf(line.c_str(), "HID_ID=%x:%x:%x", &bus, &vid, &pid) != 3 || vid != vendor) continue;
            if (std::find(products.begin(), products.end(), pid) == products.end()) continue;
            if (!usage || usageOf(e.path()) == usage)
                return Found{"/dev/" + e.path().filename().string(), static_cast<uint16_t>(pid)};
        }
    }
    return std::nullopt;
}

std::unique_ptr<Device> open(const std::string &path, bool numbered) { return std::make_unique<HidRaw>(openRaw(path), numbered); }
std::unique_ptr<Features> features(const std::string &path) { return std::make_unique<HidRawFeatures>(openRaw(path)); }

// the lights are barch-rgb.service's there, its key included
std::unique_ptr<Listener> listen(const std::string &) { return nullptr; }

}  // namespace hid

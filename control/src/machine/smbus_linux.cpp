// Linux: /dev/i2c-N (i2c-dev), an I2C_SMBUS ioctl per transfer. The graphics card's bus is "NVIDIA i2c adapter 1" of a
// card whose PCI subsystem is ASUS (NvAPI's port 1 on Windows; the other adapters are the monitors' DDC, never touched);
// the memory's is "SMBus PIIX4 adapter port 0". Our udev rule (70-barch-control.rules) gives the session's
// user access to those two; the kernel's i2c-dev and i2c-piix4 modules must be loaded.
#include "smbus.h"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <string>
#include <sys/ioctl.h>
#include <unistd.h>

namespace smbus {
namespace {

namespace fs = std::filesystem;

std::string line(const fs::path &file) {
    std::ifstream f(file);
    std::string s;
    std::getline(f, s);
    return s;
}

class DevBus final : public Bus {
public:
    explicit DevBus(const std::string &path) : m_fd(::open(path.c_str(), O_RDWR | O_CLOEXEC)) {
        if (m_fd < 0) throw Error(path + ": " + std::strerror(errno));
    }
    ~DevBus() override { ::close(m_fd); }
    DevBus(const DevBus &) = delete;
    DevBus &operator=(const DevBus &) = delete;

    void write(uint8_t addr, uint8_t cmd, std::span<const uint8_t> data) override {
        if (data.empty() || data.size() > 2) throw Error("unsupported SMBus write");
        i2c_smbus_data d{};
        if (data.size() == 2) d.word = static_cast<uint16_t>(data[0] | data[1] << 8);          // a word goes low byte first
        else d.byte = data[0];
        if (!xfer(addr, I2C_SMBUS_WRITE, cmd, data.size() == 2 ? I2C_SMBUS_WORD_DATA : I2C_SMBUS_BYTE_DATA, d))
            throw Error(std::string("SMBus write failed: ") + std::strerror(errno));
    }

    uint8_t read(uint8_t addr, uint8_t cmd) override {
        i2c_smbus_data d{};
        if (!xfer(addr, I2C_SMBUS_READ, cmd, I2C_SMBUS_BYTE_DATA, d)) throw Error(std::string("SMBus read failed: ") + std::strerror(errno));
        return d.byte;
    }

    bool present(uint8_t addr) override {
        i2c_smbus_data d{};
        return xfer(addr, I2C_SMBUS_READ, 0, I2C_SMBUS_BYTE, d);
    }

private:
    // I2C_SLAVE and not I2C_SLAVE_FORCE: an address a kernel driver holds is refused
    bool xfer(uint8_t addr, uint8_t rw, uint8_t cmd, uint32_t size, i2c_smbus_data &d) {
        if (::ioctl(m_fd, I2C_SLAVE, static_cast<unsigned long>(addr)) < 0) return false;
        i2c_smbus_ioctl_data a{rw, cmd, size, &d};
        return ::ioctl(m_fd, I2C_SMBUS, &a) >= 0;
    }

    int m_fd;
};

template <typename Match> std::string busOf(Match match) {
    std::error_code ec;
    for (const auto &e : fs::directory_iterator("/sys/class/i2c-dev", ec))
        if (match(e.path())) return "/dev/" + e.path().filename().string();
    return {};
}

}  // namespace

std::unique_ptr<Bus> asusGpu() {
    const std::string path = busOf([](const fs::path &p) {
        // i2c-N -> its adapter -> the card's PCI device
        return line(p / "name").starts_with("NVIDIA i2c adapter 1 ") && line(p / "device/../subsystem_vendor") == "0x1043";
    });
    return path.empty() ? nullptr : std::make_unique<DevBus>(path);
}

std::unique_ptr<Bus> dimms() {
    const std::string path = busOf([](const fs::path &p) { return line(p / "name").starts_with("SMBus PIIX4 adapter port 0 "); });
    return path.empty() ? nullptr : std::make_unique<DevBus>(path);
}

}  // namespace smbus

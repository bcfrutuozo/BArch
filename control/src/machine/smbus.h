// The two SMBus buses with lights on them (ene.h speaks over them): the graphics card's own I2C (ASUS TUF RTX 5090, its
// RGB controller at 0x67) and the memory's (AMD PIIX4 port 0, the Trident Z5 RGB sticks at 0x70-0x77).
// Windows: the card through NvAPI's I2C (port 1, where the RGB controllers are), the memory through PawnIO with its
// signed SmbusPIIX4 module next to the program (build-windows.bat fetches it), which only opens as Administrator.
// Linux: not yet (smbus_linux.cpp): /dev/i2c-* of the nvidia and i2c-piix4 adapters, with i2c-dev.
#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <stdexcept>

namespace smbus {

struct Error : std::runtime_error {
    using std::runtime_error::runtime_error;
};

class Bus {
public:
    virtual ~Bus() = default;
    // SMBus write: one byte (byte data) or two (word), in the order they go on the wire
    virtual void write(uint8_t addr, uint8_t cmd, std::span<const uint8_t> data) = 0;
    virtual uint8_t read(uint8_t addr, uint8_t cmd) = 0;          // byte data
    virtual bool present(uint8_t addr) = 0;                       // something answers a byte read there
};

// nullptr: no such card. Throws when it is there but cannot be reached
std::unique_ptr<Bus> asusGpu();
// nullptr: not an AMD board. Throws when it cannot be reached (not Administrator, PawnIO or its module missing)
std::unique_ptr<Bus> dimms();

}  // namespace smbus

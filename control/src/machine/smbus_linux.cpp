// Linux: not yet. The same buses are /dev/i2c-N (i2c-dev): the "NVIDIA i2c adapter" ones of the card (its PCI ids in
// sysfs) and "SMBus PIIX4 adapter port 0", with an I2C_SMBUS ioctl per transfer; they come with the port of
// agent/rgb.py (barch-rgb.service), which owns the lights there.
#include "smbus.h"

namespace smbus {

std::unique_ptr<Bus> asusGpu() { return nullptr; }
std::unique_ptr<Bus> dimms() { return nullptr; }

}  // namespace smbus

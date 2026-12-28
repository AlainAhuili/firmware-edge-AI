// Fake implementation of i2c_bus.hpp for host tests.
// Simulates one INA219 at address 0x40 with its 6 registers, following the
// datasheet section "Writing to and Reading from the INA219".
#include "i2c_bus.hpp"
#include "fake_i2c_bus.hpp"

#include <array>

namespace {
    std::array<uint16_t, 6> regs{};
}

bool i2c_bus_init(int /*sda*/, int /*scl*/, uint32_t /*frequencyHz*/)
{
    return true;  // no real bus to set up
}

bool i2c_bus_probe(uint8_t device)
{
    return device == fake_ina219::kAddress;
}

bool i2c_bus_write(uint8_t device, const uint8_t* tx, size_t tx_len)
{
    if (device != fake_ina219::kAddress) {
        return false;  // no device answers at this address
    }
    if (tx_len != 1 && tx_len != 3) {
        return false;  // valid: pointer only, or pointer + MSByte + LSByte
    }
    if (tx[0] >= regs.size()) {
        return false;  // the INA219 has registers 0x00..0x05 only
    }
    if (tx_len == 3) {
        regs[tx[0]] = static_cast<uint16_t>((tx[1] << 8) | tx[2]);
    }
    return true;
}

bool i2c_bus_write_read(uint8_t device,
                        const uint8_t* tx, size_t tx_len,
                        uint8_t*       rx, size_t rx_len)
{
    if (device != fake_ina219::kAddress) {
        return false;
    }
    if (tx_len != 1 || rx_len != 2) {
        return false;  // a register read is: 1 byte pointer out, 2 bytes back
    }
    if (tx[0] >= regs.size()) {
        return false;
    }
    const uint16_t raw = regs[tx[0]];
    rx[0] = static_cast<uint8_t>(raw >> 8);    // MSByte first
    rx[1] = static_cast<uint8_t>(raw & 0xFF);  // then LSByte
    return true;
}

namespace fake_ina219 {

void reset()
{
    regs.fill(0);
    regs[0x00] = kConfigPowerOnValue;
}

void set_register(uint8_t reg, uint16_t value)
{
    regs.at(reg) = value;
}

uint16_t get_register(uint8_t reg)
{
    return regs.at(reg);
}

}  // namespace fake_ina219

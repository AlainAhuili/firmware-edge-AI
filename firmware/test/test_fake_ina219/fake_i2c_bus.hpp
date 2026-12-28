// Test helpers for the fake I2C bus (host tests only).
// The fake implements i2c_bus.hpp and simulates one INA219 at address 0x40.
#pragma once

#include <cstdint>

namespace fake_ina219 {

constexpr uint8_t kAddress = 0x40;
constexpr uint16_t kConfigPowerOnValue = 0x399F;  // datasheet: Configuration register reset value

// Restore the power-on register values (Configuration = 0x399F, all others 0).
void reset();

// Direct access to the simulated registers, bypassing the bus.
void set_register(uint8_t reg, uint16_t value);
uint16_t get_register(uint8_t reg);

}  // namespace fake_ina219

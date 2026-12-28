// INA219 current/voltage/power monitor driver.
// Talks to the chip only through i2c_bus.hpp, so it runs unchanged on the
// ESP32 (real bus) and in host tests (fake bus).
#pragma once

#include <cstdint>

class Ina219 {
public:
    struct Config {
        uint8_t address       = 0x40;  // A0/A1 open
        float   shunt_ohms    = 0.1f;  // "R100" resistor on the module
        float   max_current_a = 3.2f;  // largest current to measure
    };

    explicit Ina219(const Config& cfg);

    // Writes the configuration and the calibration register.
    // Must be called once before reading current or power.
    // Returns false on invalid config or bus error.
    bool begin();

    bool read_bus_voltage_v(float& volts);          // voltage at the load
    bool read_shunt_voltage_mv(float& millivolts);  // drop across the shunt
    bool read_current_ma(float& milliamps);         // needs begin()
    bool read_power_mw(float& milliwatts);          // needs begin()

    uint16_t calibration() const { return calibration_; }

private:
    bool read_register(uint8_t reg, uint16_t& value);
    bool write_register(uint8_t reg, uint16_t value);

    Config   cfg_;
    float    current_lsb_a_ = 0.0f;  // amps per bit of the Current register
    uint16_t calibration_   = 0;     // 0 = begin() not done yet
};

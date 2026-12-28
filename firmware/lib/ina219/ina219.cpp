#include "ina219.hpp"

#include <cmath>

#include "i2c_bus.hpp"

namespace {
    // Register map (datasheet, Table 2)
    constexpr uint8_t kRegConfig      = 0x00;
    constexpr uint8_t kRegShunt       = 0x01;
    constexpr uint8_t kRegBus         = 0x02;
    constexpr uint8_t kRegPower       = 0x03;
    constexpr uint8_t kRegCurrent     = 0x04;
    constexpr uint8_t kRegCalibration = 0x05;

    // Power-on default: 32 V range, PGA /8 (+-320 mV), 12-bit, continuous
    constexpr uint16_t kConfigDefault = 0x399F;

    constexpr float kCalibrationScale = 0.04096f;  // datasheet calibration equation
    constexpr float kShuntLsbMv       = 0.01f;     // 10 uV per bit
    constexpr float kBusLsbV          = 0.004f;    // 4 mV per bit
    constexpr float kPowerLsbFactor   = 20.0f;     // Power_LSB = 20 * Current_LSB
}

Ina219::Ina219(const Config& cfg) : cfg_(cfg) {}

bool Ina219::begin()
{
    if (cfg_.shunt_ohms <= 0.0f || cfg_.max_current_a <= 0.0f) {
        return false;
    }

    // Current_LSB = Max_Expected_Current / 2^15
    const float lsb = cfg_.max_current_a / 32768.0f;
    // Cal = trunc(0.04096 / (Current_LSB * R_shunt))
    const float cal = std::floor(kCalibrationScale / (lsb * cfg_.shunt_ohms));
    if (cal < 2.0f || cal > 65534.0f) {
        return false;  // does not fit the 16-bit register
    }
    // Bit 0 of the Calibration register is not used and always reads 0.
    const uint16_t cal_reg = static_cast<uint16_t>(static_cast<uint16_t>(cal) & 0xFFFE);

    if (!write_register(kRegConfig, kConfigDefault)) {
        return false;
    }
    if (!write_register(kRegCalibration, cal_reg)) {
        return false;
    }

    current_lsb_a_ = lsb;
    calibration_   = cal_reg;
    return true;
}

bool Ina219::read_bus_voltage_v(float& volts)
{
    uint16_t raw = 0;
    if (!read_register(kRegBus, raw)) {
        return false;
    }
    // Bits 15..3 hold the value; bit 1 (CNVR) and bit 0 (OVF) are flags.
    volts = static_cast<float>(raw >> 3) * kBusLsbV;
    return true;
}

bool Ina219::read_shunt_voltage_mv(float& millivolts)
{
    uint16_t raw = 0;
    if (!read_register(kRegShunt, raw)) {
        return false;
    }
    // Signed value (two's complement): current can flow both ways.
    millivolts = static_cast<float>(static_cast<int16_t>(raw)) * kShuntLsbMv;
    return true;
}

bool Ina219::read_current_ma(float& milliamps)
{
    if (calibration_ == 0) {
        return false;  // the chip reports 0 until calibrated
    }
    uint16_t raw = 0;
    if (!read_register(kRegCurrent, raw)) {
        return false;
    }
    milliamps = static_cast<float>(static_cast<int16_t>(raw)) * current_lsb_a_ * 1000.0f;
    return true;
}

bool Ina219::read_power_mw(float& milliwatts)
{
    if (calibration_ == 0) {
        return false;
    }
    uint16_t raw = 0;
    if (!read_register(kRegPower, raw)) {
        return false;
    }
    milliwatts = static_cast<float>(raw) * kPowerLsbFactor * current_lsb_a_ * 1000.0f;
    return true;
}

bool Ina219::read_register(uint8_t reg, uint16_t& value)
{
    uint8_t buf[2] = {0, 0};
    if (!i2c_bus_write_read(cfg_.address, &reg, 1, buf, 2)) {
        return false;
    }
    value = static_cast<uint16_t>((buf[0] << 8) | buf[1]);  // MSByte first
    return true;
}

bool Ina219::write_register(uint8_t reg, uint16_t value)
{
    const uint8_t tx[3] = {
        reg,
        static_cast<uint8_t>(value >> 8),    // MSByte first
        static_cast<uint8_t>(value & 0xFF),
    };
    return i2c_bus_write(cfg_.address, tx, 3);
}

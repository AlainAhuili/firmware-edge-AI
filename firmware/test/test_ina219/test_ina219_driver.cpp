// Tests for the INA219 driver against the fake bus.
// Expected values come from the INA219 datasheet (SBOS448G).
#include <unity.h>

#include "fake_i2c_bus.hpp"
#include "ina219.hpp"

namespace {
    constexpr float kTolerance = 0.001f;

    Ina219 make_default_driver()
    {
        return Ina219(Ina219::Config{});  // 0x40, 0.1 ohm, 3.2 A
    }
}

// --- begin() and calibration ---------------------------------------------

void test_begin_writes_default_config()
{
    fake_ina219::set_register(0x00, 0x0000);  // prove begin() writes it
    Ina219 ina = make_default_driver();
    TEST_ASSERT_TRUE(ina.begin());
    TEST_ASSERT_EQUAL_HEX16(0x399F, fake_ina219::get_register(0x00));
}

void test_begin_writes_calibration_from_datasheet_formula()
{
    // Current_LSB = 3.2 A / 32768 = 97.66 uA
    // Cal = trunc(0.04096 / (97.66e-6 * 0.1)) = trunc(4194.3) = 4194
    Ina219 ina = make_default_driver();
    TEST_ASSERT_TRUE(ina.begin());
    TEST_ASSERT_EQUAL_UINT16(4194, ina.calibration());
    TEST_ASSERT_EQUAL_UINT16(4194, fake_ina219::get_register(0x05));
}

void test_begin_rejects_invalid_shunt()
{
    Ina219::Config cfg;
    cfg.shunt_ohms = 0.0f;
    Ina219 ina(cfg);
    TEST_ASSERT_FALSE(ina.begin());
    TEST_ASSERT_EQUAL_HEX16(0x0000, fake_ina219::get_register(0x05));
}

void test_begin_fails_when_no_device_answers()
{
    Ina219::Config cfg;
    cfg.address = 0x41;
    Ina219 ina(cfg);
    TEST_ASSERT_FALSE(ina.begin());
}

// --- conversions -----------------------------------------------------------

void test_bus_voltage_ignores_flag_bits()
{
    // 12.000 V = 3000 * 4 mV -> 3000 << 3 = 0x5DC0, plus CNVR flag (bit 1)
    fake_ina219::set_register(0x02, 0x5DC2);
    Ina219 ina = make_default_driver();
    float volts = 0.0f;
    TEST_ASSERT_TRUE(ina.read_bus_voltage_v(volts));
    TEST_ASSERT_FLOAT_WITHIN(kTolerance, 12.0f, volts);
}

void test_shunt_voltage_is_signed()
{
    Ina219 ina = make_default_driver();
    float mv = 0.0f;

    fake_ina219::set_register(0x01, 1000);  // 1000 * 10 uV = 10 mV
    TEST_ASSERT_TRUE(ina.read_shunt_voltage_mv(mv));
    TEST_ASSERT_FLOAT_WITHIN(kTolerance, 10.0f, mv);

    fake_ina219::set_register(0x01, 0xFC18);  // -1000 in two's complement
    TEST_ASSERT_TRUE(ina.read_shunt_voltage_mv(mv));
    TEST_ASSERT_FLOAT_WITHIN(kTolerance, -10.0f, mv);
}

void test_current_uses_current_lsb()
{
    Ina219 ina = make_default_driver();
    TEST_ASSERT_TRUE(ina.begin());
    float ma = 0.0f;

    fake_ina219::set_register(0x04, 1024);  // 1024 * 97.66 uA = 100 mA
    TEST_ASSERT_TRUE(ina.read_current_ma(ma));
    TEST_ASSERT_FLOAT_WITHIN(kTolerance, 100.0f, ma);

    fake_ina219::set_register(0x04, 0xFE00);  // -512 -> -50 mA
    TEST_ASSERT_TRUE(ina.read_current_ma(ma));
    TEST_ASSERT_FLOAT_WITHIN(kTolerance, -50.0f, ma);
}

void test_power_uses_twenty_times_current_lsb()
{
    Ina219 ina = make_default_driver();
    TEST_ASSERT_TRUE(ina.begin());
    float mw = 0.0f;

    fake_ina219::set_register(0x03, 100);  // 100 * 20 * 97.66 uA = 195.3125 mW
    TEST_ASSERT_TRUE(ina.read_power_mw(mw));
    TEST_ASSERT_FLOAT_WITHIN(kTolerance, 195.3125f, mw);
}

void test_current_and_power_need_begin()
{
    Ina219 ina = make_default_driver();
    float value = 123.0f;
    TEST_ASSERT_FALSE(ina.read_current_ma(value));
    TEST_ASSERT_FALSE(ina.read_power_mw(value));
    TEST_ASSERT_EQUAL_FLOAT(123.0f, value);  // output untouched on failure
}

void test_reads_fail_on_bus_error()
{
    Ina219::Config cfg;
    cfg.address = 0x41;  // nobody answers
    Ina219 ina(cfg);
    float value = 0.0f;
    TEST_ASSERT_FALSE(ina.read_bus_voltage_v(value));
    TEST_ASSERT_FALSE(ina.read_shunt_voltage_mv(value));
}

void run_driver_tests()
{
    RUN_TEST(test_begin_writes_default_config);
    RUN_TEST(test_begin_writes_calibration_from_datasheet_formula);
    RUN_TEST(test_begin_rejects_invalid_shunt);
    RUN_TEST(test_begin_fails_when_no_device_answers);
    RUN_TEST(test_bus_voltage_ignores_flag_bits);
    RUN_TEST(test_shunt_voltage_is_signed);
    RUN_TEST(test_current_uses_current_lsb);
    RUN_TEST(test_power_uses_twenty_times_current_lsb);
    RUN_TEST(test_current_and_power_need_begin);
    RUN_TEST(test_reads_fail_on_bus_error);
}

// Host tests for the fake INA219 bus itself (pio test -e native).
// They pin down the fake's behaviour before the INA219 driver is tested against it.
#include <unity.h>

#include "fake_i2c_bus.hpp"
#include "i2c_bus.hpp"

void setUp()
{
    fake_ina219::reset();
}
void tearDown() {}

void test_probe_answers_only_at_ina219_address()
{
    TEST_ASSERT_TRUE(i2c_bus_probe(0x40));
    TEST_ASSERT_FALSE(i2c_bus_probe(0x41));
}

void test_reset_restores_power_on_config()
{
    fake_ina219::set_register(0x00, 0x1234);
    fake_ina219::reset();
    TEST_ASSERT_EQUAL_HEX16(0x399F, fake_ina219::get_register(0x00));
    TEST_ASSERT_EQUAL_HEX16(0x0000, fake_ina219::get_register(0x05));
}

void test_write_three_bytes_stores_value_msbyte_first()
{
    const uint8_t tx[3] = {0x05, 0x10, 0x00};  // Calibration = 0x1000
    TEST_ASSERT_TRUE(i2c_bus_write(0x40, tx, 3));
    TEST_ASSERT_EQUAL_HEX16(0x1000, fake_ina219::get_register(0x05));
}

void test_write_pointer_only_is_accepted_and_changes_nothing()
{
    const uint8_t tx[1] = {0x02};
    TEST_ASSERT_TRUE(i2c_bus_write(0x40, tx, 1));
    TEST_ASSERT_EQUAL_HEX16(0x0000, fake_ina219::get_register(0x02));
}

void test_write_with_invalid_length_fails()
{
    const uint8_t tx[3] = {0x05, 0x10, 0x00};
    TEST_ASSERT_FALSE(i2c_bus_write(0x40, tx, 2));
    TEST_ASSERT_EQUAL_HEX16(0x0000, fake_ina219::get_register(0x05));
}

void test_write_to_unknown_register_fails()
{
    const uint8_t tx[3] = {0x06, 0xAB, 0xCD};
    TEST_ASSERT_FALSE(i2c_bus_write(0x40, tx, 3));
}

void test_write_to_wrong_address_fails()
{
    const uint8_t tx[3] = {0x05, 0x10, 0x00};
    TEST_ASSERT_FALSE(i2c_bus_write(0x41, tx, 3));
    TEST_ASSERT_EQUAL_HEX16(0x0000, fake_ina219::get_register(0x05));
}

void test_read_returns_msbyte_then_lsbyte()
{
    fake_ina219::set_register(0x02, 0x3E80);
    const uint8_t reg = 0x02;
    uint8_t rx[2] = {0, 0};
    TEST_ASSERT_TRUE(i2c_bus_write_read(0x40, &reg, 1, rx, 2));
    TEST_ASSERT_EQUAL_HEX8(0x3E, rx[0]);
    TEST_ASSERT_EQUAL_HEX8(0x80, rx[1]);
}

void test_read_with_wrong_lengths_fails()
{
    const uint8_t reg = 0x02;
    uint8_t rx[2] = {0, 0};
    TEST_ASSERT_FALSE(i2c_bus_write_read(0x40, &reg, 1, rx, 1));
    TEST_ASSERT_FALSE(i2c_bus_write_read(0x40, &reg, 2, rx, 2));
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_probe_answers_only_at_ina219_address);
    RUN_TEST(test_reset_restores_power_on_config);
    RUN_TEST(test_write_three_bytes_stores_value_msbyte_first);
    RUN_TEST(test_write_pointer_only_is_accepted_and_changes_nothing);
    RUN_TEST(test_write_with_invalid_length_fails);
    RUN_TEST(test_write_to_unknown_register_fails);
    RUN_TEST(test_write_to_wrong_address_fails);
    RUN_TEST(test_read_returns_msbyte_then_lsbyte);
    RUN_TEST(test_read_with_wrong_lengths_fails);
    return UNITY_END();
}

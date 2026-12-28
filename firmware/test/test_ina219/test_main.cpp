// Host tests (pio test -e native): the fake INA219 bus and the INA219 driver.
#include <unity.h>

#include "fake_i2c_bus.hpp"

void run_fake_bus_tests();
void run_driver_tests();

void setUp()
{
    fake_ina219::reset();  // every test starts from a freshly powered chip
}
void tearDown() {}

int main()
{
    UNITY_BEGIN();
    run_fake_bus_tests();
    run_driver_tests();
    return UNITY_END();
}

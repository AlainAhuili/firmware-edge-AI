#pragma once

#include <cstddef>
#include <cstdint>

// Set up the I2C bus on the given pins and clock frequency.
// Return true on success; false if the bus could not be created. 
bool i2c_bus_init(int sda, int scl, uint32_t frequencyHz);

// Send the device address on the bus, transfer tx_len bytes and receive rx_len bytes.
// Return true on success; false if no answer or timeout(rx content then invalid).
bool i2c_bus_write_read(uint8_t device,
                        const uint8_t* tx, size_t tx_len,
                        uint8_t*       rx, size_t rx_len);

// Send the device address on the bus, transfer tx_len bytes.
// Return true on success; false if no answer or timeout.
bool i2c_bus_write(uint8_t device,
                        const uint8_t* tx, size_t tx_len);
                       

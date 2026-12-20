#include "i2c_bus.hpp"
#include "driver/i2c_master.h"
#include "esp_log.h"


namespace {    
    i2c_master_bus_handle_t g_i2c_bus = nullptr;
    uint32_t g_frequencyHz = 0;
    constexpr int kI2cTimeoutMs = 50;

    bool add_device(uint8_t device, i2c_master_dev_handle_t &dev)
    {
        
        i2c_device_config_t dev_cfg = {};
        dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
        dev_cfg.device_address = device;
        dev_cfg.scl_speed_hz = g_frequencyHz;

        esp_err_t err = i2c_master_bus_add_device(g_i2c_bus, &dev_cfg, &dev);
        if (err != ESP_OK) {
            ESP_LOGE("i2c_bus", "Failed to add I2C device: %s", esp_err_to_name(err));
            return false;
        }       

        return true;
    }

} // namespace

bool i2c_bus_init(int sda, int scl, uint32_t frequencyHz)
{
    if (g_i2c_bus != nullptr) {
        ESP_LOGE("i2c_bus", "I2C bus already initialized");
        return false;
    }

    i2c_master_bus_config_t cfg = {};
    cfg.sda_io_num = static_cast<gpio_num_t>(sda);
    cfg.scl_io_num = static_cast<gpio_num_t>(scl);
    cfg.flags.enable_internal_pullup = true;  // the breakout boards also have pull-ups
    cfg.glitch_ignore_cnt = 7;
    cfg.i2c_port = I2C_NUM_0;
    cfg.clk_source = I2C_CLK_SRC_DEFAULT;
    

    esp_err_t err = i2c_new_master_bus(&cfg, &g_i2c_bus);
    if (err != ESP_OK) {
        ESP_LOGE("i2c_bus", "Failed to create I2C master bus: %s", esp_err_to_name(err));
        g_i2c_bus = nullptr;
        return false;
    }

    g_frequencyHz = frequencyHz;

    esp_log_level_set("i2c.master", ESP_LOG_NONE);

    return true;
}

bool i2c_bus_write_read(uint8_t device,
                        const uint8_t* tx, size_t tx_len,
                        uint8_t*       rx, size_t rx_len)
{
    if (g_i2c_bus == nullptr) {
        ESP_LOGE("i2c_bus", "I2C bus not initialized");
        return false;
    }

    i2c_master_dev_handle_t dev = nullptr;
    if (!add_device(device, dev)) {
        return false;
    }

    esp_err_t err = i2c_master_transmit_receive(dev, tx, tx_len, rx, rx_len, kI2cTimeoutMs);
    i2c_master_bus_rm_device(dev);
    if (err != ESP_OK) {
        ESP_LOGE("i2c_bus", "I2C write-read failed: %s", esp_err_to_name(err));
        return false;
    }

    return true;
}


bool i2c_bus_write(uint8_t device,
                        const uint8_t* tx, size_t tx_len)
{
    if (g_i2c_bus == nullptr) {
        ESP_LOGE("i2c_bus", "I2C bus not initialized");
        return false;
    }

    i2c_master_dev_handle_t dev = nullptr;
    if (!add_device(device, dev)) {
        return false;
    }    
    
    esp_err_t err = i2c_master_transmit(dev, tx, tx_len, kI2cTimeoutMs);
    i2c_master_bus_rm_device(dev);
    if (err != ESP_OK) {
        ESP_LOGE("i2c_bus", "I2C write failed: %s", esp_err_to_name(err));
        return false;
    }
    return true;
}

bool i2c_bus_probe(uint8_t device)
{
    if (g_i2c_bus == nullptr) {
        ESP_LOGE("i2c_bus", "I2C bus not initialized");
        return false;
    }
    return i2c_master_probe(g_i2c_bus, device, kI2cTimeoutMs) == ESP_OK;
}
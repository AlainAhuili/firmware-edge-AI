// Board check plus sensor-window walking skeleton, ESP-IDF version.
//
// Verifies that the board is the expected N16R8 (16 MB flash, 8 MB PSRAM),
// scans the I2C bus for the MPU-6050, OLED and INA219, reads the MPU-6050's
// WHO_AM_I register, and blinks the on-board RGB LED green (all checks
// passed) or red. Press the BOOT button to run the check again.
//
// After the first check, a separate task samples an analog input at 100 Hz
// into a sliding window and prints the window mean. The model inference step
// replaces that print in a later iteration.
//
// Uses ESP-IDF's native APIs: the i2c_master driver, esp_flash/esp_psram for
// the memory checks, the RMT-based led_strip component for the WS2812, and
// the adc_oneshot driver for the analog input.

#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "board_config.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_chip_info.h"
#include "esp_err.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_psram.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led_strip.h"
#include "ring_buffer.h"
#include "sdkconfig.h"
#include "i2c_bus.hpp"
#include "ina219.hpp"

namespace {

constexpr uint32_t kBlinkHalfPeriodMs = 500;
constexpr uint32_t kButtonPollMs = 20;
constexpr int kButtonDebouncePolls = 3;  // 3 x 20 ms = 60 ms stable press
constexpr uint8_t kLedBrightness = 40;

// Sensor window: 100 Hz sampling, 32-sample window, mean printed at 10 Hz.
constexpr uint32_t kSamplePeriodMs = 10;
constexpr std::size_t kWindowSize = 32;
constexpr uint32_t kPrintEverySamples = 10;
constexpr uint32_t kSamplerStackBytes = 4096;
constexpr UBaseType_t kSamplerPriority = 5;

int g_checks_failed = 0;
led_strip_handle_t g_led = nullptr;

void check(bool ok, const char* what)
{
    std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) {
        ++g_checks_failed;
    }
}

const char* name_for_address(uint8_t address)
{
    switch (address) {
        case 0x68:
        case 0x69:
            return "MPU-6050 accelerometer/gyro";
        case 0x3C:
        case 0x3D:
            return "SSD1306 OLED";
        case 0x40:
            return "INA219 current sensor";
        default:
            return "unknown device";
    }
}

// ---------------------------------------------------------------- hardware init

void init_led()
{
    led_strip_config_t strip_cfg = {};
    strip_cfg.strip_gpio_num = board::kRgbLedGpio;
    strip_cfg.max_leds = 1;
    strip_cfg.led_model = LED_MODEL_WS2812;

    led_strip_rmt_config_t rmt_cfg = {};
    rmt_cfg.resolution_hz = 10 * 1000 * 1000;  // 10 MHz: 0.1 us per RMT tick

    ESP_ERROR_CHECK(led_strip_new_rmt_device(&strip_cfg, &rmt_cfg, &g_led));
    ESP_ERROR_CHECK(led_strip_clear(g_led));
}

void set_led(uint8_t red, uint8_t green)
{
    ESP_ERROR_CHECK(led_strip_set_pixel(g_led, 0, red, green, 0));
    ESP_ERROR_CHECK(led_strip_refresh(g_led));
}

void init_boot_button()
{
    gpio_config_t cfg = {};
    cfg.pin_bit_mask = 1ULL << board::kBootButtonGpio;
    cfg.mode = GPIO_MODE_INPUT;
    cfg.pull_up_en = GPIO_PULLUP_ENABLE;
    cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
    cfg.intr_type = GPIO_INTR_DISABLE;
    ESP_ERROR_CHECK(gpio_config(&cfg));
}

bool boot_button_pressed()
{
    return gpio_get_level(static_cast<gpio_num_t>(board::kBootButtonGpio)) == 0;
}

// ---------------------------------------------------------------- sensor window

// Owns the ADC unit and the window; both are only touched from this task, so
// the (not thread-safe) RingBuffer needs no lock.
void sampler_task(void* /*arg*/)
{
    adc_unit_t unit = ADC_UNIT_1;
    adc_channel_t channel = ADC_CHANNEL_0;
    ESP_ERROR_CHECK(adc_oneshot_io_to_channel(board::kSensorAdcGpio, &unit, &channel));

    adc_oneshot_unit_handle_t adc = nullptr;
    adc_oneshot_unit_init_cfg_t unit_cfg = {};
    unit_cfg.unit_id = unit;
    unit_cfg.ulp_mode = ADC_ULP_MODE_DISABLE;
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_cfg, &adc));

    adc_oneshot_chan_cfg_t chan_cfg = {};
    chan_cfg.atten = ADC_ATTEN_DB_12;         // full 0..~3.1 V input range
    chan_cfg.bitwidth = ADC_BITWIDTH_12;      // 0..4095, as analogReadResolution(12)
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc, channel, &chan_cfg));

    RingBuffer<uint16_t, kWindowSize> window;
    uint32_t samples = 0;
    TickType_t last_wake = xTaskGetTickCount();

    for (;;) {
        // Fixed-rate wake-up: no drift from the time spent in the loop body.
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(kSamplePeriodMs));

        int raw = 0;
        if (adc_oneshot_read(adc, channel, &raw) != ESP_OK) {
            continue;
        }

        if (window.full()) {
            uint16_t oldest = 0;
            window.pop(oldest);  // slide the window by one sample
        }
        window.push(static_cast<uint16_t>(raw));

        if (window.full() && ++samples % kPrintEverySamples == 0) {
            std::printf("mean=%.1f\n", static_cast<double>(window_mean(window)));
        }
    }
}

void start_sampler()
{
    const BaseType_t ok = xTaskCreate(sampler_task, "sampler", kSamplerStackBytes, nullptr,
                                      kSamplerPriority, nullptr);
    ESP_ERROR_CHECK(ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
}

// ---------------------------------------------------------------- checks

void report_chip()
{
    esp_chip_info_t info;
    esp_chip_info(&info);

    uint32_t flash_bytes = 0;
    const esp_err_t flash_err = esp_flash_get_size(nullptr, &flash_bytes);
    const size_t psram_bytes = esp_psram_is_initialized() ? esp_psram_get_size() : 0;

    std::printf("Chip\n");
    std::printf("  Model: ESP32-S3 rev v%d.%d, %d cores @ %d MHz\n", info.revision / 100,
                info.revision % 100, info.cores, CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ);
    std::printf("  Flash: %" PRIu32 " MB\n", flash_bytes / (1024u * 1024u));
    std::printf("  PSRAM: %zu MB (free %zu KB)\n", psram_bytes / (1024u * 1024u),
                heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024u);
    std::printf("  Internal heap free: %zu KB\n",
                heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024u);
    std::printf("  ESP-IDF: %s\n", esp_get_idf_version());

    check(info.model == CHIP_ESP32S3, "chip is an ESP32-S3");
    check(flash_err == ESP_OK && flash_bytes == board::kExpectedFlashBytes, "16 MB flash");
    check(psram_bytes >= board::kExpectedPsramBytes - 512u * 1024u,
          "8 MB PSRAM (a few hundred KB are reserved by the system)");
}

bool i2c_device_present(uint8_t address)
{
   return i2c_bus_probe(address);
}

int scan_i2c_bus()
{
    std::printf("I2C scan (SDA=%d, SCL=%d)\n", board::kI2cSda, board::kI2cScl);
    int found = 0;
    for (uint8_t address = 0x08; address < 0x78; ++address) {
        if (i2c_device_present(address)) {
            std::printf("  0x%02X  %s\n", address, name_for_address(address));
            ++found;
        }
    }
    if (found == 0) {
        std::printf("  no devices: check wiring (VCC 3V3, GND, SDA, SCL)\n");
    }
    return found;
}

bool read_register(uint8_t device, uint8_t reg, uint8_t& value)
{
    // Write the register address, then read one byte (repeated start).
    return i2c_bus_write_read(device, &reg, 1, &value, 1);
}

void check_mpu6050()
{
    std::printf("MPU-6050\n");
    uint8_t who_am_i = 0;
    if (!read_register(board::kMpu6050Address, board::kMpuWhoAmIRegister, who_am_i)) {
        check(false, "MPU-6050 answers at 0x68");
        return;
    }
    std::printf("  WHO_AM_I = 0x%02X\n", who_am_i);
    const bool genuine = who_am_i == 0x68;
    const bool clone = who_am_i == 0x70 || who_am_i == 0x72;
    check(genuine || clone,
          genuine ? "genuine MPU-6050" : "MPU-6500-compatible clone (usable)");
}

void check_ina219()
{
    std::printf("INA219\n");
    Ina219::Config cfg;
    cfg.address = board::kIna219Address;  // 0.1 ohm shunt, 3.2 A range (defaults)
    Ina219 ina(cfg);
    if (!ina.begin()) {
        check(false, "INA219 configured and calibrated");
        return;
    }
    std::printf("  calibration = %u\n", static_cast<unsigned>(ina.calibration()));

    // The Current and Power registers are only updated by the next conversion
    // after calibration (12-bit: about 0.6 ms for shunt + bus), so wait a moment.
    vTaskDelay(pdMS_TO_TICKS(2));

    float bus_v = 0.0f;
    float shunt_mv = 0.0f;
    float current_ma = 0.0f;
    float power_mw = 0.0f;
    const bool ok = ina.read_bus_voltage_v(bus_v) && ina.read_shunt_voltage_mv(shunt_mv) &&
                    ina.read_current_ma(current_ma) && ina.read_power_mw(power_mw);
    if (ok) {
        std::printf("  bus %.3f V | shunt %.2f mV | current %.2f mA | power %.2f mW\n",
                    static_cast<double>(bus_v), static_cast<double>(shunt_mv),
                    static_cast<double>(current_ma), static_cast<double>(power_mw));
    }
    check(ok, "INA219 readings");
}

void run_board_check()
{
    g_checks_failed = 0;
    std::printf("\n=== firmware-edge-AI board check ===\n");
    report_chip();

    scan_i2c_bus();
    if (i2c_device_present(board::kMpu6050Address)) {
        check_mpu6050();
    } else {
        std::printf("MPU-6050 not found at 0x68 (skipping WHO_AM_I check)\n");
    }
    if (i2c_device_present(board::kIna219Address)) {
        check_ina219();
    } else {
        std::printf("INA219 not found at 0x40 (skipping readings)\n");
    }

    std::printf("=== %s: %d check(s) failed ===\n",
                g_checks_failed == 0 ? "ALL PASSED" : "ATTENTION", g_checks_failed);
    std::printf("(press the BOOT button to run the check again)\n");
    std::fflush(stdout);
}

}  // namespace

extern "C" void app_main(void)
{
    init_led();
    init_boot_button();
    if (!i2c_bus_init(board::kI2cSda, board::kI2cScl, board::kI2cFrequencyHz)) {
        ESP_LOGE("main", "Failed to initialize I2C bus");
        return;
    }

    // Give the serial monitor time to attach after reset.
    vTaskDelay(pdMS_TO_TICKS(board::kStartupDelayMs));
    run_board_check();
    start_sampler();

    // Main loop: poll the BOOT button (debounced, edge-triggered) and blink
    // the LED green (all passed) or red (a check failed).
    TickType_t last_toggle = xTaskGetTickCount();
    bool led_on = false;
    bool button_was_down = false;
    int pressed_polls = 0;

    for (;;) {
        pressed_polls = boot_button_pressed() ? pressed_polls + 1 : 0;
        const bool button_down = pressed_polls >= kButtonDebouncePolls;
        if (button_down && !button_was_down) {
            run_board_check();
        }
        button_was_down = button_down;

        const TickType_t now = xTaskGetTickCount();
        if (now - last_toggle >= pdMS_TO_TICKS(kBlinkHalfPeriodMs)) {
            last_toggle = now;
            led_on = !led_on;
            if (led_on) {
                const uint8_t red = g_checks_failed ? kLedBrightness : 0;
                const uint8_t green = g_checks_failed ? 0 : kLedBrightness;
                set_led(red, green);
            } else {
                ESP_ERROR_CHECK(led_strip_clear(g_led));
            }
        }

        vTaskDelay(pdMS_TO_TICKS(kButtonPollMs));
    }
}

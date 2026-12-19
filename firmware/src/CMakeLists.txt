# Main application component
idf_component_register(
    SRCS "main.cpp" "i2c_bus.cpp"
    INCLUDE_DIRS "${CMAKE_SOURCE_DIR}/include" "${CMAKE_SOURCE_DIR}/lib/sensor_window"
    PRIV_REQUIRES driver esp_adc esp_psram spi_flash
)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra)

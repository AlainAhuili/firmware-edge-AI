# Main application component
idf_component_register(
    SRCS "main.cpp"
    INCLUDE_DIRS "${CMAKE_SOURCE_DIR}/include"
    PRIV_REQUIRES driver esp_psram spi_flash
)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra)

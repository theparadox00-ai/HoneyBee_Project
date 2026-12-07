# Application entry point lives in main/, all modules live in ../src/
file(GLOB SN_SOURCES "${CMAKE_CURRENT_LIST_DIR}/*.c" "${CMAKE_CURRENT_LIST_DIR}/../src/*.c")

idf_component_register(
    SRCS ${SN_SOURCES}
    INCLUDE_DIRS "." "../src"
    PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_i2s esp_driver_sdspi
                  esp_driver_spi fatfs sdmmc vfs esp_wifi esp_netif esp_event nvs_flash
                  esp-tls esp_http_client mbedtls esp_timer
)

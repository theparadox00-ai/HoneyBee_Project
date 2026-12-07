# Sources live in ../src, headers in ../inc. Drop a new .c into src/ and its
# .h into inc/ and it is picked up automatically (re-run idf.py reconfigure).
file(GLOB SN_SOURCES "${CMAKE_CURRENT_LIST_DIR}/../src/*.c")

idf_component_register(
    SRCS ${SN_SOURCES}
    INCLUDE_DIRS "../inc"
    PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_i2s esp_driver_sdspi
                  esp_driver_spi fatfs sdmmc vfs esp_wifi esp_netif esp_event nvs_flash
                  esp-tls esp_http_client mbedtls esp_timer
)

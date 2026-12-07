idf_component_register(
    SRCS "app_main.c" "power.c" "i2c_bus.c" "sht4x.c" "ds3231.c" "max17043.c"
         "hx711.c" "loadcell.c" "storage.c" "audio.c" "clock.c" "net.c"
         "mailer.c" "drive.c" "report.c" "scheduler.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_i2s esp_driver_sdspi
                  esp_driver_spi fatfs sdmmc vfs esp_wifi esp_netif esp_event nvs_flash
                  esp-tls esp_http_client mbedtls esp_timer
)

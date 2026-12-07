#include "power.h"
#include "storage.h"
#include "driver/gpio.h"
#include "esp_sleep.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "power";

void power_init(void)
{
    gpio_hold_dis(CONFIG_SN_PIN_PERIPH_POWER);
    gpio_reset_pin(CONFIG_SN_PIN_PERIPH_POWER);
    gpio_set_direction(CONFIG_SN_PIN_PERIPH_POWER, GPIO_MODE_OUTPUT);
    gpio_set_level(CONFIG_SN_PIN_PERIPH_POWER, 1);
    vTaskDelay(pdMS_TO_TICKS(100));
}

void power_sleep(uint32_t seconds)
{
    storage_unmount();

    /* SD chip select low so the unpowered card does not back-feed through it. */
    gpio_reset_pin(CONFIG_SN_PIN_SD_CS);
    gpio_set_direction(CONFIG_SN_PIN_SD_CS, GPIO_MODE_OUTPUT);
    gpio_set_level(CONFIG_SN_PIN_SD_CS, 0);

    /* Peripherals off, and keep them off while the chip sleeps. */
    gpio_set_level(CONFIG_SN_PIN_PERIPH_POWER, 0);
    gpio_hold_en(CONFIG_SN_PIN_PERIPH_POWER);
    gpio_deep_sleep_hold_en();

    if (seconds > 0) {
        ESP_LOGI(TAG, "Deep sleep for %lu s", (unsigned long)seconds);
        esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000ULL);
    } else {
        ESP_LOGW(TAG, "Deep sleep with no wake timer (reset to resume)");
    }
    vTaskDelay(pdMS_TO_TICKS(50)); /* let the log drain */
    esp_deep_sleep_start();
}

#include "loadcell.h"
#include "hx711.h"
#include "storage.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "loadcell";
#define CAL_FACTOR (CONFIG_SN_LC_CALIBRATION_X1000 / 1000.0f)

bool loadcell_load_offset(int32_t *offset)
{
    long v;
    if (!storage_read_long(SN_OFFSET_FILE, &v)) return false;
    *offset = (int32_t)v;
    ESP_LOGI(TAG, "offset loaded from SD: %ld", v);
    return true;
}

bool loadcell_measure(int32_t *offset, bool *offset_ready, float *grams)
{
    hx711_begin();

    if (!*offset_ready) {
        if (loadcell_load_offset(offset)) {
            *offset_ready = true;
        } else {
            ESP_LOGW(TAG, "no tare offset stored: remove all weight, taring in 10 s");
            vTaskDelay(pdMS_TO_TICKS(10000));
            int32_t raw;
            if (!hx711_read_average(10, &raw)) {
                ESP_LOGE(TAG, "HX711 not responding, tare failed");
                hx711_power_down();
                return false;
            }
            *offset = raw;
            *offset_ready = true;
            storage_write_long(SN_OFFSET_FILE, raw);
            ESP_LOGI(TAG, "tare offset %ld saved to SD", (long)raw);
        }
    } else {
        ESP_LOGI(TAG, "using RTC-memory offset %ld", (long)*offset);
    }

    vTaskDelay(pdMS_TO_TICKS(500));         /* let the HX711 settle after power-up */
    int32_t raw;
    bool ok = hx711_read_average(5, &raw);
    hx711_power_down();
    if (!ok) {
        ESP_LOGW(TAG, "HX711 not ready");
        return false;
    }
    *grams = (raw - *offset) / CAL_FACTOR;
    ESP_LOGI(TAG, "weight %.2f g", *grams);
    return true;
}


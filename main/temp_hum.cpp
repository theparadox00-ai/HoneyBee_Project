#include "sht4x.h"
#include "i2c_bus.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "sht4x";
static i2c_master_dev_handle_t s_dev;

static uint8_t crc8(const uint8_t *d, int n)
{
    uint8_t crc = 0xFF;
    for (int i = 0; i < n; i++) {
        crc ^= d[i];
        for (int b = 0; b < 8; b++) crc = (crc & 0x80) ? (crc << 1) ^ 0x31 : crc << 1;
    }
    return crc;
}

static bool cmd_read6(uint8_t cmd, int wait_ms, uint8_t out[6])
{
    if (i2c_master_transmit(s_dev, &cmd, 1, 100) != ESP_OK) return false;
    vTaskDelay(pdMS_TO_TICKS(wait_ms));
    if (i2c_master_receive(s_dev, out, 6, 100) != ESP_OK) return false;
    return crc8(out, 2) == out[2] && crc8(out + 3, 2) == out[5];
}

bool sht4x_init(void)
{
    if (!s_dev) s_dev = i2c_bus_add(0x44);
    if (!s_dev) return false;
    uint8_t reset = 0x94;
    i2c_master_transmit(s_dev, &reset, 1, 100);
    vTaskDelay(pdMS_TO_TICKS(10));
    uint8_t b[6];
    if (!cmd_read6(0x89, 2, b)) {
        ESP_LOGW(TAG, "serial number read failed");
        return false;
    }
    ESP_LOGI(TAG, "OK, serial %lu",
             (unsigned long)((uint32_t)b[0] << 24 | b[1] << 16 | b[3] << 8 | b[4]));
    return true;
}

bool sht4x_read(float *temp_c, float *rh_pct)
{
    uint8_t b[6];
    if (!s_dev || !cmd_read6(0xFD, 10, b)) { /* high precision */
        ESP_LOGW(TAG, "measurement failed");
        return false;
    }
    uint16_t t = (uint16_t)b[0] << 8 | b[1];
    uint16_t h = (uint16_t)b[3] << 8 | b[4];
    *temp_c = -45.0f + 175.0f * t / 65535.0f;
    float rh = -6.0f + 125.0f * h / 65535.0f;
    *rh_pct = rh < 0 ? 0 : (rh > 100 ? 100 : rh);
    return true;
}

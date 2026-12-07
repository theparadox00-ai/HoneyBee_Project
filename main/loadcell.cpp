#include "hx711.h"
#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#define DOUT CONFIG_SN_PIN_HX711_DOUT
#define SCK  CONFIG_SN_PIN_HX711_SCK

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

void hx711_begin(void)
{
    gpio_reset_pin(DOUT);
    gpio_set_direction(DOUT, GPIO_MODE_INPUT);
    gpio_set_pull_mode(DOUT, GPIO_PULLUP_ONLY);
    gpio_reset_pin(SCK);
    gpio_set_direction(SCK, GPIO_MODE_OUTPUT);
    gpio_set_level(SCK, 0);                 /* low = powered up */
}

bool hx711_wait_ready(int timeout_ms)
{
    for (int t = 0; t <= timeout_ms; t += 5) {
        if (gpio_get_level(DOUT) == 0) return true;
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    return false;
}

static bool read_once(int32_t *out)
{
    if (!hx711_wait_ready(1000)) return false;
    uint32_t v = 0;
    /* SCK high must stay under 60 us or the chip powers down: no interrupts. */
    portENTER_CRITICAL(&s_mux);
    for (int i = 0; i < 24; i++) {
        gpio_set_level(SCK, 1);
        esp_rom_delay_us(1);
        v = (v << 1) | (uint32_t)gpio_get_level(DOUT);
        gpio_set_level(SCK, 0);
        esp_rom_delay_us(1);
    }
    gpio_set_level(SCK, 1);                 /* 25th pulse: channel A, gain 128 next */
    esp_rom_delay_us(1);
    gpio_set_level(SCK, 0);
    portEXIT_CRITICAL(&s_mux);
    if (v & 0x800000) v |= 0xFF000000;      /* sign-extend 24 -> 32 bit */
    *out = (int32_t)v;
    return true;
}

bool hx711_read_average(int times, int32_t *avg)
{
    int64_t sum = 0;
    for (int i = 0; i < times; i++) {
        int32_t v;
        if (!read_once(&v)) return false;
        sum += v;
    }
    *avg = (int32_t)(sum / times);
    return true;
}

void hx711_power_down(void)
{
    gpio_set_level(SCK, 0);
    gpio_set_level(SCK, 1);
    esp_rom_delay_us(80);
}

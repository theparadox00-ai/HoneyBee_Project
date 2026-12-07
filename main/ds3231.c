#include "ds3231.h"
#include "i2c_bus.h"
#include "esp_log.h"

static i2c_master_dev_handle_t s_dev;

static uint8_t bcd2bin(uint8_t v) { return (v & 0x0F) + 10 * (v >> 4); }
static uint8_t bin2bcd(uint8_t v) { return (uint8_t)((v / 10) << 4 | (v % 10)); }

bool ds3231_init(void)
{
    if (!s_dev) s_dev = i2c_bus_add(0x68);
    return s_dev != NULL;
}

bool ds3231_get(struct tm *t, bool *lost_power)
{
    if (!s_dev) return false;
    uint8_t reg = 0x00, r[7];
    if (i2c_master_transmit_receive(s_dev, &reg, 1, r, 7, 100) != ESP_OK) return false;
    t->tm_sec  = bcd2bin(r[0] & 0x7F);
    t->tm_min  = bcd2bin(r[1] & 0x7F);
    t->tm_hour = bcd2bin(r[2] & 0x3F);  /* 24h mode */
    t->tm_wday = (r[3] & 0x07) % 7;
    t->tm_mday = bcd2bin(r[4] & 0x3F);
    t->tm_mon  = bcd2bin(r[5] & 0x1F) - 1;
    t->tm_year = bcd2bin(r[6]) + 100;    /* 2000-2099 */
    t->tm_isdst = -1;
    if (lost_power) {
        uint8_t sreg = 0x0F, st = 0;
        *lost_power = i2c_master_transmit_receive(s_dev, &sreg, 1, &st, 1, 100) != ESP_OK
                      || (st & 0x80);
    }
    return true;
}

bool ds3231_set(const struct tm *t)
{
    if (!s_dev) return false;
    uint8_t w[8] = {
        0x00,
        bin2bcd(t->tm_sec), bin2bcd(t->tm_min), bin2bcd(t->tm_hour),
        (uint8_t)(t->tm_wday == 0 ? 7 : t->tm_wday),
        bin2bcd(t->tm_mday), bin2bcd(t->tm_mon + 1), bin2bcd(t->tm_year % 100),
    };
    if (i2c_master_transmit(s_dev, w, sizeof w, 100) != ESP_OK) return false;
    /* Clear the oscillator-stop flag now that the time is good. */
    uint8_t sreg = 0x0F, st = 0;
    if (i2c_master_transmit_receive(s_dev, &sreg, 1, &st, 1, 100) == ESP_OK) {
        uint8_t clr[2] = { 0x0F, (uint8_t)(st & ~0x80) };
        i2c_master_transmit(s_dev, clr, 2, 100);
    }
    return true;
}

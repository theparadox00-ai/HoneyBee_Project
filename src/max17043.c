#include "max17043.h"
#include "i2c_bus.h"

static i2c_master_dev_handle_t s_dev;

static bool read16(uint8_t reg, uint16_t *v)
{
    uint8_t b[2];
    if (i2c_master_transmit_receive(s_dev, &reg, 1, b, 2, 100) != ESP_OK) return false;
    *v = (uint16_t)b[0] << 8 | b[1];
    return true;
}

bool max17043_read(float *soc_pct, float *volts)
{
    if (!s_dev) s_dev = i2c_bus_add(0x36);
    if (!s_dev) return false;
    uint16_t vcell, soc;
    if (!read16(0x02, &vcell) || !read16(0x04, &soc)) return false;
    *volts = (vcell >> 4) * 0.00125f;           /* 1.25 mV per LSB */
    *soc_pct = (soc >> 8) + (soc & 0xFF) / 256.0f;
    return true;
}

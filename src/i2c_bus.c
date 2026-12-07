#include "i2c_bus.h"
#include "esp_log.h"
#include "sdkconfig.h"

static const char *TAG = "i2c";
static i2c_master_bus_handle_t s_bus;

i2c_master_bus_handle_t i2c_bus_get(void)
{
    if (s_bus) return s_bus;
    i2c_master_bus_config_t cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = CONFIG_SN_PIN_I2C_SDA,
        .scl_io_num = CONFIG_SN_PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    esp_err_t err = i2c_new_master_bus(&cfg, &s_bus);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "bus init failed: %s", esp_err_to_name(err));
        s_bus = NULL;
    }
    return s_bus;
}

i2c_master_dev_handle_t i2c_bus_add(uint8_t addr)
{
    i2c_master_bus_handle_t bus = i2c_bus_get();
    if (!bus) return NULL;
    if (i2c_master_probe(bus, addr, 50) != ESP_OK) {
        ESP_LOGW(TAG, "no device at 0x%02X", addr);
        return NULL;
    }
    i2c_device_config_t dev = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = addr,
        .scl_speed_hz = 100000,
    };
    i2c_master_dev_handle_t h = NULL;
    if (i2c_master_bus_add_device(bus, &dev, &h) != ESP_OK) return NULL;
    return h;
}

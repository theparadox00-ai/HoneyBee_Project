#pragma once
#include "driver/i2c_master.h"

/* Shared I2C bus (SHT45, DS3231, MAX17043). Safe to call more than once. */
i2c_master_bus_handle_t i2c_bus_get(void);

/* Add a device at 100 kHz. Returns NULL if the bus could not be created. */
i2c_master_dev_handle_t i2c_bus_add(uint8_t addr);

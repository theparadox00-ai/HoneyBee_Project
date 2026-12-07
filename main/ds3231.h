#pragma once
#include <stdbool.h>
#include <time.h>

/* Maxim DS3231 RTC at 0x68. It stores broken-down local time. */
bool ds3231_init(void);
/* Returns false on I2C error. *lost_power is true if the oscillator stopped. */
bool ds3231_get(struct tm *t, bool *lost_power);
bool ds3231_set(const struct tm *t);

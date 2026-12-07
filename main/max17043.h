#pragma once
#include <stdbool.h>

/* Maxim MAX17043 fuel gauge at 0x36. */
bool max17043_read(float *soc_pct, float *volts);

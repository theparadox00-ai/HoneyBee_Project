#pragma once
#include <stdbool.h>

/* Sensirion SHT4x (SHT45) at 0x44. */
bool sht4x_init(void);
bool sht4x_read(float *temp_c, float *rh_pct);

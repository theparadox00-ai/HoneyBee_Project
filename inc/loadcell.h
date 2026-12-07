#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Load the tare offset from the SD card. */
bool loadcell_load_offset(int32_t *offset);

/* Power the HX711, make sure a tare offset exists (taring and saving it to SD if
 * none is stored), take a weight reading and power the HX711 down again.
 * *offset / *offset_ready are the copies kept in RTC memory. */
bool loadcell_measure(int32_t *offset, bool *offset_ready, float *grams);

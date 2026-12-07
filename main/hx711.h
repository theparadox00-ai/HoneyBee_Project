#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Avia HX711 24-bit load cell ADC, channel A, gain 128 (bit-banged). */
void hx711_begin(void);
bool hx711_wait_ready(int timeout_ms);
bool hx711_read_average(int times, int32_t *avg);
void hx711_power_down(void);

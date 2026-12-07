#pragma once
#include <stdbool.h>
#include <time.h>
#include "report.h"

/* Sunrise / sunset (minutes after local midnight) for a date, interpolated
 * from a monthly table. */
void scheduler_sun_window(const struct tm *date, int *sunrise_min, int *sunset_min);

/* If this boot ends a night sleep, send the wake-up email and continue.
 * If it is night now, send the night email and deep sleep until sunrise
 * (does not return). Otherwise return. */
void scheduler_night_check(const battery_t *batt);

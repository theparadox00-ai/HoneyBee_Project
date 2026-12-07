#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <time.h>

/* Apply the time zone and look for the DS3231. Returns true if it is present. */
bool clock_init(void);

/* Load a trustworthy time into the system clock: from the DS3231 if present,
 * otherwise from the ESP32's own clock, which keeps running through deep sleep.
 * Returns false if no valid time is available. */
bool clock_load(void);

/* NTP sync over an already-connected WiFi link; also writes the DS3231. */
bool clock_sync_ntp(void);

/* clock_load(), and if that fails connect WiFi, NTP sync, disconnect. */
bool clock_ensure_valid(void);

bool clock_rtc_present(void);
void clock_now(struct tm *out);
/* "YYYY-MM-DD HH:MM:SS" */
void clock_timestamp(char *buf, size_t len);
/* "YYYYMMDD_HHMMSS" */
void clock_file_stamp(char *buf, size_t len);

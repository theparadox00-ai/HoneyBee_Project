#pragma once
#include <stdbool.h>

typedef struct {
    bool ok;        /* fuel gauge answered */
    float soc;      /* state of charge, % */
    float volts;
} battery_t;

typedef enum { ALERT_NIGHT_SLEEP, ALERT_WAKE_UP, ALERT_LOW_BATTERY } alert_t;

/* Status email (connects and disconnects WiFi itself). No-op if alerts are off. */
bool report_alert(alert_t kind, const battery_t *batt);

/* Push the waiting CSV rows and WAV clips to Google Drive and/or email.
 * WiFi must be connected. Only what was delivered is cleared from the SD card. */
bool report_upload(const battery_t *batt);

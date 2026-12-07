#include "scheduler.h"
#include "storage.h"
#include "clock.h"
#include "power.h"
#include "esp_log.h"

static const char *TAG = "sched";

/* Sunrise / sunset on the 1st of each month (local time). The defaults match
 * the original deployment site in India; replace them for your location. */
static const struct { uint8_t rh, rm, sh, sm; } s_table[13] = {
    { 6, 41, 18,  5 }, { 6, 47, 18, 22 }, { 6, 40, 18, 28 }, { 6, 20, 18, 28 },
    { 6,  3, 18, 33 }, { 5, 54, 18, 42 }, { 5, 55, 18, 47 }, { 6,  3, 18, 43 },
    { 6,  7, 18, 25 }, { 6,  5, 18,  3 }, { 6,  9, 17, 44 }, { 6, 22, 17, 41 },
    { 6, 41, 18,  5 },  /* Jan 1 again, for December interpolation */
};
static const uint8_t s_dim[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

void scheduler_sun_window(const struct tm *d, int *sunrise, int *sunset)
{
    int m = (d->tm_mon >= 0 && d->tm_mon < 12) ? d->tm_mon : 0;
    float f = (float)(d->tm_mday - 1) / s_dim[m];
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    int r0 = s_table[m].rh * 60 + s_table[m].rm, r1 = s_table[m + 1].rh * 60 + s_table[m + 1].rm;
    int s0 = s_table[m].sh * 60 + s_table[m].sm, s1 = s_table[m + 1].sh * 60 + s_table[m + 1].sm;
    *sunrise = (int)(r0 + (r1 - r0) * f + 0.5f);
    *sunset  = (int)(s0 + (s1 - s0) * f + 0.5f);
}

void scheduler_night_check(const battery_t *batt)
{
    long flag = 0;
    if (storage_read_long(SN_NIGHT_FLAG, &flag) && flag == 1) {
        ESP_LOGI(TAG, "woke from night sleep");
        report_alert(ALERT_WAKE_UP, batt);
        storage_write_long(SN_NIGHT_FLAG, 0);
        return;
    }

    struct tm now;
    clock_now(&now);
    int sr, ss, cur = now.tm_hour * 60 + now.tm_min;
    scheduler_sun_window(&now, &sr, &ss);
    if (cur >= sr && cur < ss) {
        ESP_LOGI(TAG, "daytime, active window %02d:%02d-%02d:%02d", sr / 60, sr % 60, ss / 60, ss % 60);
        return;
    }

    /* Night: sleep until today's sunrise if before it, else tomorrow's. */
    struct tm target = now;
    if (cur >= sr) target.tm_mday += 1;
    target.tm_hour = 0; target.tm_min = 0; target.tm_sec = 0; target.tm_isdst = -1;
    time_t midnight = mktime(&target);      /* normalises day overflow */
    struct tm tday;
    localtime_r(&midnight, &tday);
    int tsr, tss;
    scheduler_sun_window(&tday, &tsr, &tss);
    time_t wake = midnight + tsr * 60;
    time_t t = time(NULL);
    uint32_t secs = wake > t ? (uint32_t)(wake - t) : 60;

    ESP_LOGI(TAG, "night: sleeping %lu s until %02d:%02d", (unsigned long)secs, tsr / 60, tsr % 60);
    storage_write_long(SN_NIGHT_FLAG, 1);
    report_alert(ALERT_NIGHT_SLEEP, batt);
    power_sleep(secs);
}

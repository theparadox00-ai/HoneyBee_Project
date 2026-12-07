/*
 * Sentinel Node: low-power multi-sensor environmental logger (ESP32-S3, ESP-IDF).
 *
 * Every wake-up runs one cycle and goes back to deep sleep:
 *   power on sensors -> battery check -> valid time -> SD card -> night check
 *   -> scheduled tasks (audio, weight, climate, upload) -> deep sleep
 */
#include <stdio.h>
#include <inttypes.h>
#include "esp_attr.h"
#include "esp_log.h"
#include "sdkconfig.h"
 
#include "power.h"
#include "clock.h"
#include "storage.h"
#include "max17043.h"
#include "sht4x.h"
#include "loadcell.h"
#include "audio.h"
#include "net.h"
#include "report.h"
#include "scheduler.h"
 
static const char *TAG = "node";
 
/* Kept in RTC memory across deep sleep; lost on power-up, then restored from SD. */
RTC_DATA_ATTR static uint32_t s_boot_count;
RTC_DATA_ATTR static bool     s_boot_count_ready;
RTC_DATA_ATTR static int32_t  s_lc_offset;
RTC_DATA_ATTR static bool     s_lc_offset_ready;
 
static battery_t s_batt;
 
static bool due(uint32_t boot, int interval) { return boot != 0 && boot % interval == 0; }
 
static void read_battery(void)
{
    s_batt.ok = max17043_read(&s_batt.soc, &s_batt.volts);
    if (s_batt.ok) ESP_LOGI(TAG, "battery %.1f%% / %.3f V", s_batt.soc, s_batt.volts);
    else ESP_LOGW(TAG, "MAX17043 not found, battery level unknown");
}
 
static uint32_t restore_boot_count(void)
{
    long v = 0;
    if (!storage_read_long(SN_BOOTCOUNT, &v) || v < 0 || v > 100000000L) {
        ESP_LOGW(TAG, "boot count missing or invalid on SD, starting from 0");
        v = 0;
        storage_write_long(SN_BOOTCOUNT, 0);
    }
    return (uint32_t)v;
}
 
static void task_weight(uint32_t boot)
{
    float g;
    if (!loadcell_measure(&s_lc_offset, &s_lc_offset_ready, &g)) return;
    if (boot == 0) {
        ESP_LOGI(TAG, "boot 0: tare only, not logged");
        return;
    }
    char ts[24];
    clock_timestamp(ts, sizeof ts);
    storage_log_weight(ts, g);
}
 
static void task_climate(void)
{
    float t, h;
    if (!sht4x_init() || !sht4x_read(&t, &h)) {
        ESP_LOGW(TAG, "SHT45 read failed, nothing logged");
        return;
    }
    ESP_LOGI(TAG, "temperature %.2f C, humidity %.2f %%", t, h);
    char ts[24];
    clock_timestamp(ts, sizeof ts);
    storage_log_climate(ts, t, h);
}
 
static void task_upload(void)
{
    if (!net_connect()) {
        ESP_LOGW(TAG, "WiFi failed, upload skipped; data stays queued on SD");
        return;
    }
    clock_sync_ntp();           /* keep the RTC honest while we are online */
    report_upload(&s_batt);
    net_disconnect();
}
 
void app_main(void)
{
    power_init();
    ESP_LOGI(TAG, "=== Sentinel Node ===");
 
    /* 1. Battery first, so a flat cell never tries WiFi for a time sync. */
    read_battery();
    if (s_batt.ok && s_batt.volts * 1000.0f <= CONFIG_SN_LOW_BATT_MV) {
        ESP_LOGE(TAG, "battery at or below %d mV, shutting down", CONFIG_SN_LOW_BATT_MV);
        report_alert(ALERT_LOW_BATTERY, &s_batt);
        power_sleep(0);
    }
 
    /* 2. A valid clock: DS3231, else the ESP32 clock, else NTP. Without one,
     *    retry later rather than log rows with bogus timestamps. */
    clock_init();
    if (!clock_ensure_valid()) {
        ESP_LOGE(TAG, "no valid time, retrying in %d s", CONFIG_SN_RETRY_SLEEP_SEC);
        power_sleep(CONFIG_SN_RETRY_SLEEP_SEC);
    }
    char ts[24];
    clock_timestamp(ts, sizeof ts);
    ESP_LOGI(TAG, "time %s%s", ts, clock_rtc_present() ? "" : " (no DS3231)");
 
    /* 3. SD card. */
    if (!storage_mount()) {
        ESP_LOGE(TAG, "SD card unavailable, retrying in %d s", CONFIG_SN_RETRY_SLEEP_SEC);
        power_sleep(CONFIG_SN_RETRY_SLEEP_SEC);
    }
 
    /* 4. Night sleep (may not return). */
#if CONFIG_SN_NIGHT_SLEEP
    scheduler_night_check(&s_batt);
#endif
 
    /* 5. Boot counter and tare offset: RTC memory, else SD. */
    if (!s_boot_count_ready) {
        s_boot_count = restore_boot_count();
        s_boot_count_ready = true;
    }
    if (!s_lc_offset_ready && loadcell_load_offset(&s_lc_offset)) s_lc_offset_ready = true;
    uint32_t boot = s_boot_count;
    ESP_LOGI(TAG, "--- boot #%" PRIu32 " ---", boot);
 
    /* 6. Scheduled tasks. */
    if (boot == 0) {
        task_weight(boot);      /* first boot: tare only */
    } else {
        bool upload = due(boot, CONFIG_SN_UPLOAD_INTERVAL);
        if (due(boot, CONFIG_SN_AUDIO_INTERVAL)) audio_record_clip(upload);
        if (due(boot, CONFIG_SN_LC_INTERVAL))    task_weight(boot);
        if (due(boot, CONFIG_SN_SHT_INTERVAL))   task_climate();
        if (upload)                              task_upload();
    }
 
    /* 7. Advance the counter and sleep. */
    s_boot_count++;
    storage_write_long(SN_BOOTCOUNT, (long)s_boot_count);
    power_sleep(CONFIG_SN_SLEEP_SEC);
}
 

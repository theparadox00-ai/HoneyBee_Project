#include "clock.h"
#include "ds3231.h"
#include "net.h"
#include <stdlib.h>
#include <sys/time.h>
#include "esp_netif_sntp.h"
#include "esp_log.h"
#include "sdkconfig.h"

static const char *TAG = "clock";
static bool s_rtc;

static bool tm_valid(const struct tm *t)
{
    int y = t->tm_year + 1900;
    return y >= 2020 && y <= 2099 && t->tm_mon >= 0 && t->tm_mon <= 11
        && t->tm_mday >= 1 && t->tm_mday <= 31 && t->tm_hour <= 23
        && t->tm_min <= 59 && t->tm_sec <= 59;
}

bool clock_init(void)
{
    setenv("TZ", CONFIG_SN_TZ, 1);
    tzset();
    s_rtc = ds3231_init();
    if (!s_rtc) ESP_LOGW(TAG, "DS3231 not found, using the ESP32 clock");
    return s_rtc;
}

bool clock_rtc_present(void) { return s_rtc; }

bool clock_load(void)
{
    if (s_rtc) {
        struct tm t;
        bool lost = false;
        if (ds3231_get(&t, &lost) && tm_valid(&t) && !lost) {
            struct timeval tv = { .tv_sec = mktime(&t) };
            settimeofday(&tv, NULL);
            return true;
        }
        ESP_LOGW(TAG, "DS3231 time invalid%s", lost ? " (oscillator stopped)" : "");
        return false;
    }
    struct tm now;
    clock_now(&now);
    return tm_valid(&now);
}

bool clock_sync_ntp(void)
{
    esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG(CONFIG_SN_NTP_SERVER);
    esp_netif_sntp_init(&cfg);
    bool ok = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(20000)) == ESP_OK;
    esp_netif_sntp_deinit();
    if (!ok) {
        ESP_LOGE(TAG, "NTP sync failed");
        return false;
    }
    struct tm now;
    clock_now(&now);
    if (s_rtc && !ds3231_set(&now)) ESP_LOGW(TAG, "could not write DS3231");
    char ts[24];
    clock_timestamp(ts, sizeof ts);
    ESP_LOGI(TAG, "synced: %s", ts);
    return true;
}

bool clock_ensure_valid(void)
{
    if (clock_load()) return true;
    ESP_LOGI(TAG, "syncing time over NTP");
    bool ok = net_connect() && clock_sync_ntp();
    net_disconnect();
    return ok;
}

void clock_now(struct tm *out)
{
    time_t t = time(NULL);
    localtime_r(&t, out);
}

void clock_timestamp(char *buf, size_t len)
{
    struct tm t;
    clock_now(&t);
    strftime(buf, len, "%Y-%m-%d %H:%M:%S", &t);
}

void clock_file_stamp(char *buf, size_t len)
{
    struct tm t;
    clock_now(&t);
    strftime(buf, len, "%Y%m%d_%H%M%S", &t);
}

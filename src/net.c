#include "net.h"
#include <string.h>
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "sdkconfig.h"

static const char *TAG = "net";
static EventGroupHandle_t s_events;
static bool s_inited, s_started, s_connected;
#define GOT_IP BIT0

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        s_connected = false;
        xEventGroupClearBits(s_events, GOT_IP);
        if (s_started) esp_wifi_connect();  /* keep retrying until the timeout */
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        s_connected = true;
        xEventGroupSetBits(s_events, GOT_IP);
    }
}

static bool init_once(void)
{
    if (s_inited) return true;
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        err = nvs_flash_init();
    }
    if (err != ESP_OK) return false;
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    if (esp_wifi_init(&cfg) != ESP_OK) return false;
    esp_wifi_set_storage(WIFI_STORAGE_RAM);   /* don't wear flash with credentials */
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL);
    s_events = xEventGroupCreate();
    s_inited = true;
    return true;
}

bool net_connect(void)
{
    if (s_connected) return true;
    if (strlen(CONFIG_SN_WIFI_SSID) == 0) {
        ESP_LOGE(TAG, "WiFi SSID not configured (see secrets.defaults.example)");
        return false;
    }
    if (!init_once()) return false;

    wifi_config_t wc = { 0 };
    strlcpy((char *)wc.sta.ssid, CONFIG_SN_WIFI_SSID, sizeof wc.sta.ssid);
    strlcpy((char *)wc.sta.password, CONFIG_SN_WIFI_PASSWORD, sizeof wc.sta.password);
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_config(WIFI_IF_STA, &wc);
    s_started = true;
    esp_wifi_start();

    ESP_LOGI(TAG, "connecting to \"%s\"", CONFIG_SN_WIFI_SSID);
    EventBits_t bits = xEventGroupWaitBits(s_events, GOT_IP, pdFALSE, pdTRUE,
                                           pdMS_TO_TICKS(CONFIG_SN_WIFI_TIMEOUT_MS));
    if (!(bits & GOT_IP)) {
        ESP_LOGW(TAG, "WiFi connect timed out");
        net_disconnect();
        return false;
    }
    ESP_LOGI(TAG, "WiFi connected");
    return true;
}

void net_disconnect(void)
{
    if (!s_started) return;
    s_started = false;
    esp_wifi_disconnect();
    esp_wifi_stop();
    s_connected = false;
    xEventGroupClearBits(s_events, GOT_IP);
}

bool net_is_connected(void) { return s_connected; }

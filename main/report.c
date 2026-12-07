#include "report.h"
#include "mailer.h"
#include "drive.h"
#include "storage.h"
#include "clock.h"
#include "net.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "esp_log.h"
#include "sdkconfig.h"

static const char *TAG = "report";

__attribute__((unused)) static void battery_line(const battery_t *b, char *out, size_t len, int decimals)
{
    if (b && b->ok) snprintf(out, len, "Battery: %d%% / %.*f V\n", (int)b->soc, decimals, b->volts);
    else snprintf(out, len, "Battery: unavailable\n");
}

bool report_alert(alert_t kind, const battery_t *batt)
{
#if CONFIG_SN_ALERT_EMAIL
    char bl[48], body[512];
    const char *subject;
    switch (kind) {
    case ALERT_NIGHT_SLEEP:
        subject = "Sentinel Node - Entering night sleep";
        battery_line(batt, bl, sizeof bl, 2);
        snprintf(body, sizeof body,
                 "The node is entering night sleep.\n\n%sIt will wake at the next sunrise.\n", bl);
        break;
    case ALERT_WAKE_UP:
        subject = "Sentinel Node - Good morning (waking up)";
        battery_line(batt, bl, sizeof bl, 2);
        snprintf(body, sizeof body,
                 "Good morning!\n\nThe node has woken from night sleep and is resuming "
                 "daytime monitoring.\n\n%s", bl);
        break;
    default:
        subject = "Sentinel Node - LOW BATTERY";
        battery_line(batt, bl, sizeof bl, 3);
        snprintf(body, sizeof body,
                 "LOW BATTERY ALERT\n\nThe node battery is critically low.\n%s"
                 "Threshold: %.3f V\n\nThe node has shut down (deep sleep with no wake timer).\n"
                 "Recharge the battery and press reset to resume monitoring.\n",
                 bl, CONFIG_SN_LOW_BATT_MV / 1000.0f);
        break;
    }
    bool was_up = net_is_connected();
    bool ok = net_connect() && mail_send(subject, body, NULL, 0);
    if (!was_up) net_disconnect();
    return ok;
#else
    return true;
#endif
}

typedef struct {
    char path[96];
    char name[64];
    const char *mime;
    const char *folder;
    const char *header;   /* CSV: header to reset to; WAV: NULL (delete) */
    bool delivered;
} item_t;

bool report_upload(const battery_t *batt)
{
#if !CONFIG_SN_UPLOAD_DRIVE && !CONFIG_SN_UPLOAD_EMAIL
    ESP_LOGW(TAG, "no upload method enabled in menuconfig");
    return false;
#else
    const int max_wav = CONFIG_SN_MAX_WAV_PER_UPLOAD;
    item_t *items = calloc(2 + max_wav, sizeof *items);
    char (*wavs)[96] = calloc(max_wav, sizeof *wavs);
    if (!items || !wavs) { free(items); free(wavs); return false; }

    char stamp[20];
    clock_file_stamp(stamp, sizeof stamp);
    int n = 0;

    if (storage_csv_rows(SN_LC_TX_PATH) > 0) {
        item_t *it = &items[n++];
        strlcpy(it->path, SN_LC_TX_PATH, sizeof it->path);
        snprintf(it->name, sizeof it->name, "weight_%s.csv", stamp);
        it->mime = "text/csv"; it->folder = "csv"; it->header = SN_LC_HEADER;
    }
    if (storage_csv_rows(SN_SHT_TX_PATH) > 0) {
        item_t *it = &items[n++];
        strlcpy(it->path, SN_SHT_TX_PATH, sizeof it->path);
        snprintf(it->name, sizeof it->name, "climate_%s.csv", stamp);
        it->mime = "text/csv"; it->folder = "csv"; it->header = SN_SHT_HEADER;
    }
    int nw = storage_list_tx_wavs(wavs, max_wav);
    for (int i = 0; i < nw; i++) {
        item_t *it = &items[n++];
        strlcpy(it->path, wavs[i], sizeof it->path);
        const char *slash = strrchr(wavs[i], '/');
        strlcpy(it->name, slash ? slash + 1 : wavs[i], sizeof it->name);
        it->mime = "audio/wav"; it->folder = "audio"; it->header = NULL;
    }
    free(wavs);

    if (n == 0) {
        ESP_LOGI(TAG, "nothing waiting to upload");
        free(items);
        return true;
    }
    ESP_LOGI(TAG, "uploading %d file(s) (%d WAV)", n, nw);
    for (int i = 0; i < n; i++) items[i].delivered = true;

#if CONFIG_SN_UPLOAD_DRIVE
    for (int i = 0; i < n; i++)
        items[i].delivered = drive_upload(items[i].path, items[i].name, items[i].folder,
                                          items[i].mime);
#endif

#if CONFIG_SN_UPLOAD_EMAIL
    {
        mail_attachment_t *att = calloc(n, sizeof *att);
        bool sent = false;
        if (att) {
            for (int i = 0; i < n; i++)
                att[i] = (mail_attachment_t){ items[i].path, items[i].name, items[i].mime };
            char bl[48], body[256];
            battery_line(batt, bl, sizeof bl, 2);
            snprintf(body, sizeof body, "%sAttached: %d file(s) - weight / climate CSV and "
                     "audio clips.\n", bl, n);
            sent = mail_send("Sentinel Node - Sensor + audio data", body, att, n);
            free(att);
        }
        for (int i = 0; i < n; i++) items[i].delivered &= sent;
    }
#endif

    /* Clear only what actually went out; the rest waits for the next cycle. */
    int delivered = 0;
    for (int i = 0; i < n; i++) {
        if (!items[i].delivered) continue;
        delivered++;
        if (items[i].header) storage_reset_csv(items[i].path, items[i].header);
        else remove(items[i].path);
    }
    ESP_LOGI(TAG, "%d of %d file(s) delivered and cleared", delivered, n);
    free(items);
    return delivered == n;
#endif
}

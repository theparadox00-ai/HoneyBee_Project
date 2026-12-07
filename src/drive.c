#include "drive.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "mbedtls/base64.h"
#include "esp_log.h"
#include "sdkconfig.h"

#if CONFIG_SN_UPLOAD_DRIVE

static const char *TAG = "drive";

typedef struct {
    char location[1024];
    char body[256];
    int body_len;
} resp_t;

static esp_err_t on_http(esp_http_client_event_t *e)
{
    resp_t *r = e->user_data;
    if (e->event_id == HTTP_EVENT_ON_HEADER && strcasecmp(e->header_key, "Location") == 0) {
        strlcpy(r->location, e->header_value, sizeof r->location);
    } else if (e->event_id == HTTP_EVENT_ON_DATA) {
        int room = (int)sizeof r->body - 1 - r->body_len;
        int n = e->data_len < room ? e->data_len : room;
        if (n > 0) {
            memcpy(r->body + r->body_len, e->data, n);
            r->body_len += n;
            r->body[r->body_len] = 0;
        }
    }
    return ESP_OK;
}

static void url_encode(const char *in, char *out, size_t len)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t o = 0;
    for (; *in && o + 4 < len; in++) {
        unsigned char c = (unsigned char)*in;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            out[o++] = c;
        } else {
            out[o++] = '%';
            out[o++] = hex[c >> 4];
            out[o++] = hex[c & 15];
        }
    }
    out[o] = 0;
}

/* Apps Script answers a POST with a 302 to a URL that holds the script's reply.
 * Fetch it to see whether the upload was accepted. */
static bool read_reply(const char *url, resp_t *r)
{
    r->body_len = 0;
    r->body[0] = 0;
    esp_http_client_config_t cfg = {
        .url = url,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .event_handler = on_http,
        .user_data = r,
        .timeout_ms = 20000,
        .buffer_size = 2048,
        .buffer_size_tx = 1536,
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    bool ok = esp_http_client_perform(c) == ESP_OK && esp_http_client_get_status_code(c) == 200;
    esp_http_client_cleanup(c);
    return ok;
}

bool drive_upload(const char *path, const char *remote_name, const char *folder, const char *mime)
{
    if (!strlen(CONFIG_SN_DRIVE_URL) || !strlen(CONFIG_SN_DRIVE_TOKEN)) {
        ESP_LOGE(TAG, "Drive URL/token not configured (see secrets.defaults.example)");
        return false;
    }
    struct stat st;
    if (stat(path, &st) != 0) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;

    char tok[160], name[96], fold[48], mim[48];
    url_encode(CONFIG_SN_DRIVE_TOKEN, tok, sizeof tok);
    url_encode(remote_name, name, sizeof name);
    url_encode(folder, fold, sizeof fold);
    url_encode(mime, mim, sizeof mim);
    size_t url_len = strlen(CONFIG_SN_DRIVE_URL) + strlen(tok) + strlen(name) + strlen(fold)
                     + strlen(mim) + 40;
    char *url = malloc(url_len);
    resp_t *r = calloc(1, sizeof *r);
    enum { IN = 3 * 1024, OUT = 4 * 1024 + 4 };
    unsigned char *in = malloc(IN), *out = malloc(OUT);
    bool ok = url && r && in && out;
    esp_http_client_handle_t c = NULL;

    if (ok) {
        snprintf(url, url_len, "%s?token=%s&name=%s&folder=%s&mime=%s",
                 CONFIG_SN_DRIVE_URL, tok, name, fold, mim);
        esp_http_client_config_t cfg = {
            .url = url,
            .method = HTTP_METHOD_POST,
            .crt_bundle_attach = esp_crt_bundle_attach,
            .event_handler = on_http,
            .user_data = r,
            .timeout_ms = 30000,
            .disable_auto_redirect = true,
            .buffer_size = 2048,
            .buffer_size_tx = 1536,
        };
        c = esp_http_client_init(&cfg);
        ok = c != NULL;
    }
    /* The body is the file in base64; the script decodes it. */
    size_t b64_len = 4 * (((size_t)st.st_size + 2) / 3);
    if (ok) {
        esp_http_client_set_header(c, "Content-Type", "text/plain");
        ok = esp_http_client_open(c, (int)b64_len) == ESP_OK;
    }
    size_t n;
    while (ok && (n = fread(in, 1, IN, f)) > 0) {
        size_t olen = 0;
        mbedtls_base64_encode(out, OUT, &olen, in, n);
        size_t sent = 0;
        while (ok && sent < olen) {
            int w = esp_http_client_write(c, (const char *)out + sent, (int)(olen - sent));
            if (w <= 0) ok = false; else sent += w;
        }
    }
    int status = 0;
    if (ok) {
        ok = esp_http_client_fetch_headers(c) >= 0;
        status = esp_http_client_get_status_code(c);
        char sink[128];
        while (esp_http_client_read(c, sink, sizeof sink) > 0) { }
    }
    if (ok) {
        if ((status == 302 || status == 303) && r->location[0]) {
            ok = read_reply(r->location, r);
        } else {
            ok = status == 200;
        }
        ok = ok && strstr(r->body, "\"ok\":true") != NULL;
        if (!ok) ESP_LOGE(TAG, "upload of %s rejected (HTTP %d): %s", remote_name, status, r->body);
    } else {
        ESP_LOGE(TAG, "upload of %s failed in transfer", remote_name);
    }
    if (ok) ESP_LOGI(TAG, "uploaded %s (%ld bytes)", remote_name, (long)st.st_size);

    if (c) { esp_http_client_close(c); esp_http_client_cleanup(c); }
    fclose(f);
    free(url); free(r); free(in); free(out);
    return ok;
}

#else
bool drive_upload(const char *path, const char *remote_name, const char *folder, const char *mime)
{
    return false;
}
#endif

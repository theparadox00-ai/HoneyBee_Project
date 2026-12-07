#include "mailer.h"
#include "clock.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "esp_tls.h"
#include "esp_crt_bundle.h"
#include "mbedtls/base64.h"
#include "esp_log.h"
#include "esp_random.h"
#include "sdkconfig.h"

static const char *TAG = "mail";

static bool tls_write(esp_tls_t *tls, const char *buf, size_t len)
{
    while (len > 0) {
        ssize_t n = esp_tls_conn_write(tls, buf, len);
        if (n == ESP_TLS_ERR_SSL_WANT_READ || n == ESP_TLS_ERR_SSL_WANT_WRITE) continue;
        if (n <= 0) return false;
        buf += n;
        len -= n;
    }
    return true;
}

static bool tls_puts(esp_tls_t *tls, const char *s) { return tls_write(tls, s, strlen(s)); }

/* Read a (possibly multi-line) SMTP reply and check its status code. */
static bool expect(esp_tls_t *tls, int code)
{
    char line[256];
    size_t pos = 0;
    for (;;) {
        char c;
        ssize_t n = esp_tls_conn_read(tls, &c, 1);
        if (n == ESP_TLS_ERR_SSL_WANT_READ || n == ESP_TLS_ERR_SSL_WANT_WRITE) continue;
        if (n <= 0) {
            ESP_LOGE(TAG, "connection closed while waiting for %d", code);
            return false;
        }
        if (pos < sizeof line - 1) line[pos++] = c;
        if (c != '\n') continue;
        line[pos] = 0;
        pos = 0;
        if (strlen(line) < 4) continue;
        if (line[3] == '-') continue;          /* more lines follow */
        int got = atoi(line);
        if (got != code) {
            ESP_LOGE(TAG, "expected %d, server said: %s", code, line);
            return false;
        }
        return true;
    }
}

static bool cmd(esp_tls_t *tls, const char *text, int code)
{
    return tls_puts(tls, text) && tls_puts(tls, "\r\n") && expect(tls, code);
}

static bool b64_line(esp_tls_t *tls, const char *plain, int code)
{
    unsigned char out[256];
    size_t olen = 0;
    if (mbedtls_base64_encode(out, sizeof out - 1, &olen,
                              (const unsigned char *)plain, strlen(plain)) != 0) return false;
    out[olen] = 0;
    return cmd(tls, (const char *)out, code);
}

/* Stream a file as base64 in 76-character lines. */
static bool send_file_b64(esp_tls_t *tls, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) { ESP_LOGW(TAG, "cannot open %s", path); return false; }
    enum { LINES = 48, IN = 57 * LINES, OUT = 78 * LINES };
    unsigned char *in = malloc(IN);
    char *out = malloc(OUT + 1);
    bool ok = in && out;
    size_t n;
    while (ok && (n = fread(in, 1, IN, f)) > 0) {
        size_t o = 0;
        for (size_t i = 0; i < n; i += 57) {
            size_t take = n - i < 57 ? n - i : 57, w = 0;
            mbedtls_base64_encode((unsigned char *)out + o, OUT + 1 - o, &w, in + i, take);
            o += w;
            out[o++] = '\r';
            out[o++] = '\n';
        }
        ok = tls_write(tls, out, o);
    }
    fclose(f);
    free(in);
    free(out);
    return ok;
}

/* Text body with SMTP dot-stuffing and CRLF line endings. */
static bool send_text(esp_tls_t *tls, const char *body)
{
    const char *p = body;
    while (*p) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if (len && p[len - 1] == '\r') len--;
        if (*p == '.' && !tls_puts(tls, ".")) return false;
        if (!tls_write(tls, p, len) || !tls_puts(tls, "\r\n")) return false;
        if (!nl) break;
        p = nl + 1;
    }
    return true;
}

bool mail_send(const char *subject, const char *body, const mail_attachment_t *att, int n_att)
{
    if (!strlen(CONFIG_SN_SMTP_USER) || !strlen(CONFIG_SN_SMTP_PASSWORD) ||
        !strlen(CONFIG_SN_MAIL_RECIPIENT)) {
        ESP_LOGE(TAG, "SMTP not configured (see secrets.defaults.example)");
        return false;
    }

    esp_tls_cfg_t cfg = {
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 20000,
    };
    esp_tls_t *tls = esp_tls_init();
    if (!tls) return false;
    if (esp_tls_conn_new_sync(CONFIG_SN_SMTP_HOST, strlen(CONFIG_SN_SMTP_HOST),
                              CONFIG_SN_SMTP_PORT, &cfg, tls) != 1) {
        ESP_LOGE(TAG, "TLS connect to %s failed", CONFIG_SN_SMTP_HOST);
        esp_tls_conn_destroy(tls);
        return false;
    }

    char buf[320], boundary[40], date[48];
    snprintf(boundary, sizeof boundary, "sn-%08lx%08lx",
             (unsigned long)esp_random(), (unsigned long)esp_random());
    struct tm now;
    clock_now(&now);
    strftime(date, sizeof date, "%a, %d %b %Y %H:%M:%S %z", &now);

    bool ok = expect(tls, 220)
        && cmd(tls, "EHLO sentinel-node", 250)
        && cmd(tls, "AUTH LOGIN", 334)
        && b64_line(tls, CONFIG_SN_SMTP_USER, 334)
        && b64_line(tls, CONFIG_SN_SMTP_PASSWORD, 235);
    if (ok) { snprintf(buf, sizeof buf, "MAIL FROM:<%s>", CONFIG_SN_SMTP_USER); ok = cmd(tls, buf, 250); }
    if (ok) { snprintf(buf, sizeof buf, "RCPT TO:<%s>", CONFIG_SN_MAIL_RECIPIENT); ok = cmd(tls, buf, 250); }
    if (ok) ok = cmd(tls, "DATA", 354);

    if (ok) {
        snprintf(buf, sizeof buf,
                 "From: \"Sentinel Node\" <%s>\r\nTo: <%s>\r\nSubject: %s\r\nDate: %s\r\n"
                 "MIME-Version: 1.0\r\nContent-Type: multipart/mixed; boundary=\"%s\"\r\n\r\n",
                 CONFIG_SN_SMTP_USER, CONFIG_SN_MAIL_RECIPIENT, subject, date, boundary);
        ok = tls_puts(tls, buf);
    }
    if (ok) {
        snprintf(buf, sizeof buf, "--%s\r\nContent-Type: text/plain; charset=UTF-8\r\n"
                 "Content-Transfer-Encoding: 8bit\r\n\r\n", boundary);
        ok = tls_puts(tls, buf) && send_text(tls, body);
    }
    for (int i = 0; ok && i < n_att; i++) {
        snprintf(buf, sizeof buf,
                 "\r\n--%s\r\nContent-Type: %s; name=\"%s\"\r\n"
                 "Content-Disposition: attachment; filename=\"%s\"\r\n"
                 "Content-Transfer-Encoding: base64\r\n\r\n",
                 boundary, att[i].mime, att[i].name, att[i].name);
        ok = tls_puts(tls, buf) && send_file_b64(tls, att[i].path);
        if (ok) ESP_LOGI(TAG, "attached %s", att[i].name);
    }
    if (ok) {
        snprintf(buf, sizeof buf, "\r\n--%s--\r\n.", boundary);
        ok = cmd(tls, buf, 250);
    }
    if (ok) cmd(tls, "QUIT", 221);

    esp_tls_conn_destroy(tls);
    ESP_LOGI(TAG, "\"%s\" %s", subject, ok ? "sent" : "FAILED");
    return ok;
}

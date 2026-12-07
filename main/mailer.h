#pragma once
#include <stdbool.h>

typedef struct {
    const char *path;   /* file on the SD card */
    const char *name;   /* file name shown in the email */
    const char *mime;
} mail_attachment_t;

/* Send a plain-text email, with optional SD-card attachments, over SMTP with
 * implicit TLS (Gmail: smtp.gmail.com:465). WiFi must already be connected. */
bool mail_send(const char *subject, const char *body,
               const mail_attachment_t *att, int n_att);

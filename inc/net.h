#pragma once
#include <stdbool.h>

/* Connect to the configured WiFi network (blocking, with timeout). */
bool net_connect(void);
/* Disconnect and switch the radio off. Safe to call when not connected. */
void net_disconnect(void);
bool net_is_connected(void);

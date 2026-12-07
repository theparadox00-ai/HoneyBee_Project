#pragma once
#include <stdint.h>

/* Switch the peripheral power rail on (MOSFET) and release any deep-sleep hold. */
void power_init(void);

/* Unmount storage, cut peripheral power and deep sleep.
 * seconds == 0 means sleep with no wake timer (only reset or power cycle wakes it). */
void power_sleep(uint32_t seconds) __attribute__((noreturn));

#pragma once
#include <stdbool.h>

/* Record one clip from the ICS43434 I2S microphone (16 kHz, 24-bit mono WAV)
 * into /Audio, and also into /Transmit/Audio when also_tx is true.
 * Returns false if the microphone or the SD card failed. */
bool audio_record_clip(bool also_tx);

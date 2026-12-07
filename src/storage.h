#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* SD card layout (unchanged from the Arduino firmware, so old cards keep working)
 *   /LoadCell/data.csv          permanent weight log
 *   /LoadCell/offset.txt        HX711 tare offset
 *   /SHT45/data.csv             permanent temperature / humidity log
 *   /Audio/YYYYMMDD_HHMMSS.wav  permanent audio archive
 *   /Transmit/lc_tx.csv         weight rows waiting for upload
 *   /Transmit/sht_tx.csv        climate rows waiting for upload
 *   /Transmit/Audio/            WAV copies waiting for upload
 *   /BootCount/count.txt        boot counter
 *   /BootCount/night_flag.txt   1 while in night sleep
 */
#define SN_MOUNT         "/sdcard"
#define SN_DIR_AUDIO     SN_MOUNT "/Audio"
#define SN_DIR_AUDIO_TX  SN_MOUNT "/Transmit/Audio"
#define SN_LC_PATH       SN_MOUNT "/LoadCell/data.csv"
#define SN_SHT_PATH      SN_MOUNT "/SHT45/data.csv"
#define SN_LC_TX_PATH    SN_MOUNT "/Transmit/lc_tx.csv"
#define SN_SHT_TX_PATH   SN_MOUNT "/Transmit/sht_tx.csv"
#define SN_OFFSET_FILE   SN_MOUNT "/LoadCell/offset.txt"
#define SN_BOOTCOUNT     SN_MOUNT "/BootCount/count.txt"
#define SN_NIGHT_FLAG    SN_MOUNT "/BootCount/night_flag.txt"

#define SN_LC_HEADER     "Timestamp,Weight_g"
#define SN_SHT_HEADER    "Timestamp,Temperature_C,Humidity_pct"

bool storage_mount(void);
void storage_unmount(void);
bool storage_exists(const char *path);

bool storage_read_long(const char *path, long *out);
bool storage_write_long(const char *path, long value);

void storage_log_weight(const char *ts, float grams);
void storage_log_climate(const char *ts, float temp_c, float rh_pct);

/* Truncate a TX CSV back to just its header. */
void storage_reset_csv(const char *path, const char *header);

/* Number of data rows (lines after the header) in a CSV. */
int storage_csv_rows(const char *path);

/* List up to max WAV files waiting in /Transmit/Audio, oldest name first.
 * Each entry is a full path. Returns the count. */
int storage_list_tx_wavs(char (*paths)[96], int max);

#include "storage.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "driver/sdspi_host.h"
#include "esp_log.h"
#include "sdkconfig.h"

static const char *TAG = "storage";
static sdmmc_card_t *s_card;
static bool s_bus_ready;
static int s_spi_host = SPI2_HOST;

bool storage_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

static void ensure_dir(const char *path)
{
    if (!storage_exists(path) && mkdir(path, 0775) != 0)
        ESP_LOGE(TAG, "mkdir %s failed", path);
}

static void create_if_missing(const char *path, const char *header)
{
    if (storage_exists(path)) return;
    FILE *f = fopen(path, "w");
    if (!f) { ESP_LOGE(TAG, "create %s failed", path); return; }
    fprintf(f, "%s\r\n", header);
    fclose(f);
    ESP_LOGI(TAG, "created %s", path);
}

bool storage_mount(void)
{
    if (s_card) return true;

    if (!s_bus_ready) {
        spi_bus_config_t bus = {
            .mosi_io_num = CONFIG_SN_PIN_SD_MOSI,
            .miso_io_num = CONFIG_SN_PIN_SD_MISO,
            .sclk_io_num = CONFIG_SN_PIN_SD_SCK,
            .quadwp_io_num = -1,
            .quadhd_io_num = -1,
            .max_transfer_sz = 4096,
        };
        if (spi_bus_initialize(s_spi_host, &bus, SPI_DMA_CH_AUTO) != ESP_OK) {
            ESP_LOGE(TAG, "SPI bus init failed");
            return false;
        }
        s_bus_ready = true;
    }

    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = s_spi_host;
    sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot.gpio_cs = CONFIG_SN_PIN_SD_CS;
    slot.host_id = s_spi_host;

    esp_vfs_fat_mount_config_t mcfg = {
        .format_if_mount_failed = false,
        .max_files = 5,
        .allocation_unit_size = 16 * 1024,
    };
    esp_err_t err = esp_vfs_fat_sdspi_mount(SN_MOUNT, &host, &slot, &mcfg, &s_card);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "mount failed: %s", esp_err_to_name(err));
        s_card = NULL;
        return false;
    }

    const char *dirs[] = { SN_MOUNT "/LoadCell", SN_MOUNT "/SHT45", SN_MOUNT "/BootCount",
                           SN_DIR_AUDIO, SN_MOUNT "/Transmit", SN_DIR_AUDIO_TX };
    for (size_t i = 0; i < sizeof dirs / sizeof dirs[0]; i++) ensure_dir(dirs[i]);
    create_if_missing(SN_LC_PATH, SN_LC_HEADER);
    create_if_missing(SN_SHT_PATH, SN_SHT_HEADER);
    create_if_missing(SN_LC_TX_PATH, SN_LC_HEADER);
    create_if_missing(SN_SHT_TX_PATH, SN_SHT_HEADER);
    ESP_LOGI(TAG, "SD mounted");
    return true;
}

void storage_unmount(void)
{
    if (s_card) {
        esp_vfs_fat_sdcard_unmount(SN_MOUNT, s_card);
        s_card = NULL;
        ESP_LOGI(TAG, "SD unmounted");
    }
    if (s_bus_ready) {
        spi_bus_free(s_spi_host);
        s_bus_ready = false;
    }
}

bool storage_read_long(const char *path, long *out)
{
    FILE *f = fopen(path, "r");
    if (!f) return false;
    char line[32] = { 0 };
    bool ok = fgets(line, sizeof line, f) != NULL;
    fclose(f);
    if (!ok) return false;
    char *end;
    long v = strtol(line, &end, 10);
    if (end == line) return false;
    *out = v;
    return true;
}

bool storage_write_long(const char *path, long value)
{
    FILE *f = fopen(path, "w");
    if (!f) { ESP_LOGE(TAG, "write %s failed", path); return false; }
    fprintf(f, "%ld\r\n", value);
    fclose(f);
    return true;
}

static void append_line(const char *path, const char *line)
{
    FILE *f = fopen(path, "a");
    if (!f) { ESP_LOGE(TAG, "append %s failed", path); return; }
    fputs(line, f);
    fclose(f);
}

void storage_log_weight(const char *ts, float grams)
{
    char line[64];
    snprintf(line, sizeof line, "%s,%.2f\r\n", ts, grams);
    append_line(SN_LC_PATH, line);
    append_line(SN_LC_TX_PATH, line);
}

void storage_log_climate(const char *ts, float temp_c, float rh_pct)
{
    char line[80];
    snprintf(line, sizeof line, "%s,%.2f,%.2f\r\n", ts, temp_c, rh_pct);
    append_line(SN_SHT_PATH, line);
    append_line(SN_SHT_TX_PATH, line);
}

void storage_reset_csv(const char *path, const char *header)
{
    FILE *f = fopen(path, "w");
    if (!f) { ESP_LOGE(TAG, "reset %s failed", path); return; }
    fprintf(f, "%s\r\n", header);
    fclose(f);
}

int storage_csv_rows(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    int lines = 0, c, last = '\n';
    while ((c = fgetc(f)) != EOF) {
        if (c == '\n') lines++;
        last = c;
    }
    fclose(f);
    if (last != '\n') lines++;
    return lines > 0 ? lines - 1 : 0;
}

static int cmp_path(const void *a, const void *b) { return strcmp(a, b); }

int storage_list_tx_wavs(char (*paths)[96], int max)
{
    DIR *d = opendir(SN_DIR_AUDIO_TX);
    if (!d) return 0;
    /* Collect all names first, sort, then keep the oldest `max`. */
    int cap = 64, n = 0;
    char (*all)[96] = malloc(cap * sizeof *all);
    struct dirent *e;
    while (all && (e = readdir(d)) != NULL) {
        if (e->d_type == DT_DIR) continue;
        size_t len = strlen(e->d_name);
        if (len < 5 || strcasecmp(e->d_name + len - 4, ".wav") != 0) continue;
        if (n == cap) {
            void *bigger = realloc(all, 2 * cap * sizeof *all);
            if (!bigger) break;
            all = bigger;
            cap *= 2;
        }
        if (len > 60) continue;              /* our names are ~24 chars */
        snprintf(all[n++], 96, "%s/%.60s", SN_DIR_AUDIO_TX, e->d_name);
    }
    closedir(d);
    if (!all) return 0;
    qsort(all, n, sizeof *all, cmp_path);
    int keep = n < max ? n : max;
    memcpy(paths, all, keep * sizeof *all);
    free(all);
    return keep;
}

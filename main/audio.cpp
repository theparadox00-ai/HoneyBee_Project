#include "audio.h"
#include "storage.h"
#include "clock.h"
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "driver/i2s_std.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "sdkconfig.h"

static const char *TAG = "audio";

#define SAMPLE_RATE     16000
#define BYTES_PER_SAMP  3
#define CHUNK_SAMPLES   1024
#define FLUSH_SAMPLES   2048

static i2s_chan_handle_t s_rx;
static int32_t s_raw[CHUNK_SAMPLES];
static uint8_t s_pcm[CHUNK_SAMPLES * BYTES_PER_SAMP];

static bool mic_init(void)
{
    i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    cc.dma_desc_num = 8;
    cc.dma_frame_num = 1000;   /* ~0.5 s of buffering rides out slow SD writes */
    if (i2s_new_channel(&cc, NULL, &s_rx) != ESP_OK) {
        s_rx = NULL;
        return false;
    }
    i2s_std_config_t sc = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT,
                                                        I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = CONFIG_SN_PIN_I2S_BCLK,
            .ws = CONFIG_SN_PIN_I2S_WS,
            .dout = I2S_GPIO_UNUSED,
            .din = CONFIG_SN_PIN_I2S_DIN,
        },
    };
    sc.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;
    if (i2s_channel_init_std_mode(s_rx, &sc) != ESP_OK || i2s_channel_enable(s_rx) != ESP_OK) {
        i2s_del_channel(s_rx);
        s_rx = NULL;
        return false;
    }
    /* Throw away the first samples while the mic powers up. */
    for (int left = FLUSH_SAMPLES; left > 0; left -= CHUNK_SAMPLES) {
        size_t got = 0;
        if (i2s_channel_read(s_rx, s_raw, sizeof s_raw, &got, pdMS_TO_TICKS(500)) != ESP_OK) {
            ESP_LOGE(TAG, "no data from microphone");
            return false;
        }
    }
    return true;
}

static void mic_deinit(void)
{
    if (!s_rx) return;
    i2s_channel_disable(s_rx);
    i2s_del_channel(s_rx);
    s_rx = NULL;
}

static void put_le(uint8_t *p, uint32_t v, int n)
{
    for (int i = 0; i < n; i++) p[i] = (uint8_t)(v >> (8 * i));
}

static void write_wav_header(FILE *f, uint32_t data_bytes)
{
    uint8_t h[44];
    memcpy(h, "RIFF", 4);      put_le(h + 4, data_bytes + 36, 4);
    memcpy(h + 8, "WAVEfmt ", 8);
    put_le(h + 16, 16, 4);     put_le(h + 20, 1, 2);    /* PCM */
    put_le(h + 22, 1, 2);      put_le(h + 24, SAMPLE_RATE, 4);
    put_le(h + 28, SAMPLE_RATE * BYTES_PER_SAMP, 4);
    put_le(h + 32, BYTES_PER_SAMP, 2);
    put_le(h + 34, 24, 2);
    memcpy(h + 36, "data", 4); put_le(h + 40, data_bytes, 4);
    fseek(f, 0, SEEK_SET);
    fwrite(h, 1, sizeof h, f);
}

static void unique_path(const char *dir, const char *stamp, char *out, size_t len)
{
    snprintf(out, len, "%s/%s.wav", dir, stamp);
    for (int i = 1; i <= 999 && storage_exists(out); i++)
        snprintf(out, len, "%s/%s_%03d.wav", dir, stamp, i);
}

bool audio_record_clip(bool also_tx)
{
    if (!mic_init()) {
        ESP_LOGE(TAG, "microphone init failed, skipping recording");
        mic_deinit();
        return false;
    }

    char stamp[20], perm_path[96], tx_path[96];
    clock_file_stamp(stamp, sizeof stamp);
    unique_path(SN_DIR_AUDIO, stamp, perm_path, sizeof perm_path);
    unique_path(SN_DIR_AUDIO_TX, stamp, tx_path, sizeof tx_path);

    FILE *perm = fopen(perm_path, "wb");
    FILE *tx = also_tx ? fopen(tx_path, "wb") : NULL;
    if (!perm || (also_tx && !tx)) {
        ESP_LOGE(TAG, "cannot open WAV file(s)");
        if (perm) { fclose(perm); remove(perm_path); }
        if (tx) { fclose(tx); remove(tx_path); }
        mic_deinit();
        return false;
    }
    write_wav_header(perm, 0);
    if (tx) write_wav_header(tx, 0);

    const uint32_t total = SAMPLE_RATE * CONFIG_SN_RECORD_SEC;
    uint32_t done = 0;
    int errors = 0;
    int64_t t0 = esp_timer_get_time();
    ESP_LOGI(TAG, "recording %d s -> %s", CONFIG_SN_RECORD_SEC, perm_path);

    while (done < total) {
        uint32_t want = total - done;
        if (want > CHUNK_SAMPLES) want = CHUNK_SAMPLES;
        size_t got_bytes = 0;
        esp_err_t err = i2s_channel_read(s_rx, s_raw, want * sizeof(int32_t), &got_bytes,
                                         pdMS_TO_TICKS(1000));
        size_t got = got_bytes / sizeof(int32_t);
        if (err != ESP_OK || got == 0) {
            /* Previously this spun forever; now give up after a few tries. */
            if (++errors >= 3) {
                ESP_LOGE(TAG, "microphone stopped delivering data, clip cut short");
                break;
            }
            continue;
        }
        for (size_t i = 0; i < got; i++) {
            int32_t s = (s_raw[i] >> 8) * CONFIG_SN_AUDIO_GAIN;  /* 24-bit sample, gain */
            if (s > 8388607) s = 8388607;
            if (s < -8388608) s = -8388608;
            put_le(s_pcm + i * 3, (uint32_t)s, 3);
        }
        size_t n = got * BYTES_PER_SAMP;
        bool wrote = fwrite(s_pcm, 1, n, perm) == n;
        if (tx) wrote &= fwrite(s_pcm, 1, n, tx) == n;
        if (!wrote) {
            ESP_LOGE(TAG, "SD write failed, clip cut short");
            break;
        }
        done += got;
    }
    mic_deinit();

    uint32_t bytes = done * BYTES_PER_SAMP;  /* header matches what was really written */
    write_wav_header(perm, bytes);
    fclose(perm);
    if (tx) { write_wav_header(tx, bytes); fclose(tx); }
    if (done == 0) {
        remove(perm_path);
        if (tx) remove(tx_path);
        return false;
    }
    ESP_LOGI(TAG, "done in %.2f s (%lu samples)",
             (esp_timer_get_time() - t0) / 1e6, (unsigned long)done);
    return done == total;
}

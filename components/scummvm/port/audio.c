// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: BSD-2-Clause
//
// The codec runs 16 bit stereo Philips I2S at 44100 Hz. Two tasks on core
// 1: one pulls blocks from ScummVM's mixer into a ring of AUDIO_BLOCKS, the
// other writes them to I2S, which paces both to the codec. The ring lets a
// slow mixer call (a game that streams its speech from the SD card, such as
// Loom's CDDA.SOU) pass without a gap. The game runs on core 0.

#include "audio.h"

#include <stdbool.h>
#include <string.h>

#include "bsp/audio.h"
#include "bsp/input.h"
#ifdef SCUMMVM_TEST
#include "bsp/tanmatsu.h"
#endif
#include "driver/i2s_common.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static char const TAG[] = "audio";

// 1024 frames is 23.2 ms. The siblings use 512; ScummVM's mixer with an
// engine's music can take 12 to 17 ms for one 512-frame call on the P4
// (fiedoruk/tab5adv, Queen on the Tab5), which leaves no room at 11.6 ms.
#define AUDIO_BLOCK_FRAMES 1024

// Blocks in the ring: 4 x 23.2 ms. A mixer call can take up to about 70 ms
// once, at the cost of that much more delay before a sound is heard.
#define AUDIO_BLOCKS 4

static i2s_chan_handle_t i2s_handle   = NULL;
static TaskHandle_t      mix_task     = NULL;
static TaskHandle_t      out_task     = NULL;
static SemaphoreHandle_t free_blocks  = NULL;  // blocks the mixer may fill
static SemaphoreHandle_t full_blocks  = NULL;  // blocks ready for I2S
static audio_fill_cb_t   fill_cb      = NULL;
static volatile bool     running      = false;
// The BSP scales this so that 100 stays below the level where the speaker clips.
static int               volume       = 100;
// Stereo until the jack says otherwise (audio_set_headphones()).
static volatile bool     headphones   = true;
#ifdef SCUMMVM_TEST
static bool              silent       = false;

void audio_set_silent(void) {
    silent = true;
    volume = 0;
}

void audio_read_back(int* volume_percent, int* amplifier) {
    float                         percent = 0;
    bool                          on      = false;
    tanmatsu_coprocessor_handle_t handle  = NULL;
    *volume_percent = bsp_audio_get_volume(&percent) == ESP_OK ? (int)(percent + 0.99f) : -1;
    *amplifier      = bsp_tanmatsu_coprocessor_get_handle(&handle) == ESP_OK &&
                         tanmatsu_coprocessor_get_amplifier_enable(handle, &on) == ESP_OK
                          ? on
                          : -1;
}
#else
#define silent false
#endif

// In internal RAM, so the output path never competes with the renderer for PSRAM.
static int16_t ring[AUDIO_BLOCKS][AUDIO_BLOCK_FRAMES * 2];

static void mix_task_entry(void* arg) {
    (void)arg;
    int next = 0;
    while (running) {
        if (xSemaphoreTake(free_blocks, pdMS_TO_TICKS(100)) != pdTRUE) {
            continue;
        }
        fill_cb(ring[next], AUDIO_BLOCK_FRAMES);
        if (silent) {
            memset(ring[next], 0, sizeof(ring[0]));
        } else if (!headphones) {
            // The speaker plays one channel (tanmatsu-esp32ami 03fb1d1): give
            // it both, so that a sound panned to the other side is not lost.
            int16_t* frame = ring[next];
            for (int i = 0; i < AUDIO_BLOCK_FRAMES; i++, frame += 2) {
                const int16_t mono = (int16_t)(((int32_t)frame[0] + frame[1]) / 2);
                frame[0] = frame[1] = mono;
            }
        }
        next = (next + 1) % AUDIO_BLOCKS;
        xSemaphoreGive(full_blocks);
    }
    mix_task = NULL;
    vTaskDelete(NULL);
}

static void out_task_entry(void* arg) {
    (void)arg;
    int next = 0;
    while (running) {
        if (xSemaphoreTake(full_blocks, pdMS_TO_TICKS(100)) != pdTRUE) {
            continue;
        }
        const uint8_t* data      = (const uint8_t*)ring[next];
        size_t         remaining = sizeof(ring[0]);
        while (remaining > 0 && running) {
            size_t    written = 0;
            esp_err_t res     = i2s_channel_write(i2s_handle, data, remaining, &written, pdMS_TO_TICKS(100));
            if (res == ESP_ERR_INVALID_STATE) {
                // Something disabled the channel under us; bring it back.
                if (i2s_channel_enable(i2s_handle) == ESP_OK) {
                    bsp_audio_set_amplifier(!silent);
                }
                vTaskDelay(1);  // at least one tick; pdMS_TO_TICKS(2) is 0 at 100 Hz
            } else if (res != ESP_OK && written == 0) {
                vTaskDelay(1);
                break;
            }
            data      += written;
            remaining -= written;
        }
        next = (next + 1) % AUDIO_BLOCKS;
        xSemaphoreGive(free_blocks);
    }
    out_task = NULL;
    vTaskDelete(NULL);
}

esp_err_t audio_start(audio_fill_cb_t fill) {
    if (fill == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t res = bsp_audio_get_i2s_handle(&i2s_handle);
    if (res != ESP_OK) {
        ESP_LOGE(TAG, "No I2S handle: %s", esp_err_to_name(res));
        return res;
    }

    // The BSP brings the codec up at 44100 Hz already. Say so anyway in case
    // that default moves; the clock can only change while the channel is off.
    if (i2s_channel_disable(i2s_handle) == ESP_OK) {
        res = bsp_audio_set_rate(AUDIO_SAMPLE_RATE);
        if (res != ESP_OK) {
            ESP_LOGW(TAG, "Failed to set the sample rate: %s", esp_err_to_name(res));
        }
        res = i2s_channel_enable(i2s_handle);
        if (res != ESP_OK) {
            ESP_LOGE(TAG, "Failed to re-enable the I2S channel: %s", esp_err_to_name(res));
            return res;
        }
    }

    audio_set_volume(volume);
    bsp_audio_set_amplifier(!silent);
    bool jack = true;
    if (bsp_input_read_action(BSP_INPUT_ACTION_TYPE_AUDIO_JACK, &jack) == ESP_OK) {
        audio_set_headphones(jack);
        ESP_LOGI(TAG, "Audio jack at start: %s", jack ? "headphones" : "speaker");
    }

    // A new, empty ring: both tasks start at block 0.
    if (free_blocks != NULL) {
        vSemaphoreDelete(free_blocks);
        vSemaphoreDelete(full_blocks);
    }
    free_blocks = xSemaphoreCreateCounting(AUDIO_BLOCKS, AUDIO_BLOCKS);
    full_blocks = xSemaphoreCreateCounting(AUDIO_BLOCKS, 0);
    if (free_blocks == NULL || full_blocks == NULL) {
        return ESP_ERR_NO_MEM;
    }

    fill_cb = fill;
    running = true;
    // The stacks are in internal RAM. ScummVM's mixer runs in mix_task, with
    // the engines' music players and OPL emulators under it: 16 KB, as
    // espressif/esp32-scummvm gives its audio task. The output task comes
    // first, so that a full block goes out at once.
    if (xTaskCreatePinnedToCore(out_task_entry, "svm-audio-out", 4096, NULL, 11, &out_task, 1) != pdPASS ||
        xTaskCreatePinnedToCore(mix_task_entry, "svm-audio", 16384, NULL, 10, &mix_task, 1) != pdPASS) {
        ESP_LOGE(TAG, "Could not start the audio tasks");
        audio_stop();
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void audio_stop(void) {
    running = false;
    for (int i = 0; i < 50 && (mix_task != NULL || out_task != NULL); i++) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    bsp_audio_set_amplifier(false);
}

void audio_set_volume(int percent) {
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    if (silent) percent = 0;
    volume        = percent;
    esp_err_t res = bsp_audio_set_volume((float)percent);
    if (res != ESP_OK) {
        ESP_LOGW(TAG, "Failed to set the volume: %s", esp_err_to_name(res));
    }
}

int audio_get_volume(void) {
    return volume;
}

void audio_set_headphones(bool in) {
    if (in != headphones) {
        ESP_LOGI(TAG, "%s", in ? "Headphones in: stereo" : "No headphones: mono on the speaker");
    }
    headphones = in;
}

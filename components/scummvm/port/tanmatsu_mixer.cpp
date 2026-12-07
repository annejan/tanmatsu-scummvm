// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ScummVM's mixer on the badge's codec. The audio task of port/audio.c asks
// for one block at a time and blocks on the I2S write, which paces the mixer.

#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "tanmatsu_backend.h"

#include <string.h>
#include "audio.h"
#include "audio/mixer_intern.h"
#include "esp_log.h"
#include "esp_timer.h"

static char const TAG[] = "mixer";

static TanmatsuMixerManager* s_manager = nullptr;

// The worst mixer call so far, in microseconds: the heartbeat logs it.
static volatile int32_t s_worst_us = 0;

int32_t tanmatsu_mixer_worst_us(void) {
    int32_t worst = s_worst_us;
    s_worst_us    = 0;
    return worst;
}

static void fill(int16_t* samples, int frames) {
    TanmatsuMixerManager* manager = s_manager;
    if (manager == nullptr || manager->suspended()) {
        memset(samples, 0, (size_t)frames * 4);
        return;
    }
    int64_t start = esp_timer_get_time();
    manager->mix((byte*)samples, (uint)frames * 4);
    int32_t took = (int32_t)(esp_timer_get_time() - start);
    if (took > s_worst_us) {
        s_worst_us = took;
    }
}

TanmatsuMixerManager::~TanmatsuMixerManager() {
    s_manager = nullptr;
    audio_stop();
}

void TanmatsuMixerManager::init() {
    _mixer = new Audio::MixerImpl(AUDIO_SAMPLE_RATE);
    s_manager = this;
    if (audio_start(fill) != ESP_OK) {
        ESP_LOGE(TAG, "No sound: the audio task did not start");
        return;
    }
    _mixer->setReady(true);
}

void TanmatsuMixerManager::mix(byte* buffer, uint bytes) {
    _mixer->mixCallback(buffer, bytes);
}

void TanmatsuMixerManager::suspendAudio() {
    _audioSuspended = true;
}

int TanmatsuMixerManager::resumeAudio() {
    if (!_audioSuspended) {
        return -2;
    }
    _audioSuspended = false;
    return 0;
}

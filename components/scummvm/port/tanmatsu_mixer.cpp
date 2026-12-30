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
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

static char const TAG[] = "mixer";

static TanmatsuMixerManager* s_manager = nullptr;

// The worst mixer call so far, in microseconds: the heartbeat logs it.
static volatile int32_t s_worst_us = 0;
#ifdef SCUMMVM_TEST
// For a test run's results: the same over the whole run, and the average.
static volatile int32_t  s_run_worst_us = 0;
static volatile uint32_t s_run_us = 0, s_run_calls = 0;
// Blocks that took longer than the ring of finished blocks lasts: gaps that
// people hear. The test's own pictures on the card make some: apart.
static volatile uint32_t s_run_gaps          = 0;
static volatile int32_t  s_run_shot_worst_us = 0;
static volatile bool     s_shot              = false;
// Was there anything to hear: the loudest sample, and the frames in blocks
// that were not silent.
static volatile int      s_run_peak = 0;
static volatile uint32_t s_run_loud = 0;

// A recording of the output, before the codec's volume.
static int16_t* volatile s_rec     = nullptr;
static size_t            s_recSize = 0;
static volatile size_t   s_recLen  = 0;

bool tanmatsu_mixer_record(int seconds) {
    if (s_rec == nullptr && seconds > 0) {
        s_recSize = (size_t)seconds * AUDIO_SAMPLE_RATE;
        s_rec     = (int16_t*)heap_caps_malloc(s_recSize * sizeof(int16_t), MALLOC_CAP_SPIRAM);
    }
    return s_rec != nullptr;
}

const int16_t* tanmatsu_mixer_recorded(size_t* samples) {
    *samples = s_recLen;
    return s_rec;
}

void tanmatsu_mixer_heard(int* peak, uint32_t* ms) {
    *peak = s_run_peak;
    *ms   = (uint32_t)((uint64_t)s_run_loud * 1000 / AUDIO_SAMPLE_RATE);
}

void tanmatsu_mixer_shot(bool writing) {
    s_shot = writing;
}

void tanmatsu_mixer_run(int32_t* worst_us, uint32_t* average_us, uint32_t* gaps, int32_t* shot_worst_us) {
    *gaps          = s_run_gaps;
    *shot_worst_us = s_run_shot_worst_us;
    *worst_us   = s_run_worst_us;
    *average_us = s_run_calls != 0 ? s_run_us / s_run_calls : 0;
}
#endif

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
#ifdef SCUMMVM_TEST
    const bool shot = s_shot;
#endif
    int64_t start = esp_timer_get_time();
    manager->mix((byte*)samples, (uint)frames * 4);
    int32_t took = (int32_t)(esp_timer_get_time() - start);
    if (took > s_worst_us) {
        s_worst_us = took;
    }
#ifdef SCUMMVM_TEST
    if (shot || s_shot) {
        if (took > s_run_shot_worst_us) {
            s_run_shot_worst_us = took;
        }
    } else {
        if (took > s_run_worst_us) {
            s_run_worst_us = took;
        }
        if (took > (int64_t)AUDIO_BLOCKS * AUDIO_BLOCK_FRAMES * 1000000 / AUDIO_SAMPLE_RATE) {
            s_run_gaps = s_run_gaps + 1;
        }
    }
    s_run_us    = s_run_us + (uint32_t)took;
    s_run_calls = s_run_calls + 1;
    int peak    = 0;
    for (int i = 0; i < frames * 2; i++) {
        const int level = samples[i] < 0 ? -samples[i] : samples[i];
        peak            = level > peak ? level : peak;
    }
    if (s_rec != nullptr) {
        size_t at = s_recLen;
        for (int i = 0; i < frames && at < s_recSize; i++) {
            s_rec[at++] = (int16_t)(((int32_t)samples[2 * i] + samples[2 * i + 1]) / 2);
        }
        s_recLen = at;
    }
    if (peak > s_run_peak) {
        s_run_peak = peak;
    }
    if (peak > 100) {
        s_run_loud = s_run_loud + (uint32_t)frames;
    }
#endif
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

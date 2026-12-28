// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: BSD-2-Clause

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AUDIO_SAMPLE_RATE 44100

/// Fills `frames` interleaved stereo int16 frames. Called from the audio task.
typedef void (*audio_fill_cb_t)(int16_t* samples, int frames);

/// Start a task on core 1 that pulls from `fill` and feeds the codec.
esp_err_t audio_start(audio_fill_cb_t fill);
void      audio_stop(void);

/// Hardware volume, 0-100.
void audio_set_volume(int percent);
int  audio_get_volume(void);

#ifdef SCUMMVM_TEST
/// Before audio_start(): no sound for the whole run, whatever the volume.
/// For scripted runs, which can come at night.
void audio_set_silent(void);
/// What the codec and the coprocessor themselves say; -1 when they do not.
void audio_read_back(int* volume_percent, int* amplifier);
#endif

// With no headphones in, the speaker plays only one of the codec's two
// channels: the output is then mixed to mono and sent on both. The event
// pump (port/tanmatsu_events.cpp) reports the audio jack here.
void audio_set_headphones(bool in);

#ifdef __cplusplus
}
#endif

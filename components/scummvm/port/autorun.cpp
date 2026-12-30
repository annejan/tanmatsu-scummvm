// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// See autorun.h.

#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "audio.h"
#include "autorun.h"

#ifdef SCUMMVM_TEST

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "audio/mixer.h"
#include "bsp/input.h"
#include "tanmatsu_backend.h"

static const char* TAG = "autorun";

struct Step {
    uint32_t wait_ms;
    char     cmd[8];
    char     arg[24];
};

#define NEXT_FILE    SCUMMVM_DIR "/autorun.next"
#define RESULTS_FILE SCUMMVM_DIR "/results.txt"

static int   s_index = 0, s_games = 0;
static bool  s_over = false;
static char  s_game[64];
static Step* s_steps = nullptr;
static int   s_count = 0, s_next = 0;
static int64_t s_due_us  = 0;
static bool    s_started = false;
static int     s_volume  = -1;
static bool    s_saved   = false;

// The trace, in memory: writing it at once would disturb what it is about.
static const size_t kTraceSize = 64 * 1024;
static char*        s_trace    = nullptr;
static size_t       s_traceLen = 0;

int autorun_volume(void) {
    return s_volume;
}

void autorun_trace(const char* format, ...) {
    if (s_trace == nullptr || kTraceSize - s_traceLen < 256) {
        return;
    }
    s_traceLen += snprintf(s_trace + s_traceLen, 32, "%8lu ", (unsigned long)(esp_timer_get_time() / 1000));
    va_list args;
    va_start(args, format);
    const int n = vsnprintf(s_trace + s_traceLen, 200, format, args);
    va_end(args);
    s_traceLen += n < 200 ? n : 199;
    s_trace[s_traceLen++] = '\n';
}

static void trace_write() {
    char path[64];
    snprintf(path, sizeof(path), SCUMMVM_DIR "/trace-%d.txt", s_index);
    FILE* f = s_traceLen > 0 ? fopen(path, "w") : nullptr;
    if (f != nullptr) {
        fwrite(s_trace, 1, s_traceLen, f);
        fclose(f);
    }
}

static void save_state(const char* state) {
    FILE* next = fopen(NEXT_FILE, "w");
    if (next != nullptr) {
        fprintf(next, "%d %s\n", s_index + 1, state);
        fclose(next);
    }
}

// The line of this game in results.txt.
static void save_result() {
    s_saved              = true;
    const unsigned first = tanmatsu_first_picture_ms();
    const unsigned total = tanmatsu_frames_total();
    const unsigned now   = (unsigned)(esp_timer_get_time() / 1000);
    int32_t        worst = 0, shot_worst = 0;
    uint32_t       average = 0, gaps = 0;
    tanmatsu_mixer_run(&worst, &average, &gaps, &shot_worst);
    int      peak  = 0;
    uint32_t heard = 0;
    tanmatsu_mixer_heard(&peak, &heard);
    int volume = 0, amplifier = 0;
    audio_read_back(&volume, &amplifier);
    FILE*          f     = fopen(RESULTS_FILE, "a");
    if (f != nullptr) {
        fprintf(f, "game %d: %s, first picture %u ms, %u pictures in %u s, %u s of it waited, sound block %u us average, %d us worst, "
                "%u gaps (%d us worst while a picture was written), "
                "sound for %u ms, peak %d (codec volume %d, amplifier %d), psram lowest %u, internal lowest %u\n",
                s_index, s_game, first, total, (now - first) / 1000,
                (unsigned)(tanmatsu_waited_ms() / 1000), (unsigned)average, (int)worst, (unsigned)gaps, (int)shot_worst, (unsigned)heard, peak, volume, amplifier,
                (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM),
                (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
        fclose(f);
    }
    if (autorun_more()) {
        save_state("done");
    } else {
        remove(NEXT_FILE);
    }
}

static void load() {
    static bool loaded = false;
    if (loaded) {
        return;
    }
    loaded  = true;
    FILE* f = fopen(SCUMMVM_DIR "/autorun.txt", "r");
    if (f == nullptr) {
        return;
    }
    // Which game: "<n> running" or "<n> done", with n the next one. It is
    // moved on before the game starts, so that a crash does not repeat.
    char  state[16] = "done";
    FILE* next      = fopen(NEXT_FILE, "r");
    if (next != nullptr) {
        if (fscanf(next, "%d %15s", &s_index, state) != 2 || s_index < 0) {
            s_index = 0;
        }
        fclose(next);
    }
    if (!strcmp(state, "running")) {
        FILE* results = fopen(RESULTS_FILE, "a");
        if (results != nullptr) {
            fprintf(results, "game %d: NO RESULT, it crashed, hung or stopped: see log-%d.txt and log-%d.txt\n",
                    s_index - 1, s_index - 1, s_index);
            fclose(results);
        }
    }

    const int max = 400;
    s_steps       = (Step*)heap_caps_calloc(max, sizeof(Step), MALLOC_CAP_SPIRAM);
    char line[96];
    while (s_steps != nullptr && s_count < max && fgets(line, sizeof(line), f) != nullptr) {
        Step          s  = {};
        unsigned long ms = 0;
        if (!strncmp(line, "sound ", 6)) {
            s_volume = atoi(line + 6);
            continue;
        }
        if (!strncmp(line, "game ", 5)) {
            if (s_games++ == s_index) {
                sscanf(line, "game %63s", s_game);
            }
            continue;
        }
        if (line[0] == '#' || s_games - 1 != s_index) {
            continue;
        }
        if (sscanf(line, "%lu %7s %23[^\r\n]", &ms, s.cmd, s.arg) >= 2) {
            s.wait_ms          = ms;
            s_steps[s_count++] = s;
        }
    }
    fclose(f);
    if (s_index >= s_games) {
        s_over = s_games > 0;
        remove(NEXT_FILE);
        return;
    }
    save_state("running");
    s_trace = (char*)heap_caps_malloc(kTraceSize, MALLOC_CAP_SPIRAM);
    // A game that hangs must not hold up the others: 60 s more than its steps.
    uint64_t run_ms = 60000;
    for (int i = 0; i < s_count; i++) {
        run_ms += s_steps[i].wait_ms;
    }
    esp_timer_handle_t            timer = nullptr;
    const esp_timer_create_args_t late  = {
         .callback = [](void*) { esp_restart(); }, .arg = nullptr, .dispatch_method = ESP_TIMER_TASK, .name = "autorun", .skip_unhandled_events = false};
    if (esp_timer_create(&late, &timer) == ESP_OK) {
        esp_timer_start_once(timer, run_ms * 1000);
    }
    ESP_LOGI(TAG, "game %d of %d: %s, %d steps", s_index + 1, s_games, s_game, s_count);
}

int autorun_index(void) {
    load();
    return s_index;
}

bool autorun_over(void) {
    load();
    return s_over;
}

bool autorun_more(void) {
    load();
    return s_game[0] && s_index + 1 < s_games;
}

const char* autorun_game(void) {
    load();
    return s_game[0] ? s_game : nullptr;
}

void autorun_leaving(void) {
    if (s_game[0]) {
        if (!s_saved) {
            autorun_trace("the app leaves by itself, not by its script (step %d of %d)", s_next, s_count);
            save_result();
        }
        trace_write();
    }
}

static Common::KeyState key_of(const char* name) {
    static const struct {
        const char*     name;
        Common::KeyCode key;
        uint16          ascii;
    } kKeys[] = {
        {"UP", Common::KEYCODE_UP, 0},
        {"DOWN", Common::KEYCODE_DOWN, 0},
        {"LEFT", Common::KEYCODE_LEFT, 0},
        {"RIGHT", Common::KEYCODE_RIGHT, 0},
        {"HOME", Common::KEYCODE_HOME, 0},
        {"PAGEUP", Common::KEYCODE_PAGEUP, 0},
        {"RETURN", Common::KEYCODE_RETURN, Common::ASCII_RETURN},
        {"ESC", Common::KEYCODE_ESCAPE, Common::ASCII_ESCAPE},
        {"SPACE", Common::KEYCODE_SPACE, ' '},
        {"TAB", Common::KEYCODE_TAB, Common::ASCII_TAB},
        {"F1", Common::KEYCODE_F1, Common::ASCII_F1},
        {"F2", Common::KEYCODE_F2, Common::ASCII_F2},
        {"F5", Common::KEYCODE_F5, Common::ASCII_F5},
        {"F7", Common::KEYCODE_F7, Common::ASCII_F7},
    };
    for (const auto& k : kKeys) {
        if (strcmp(k.name, name) == 0) {
            return Common::KeyState(k.key, k.ascii);
        }
    }
    const char c = name[0];
    return Common::KeyState((Common::KeyCode)((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c), c);
}

static void push_key(Common::Queue<Common::Event>& queue, Common::EventType type, const char* name) {
    Common::Event e;
    e.type = type;
    e.kbd  = key_of(name);
    queue.push(e);
}

static void push_button(TanmatsuGraphicsManager* gfx, Common::Queue<Common::Event>& queue, Common::EventType type) {
    Common::Event e;
    e.type  = type;
    e.mouse = gfx->mousePos();
    queue.push(e);
}

// The gamepad of the script, for autorun_pad().
static usb_pad_t s_pad     = {0, 0, false, false, false, false, 128, 128};
static int64_t   s_padUpUs = 0;  // when a tap ends

static void press_pad(const char* name, bool down) {
    static const struct {
        const char* name;
        uint32_t    bit;
    } kButtons[] = {{"A", PAD_A},         {"B", PAD_B},   {"X", PAD_X},   {"Y", PAD_Y},   {"BACK", PAD_BACK},
                    {"START", PAD_START}, {"L1", PAD_L1}, {"R1", PAD_R1}, {"L3", PAD_L3}, {"R3", PAD_R3}};
    for (const auto& b : kButtons) {
        if (!strcmp(b.name, name)) {
            s_pad.buttons = down ? s_pad.buttons | b.bit : s_pad.buttons & ~b.bit;
        }
    }
    if (!strcmp(name, "UP")) s_pad.up = down;
    if (!strcmp(name, "DOWN")) s_pad.down = down;
    if (!strcmp(name, "LEFT")) s_pad.left = down;
    if (!strcmp(name, "RIGHT")) s_pad.right = down;
}

void autorun_pad(usb_pad_t* pad) {
    if (s_padUpUs != 0 && esp_timer_get_time() >= s_padUpUs) {
        s_padUpUs     = 0;
        s_pad.buttons = 0;
        s_pad.up = s_pad.down = s_pad.left = s_pad.right = false;
    }
    pad->buttons |= s_pad.buttons;
    pad->up |= s_pad.up;
    pad->down |= s_pad.down;
    pad->left |= s_pad.left;
    pad->right |= s_pad.right;
    if (s_pad.lx != 128 || s_pad.ly != 128) {
        pad->lx = s_pad.lx;
        pad->ly = s_pad.ly;
    }
}

// What changed since the last time: ScummVM's menu (or another dialog of its
// own) over the game, and speech in the mixer.
static void trace_changes(TanmatsuGraphicsManager* gfx) {
    static bool overlay = false, speech = false;
    if (gfx->isOverlayVisible() != overlay) {
        overlay = !overlay;
        autorun_trace("ScummVM's own screen %s", overlay ? "is up" : "is gone, the game's picture is back");
    }
    const bool now = g_system->getMixer()->hasActiveChannelOfType(Audio::Mixer::kSpeechSoundType);
    if (now != speech) {
        speech = now;
        autorun_trace("speech in the mixer %s", speech ? "starts" : "ends");
    }
}

bool autorun_poll(TanmatsuGraphicsManager* gfx, Common::Queue<Common::Event>& queue) {
    trace_changes(gfx);
    if (s_next >= s_count) {
        return false;
    }
    const int64_t now = esp_timer_get_time();
    if (!s_started) {
        s_started = true;
        s_due_us  = now + (int64_t)s_steps[0].wait_ms * 1000;
    }
    if (now < s_due_us) {
        return false;
    }
    const Step& s = s_steps[s_next++];
    if (s_next < s_count) {
        s_due_us = now + (int64_t)s_steps[s_next].wait_ms * 1000;
    }
    ESP_LOGI(TAG, "step %d: %s %s", s_next, s.cmd, s.arg);
    // With the pictures since the step before and the time that the game slept:
    // the speed of each scene, where results.txt has only that of the whole run.
    static unsigned pictures_before = 0, waited_before = 0;
    static int64_t  time_before = 0;
    const unsigned  pictures = tanmatsu_frames_total(), waited = tanmatsu_waited_ms();
    autorun_trace("step %d: %s %s (before it %u pictures in %u ms, %u ms of it waited)", s_next, s.cmd, s.arg,
                  pictures - pictures_before, (unsigned)((now - time_before) / 1000), waited - waited_before);
    pictures_before = pictures;
    waited_before   = waited;
    time_before     = now;
    if (!strcmp(s.cmd, "key") || !strcmp(s.cmd, "down")) {
        push_key(queue, Common::EVENT_KEYDOWN, s.arg);
    }
    if (!strcmp(s.cmd, "key") || !strcmp(s.cmd, "up")) {
        push_key(queue, Common::EVENT_KEYUP, s.arg);
    } else if (!strcmp(s.cmd, "move")) {
        int x = 0, y = 0;
        sscanf(s.arg, "%d %d", &x, &y);
        gfx->warpMouse(x, y);
    } else if (!strcmp(s.cmd, "click")) {
        push_button(gfx, queue, Common::EVENT_LBUTTONDOWN);
        push_button(gfx, queue, Common::EVENT_LBUTTONUP);
    } else if (!strcmp(s.cmd, "rclick")) {
        push_button(gfx, queue, Common::EVENT_RBUTTONDOWN);
        push_button(gfx, queue, Common::EVENT_RBUTTONUP);
    } else if (!strcmp(s.cmd, "pad")) {
        press_pad(s.arg, true);
        s_padUpUs = now + 100000;
    } else if (!strcmp(s.cmd, "paddown") || !strcmp(s.cmd, "padup")) {
        press_pad(s.arg, s.cmd[3] == 'd');
    } else if (!strcmp(s.cmd, "stick")) {
        int x = 0, y = 0;
        sscanf(s.arg, "%d %d", &x, &y);
        s_pad.lx = (uint8_t)(128 + CLIP(x, -100, 100) * 127 / 100);
        s_pad.ly = (uint8_t)(128 + CLIP(y, -100, 100) * 127 / 100);
    } else if (!strcmp(s.cmd, "shot")) {
        char path[96];
        snprintf(path, sizeof(path), SCUMMVM_DIR "/shot-%s.565", s.arg);
        tanmatsu_mixer_shot(true);
        gfx->saveShown(path);
        tanmatsu_mixer_shot(false);
    } else if (!strcmp(s.cmd, "power")) {
        QueueHandle_t     bsp = nullptr;
        bsp_input_event_t event;
        memset(&event, 0, sizeof(event));
        event.type              = INPUT_EVENT_TYPE_ACTION;
        event.args_action.type  = BSP_INPUT_ACTION_TYPE_POWER_BUTTON;
        event.args_action.state = atoi(s.arg) != 0;
        if (bsp_input_get_queue(&bsp) != ESP_OK || xQueueSend(bsp, &event, 0) != pdTRUE) {
            autorun_trace("power: the BSP's queue did not take the event");
        }
    } else if (!strcmp(s.cmd, "rec")) {
        if (!tanmatsu_mixer_record(atoi(s.arg))) {
            autorun_trace("rec: no memory");
        }
    } else if (!strcmp(s.cmd, "recsave")) {
        size_t         samples = 0;
        const int16_t* kept    = tanmatsu_mixer_recorded(&samples);
        char           path[96];
        snprintf(path, sizeof(path), SCUMMVM_DIR "/rec-%s.raw", s.arg);
        FILE* f = kept != nullptr ? fopen(path, "wb") : nullptr;
        if (f != nullptr) {
            const size_t written = fwrite(kept, sizeof(int16_t), samples, f);
            fclose(f);
            autorun_trace("%s: %u of %u samples", path, (unsigned)written, (unsigned)samples);
        }
        trace_write();
    } else if (!strcmp(s.cmd, "quit")) {
        ESP_LOGI(TAG, "done: psram lowest %u free, internal lowest %u free",
                 (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM),
                 (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
        save_result();
        return true;
    }
    return false;
}

#endif  // SCUMMVM_TEST

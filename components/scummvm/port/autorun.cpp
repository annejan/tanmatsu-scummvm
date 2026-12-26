// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// See autorun.h.

#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "autorun.h"

#ifdef SCUMMVM_TEST

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "tanmatsu_backend.h"

static const char* TAG = "autorun";

struct Step {
    uint32_t wait_ms;
    char     cmd[8];
    char     arg[24];
};

static char  s_game[64];
static Step* s_steps = nullptr;
static int   s_count = 0, s_next = 0;
static int64_t s_due_us  = 0;
static bool    s_started = false;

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
    const int max = 400;
    s_steps       = (Step*)heap_caps_calloc(max, sizeof(Step), MALLOC_CAP_SPIRAM);
    char line[96];
    while (s_steps != nullptr && s_count < max && fgets(line, sizeof(line), f) != nullptr) {
        Step          s  = {};
        unsigned long ms = 0;
        if (sscanf(line, "game %63s", s_game) == 1 || line[0] == '#') {
            continue;
        }
        if (sscanf(line, "%lu %7s %23[^\r\n]", &ms, s.cmd, s.arg) >= 2) {
            s.wait_ms          = ms;
            s_steps[s_count++] = s;
        }
    }
    fclose(f);
    ESP_LOGI(TAG, "game %s, %d steps", s_game, s_count);
}

const char* autorun_game(void) {
    load();
    return s_game[0] ? s_game : nullptr;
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

bool autorun_poll(TanmatsuGraphicsManager* gfx, Common::Queue<Common::Event>& queue) {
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
    } else if (!strcmp(s.cmd, "shot")) {
        char path[96];
        snprintf(path, sizeof(path), SCUMMVM_DIR "/shot-%s.565", s.arg);
        gfx->saveShown(path);
    } else if (!strcmp(s.cmd, "quit")) {
        ESP_LOGI(TAG, "done: psram lowest %u free, internal lowest %u free",
                 (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM),
                 (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
        return true;
    }
    return false;
}

#endif  // SCUMMVM_TEST

// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later

#include "two_cores.h"

#include <atomic>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

// Below the sound (10 and 11) and the panel (8) on core 1.
#define HELPER_PRIORITY 5

static void (*s_work)(void*, int);
static void* s_arg;
static int   s_count;
// Pieces nobody has taken yet. The helper may wake up late, in a later job:
// the three above are then valid, as they are set before this one.
static std::atomic<int>  s_left{0};
static std::atomic<int>  s_done{0};
static TaskHandle_t      s_helper   = nullptr;
static SemaphoreHandle_t s_finished = nullptr;

// Takes pieces until there are none left. True when the last piece to end was
// one of these.
static bool take_pieces() {
    bool last = false;
    int  left = s_left.load(std::memory_order_acquire);
    while (left > 0) {
        if (!s_left.compare_exchange_weak(left, left - 1, std::memory_order_acq_rel, std::memory_order_acquire)) {
            continue;
        }
        const int count = s_count;
        s_work(s_arg, count - left);
        last = s_done.fetch_add(1, std::memory_order_acq_rel) + 1 == count;
        left = s_left.load(std::memory_order_acquire);
    }
    return last;
}

static void helper_task(void*) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (take_pieces()) {
            xSemaphoreGive(s_finished);
        }
    }
}

extern "C" void two_cores(void (*work)(void* arg, int piece), void* arg, int count) {
    if (s_helper == nullptr && s_finished == nullptr) {
        s_finished = xSemaphoreCreateBinary();
        if (s_finished == nullptr ||
            xTaskCreatePinnedToCore(helper_task, "svm-helper", 4096, nullptr, HELPER_PRIORITY, &s_helper, 1) != pdPASS) {
            ESP_LOGW("two_cores", "No helper task: one core does the work");
            s_helper = nullptr;
        }
    }
    if (s_helper == nullptr || count < 2) {
        for (int i = 0; i < count; i++) {
            work(arg, i);
        }
        return;
    }
    s_work  = work;
    s_arg   = arg;
    s_count = count;
    s_done.store(0, std::memory_order_relaxed);
    s_left.store(count, std::memory_order_release);
    xTaskNotifyGive(s_helper);
    if (!take_pieces()) {
        xSemaphoreTake(s_finished, portMAX_DELAY);
    }
}

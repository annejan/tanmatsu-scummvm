// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ScummVM's mutexes on FreeRTOS. ScummVM locks a mutex again from the
// thread that holds it (the mixer, the timer list), so they are recursive.

#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "tanmatsu_backend.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

namespace {

class TanmatsuMutex : public Common::MutexInternal {
public:
    TanmatsuMutex() : _handle(xSemaphoreCreateRecursiveMutex()) {}
    ~TanmatsuMutex() override {
        if (_handle != nullptr) {
            vSemaphoreDelete(_handle);
        }
    }
    bool lock() override { return xSemaphoreTakeRecursive(_handle, portMAX_DELAY) == pdTRUE; }
    bool unlock() override { return xSemaphoreGiveRecursive(_handle) == pdTRUE; }

private:
    SemaphoreHandle_t _handle;
};

}  // namespace

Common::MutexInternal* createTanmatsuMutex() {
    return new TanmatsuMutex();
}

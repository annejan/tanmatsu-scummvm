// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ScummVM's OSystem for the Tanmatsu and Konsool badges. Built on upstream's
// modular backend, like the null backend (backends/platform/null/null.cpp)
// and espressif/esp32-scummvm (backends/platform/esp32/main/main.cpp), with
// the badge's picture, sound, input and files from the other port files.

#define FORBIDDEN_SYMBOL_ALLOW_ALL

#include "tanmatsu_backend.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "backends/events/default/default-events.h"
#include "backends/keymapper/hardware-input.h"
#include "backends/modular-backend.h"
#include "backends/saves/default/default-saves.h"
#include "backends/timer/default/default-timer.h"
#include "base/main.h"
#include "common/config-manager.h"

#include "audio.h"
#include "bsp/device.h"
#include "crashlog.h"
#include "profiler.h"
#include "display.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdlog.h"

static char const TAG[] = "scummvm";

// ScummVM's call stack. The engines and the GUI keep large objects on it,
// so it is big, and in PSRAM (CONFIG_SPIRAM_ALLOW_STACK_EXTERNAL_MEMORY).
#define MAIN_STACK_SIZE (256 * 1024)

// How often ScummVM's timers run: the engines' music and animation
// callbacks. 10 ms, as the SDL backend's timer.
#define TIMER_PERIOD_MS 10

static scummvm_fatal_fn s_fatal = nullptr;

// Set when ScummVM ends: the timer task stops calling into ScummVM.
static volatile bool s_stopping = false;

class OSystem_Tanmatsu : public ModularMixerBackend, public ModularGraphicsBackend, Common::EventSource {
public:
    OSystem_Tanmatsu() { _fsFactory = new TanmatsuFilesystemFactory(); }
    ~OSystem_Tanmatsu() override { delete _events; }

    void initBackend() override;
    bool pollEvent(Common::Event& event) override { return _events->pollEvent(event); }

    Common::HardwareInputSet* getHardwareInputSet() override;

    Common::MutexInternal* createMutex() override { return createTanmatsuMutex(); }
    uint32                 getMillis(bool skipRecord = false) override {
        return (uint32)(esp_timer_get_time() / 1000);
    }
    void delayMillis(uint msecs) override;
    void getTimeAndDate(TimeDate& td, bool skipRecord = false) const override;

    void quit() override;
    void fatalError() override;
    void logMessage(LogMessageType::Type type, const char* message) override;
    void addSysArchivesToSearchSet(Common::SearchSet& s, int priority) override;

    Common::WriteStream* createConfigWriteStream() override;

protected:
    Common::Path getDefaultConfigFileName() override { return Common::Path(SCUMMVM_DIR "/scummvm.ini"); }
    Common::Path getDefaultLogFileName() override { return Common::Path(); }

private:
    static void timerTask(void* arg);

    TanmatsuEvents* _events = nullptr;
};

// The badge's keys, a USB mouse and a USB gamepad. The gamepad is always in
// the set: it can be plugged in at any time.
Common::HardwareInputSet* OSystem_Tanmatsu::getHardwareInputSet() {
    Common::CompositeHardwareInputSet* set = new Common::CompositeHardwareInputSet();
    set->addHardwareInputSet(new Common::MouseHardwareInputSet(Common::defaultMouseButtons));
    set->addHardwareInputSet(new Common::KeyboardHardwareInputSet(Common::defaultKeys, Common::defaultModifiers));
    set->addHardwareInputSet(new Common::JoystickHardwareInputSet(Common::defaultJoystickButtons, Common::defaultJoystickAxes));
    return set;
}

void OSystem_Tanmatsu::timerTask(void* arg) {
    DefaultTimerManager* timers = (DefaultTimerManager*)arg;
    TickType_t           last   = xTaskGetTickCount();
    while (!s_stopping) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(TIMER_PERIOD_MS) > 0 ? pdMS_TO_TICKS(TIMER_PERIOD_MS) : 1);
        if (!s_stopping) {
            timers->handler();
        }
    }
    vTaskDelete(NULL);
}

void OSystem_Tanmatsu::initBackend() {
    mkdir(SCUMMVM_DIR "/saves", 0777);

    DefaultTimerManager* timers = new DefaultTimerManager();
    _timerManager               = timers;
    _eventManager               = new DefaultEventManager(this);
    _savefileManager            = new DefaultSaveFileManager(Common::Path(SCUMMVM_DIR "/saves"));

    TanmatsuGraphicsManager* gfx = new TanmatsuGraphicsManager();
    _graphicsManager             = gfx;
    _events                      = new TanmatsuEvents(gfx);
    gfx->setEvents(_events);
    _events->start();

    _mixerManager = new TanmatsuMixerManager();
    _mixerManager->init();

    ConfMan.registerDefault("savepath", Common::Path(SCUMMVM_DIR "/saves"));
    ConfMan.registerDefault("themepath", Common::Path(SCUMMVM_DIR "/data"));
    ConfMan.registerDefault("extrapath", Common::Path(SCUMMVM_DIR "/data"));
    ConfMan.registerDefault("browser_lastpath", Common::Path(SCUMMVM_DIR));
#ifdef SCUMMVM_TEST
    // A scripted run cannot answer "The game you are about to start is not
    // yet fully supported".
    ConfMan.setBool("enable_unsupported_game_warning", false, Common::ConfigManager::kTransientDomain);
    // A small set of a game's files, made for one run, is in no list of known
    // versions: let the engine look at the files itself.
    ConfMan.setBool("always_run_fallback_detection_extern", true, Common::ConfigManager::kTransientDomain);
#endif

    // Core 0: the timers are short, and core 1 has the audio and the
    // present tasks.
    xTaskCreatePinnedToCore(timerTask, "svm-timer", 8192, timers, 6, NULL, 0);

    BaseBackend::initBackend();
}

#if !defined(SCUMMVM_RELEASE) || defined(SCUMMVM_TEST)
// How long ScummVM's task slept in delayMillis(). Engines sleep there until
// their next picture is due: the share of the time says how much is left.
static volatile uint32_t s_waited_ms = 0;

uint32_t tanmatsu_waited_ms() {
    return s_waited_ms;
}
#endif

void OSystem_Tanmatsu::delayMillis(uint msecs) {
    // The FreeRTOS tick can be longer than what is asked: never sleep 0
    // ticks for a non-zero delay, which would spin.
    TickType_t ticks = pdMS_TO_TICKS(msecs);
    if (ticks == 0 && msecs > 0) {
        ticks = 1;
    }
#if !defined(SCUMMVM_RELEASE) || defined(SCUMMVM_TEST)
    const int64_t start = esp_timer_get_time();
    vTaskDelay(ticks);
    static uint32_t rest_us = 0;  // only ScummVM's own task gets here
    rest_us    += (uint32_t)(esp_timer_get_time() - start);
    s_waited_ms = s_waited_ms + rest_us / 1000;
    rest_us    %= 1000;
#else
    vTaskDelay(ticks);
#endif
}

void OSystem_Tanmatsu::getTimeAndDate(TimeDate& td, bool skipRecord) const {
    time_t    now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    td.tm_sec  = t.tm_sec;
    td.tm_min  = t.tm_min;
    td.tm_hour = t.tm_hour;
    td.tm_mday = t.tm_mday;
    td.tm_mon  = t.tm_mon;
    td.tm_year = t.tm_year;
    td.tm_wday = t.tm_wday;
}

void tanmatsu_back_to_launcher() {
    s_stopping = true;
    fflush(stdout);
#ifndef SCUMMVM_RELEASE
    // A file on the card, which keeps the size 0 without this (main/main.c).
    fsync(fileno(stdout));
#endif
    // esp_restart() resets the cores but not every peripheral: leave no
    // picture or sound transfer running for the launcher to find.
    display_present_wait();
    audio_stop();
    ESP_LOGI(TAG, "Restarting to the launcher");
#ifdef SCUMMVM_TEST
    autorun_leaving();
#endif
#ifndef SCUMMVM_RELEASE
    sdlog_stop();
#endif
#ifdef SCUMMVM_TEST
    if (autorun_more()) {
        // A plain restart starts this app again, with the next game.
        esp_restart();
    }
#endif
    bsp_device_restart_to_launcher();
}

// exit() anywhere in ScummVM or an engine: back to the launcher, never a
// reset into the same app.
extern "C" void __wrap_exit(int code) {
    ESP_LOGW(TAG, "exit(%d)", code);
    tanmatsu_back_to_launcher();
    for (;;) {
        vTaskDelay(portMAX_DELAY);
    }
}

void OSystem_Tanmatsu::quit() {
    ESP_LOGI(TAG, "Quit");
    tanmatsu_back_to_launcher();
}

// The engine's last error text (logMessage()), for fatalError().
static char s_error[400];

void OSystem_Tanmatsu::fatalError() {
    if (s_error[0] == 0) {
        snprintf(s_error, sizeof(s_error), "(the engine gave no text)");
    }
    static char text[sizeof(s_error) + 120];
    snprintf(text, sizeof(text),
             "The game stopped with an error\n\n%s\n\nThis text is in " SCUMMVM_FOLDER "/error.txt on the SD card.",
             s_error);
    scummvm_tanmatsu_fatal(text);
}

extern "C" void scummvm_tanmatsu_fatal(const char* message) {
    ESP_LOGE(TAG, "%s", message);
    s_stopping = true;
    // The message must not be covered by a picture still on its way, nor
    // cut short by the stall watch while it waits for a key.
    display_present_wait();
    // The engine stopped halfway: its sounds may be half made, and must not
    // be mixed while the message waits for a key.
    audio_stop();
    crashlog_pause(true);
    // A release build keeps no log: error.txt is the only trace of a stop
    // that nobody watched.
    FILE* file = fopen(SCUMMVM_DIR "/error.txt", "w");
    if (file != nullptr) {
        fprintf(file, "%s\n", message);
        fclose(file);
    }
    if (s_fatal != nullptr) {
        s_fatal(message);
    }
    tanmatsu_back_to_launcher();
}

void OSystem_Tanmatsu::logMessage(LogMessageType::Type type, const char* message) {
    // stdout is a file on the SD card in a debug build (main/main.c).
    FILE* out = (type == LogMessageType::kError || type == LogMessageType::kWarning) ? stderr : stdout;
    fputs(message, out);
    if (type == LogMessageType::kError) {
        fflush(out);
        snprintf(s_error, sizeof(s_error), "%s", message);
        for (size_t n = strlen(s_error); n > 0 && (s_error[n - 1] == '\n' || s_error[n - 1] == '!'); n--) {
            s_error[n - 1] = 0;  // ScummVM adds "!" and a new line
        }
#ifndef SCUMMVM_RELEASE
        sdlog_printf("ScummVM error: %s", message);
        sdlog_flush();
#endif
    }
}

void OSystem_Tanmatsu::addSysArchivesToSearchSet(Common::SearchSet& s, int priority) {
    // Engine data files and themes, should a game or the player want them.
    s.add("tanmatsu-data", new Common::FSDirectory(Common::Path(SCUMMVM_DIR "/data"), 4), priority);
#ifdef SCUMMVM_TEST
    // The installed ScummVM's engine data, only read.
    s.add("installed-data", new Common::FSDirectory(Common::Path(SCUMMVM_SD_MOUNT "/scummvm/data"), 4), priority);
#endif
}

// ---- Start ----

static int                s_argc = 0;
static const char* const* s_argv = nullptr;

#ifndef SCUMMVM_RELEASE
// Every 5 seconds: free memory and the worst mixer call. A port that dies
// quietly leaves this as its last word. Only the O(1) heap figures: the
// largest free block walks every block with interrupts off, 15-27 ms with
// many small allocations, and a late panel refresh shows light blue
// (found by tanmatsu-fallout).
static void heartbeat_task(void* arg) {
    uint32_t waited_before = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(5000));
        profiler_flush();
        const uint32_t waited = tanmatsu_waited_ms();
        ESP_LOGI(TAG, "heartbeat: internal %u free (%u lowest), psram %u free (%u lowest), mixer worst %ld us, "
                 "%lu pictures, waited %lu ms",
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                 (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM), (long)tanmatsu_mixer_worst_us(),
                 (unsigned long)tanmatsu_frames_shown(), (unsigned long)(waited - waited_before));
        waited_before = waited;
    }
}
#endif

#ifdef DYNAMIC_MODULES
// tanmatsu_plugins.cpp
void           tanmatsu_add_plugin_provider();
extern "C" uint8_t scummvm_plugin_area[];
#endif

extern "C" void* scummvm_tanmatsu_screen_memory(size_t size) {
#ifdef DYNAMIC_MODULES
    static_assert(SCUMMVM_PLUGIN_AREA_KB * 1024 >= 2 * 800 * 480 * 2, "two pictures of the panel fit");
    return size <= SCUMMVM_PLUGIN_AREA_KB * 1024 ? scummvm_plugin_area : nullptr;
#else
    return heap_caps_aligned_alloc(128, size, MALLOC_CAP_SPIRAM);  // never freed: once at the start
#endif
}

static void main_task(void* arg) {
#ifndef SCUMMVM_RELEASE
    profiler_start();  // samples this task's core: ScummVM's
#endif
#ifdef DYNAMIC_MODULES
    tanmatsu_add_plugin_provider();
#endif
    int res = scummvm_main(s_argc, s_argv);
    ESP_LOGI(TAG, "scummvm_main returned %d", res);
    // No g_system->destroy(): it deletes the timer manager while the timer
    // task may be in it, and the restart frees everything anyway.
    tanmatsu_back_to_launcher();
    vTaskDelete(NULL);
}

static scummvm_config_saved_fn s_config_saved = nullptr;

extern "C" void scummvm_tanmatsu_on_config_saved(scummvm_config_saved_fn fn) {
    s_config_saved = fn;
}

// ScummVM saves scummvm.ini at its first start, when there is none yet, and
// after --add has searched for games. Only a save over an existing file
// tells main/main.c that a search ended.
Common::WriteStream* OSystem_Tanmatsu::createConfigWriteStream() {
    struct stat st;
    const bool  existed = stat(SCUMMVM_DIR "/scummvm.ini", &st) == 0;
    Common::WriteStream* stream = OSystem::createConfigWriteStream();
    if (existed && stream != nullptr && s_config_saved != nullptr) {
        scummvm_config_saved_fn fn = s_config_saved;
        s_config_saved = nullptr;
        fn();
    }
    return stream;
}

extern "C" void scummvm_tanmatsu_start(int argc, const char* const* argv, scummvm_fatal_fn fatal) {
    s_argc  = argc;
    s_argv  = argv;
    s_fatal = fatal;

    const esp_app_desc_t* app = esp_app_get_description();
    char                  sha[17];
    esp_app_get_elf_sha256(sha, sizeof(sha));
    ESP_LOGI(TAG, "%s %s, build %s %s, elf %s", app->project_name, app->version, app->date, app->time, sha);

    g_system = new OSystem_Tanmatsu();

#ifndef SCUMMVM_RELEASE
    xTaskCreatePinnedToCore(heartbeat_task, "svm-heartbeat", 3072, NULL, 2, NULL, 1);
    crashlog_watch();
#endif

    StaticTask_t* tcb   = (StaticTask_t*)heap_caps_calloc(1, sizeof(StaticTask_t), MALLOC_CAP_INTERNAL);
    StackType_t*  stack = (StackType_t*)heap_caps_malloc(MAIN_STACK_SIZE, MALLOC_CAP_SPIRAM);
    if (tcb == nullptr || stack == nullptr ||
        xTaskCreateStaticPinnedToCore(main_task, "scummvm", MAIN_STACK_SIZE, NULL, 5, stack, tcb, 0) == NULL) {
        crashlog_pause(true);
        if (fatal != nullptr) {
            fatal("Not enough memory to start ScummVM.");
        }
        tanmatsu_back_to_launcher();
    }
}

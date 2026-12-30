// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Engines as plugins: <engine>.plg files on the SD card, loaded into a
// fixed area of PSRAM and run from there. Only one engine is in memory at a
// time (UNCACHED_PLUGINS), so one area does. A plugin is linked to run at
// the address of this area, against the app's own symbols
// (components/scummvm/plugin/): loading it is a copy, a cache sync and its
// constructors. The head of the file says which app build it belongs to;
// a plugin of another build is not used, because it would call the wrong
// addresses.

// Plain stdio for the plugin files.
#define FORBIDDEN_SYMBOL_ALLOW_ALL
#include "common/scummsys.h"

#ifdef DYNAMIC_MODULES

#include "scummvm_tanmatsu.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

// Upstream's header prints an int32 with %d.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat"
#include "backends/plugins/dynamic-plugin.h"
#pragma GCC diagnostic pop
#include "base/plugins.h"
#include "common/fs.h"

#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_cache.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "svm_plugin_head.h"
#ifdef SCUMMVM_TEST
#include "test_options.h"
#endif

static const char* TAG = "plugins";

#ifndef SCUMMVM_PLUGIN_AREA_KB
#define SCUMMVM_PLUGIN_AREA_KB 4096
#endif

// The plugin area. In PSRAM, which the CPU can run code from. Its address
// and size are read from the app's ELF when a plugin is linked.
extern "C" {
EXT_RAM_BSS_ATTR __attribute__((aligned(128))) uint8_t scummvm_plugin_area[SCUMMVM_PLUGIN_AREA_KB * 1024];
}

// Where plugins are looked for, first match wins: next to an app that the
// app repository installed (SD card or internal flash), then the folder
// that "make install-plugins" fills.
static const char* const s_plugin_dirs[] = {
    SCUMMVM_SD_MOUNT "/apps/" SCUMMVM_SLUG "/engines",
    "/int/apps/" SCUMMVM_SLUG "/engines",
    SCUMMVM_DIR "/engines",
};

// ---- File access, on a stack in internal RAM ----
//
// ScummVM's task has its stack in PSRAM. Internal flash (/int) switches the
// cache off while it reads, and with it PSRAM: a task with its stack there
// must not touch /int. So every plugin file is read by a short task of its
// own, with its stack in internal RAM, while ScummVM's task waits.

struct InternalCall {
    void (*fn)(void*);
    void*        arg;
    TaskHandle_t waiter;
};

static void internal_call_task(void* p) {
    InternalCall* call = (InternalCall*)p;
    call->fn(call->arg);
    xTaskNotifyGive(call->waiter);
    vTaskDelete(NULL);
}

static bool run_on_internal_stack(void (*fn)(void*), void* arg) {
    InternalCall call = {fn, arg, xTaskGetCurrentTaskHandle()};
    // xTaskCreate takes the stack from internal RAM.
    if (xTaskCreatePinnedToCore(internal_call_task, "svm-plugin-io", 8192, &call, uxTaskPriorityGet(NULL), NULL,
                                xPortGetCoreID()) != pdPASS) {
        ESP_LOGE(TAG, "no memory for the plugin task");
        return false;
    }
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    return true;
}

// The whole SHA-256 of the app's ELF file. Not esp_app_get_elf_sha256():
// that gives only the first CONFIG_APP_RETRIEVE_LEN_ELF_SHA (9) digits.
static const char* app_sha256() {
    static char sha[65];
    if (!sha[0]) {
        const uint8_t* raw = esp_app_get_description()->app_elf_sha256;
        for (int i = 0; i < 32; i++) {
            snprintf(sha + 2 * i, 3, "%02x", raw[i]);
        }
    }
    return sha;
}

// The last engine file that was refused because it belongs to another build of the app.
static char s_other_build[160];

// Reads the head of a plugin file and checks that it is a plugin of this
// app. Leaves the file at its start.
static bool read_head(FILE* f, const char* path, svm_plugin_head_t* head) {
    if (fread(head, 1, sizeof(*head), f) != sizeof(*head) || head->magic != SVM_PLUGIN_MAGIC) {
        ESP_LOGW(TAG, "%s: not a plugin", path);
        return false;
    }
    if (head->head_version != SVM_PLUGIN_HEAD_VERSION) {
        ESP_LOGW(TAG, "%s: plugin format %u, this app reads %u", path, (unsigned)head->head_version,
                 SVM_PLUGIN_HEAD_VERSION);
        return false;
    }
    head->app_elf_sha256[64] = 0;
    if (strcmp(head->app_elf_sha256, app_sha256()) != 0) {
        ESP_LOGW(TAG, "%s: made for another build of ScummVM (%.16s, this app is %.16s)", path,
                 head->app_elf_sha256, app_sha256());
        snprintf(s_other_build, sizeof(s_other_build), "%s", path);
        return false;
    }
    if (head->link_address != (uint32_t)scummvm_plugin_area) {
        ESP_LOGW(TAG, "%s: linked for %08lx, the area is at %p", path, (unsigned long)head->link_address,
                 scummvm_plugin_area);
        return false;
    }
    if (head->end - head->link_address > sizeof(scummvm_plugin_area) || head->file_end > head->end) {
        ESP_LOGW(TAG, "%s: %lu bytes, the area has %u", path, (unsigned long)(head->end - head->link_address),
                 (unsigned)sizeof(scummvm_plugin_area));
        return false;
    }
    fseek(f, 0, SEEK_SET);
    return true;
}

// Finds the plugins of this build: one per name, the first directory wins.
#define MAX_PLUGINS 32
struct ScanJob {
    char paths[MAX_PLUGINS][128];
    int  count;
};

static bool is_plugin_name(const char* name) {
    size_t n = strlen(name);
    return n > 4 && strcasecmp(name + n - 4, ".plg") == 0;
}

static void scan_job(void* arg) {
    ScanJob* job = (ScanJob*)arg;
    job->count   = 0;
    for (const char* dir : s_plugin_dirs) {
        DIR* d = opendir(dir);
        if (!d) {
            continue;
        }
        struct dirent* e;
        while ((e = readdir(d)) != NULL && job->count < MAX_PLUGINS) {
            if (!is_plugin_name(e->d_name)) {
                continue;
            }
            bool seen = false;
            for (int i = 0; i < job->count && !seen; i++) {
                const char* other = strrchr(job->paths[i], '/') + 1;
                seen              = strcasecmp(other, e->d_name) == 0;
            }
            if (seen) {
                continue;
            }
            char* path = job->paths[job->count];
            snprintf(path, sizeof(job->paths[0]), "%s/%s", dir, e->d_name);
            FILE*             f = fopen(path, "rb");
            svm_plugin_head_t h;
            bool              ok = f && read_head(f, path, &h);
            if (f) {
                fclose(f);
            }
            if (ok) {
                ESP_LOGI(TAG, "%s", path);
                job->count++;
            }
        }
        closedir(d);
    }
}

// Reads a plugin into the area.
struct LoadJob {
    const char* path;
    size_t      file_size;
    size_t      mem_size;
    bool        ok;
};

static void load_job(void* arg) {
    LoadJob* job = (LoadJob*)arg;
    job->ok      = false;
    FILE* f      = fopen(job->path, "rb");
    if (!f) {
        ESP_LOGE(TAG, "%s: cannot open", job->path);
        return;
    }
    svm_plugin_head_t h;
    if (read_head(f, job->path, &h)) {
        job->file_size = h.file_end - h.link_address;
        job->mem_size  = h.end - h.link_address;
        size_t got     = fread(scummvm_plugin_area, 1, job->file_size, f);
        if (got == job->file_size) {
            job->ok = true;
        } else {
            ESP_LOGE(TAG, "%s: read %u of %u bytes", job->path, (unsigned)got, (unsigned)job->file_size);
        }
    }
    fclose(f);
}

// ---- The plugin ----

class TanmatsuPlugin;
static TanmatsuPlugin* s_loaded = nullptr;  // the plugin in the area

class TanmatsuPlugin : public DynamicPlugin {
  public:
    explicit TanmatsuPlugin(const Common::Path& filename) : DynamicPlugin(filename) {}

    bool loadPlugin() override;
    void unloadPlugin() override;

  protected:
    VoidFunc findSymbol(const char* symbol) override;

  private:
    const svm_plugin_head_t* head() const { return (const svm_plugin_head_t*)scummvm_plugin_area; }
    bool _inArea = false;
};

bool TanmatsuPlugin::loadPlugin() {
    if (s_loaded && s_loaded != this) {
        ESP_LOGW(TAG, "a second plugin while one is loaded: unloading the first");
        s_loaded->unloadPlugin();
    }
    if (_inArea) {
        return true;
    }
    Common::String path = _filename.toString(Common::Path::kNativeSeparator);
    LoadJob        job  = {path.c_str(), 0, 0, false};
    if (!run_on_internal_stack(load_job, &job) || !job.ok) {
        // Whatever is in the area now is not a plugin.
        memset(scummvm_plugin_area, 0, sizeof(svm_plugin_head_t));
        return false;
    }
    memset(scummvm_plugin_area + job.file_size, 0, job.mem_size - job.file_size);
    // The code went in through the data cache: write it out to PSRAM, and
    // drop whatever the instruction cache still has of the last plugin.
    // Through esp_cache_msync(), which holds the lock of the one cache sync
    // controller: the SD card driver on the other core uses it too. The
    // size is rounded up to 128 bytes, which fits either L2 cache line.
    size_t sync_size = (job.mem_size + 127) & ~(size_t)127;
    __asm__ volatile("fence rw, rw" ::: "memory");
    if (esp_cache_msync(scummvm_plugin_area, sync_size, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_TYPE_DATA) !=
            ESP_OK ||
        esp_cache_msync(scummvm_plugin_area, sync_size, ESP_CACHE_MSYNC_FLAG_DIR_M2C | ESP_CACHE_MSYNC_FLAG_TYPE_INST) !=
            ESP_OK) {
        ESP_LOGE(TAG, "%s: cache sync of the plugin area failed", path.c_str());
        memset(scummvm_plugin_area, 0, sizeof(svm_plugin_head_t));
        return false;
    }
    __asm__ volatile("fence.i" ::: "memory");
    _inArea  = true;
    s_loaded = this;
    ESP_LOGI(TAG, "%s: loaded, %u bytes (%u with .bss)", path.c_str(), (unsigned)job.file_size,
             (unsigned)job.mem_size);

    for (const svm_plugin_func_t* c = head()->ctors; c < head()->ctors_end; c++) {
        (*c)();
    }
    return DynamicPlugin::loadPlugin();
}

void TanmatsuPlugin::unloadPlugin() {
    // The plugin object's destructor is plugin code: first that.
    DynamicPlugin::unloadPlugin();
    if (_inArea) {
        for (const svm_plugin_func_t* d = head()->dtors_end; d > head()->dtors;) {
            (*--d)();
        }
        _inArea  = false;
        s_loaded = nullptr;
        // Leave nothing that looks like a plugin: a stale call into the area
        // then crashes at once instead of running the last engine's code.
        memset(scummvm_plugin_area, 0, sizeof(svm_plugin_head_t));
    }
}

DynamicPlugin::VoidFunc TanmatsuPlugin::findSymbol(const char* symbol) {
    if (!_inArea) {
        return nullptr;
    }
    const svm_plugin_head_t* h = head();
    svm_plugin_func_t        f = nullptr;
    if (!strcmp(symbol, "PLUGIN_getVersion")) {
        f = h->get_version;
    } else if (!strcmp(symbol, "PLUGIN_getType")) {
        f = h->get_type;
    } else if (!strcmp(symbol, "PLUGIN_getTypeVersion")) {
        f = h->get_type_version;
    } else if (!strcmp(symbol, "PLUGIN_getObject")) {
        f = h->get_object;
    }
    return (VoidFunc)f;
}

class TanmatsuPluginProvider : public FilePluginProvider {
  public:
    // Every plugin of this app build, once per engine.
    PluginList getPlugins() override {
#ifdef SCUMMVM_TEST
        tanmatsu_detect_unknown_versions();
#endif
        PluginList list;
        ScanJob*   job = new ScanJob;
        if (run_on_internal_stack(scan_job, job)) {
            for (int i = 0; i < job->count; i++) {
                // No FSNode: that may stat() the file, on this task's stack.
                list.push_back(new TanmatsuPlugin(Common::Path(job->paths[i], '/')));
            }
        }
        delete job;
        if (list.empty()) {
            ESP_LOGW(TAG, "no engine plugins of this build next to the app or in %s/engines", SCUMMVM_DIR);
            // No game can start: say why and what to do, in place of ScummVM's
            // "Could not find suitable engine plugin" after a game is chosen.
            static char text[420];
            if (s_other_build[0] != 0) {
                snprintf(text, sizeof(text),
                         "The engine files do not match the app\n\n"
                         "%s\nbelongs to another version of the app.\n\n"
                         "Install the app again, or copy the .plg files of the\n"
                         "same download as the app to\n%s/engines on the SD card.",
                         s_other_build, SCUMMVM_FOLDER);
            } else {
                snprintf(text, sizeof(text),
                         "There are no engine files\n\n"
                         "ScummVM keeps the engine of each game in a .plg file.\n\n"
                         "Install the app again, or copy the .plg files of the\n"
                         "same download as the app to\n%s/engines on the SD card.",
                         SCUMMVM_FOLDER);
            }
            scummvm_tanmatsu_fatal(text);
        }
        return list;
    }

  protected:
    Plugin* createPlugin(const Common::FSNode& node) const override { return new TanmatsuPlugin(node.getPath()); }

    bool isPluginFilename(const Common::FSNode& node) const override { return is_plugin_name(node.getName().c_str()); }
};

void tanmatsu_add_plugin_provider() {
    PluginManager::instance().addPluginProvider(new TanmatsuPluginProvider());
}

#endif  // DYNAMIC_MODULES

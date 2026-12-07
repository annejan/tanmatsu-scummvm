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

#include <stdio.h>
#include <string.h>

// Upstream's header prints an int32 with %d.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat"
#include "backends/plugins/dynamic-plugin.h"
#pragma GCC diagnostic pop
#include "base/plugins.h"
#include "common/fs.h"
#include "common/hashmap.h"

#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "hal/cache_hal.h"
#include "svm_plugin_head.h"

static const char* TAG = "plugins";

#ifndef SCUMMVM_PLUGIN_AREA_KB
#define SCUMMVM_PLUGIN_AREA_KB 4096
#endif

// The plugin area. In PSRAM, which the CPU can run code from. Its address
// and size are read from the app's ELF when a plugin is linked.
extern "C" {
EXT_RAM_BSS_ATTR __attribute__((aligned(64))) uint8_t scummvm_plugin_area[SCUMMVM_PLUGIN_AREA_KB * 1024];
}

// Where plugins are looked for, first match wins: next to an app that the
// app repository installed (SD card or internal flash), then the folder
// that "make install-plugins" fills.
static const char* const s_plugin_dirs[] = {
    "/sd/apps/com.annejan.scummvm/engines",
    "/int/apps/com.annejan.scummvm/engines",
    SCUMMVM_DIR "/engines",
};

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

static void unload_area();

bool TanmatsuPlugin::loadPlugin() {
    if (s_loaded && s_loaded != this) {
        ESP_LOGW(TAG, "a second plugin while one is loaded: unloading the first");
        s_loaded->unloadPlugin();
    }
    if (_inArea) {
        return true;
    }
    Common::String path = _filename.toString(Common::Path::kNativeSeparator);
    FILE*          f    = fopen(path.c_str(), "rb");
    if (!f) {
        ESP_LOGE(TAG, "%s: cannot open", path.c_str());
        return false;
    }
    svm_plugin_head_t h;
    if (!read_head(f, path.c_str(), &h)) {
        fclose(f);
        return false;
    }
    size_t file_size = h.file_end - h.link_address;
    size_t mem_size  = h.end - h.link_address;
    size_t got       = fread(scummvm_plugin_area, 1, file_size, f);
    fclose(f);
    if (got != file_size) {
        ESP_LOGE(TAG, "%s: read %u of %u bytes", path.c_str(), (unsigned)got, (unsigned)file_size);
        return false;
    }
    memset(scummvm_plugin_area + file_size, 0, mem_size - file_size);
    // The code went in through the data cache: write it out to PSRAM, and
    // drop whatever the instruction cache still has of the last plugin.
    cache_hal_writeback_addr((uint32_t)scummvm_plugin_area, mem_size);
    cache_hal_invalidate_addr((uint32_t)scummvm_plugin_area, mem_size);
    _inArea  = true;
    s_loaded = this;
    ESP_LOGI(TAG, "%s: loaded, %u bytes (%u with .bss)", path.c_str(), (unsigned)file_size, (unsigned)mem_size);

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
        unload_area();
        _inArea = false;
    }
}

static void unload_area() {
    s_loaded = nullptr;
    // Leave nothing that looks like a plugin: a stale call into the area
    // then crashes at once instead of running the last engine's code.
    memset(scummvm_plugin_area, 0, sizeof(svm_plugin_head_t));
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
        PluginList                     list;
        Common::HashMap<Common::String, bool, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> seen;
        for (const char* dir : s_plugin_dirs) {
            Common::FSNode   node{Common::Path(dir)};
            Common::FSList files;
            if (!node.isDirectory() || !node.getChildren(files, Common::FSNode::kListFilesOnly)) {
                continue;
            }
            for (const Common::FSNode& file : files) {
                Common::String name = file.getName();
                if (!isPluginFilename(file) || seen.contains(name)) {
                    continue;
                }
                Common::String path = file.getPath().toString(Common::Path::kNativeSeparator);
                FILE*          f    = fopen(path.c_str(), "rb");
                svm_plugin_head_t h;
                bool           ok = f && read_head(f, path.c_str(), &h);
                if (f) {
                    fclose(f);
                }
                if (!ok) {
                    continue;
                }
                seen[name] = true;
                ESP_LOGI(TAG, "%s", path.c_str());
                list.push_back(createPlugin(file));
            }
        }
        if (list.empty()) {
            ESP_LOGW(TAG, "no engine plugins of this build in /sd/apps/com.annejan.scummvm/engines or %s/engines",
                     SCUMMVM_DIR);
        }
        return list;
    }

  protected:
    Plugin* createPlugin(const Common::FSNode& node) const override { return new TanmatsuPlugin(node.getPath()); }

    bool isPluginFilename(const Common::FSNode& node) const override {
        return node.getName().hasSuffixIgnoreCase(".plg");
    }
};

void tanmatsu_add_plugin_provider() {
    PluginManager::instance().addPluginProvider(new TanmatsuPluginProvider());
}

#endif  // DYNAMIC_MODULES

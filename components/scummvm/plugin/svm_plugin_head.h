// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The head of an engine plugin: the first bytes of a .plg file, and of the
// plugin area once the plugin is loaded. A plugin is a raw image, linked to
// run at the address of the app's plugin area (plugin.ld), so loading it is
// a copy and nothing else: no relocation, no symbol table. The app checks
// this head before it loads the rest.

#pragma once

#include <stdint.h>

#define SVM_PLUGIN_MAGIC        0x50474c53u  // "SLGP"
#define SVM_PLUGIN_HEAD_VERSION 1u
// The placeholder that link_plugin.py replaces with the app's ELF SHA-256.
#define SVM_PLUGIN_SHA_PLACEHOLDER "svm-plugin-sha-placeholder-0123456789abcdef0123456789abcdef0123"

typedef void (*svm_plugin_func_t)(void);

typedef struct {
    uint32_t magic;
    uint32_t head_version;
    // The SHA-256 of the app's ELF file that the plugin was linked against,
    // in hex, as esp_app_get_elf_sha256() gives it. A plugin calls the
    // app's functions at fixed addresses: with any other app it crashes.
    char     app_elf_sha256[65];
    char     name[15];
    uint32_t link_address;  // where the image must be: the plugin area
    uint32_t file_end;      // link_address + the size of the file
    uint32_t end;           // file_end + .bss
    const svm_plugin_func_t* ctors;
    const svm_plugin_func_t* ctors_end;
    const svm_plugin_func_t* dtors;
    const svm_plugin_func_t* dtors_end;
    // ScummVM's plugin interface (REGISTER_PLUGIN_DYNAMIC, base/plugins.h)
    svm_plugin_func_t get_version;
    svm_plugin_func_t get_type;
    svm_plugin_func_t get_type_version;
    svm_plugin_func_t get_object;
} svm_plugin_head_t;

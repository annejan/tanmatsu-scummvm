// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The head of every plugin (svm_plugin_head.h). plugin.ld puts it first.
// The name is set by link_plugin.py, together with the app's SHA-256.

#include "svm_plugin_head.h"

extern char __plugin_area[];
extern char __plugin_file_end[];
extern char __plugin_end[];
extern const svm_plugin_func_t __plugin_ctors[];
extern const svm_plugin_func_t __plugin_ctors_end[];
extern const svm_plugin_func_t __plugin_dtors[];
extern const svm_plugin_func_t __plugin_dtors_end[];

void PLUGIN_getVersion(void);
void PLUGIN_getType(void);
void PLUGIN_getTypeVersion(void);
void PLUGIN_getObject(void);

__attribute__((section(".svm_plugin_head"), used)) const svm_plugin_head_t svm_plugin_head = {
    .magic            = SVM_PLUGIN_MAGIC,
    .head_version     = SVM_PLUGIN_HEAD_VERSION,
    .app_elf_sha256   = SVM_PLUGIN_SHA_PLACEHOLDER,
    .name             = "",
    .link_address     = (uint32_t)__plugin_area,
    .file_end         = (uint32_t)__plugin_file_end,
    .end              = (uint32_t)__plugin_end,
    .ctors            = __plugin_ctors,
    .ctors_end        = __plugin_ctors_end,
    .dtors            = __plugin_dtors,
    .dtors_end        = __plugin_dtors_end,
    .get_version      = PLUGIN_getVersion,
    .get_type         = PLUGIN_getType,
    .get_type_version = PLUGIN_getTypeVersion,
    .get_object       = PLUGIN_getObject,
};

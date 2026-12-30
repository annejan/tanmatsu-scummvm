// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Settings of test builds (SCUMMVM_TEST) that ScummVM reads before it calls
// initBackend().
#pragma once

#include "common/config-manager.h"

// A small set of a game's files, made for one run, is in no list of known
// versions: let the engine look at the files itself.
//
// Call it from the plugin provider's getPlugins(). scummvm_main() turns the
// option off in PluginManagerUncached::init(), which then asks the provider
// for its plugins; next comes --auto-detect, and only after that
// initBackend(). The transient domain wins over the one that init() uses, and
// is not saved in scummvm.ini.
inline void tanmatsu_detect_unknown_versions() {
    ConfMan.setBool("always_run_fallback_detection_extern", true, Common::ConfigManager::kTransientDomain);
}

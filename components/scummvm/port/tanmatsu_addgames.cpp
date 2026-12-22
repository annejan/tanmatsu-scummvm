// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The search for games at start (--add --recursive) skips a game when its
// usual target name is on the list already (base/commandLine.cpp, "TODO
// Better check"), even when that target is another folder. A second game
// with the same name was never added: a homebrew game that ScummC names
// Day of the Tentacle next to the real one, or a second version of a game.
// The build has recAddGames call this as well (CMakeLists.txt). The name
// check stays: variants of a game in one folder (languages) have different
// names, and each is added. A game with a known name is on the list when a
// target has the same game id and the same folder, a
// folder above it or a folder below it. A game's own subfolders can look
// like the game again (Zork Nemesis: DATA3/ZASSETS and ZNEMSCR), and the
// search, unlike Mass Add in the launcher, has no list to untick them in.
// A new game gets a free target name, as with Add Game... in the launcher.

#include "common/scummsys.h"

#include "common/config-manager.h"
#include "common/path.h"
#include "engines/game.h"

// The folder as text, without a trailing separator.
static Common::String folder_text(const Common::Path& path) {
    Common::String s = path.toString('/');
    while (s.size() > 1 && s.lastChar() == '/') {
        s.deleteLastChar();
    }
    return s;
}

// The same folder, or one inside the other. FAT names do not depend on case.
static bool same_or_nested(const Common::String& a, const Common::String& b) {
    const Common::String& outer = a.size() <= b.size() ? a : b;
    const Common::String& inner = a.size() <= b.size() ? b : a;
    if (outer.empty()) {
        return false;
    }
    if (inner.size() == outer.size()) {
        return inner.equalsIgnoreCase(outer);
    }
    return Common::String(inner.c_str(), outer.size()).equalsIgnoreCase(outer) &&
           (inner[outer.size()] == '/' || outer.lastChar() == '/');
}

bool tanmatsu_game_is_added(const DetectedGame& game) {
    const Common::String folder = folder_text(game.path);
    for (const auto& entry : ConfMan.getGameDomains()) {
        const Common::ConfigManager::Domain& domain = entry._value;
        if (!domain.contains("gameid") || !domain["gameid"].equalsIgnoreCase(game.gameId)) {
            continue;
        }
        if (domain.contains("engineid") && !domain["engineid"].equalsIgnoreCase(game.engineId)) {
            continue;
        }
        if (!domain.contains("path")) {
            continue;
        }
        if (same_or_nested(folder_text(Common::Path::fromConfig(domain["path"])), folder)) {
            return true;
        }
    }
    return false;
}

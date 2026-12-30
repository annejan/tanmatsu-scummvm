// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// When to open ScummVM's menu after its key was pressed. The Kyrandia engine
// (Kyrandia, Lands of Lore, Eye of the Beholder) reads events at several
// places in each turn of its main loop, and allows saving and loading at only
// one of them. The menu opens inside the read that finds the event. In the
// wrong one it says "This game cannot be saved at this time", while nothing
// is going on in the game. The Sierra games can be saved at one place of their
// main loop too (sci_saving.inc). So the event waits for the right one, for up to
// kMenuWaitMs: during a scene there is none, and the menu then opens as before.

#pragma once

#include "common/config-manager.h"
#include "engines/engine.h"

class MenuWait {
public:
    void press(uint32 now) {
        _waiting = true;
        _since   = now;
    }

    // True once for a press: open the menu now.
    bool due(uint32 now) {
        if (!_waiting || (now - _since < kMenuWaitMs && mustWait())) {
            return false;
        }
        _waiting = false;
        return true;
    }

private:
    static const uint32 kMenuWaitMs = 500;

    static bool mustWait() {
        if (g_engine == nullptr || g_engine->isPaused()) {
            return false;
        }
        const Common::ConfigManager::Domain* domain = ConfMan.getActiveDomain();
        if (domain == nullptr) {
            return false;
        }
        const Common::String engine = domain->getValOrDefault("engineid");
        return (engine == "kyra" || engine == "sci") && !g_engine->canSaveGameStateCurrently();
    }

    bool   _waiting = false;
    uint32 _since   = 0;
};

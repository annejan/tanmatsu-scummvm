// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// When ScummVM's own menu may save a Sierra SCI game, for CMakeLists.txt to
// put in place of SciEngine::canSaveGameStateCurrently().
//
// A SCI save keeps every object of the game, but not the place where the
// scripts are: a loaded game starts again at the top of the game's main loop.
// So a save is good when the scripts are in that loop and nothing deeper.
// Upstream allows a save whenever the player has control, and that is also
// true while the inventory, the control panel or a message box is open. Those
// have a loop of their own: the save then has a window that no script closes
// any more. That is why upstream warns for "corrupted" saves and has the menu
// off by default.
//
// Here the scripts must be at the one place where the game itself looks for a
// key or a click, and so for its own F5: play (or replay), Game::doit,
// User::doit, Event::new, the kernel's GetEvent. The older games (King's
// Quest V) have no Event::new there. MenuWait (menu_wait.h) waits
// for that place, which comes by in each turn of the loop.

// Is this the object itself, or a class it is made of?
static bool isOrInherits(SegManager *segMan, reg_t what, reg_t object) {
	for (int depth = 0; depth < 10 && !object.isNull(); depth++) {
		if (what == object)
			return true;
		const Object *o = segMan->getObject(object);
		if (o == nullptr)
			return false;
		object = o->getSuperClassSelector();
	}
	return false;
}

static bool inMainLoop(EngineState *s) {
	SegManager *segMan = s->_segMan;
	const reg_t game = g_sci->getGameObject();
	const reg_t user = s->variables[VAR_GLOBAL][kGlobalVarUser];
	enum { kPlay, kGameDoit, kUserDoit, kEventNew, kGetEventCall } at = kPlay;

	for (const ExecStack &call : s->_executionStack) {
		if (at == kGetEventCall)
			return false;
		if (call.type == EXEC_STACK_TYPE_KERNEL) {
			if (at < kUserDoit || g_sci->getKernel()->getKernelName(call.debugKernelFunction) != "GetEvent")
				return false;
			at = kGetEventCall;
			continue;
		}
		const Selector selector = call.debugSelector;
		if (selector == -1)
			return false;
		if (at <= kGameDoit && isOrInherits(segMan, call.sendp, game)) {
			if (at == kPlay && (selector == SELECTOR(play) || selector == SELECTOR(replay)))
				continue;
			if (selector != SELECTOR(doit))
				return false;
			at = kGameDoit;
		} else if (at >= kGameDoit && at <= kUserDoit && selector == SELECTOR(doit)) {
			const char *name = segMan->getObjectName(call.sendp);
			if (!isOrInherits(segMan, call.sendp, user) && strcmp(name, "User") && strcmp(name, "PUser"))
				return false;
			at = kUserDoit;
		} else if (at == kUserDoit && selector == SELECTOR(new_)) {
			at = kEventNew;
		} else {
			return false;
		}
	}
	return at == kGetEventCall;
}

// Somebody speaks, or a line of text waits for a click.
static bool talking(EngineState *s) {
	if (getSciVersion() <= SCI_VERSION_1_1)
		return g_sci->_gfxAnimate->isFastCastEnabled() && !s->variables[VAR_GLOBAL][kGlobalVarFastCast].isNull();
	const reg_t talkers = s->_segMan->findObjectByName("talkers");
	return !talkers.isNull() && readSelectorValue(s->_segMan, talkers, SELECTOR(size)) != 0;
}

bool SciEngine::canSaveGameStateCurrently(Common::U32String *msg) {
	// The menu's key can come before the game has started.
	if (_features == nullptr || _guestAdditions == nullptr || _gamestate == nullptr || _gamestate->_executionStack.empty())
		return false;

	const char *why = nullptr;
	if (!ConfMan.getBool("gmm_save_enabled")) {
		why = "Saving from this menu is turned off in this game's options.";
	} else if (!_features->canSaveFromGMM()) {
		why = "This game cannot be saved from this menu. If it can save, it does so in a menu of its own.";
	} else {
		// King's Quest VII has its title and menus in the rooms below 1000. A save
		// from there stops the game with a script error when it is loaded.
		if (getGameId() == GID_KQ7 && _gamestate->currentRoomNumber() < 1000)
			why = "The game has not begun. Start or continue a game first.";
		else if (_gamestate->executionStackBase || !_guestAdditions->userHasControl())
			why = "The game is busy. Try again when you can play on.";
		else if (talking(_gamestate))
			why = "Somebody is still talking. Try again after that.";
		else if (!inMainLoop(_gamestate))
			why = "A window or the button bar of the game is open. Close the window, or move the pointer away from the bar, and try again.";
	}
	if (why == nullptr)
		return true;
	if (msg) {
		Common::String text(why);
		if (_features->canSaveFromGMM()) {
			switch (getGameId()) {
			case GID_GK1:
			case GID_KQ5:
			case GID_PQ4:
			case GID_KQ7:
				text += "\nThe game's own control panel can save too.";
				break;
			default:
				text += "\nMost games also save with F5 (the blue cloud, or the left shoulder button of a gamepad), others in their control panel.";
				break;
			}
		}
		*msg = Common::U32String(text);
	}
	return false;
}

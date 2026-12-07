ScummVM for Tanmatsu
====================

[ScummVM](https://www.scummvm.org/) on the Tanmatsu and Konsool badges
(ESP32-P4). ScummVM is a submodule, the 2026.4.0 release, and is not
changed. The port adds an OSystem backend for the badge: picture, sound,
keyboard, pointer, USB mouse and files.

Two engines are built in:

- **sky**: Beneath a Steel Sky.
- **scumm**: the SCUMM games up to version 6, for example Monkey Island 1
  and 2, Indiana Jones and the Fate of Atlantis, Day of the Tentacle and
  Sam & Max. Versions 7 and 8 (The Dig, Full Throttle, The Curse of Monkey
  Island) and the Humongous games are not built in: there is no room.

Tested on the badge:

| Game | Version | Result |
|---|---|---|
| Beneath a Steel Sky | CD 1.2 (Steam) | Plays, with speech and music. Save, load and quit work. |
| The Secret of Monkey Island | Classic version from the Special Edition (GOG) | Plays. No music: this is the CD version, and its music is CD audio. |
| Monkey Island 2 | Classic version from the Special Edition (GOG) | Plays, with AdLib music. |

Game data
---------

The app has no game data. Put each game in a folder of its own in
`/scummvm` on the SD card, for example:

```
/scummvm/sky/sky.dsk, sky.dnr, sky.cpt
/scummvm/monkey2/monkey2.000, monkey2.001
```

Beneath a Steel Sky is freeware: the CD version is on
[scummvm.org](https://www.scummvm.org/games/).

At start, the app shows the folders in `/scummvm`. Select one with the
arrow keys and push Enter. ScummVM then finds the game in that folder.

The app makes these files and folders in `/scummvm`:

- `saves/`: saved games.
- `scummvm.ini`: ScummVM's settings.
- `log.txt`, `log.old.txt`, `stdout.txt`: logs of a debug build.

### Monkey Island 1 and 2 from the Special Edition

The Special Editions hold the classic games. ScummVM can read the classic
game straight from `Monkey1.pak` or `monkey2.pak`, but these files are
1.2 GB and 0.5 GB. The classic files in them are only 4.8 MB and 9.1 MB.
To take them out, use a tool that reads Double Fine's "KAPL" pak files.
Take the files in `classic/en/` and put them in a folder on the card.

Controls
--------

| Key | Does |
|---|---|
| Arrow keys | Move the pointer. Hold to go faster. |
| Left space bar | Left mouse button |
| Right space bar | Right mouse button |
| Middle space bar | Space |
| Purple diamond (F6) | ScummVM's menu: save, load, options, quit |
| F1 to F5, Esc, Enter, Backspace, Tab | Same as on a PC keyboard |
| Letters, numbers | Typed text, for example names of saved games |
| Volume keys | Volume |

A USB mouse works too.

Build and install
-----------------

You need ESP-IDF 6.0.2: `make prepare` installs it in this folder, or
put its path in a file `.IDF_PATH`. Clone with `--recursive`, or run
`git submodule update --init` for ScummVM.

```
make build DEVICE=tanmatsu RELEASE=1     # or DEVICE=konsool
make install DEVICE=tanmatsu RELEASE=1   # into AppFS, over badgelink
make run DEVICE=tanmatsu
```

Get badgelink with `make badgelink`.

`RELEASE=1` builds Beneath a Steel Sky and SCUMM. Without it, the build
has a log on the SD card and a crash report, and only Beneath a Steel
Sky. To choose the engines yourself: `SCUMMVM_ENGINES="sky;scumm"`.

### The size limit

The launcher's AppFS bootloader maps only the first 50 pages of 64 KB of
an app (`appfsBlMmap()` in badgeteam/appfs). A larger app does not start:
the screen stays black. So the build refuses an app of more than 3200 KB.
With both engines the release build is 3109 KB. To get it to fit, the
build leaves out much of ScummVM: the anti-aliased themes, the help text,
two of the three OPL emulators, the scalers and the video codecs.

Licences
--------

The whole is under the GPL version 3 or later: see `LICENSE`. Some parts
have their own licence, which their SPDX headers give. `REUSE.toml` gives
the licence of every other file, and `LICENSES/` has the texts.

| Part | Licence |
|---|---|
| ScummVM (`components/scummvm/scummvm`) | GPL-3.0-or-later, with some parts under other licences (see its `LICENSES/` folder) |
| The backend (`components/scummvm/port/tanmatsu_*`), `main/`, build files | GPL-3.0-or-later |
| `port/display.c` (from tanmatsu-lara) | MIT |
| `port/audio.c`, `port/sdlog.c` (from tanmatsu-duke3d) | BSD-2-Clause |
| `port/crashlog.c`, `port/usb_mouse.c` | GPL-3.0-or-later |
| `components/badge_hid` | Unlicense OR CC0-1.0 (Espressif), MIT (chegewara's drivers) |
| Icons (`metadata/icon*.png`, drawn by `tools/mkicon.py`) | CC0-1.0 |

Beneath a Steel Sky, Monkey Island and the other games are not part of this
project, and their data is not in it.

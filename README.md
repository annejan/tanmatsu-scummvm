ScummVM for Tanmatsu
====================

[ScummVM](https://www.scummvm.org/) on the Tanmatsu and Konsool badges
(ESP32-P4). ScummVM is a submodule, the 2026.4.0 release, and is not
changed. The port adds an OSystem backend for the badge: picture, sound,
keyboard, pointer, USB mouse and files.

The engines are plugins: files next to the app on the SD card, which
the app loads when a game starts (see [Engines as plugins](#engines-as-plugins)).
There are four:

- **sky.plg**: Beneath a Steel Sky.
- **scumm.plg**: the SCUMM games up to version 8, for example Monkey
  Island 1 to 3, Indiana Jones and the Last Crusade and the Fate of
  Atlantis, Day of the Tentacle, Sam & Max, Full Throttle and The Dig.
  Not the Humongous games.
- **agi.plg**: the early Sierra games with a text parser, for example
  King's Quest 1 to 3, Space Quest 1 and 2 and Police Quest 1.
- **sci.plg**: the Sierra games of SCI 0 to 1.1, for example King's
  Quest 1 (remake) and 4 to 6, Space Quest 1 (remake) and 3 to 5, Police
  Quest 1 (remake) to 3. Not the SCI32 games: King's Quest 7, Space
  Quest 6, Police Quest 4, Gabriel Knight and later.

Tested on the badge:

| Game | Version | Result |
|---|---|---|
| Beneath a Steel Sky | CD 1.2 (Steam) | Plays, with speech and music. Save, load and quit work. |
| The Secret of Monkey Island | Classic version from the Special Edition (GOG) | Plays, with the CD music made from the Special Edition's music (see below). |
| Monkey Island 2 | Classic version from the Special Edition (GOG) | Plays, with AdLib music. |
| Day of the Tentacle | Classic version from Day of the Tentacle Remastered (Steam) | Plays, with speech, music and sound. Save and load work. |
| Maniac Mansion | The one inside Day of the Tentacle | Plays. |
| Indiana Jones and the Last Crusade | Steam | Plays. |
| Indiana Jones and the Fate of Atlantis | Steam (CD talkie) | Plays, with speech. |
| The Dig | Steam | Plays, with the videos, speech and music. |
| King's Quest 1 (SCI remake) | King's Quest Collection (Steam) | Plays. |
| King's Quest 5 | King's Quest Collection (Steam), Windows CD version | Plays, with speech. |
| Space Quest 1 | Space Quest Collection (Steam), AGI version | Plays. |

### What is not there (yet)

- **The Humongous games** (SCUMM HE: Putt-Putt, Freddi Fish, Backyard
  sports and others): not built.
- **SCUMM games not tested yet**: The Curse of Monkey Island and Full
  Throttle (SCUMM 7 and 8, like The Dig, which works), Sam & Max Hit the
  Road, Loom and Zak McKracken.
- **The SCI32 games** (King's Quest 7, Space Quest 6, Police Quest 4,
  Gabriel Knight and later): ScummVM builds them only with its high
  resolution support, which this build leaves out.
- **Other ScummVM engines**: not built yet. Each one would be a plugin of
  its own. Its detection goes into the app, which has 10 of its 50 pages
  free: AGI and SCI added 491 KB to it, mostly their tables of games
  (273 KB) and the core code that they use. Candidates:

  | Group | Engines | Games |
  |---|---|---|
  | Freeware, data free on [scummvm.org](https://www.scummvm.org/games/) | `lure`, `queen`, `drascula`, `dreamweb`, `teenagent`, `soltys` | Lure of the Temptress, Flight of the Amazon Queen, Drascula, DreamWeb, Teen Agent, Soltys |
  | Others | `agos`, `kyra`, `sword1`, `sword2`, `tinsel`, `saga` | Simon the Sorcerer, The Legend of Kyrandia, Broken Sword 1 and 2, Discworld, Inherit the Earth |

  Some engines need a library that the build leaves out now (zlib, MP3,
  Vorbis, FLAC), for compressed data or sound.
- **Left out of ScummVM itself**, for room and speed: the anti-aliased
  GUI themes, the help text, MT-32 emulation, two of the three OPL
  emulators (only DOSBox's), the scalers, OpenGL and the video codecs
  other than the ones the engines bring.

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

The engines: the app repository installs them with the app. For a build
of your own, `make install-plugins` puts them in `/scummvm/engines`. From
a GitHub release, unpack `scummvm-<device>-engines.zip` in `/scummvm`.

At start, ScummVM looks in `/scummvm` and in its folders, and adds every
game it finds to its list. A game that is on the list already is skipped.
Then ScummVM's own launcher opens: choose a game there. "Return to
Launcher" in ScummVM's menu comes back to that list, and Quit goes back to
the badge's launcher.

The app makes these files and folders in `/scummvm`:

- `engines/`: the engine plugins, when they are not next to the app.
- `saves/`: saved games.
- `scummvm.ini`: ScummVM's settings.
- `log.txt`, `log.old.txt`, `stdout.txt`: logs of a debug build.

### The classic games in the Special Editions and Remastered

The Special Editions of Monkey Island 1 and 2 and Day of the Tentacle
Remastered hold the classic games. ScummVM can read the whole data file,
but that is 1.2 GB (`Monkey1.pak`), 0.5 GB (`monkey2.pak`) or 2.7 GB
(`tenta.cle`). The classic files in them are 4.8 MB, 9.1 MB and 280 MB.
`tools/pak.py` takes them out:

```
tools/pak.py extract Monkey1.pak classic/ monkey1
tools/pak.py extract monkey2.pak classic/ monkey2
tools/pak.py extract tenta.cle   classic/ tentacle
tools/pak.py extract tenta.cle   maniac/  tentacle/maniac
```

The last line gives Maniac Mansion, which runs on a computer in Day of the
Tentacle. ScummVM also finds it as a game of its own. Copy the folders to
`/scummvm` on the card. ScummVM does not know these files, but it finds
the games by their file names.

The classic Monkey Island 1 is the CD version: its music was CD audio.
The Special Edition has that music in `audio/MusicOriginal.xwb`, mostly in
WMA, which ScummVM does not play. `tools/xwb2tracks.py` makes CD tracks of
it with ffmpeg: `track0.wav` to `track24.wav`, 59 MB. Put them next to
`monkey1.000`:

```
tools/xwb2tracks.py audio/MusicOriginal.xwb monkey1
```

A copy of the card is faster with a card reader than over badgelink.

### The Steam versions of Indiana Jones and The Dig

Copy the game folder (`INDY3`, `ATLANTIS` or `DIG`, with `VIDEO`) and
the game's Windows launcher next to it, for example `The Dig.exe`, into
one folder on the card. The launcher holds the index file (`00.LFL`,
`ATLANTIS.000`, `DIG.LA0`), and ScummVM reads it from there. The DOS
`.EXE` files are not needed.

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

Then the engines, to `/sd/scummvm/engines`:

```
make install-plugins DEVICE=tanmatsu RELEASE=1
```

Without `RELEASE=1`, the build has a log on the SD card and a crash
report. To choose the engines yourself: `SCUMMVM_ENGINES="sky;scumm;scumm-7-8"`.
With `-DSCUMMVM_PLUGINS=OFF` (in `IDF_PARAMS`) the engines are built into
the app, as in version 0.1.0.

### The size limit

The launcher's AppFS bootloader maps only the first 50 pages of 64 KB of
an app (`appfsBlMmap()` in badgeteam/appfs). A larger app does not start:
the screen stays black. So the build refuses an app of more than 3200 KB.
With the engines built in, Beneath a Steel Sky and SCUMM up to version 6
were 3109 KB, and there was no room for more. To get that far, the build
leaves out much of ScummVM: the anti-aliased themes, the help text, two
of the three OPL emulators, the scalers and the video codecs.

### Engines as plugins

Now the app holds only ScummVM's core, the detection of every engine and
the backend: 2548 KB in a release build. Each engine is a file
`<engine>.plg`. When a game starts, the app reads its engine into a fixed
4 MB area of PSRAM, at `0x48000000`, and runs it from there. ScummVM
keeps one engine in memory at a time, so one area is enough.

A plugin is linked to run at the address of that area, against the
app's own symbols (`--just-symbols`). So loading it is a copy, a cache
sync and its constructors: no relocation and no symbol table. The cost:
a plugin belongs to one build of the app. Its head holds the SHA-256 of
the app's ELF file, and the app does not use a plugin of another build.
`components/scummvm/plugin/` has the linker script and the link step.

The app looks for plugins in `engines/` next to the app (where the app
repository puts them, on the SD card or in internal flash), then in
`/sd/scummvm/engines`.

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
| The plugin loader (`port/tanmatsu_plugins.cpp`, `components/scummvm/plugin/`) | GPL-3.0-or-later |
| `tools/pak.py`, `tools/xwb2tracks.py` | GPL-3.0-or-later |
| Icons (`metadata/icon*.png`, drawn by `tools/mkicon.py`) | CC0-1.0 |

Beneath a Steel Sky, Monkey Island and the other games are not part of this
project, and their data is not in it.

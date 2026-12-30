ScummVM for Tanmatsu
====================

[ScummVM](https://www.scummvm.org/) on the Tanmatsu and Konsool badges
(ESP32-P4). ScummVM is a submodule, the 2026.4.0 release, and is not
changed. The port adds an OSystem backend for the badge: picture, sound,
keyboard, pointer, USB mouse, USB gamepad and files.

The engines are plugins: files next to the app on the SD card, which
the app loads when a game starts (see [Engines as plugins](#engines-as-plugins)).
There are twenty-seven:

| Plugin | Games |
|---|---|
| `scumm.plg` | The SCUMM games up to version 8: Monkey Island 1 to 3, Indiana Jones 3 and 4, Loom, Maniac Mansion, Zak McKracken, Day of the Tentacle, Sam & Max, Full Throttle, The Dig. Also the Humongous games (SCUMM HE): Putt-Putt, Freddi Fish, Pajama Sam, Spy Fox. |
| `agi.plg` | Early Sierra games with a text parser: King's Quest 1 to 3, Space Quest 1 and 2, Police Quest 1, Leisure Suit Larry 1. |
| `sci.plg` | Sierra SCI 0 to 1.1: King's Quest 4 to 6, Space Quest 3 to 5, Police Quest 2 and 3, Quest for Glory 1 to 3, the remakes. Also SCI32, the later games: Quest for Glory 4, King's Quest 7, Space Quest 6, Gabriel Knight 1 and 2, Police Quest 4. |
| `agos.plg` | Simon the Sorcerer 1 and 2, Elvira, Waxworks. |
| `sky.plg` | Beneath a Steel Sky. |
| `queen.plg` | Flight of the Amazon Queen. |
| `lure.plg` | Lure of the Temptress. |
| `teenagent.plg` | Teen Agent. |
| `drascula.plg` | Drascula: The Vampire Strikes Back. |
| `dreamweb.plg` | DreamWeb. |
| `parallaction.plg` | Nippon Safes Inc. |
| `cge.plg`, `cge2.plg` | Soltys, Sfinx. |
| `tinsel.plg` | Discworld 1 and 2. |
| `draci.plg` | Dragon History. |
| `hugo.plg` | Hugo's House of Horrors, Hugo 2 and 3. |
| `got.plg` | God of Thunder. |
| `griffon.plg` | The Griffon Legend (without sound: it is Ogg Vorbis). |
| `made.plg` | Return to Zork, Rodney's Funscreen, The Manhole. |
| `zvision.plg` | Zork Nemesis and Zork: Grand Inquisitor. |
| `kyra.plg` | Eye of the Beholder 1 and 2, The Legend of Kyrandia 1 to 3, Lands of Lore. |
| `ultima.plg` | Ultima IV, VI and VIII, The Savage Empire, Martian Dreams. Also Crusader: No Remorse and No Regret. |
| `saga.plg` | I Have No Mouth, and I Must Scream; Inherit the Earth. |
| `twine.plg` | Little Big Adventure. |
| `awe.plg` | Another World (Out of This World), the DOS and Amiga versions. Not the 15th and 20th Anniversary Editions: ScummVM draws those with OpenGL only. |
| `toon.plg` | Toonstruck. |
| `neverhood.plg` | The Neverhood. |

Some engines need a data file of ScummVM's next to the game:
`queen.tbl`, `lure.dat`, `drascula.dat`, `teenagent.dat`, `hugo.dat`,
`got.aud` and `got.gfx`, from `dists/engine-data` in ScummVM. Zork
Nemesis and Grand Inquisitor need ScummVM's `fonts.dat` (also from
`dists/engine-data`) in `/scummvm/data`. So do these games, from the same
folder of ScummVM:

| Games | File in `/scummvm/data` | Size |
|---|---|---|
| Eye of the Beholder, Kyrandia, Lands of Lore | `kyra.dat` | 2.0 MB |
| Ultima IV and VI, The Savage Empire, Martian Dreams | `ultima.dat` | 16 MB |
| Ultima VIII, Crusader | `ultima8.dat` | 0.2 MB |
| Toonstruck | `toon.dat` | 21 KB |
| The Neverhood | `neverhood.dat` | 24 KB |

Tested on the badge:

| Game | Version | Result |
|---|---|---|
| Beneath a Steel Sky | CD 1.2 (Steam) | Plays, with speech and music. Save, load and quit work. |
| The Secret of Monkey Island | Classic version from the Special Edition (GOG) | Plays, with the CD music made from the Special Edition's music (see below). |
| Monkey Island 2 | Classic version from the Special Edition (GOG) | Plays, with AdLib music. |
| The Curse of Monkey Island | GOG | Plays in 640x480, with the videos, speech and music. |
| Day of the Tentacle | Classic version from Day of the Tentacle Remastered (Steam) | Plays, with speech, music and sound. Save and load work. |
| Maniac Mansion | The one inside Day of the Tentacle | Plays. |
| Indiana Jones and the Last Crusade | Steam | Plays. |
| Indiana Jones and the Fate of Atlantis | Steam (CD talkie) | Plays, with speech. |
| Loom | Steam (CD talkie) | Plays, with speech and music. |
| The Dig | Steam | Plays, with the videos, speech and music. |
| Sam & Max Hit the Road | CD | Plays, with speech. |
| King's Quest 1 (SCI remake) | King's Quest Collection (Steam) | Plays. |
| King's Quest 5, King's Quest 6 | King's Quest Collection (Steam), CD versions | Play, with speech. |
| Space Quest 1 | Space Quest Collection (Steam), AGI version | Plays. |
| Simon the Sorcerer | CD | Plays, with speech and music. |
| Flight of the Amazon Queen | CD, freeware (`FOTAQ_Talkie-original.zip`) | Plays, with speech. |
| Lure of the Temptress | Freeware | Plays. |
| Teen Agent | GOG (freeware) | Plays. |
| Drascula | Freeware, with its music as WAV (see below) | Plays, with music. |
| Nippon Safes Inc., Soltys, Sfinx, God of Thunder | Freeware | Play. |
| The Griffon Legend | Freeware | Plays, without sound. |
| DreamWeb | CD, freeware | Plays, with speech. |
| Discworld | CD | Plays, with speech and music. The speech must not be compressed (see below). |
| Discworld 2 | CD, US, both CDs | Plays, with the videos and speech. |
| Dragon History | Freeware, English (`dh-en-2012.zip`) | Plays. |
| Hugo's House of Horrors | DOS shareware | Plays. |
| Waxworks | GOG (DOS) | Plays, with music. |
| Return to Zork | GOG (from its CD image) | Plays, with the videos and speech. No music: GOG's music is Ogg Vorbis. |
| Zork Nemesis | GOG | Plays, with smooth videos, speech and music. Save and load work. |
| Zork: Grand Inquisitor | GOG (DVD version) | Plays, with the videos, speech and music. Save and load work. |
| Putt-Putt Goes to the Moon, Travels Through Time, Enters the Race | Putt-Putt Games for ScummVM (US) | Play, with speech. |

The engines that are new in 0.8.0 ran on the badge by script, which pressed
the keys and clicked. The owner of the badge watched and listened to all of
these runs but that of the full Little Big Adventure, which was judged by
its log and its pictures. The owner also played Eye of the Beholder 1 and 2,
Another World and the demo of Little Big Adventure by hand, from half a
minute to three and a half minutes each, with a USB mouse too. No game was played to
its end. "Idle" is the part of the run in which the game waited for its next
picture or for a key: what the badge has left.

| Game | Version | Seen in the run | Idle |
|---|---|---|---|
| Another World | Amiga (GOG) | Intro film, with sound | 77% |
| Eye of the Beholder | GOG | Making a party, first steps in the dungeon | 77% |
| Ultima IV | GOG, EGA pictures | The opening, up to the circle of stones | 84% |
| Ultima VIII | GOG | First scene, with sound | 15% |
| Quest for Glory 4 | CD (Steam) | Opening with music and voices, making a hero, first cave | 79% |
| I Have No Mouth, and I Must Scream | Demo | Walking, looking, with speech | 39% |
| Little Big Adventure | Demo | Menu, intro, first room | 8%, it loads for 23 of the 61 seconds |
| Little Big Adventure | Full game (Steam, see below) | Opening film, menu with the CD music, new game, walking in the first room, saving and loading | 7%, it loads for 28 of the 132 seconds |

Thirteen more games ran on the badge by script for 0.9.0, one to three times
each. The pictures, the log and the times were looked at afterwards. Nobody has
played these thirteen by hand on the badge yet, and nobody has judged their sound:
the log says only that music and speech were played. The full version of
The Neverhood came with 0.9.1. It ran twice by script, and
the owner also played it on the badge with a USB mouse: it looked and played
well, and the short stop at the first step in a room did not feel long.
Gabriel Knight 2 came with 0.9.2. It ran twice by script: a small set of files
for 251 seconds, which the owner watched and heard, and the full game for 266
seconds. Then the owner played it by hand with the release build. It worked very
well.

| Game | Version | Seen in the run | First picture | Idle | Memory left |
|---|---|---|---|---|---|
| The Legend of Kyrandia | CD ([GOG](https://www.gog.com/en/game/legend_of_kyrandia)) | Film, first rooms, saving and loading in the game's own menu | 10 s | 73% | 24.2 MB |
| The Hand of Fate (Kyrandia 2) | CD ([GOG](https://www.gog.com/en/game/legend_of_kyrandia_hand_of_fate)) | Film, first room, saving and loading in the game's own menu | 9 s | 45% | 23.2 MB |
| Malcolm's Revenge (Kyrandia 3) | CD ([GOG](https://www.gog.com/en/game/legend_of_kyrandia_malcolms_revenge)) | Film, the castle dump, a talk, saving and loading in ScummVM's menu | 17 s | 75% | 21.5 MB |
| Lands of Lore: The Throne of Chaos | CD ([GOG](https://www.gog.com/en/game/lands_of_lore_1_2)) | Choosing a hero, the king, first steps in the castle, saving and loading | 11 s | 61% | 23.1 MB |
| King's Quest VII | DOS 2.00b ([Steam](https://store.steampowered.com/app/10100/), King's Quest Collection) | Title, new game, the desert of chapter 1, walking; a second start with the saved game | 11 s | 3% | 17.8 MB |
| Crusader: No Remorse | 1.21 ([GOG](https://www.gog.com/en/game/crusader_no_remorse)) | Films, first level: walking, weapon, quick save and load | 9 s | 6% | 14.8 MB |
| Crusader: No Regret | 1.06 ([GOG](https://www.gog.com/en/game/crusader_no_regret)) | Film, first level: walking, weapon, quick save and load | 10 s | 13% | 14.6 MB |
| Space Quest 5 | [Steam](https://store.steampowered.com/app/10110/), Space Quest Collection | One corridor: saving and loading in ScummVM's menu with keys, saving with a gamepad (by script) | 9 s | 65% | 23.6 MB |
| Space Quest 6 | [Steam](https://store.steampowered.com/app/10110/), Space Quest Collection | New game, a second place, saving and loading | 8 s | 13 to 19% | 16.9 MB |
| Gabriel Knight: Sins of the Fathers | CD, DOS ([Steam](https://store.steampowered.com/app/495700/)) | New game, the book shop, the map, the church, saving and loading | 22 s | 50% | 12.7 MB |
| Police Quest: Open Season | CD ([Steam](https://store.steampowered.com/app/494740/), Police Quest Collection) | New game, two places, a talk, saving and loading | 16 s | 38% | 19.2 MB |
| Toonstruck | CD ([GOG](https://www.gog.com/en/game/toonstruck)) | Opening film, a new game, five places in both worlds, a talk, saving and loading | about 8 s | 36% | 8.3 MB |
| The Neverhood | The free demo of 1997 only | Two rooms with their films, saving and loading | 5 s | 52% | 20.5 MB |
| The Neverhood | The full game, from the original CD (English) | Opening film, the first two rooms and their puzzle, the way outside, the first house, saving and loading; from saved games also the hall with the texts and the disk player | 5 s | 50% | 18.1 MB |
| Gabriel Knight 2: The Beast Within | DOS ([Steam](https://store.steampowered.com/app/496760/)). The full game, 3.3 GB | Menu, prologue, opening film, the first two rooms, the farm, the map, Munich, saving and loading | 6 s | 20% | 16.9 MB |

"First picture" is the time from the start of the app, which went straight to the
game, to the game's own first picture. "Memory left" is the lowest free PSRAM of the run. King's Quest VII
draws as fast as it can, 19 to 34 pictures a second in its rooms, so it is
hardly ever idle. The first level of No Remorse has about 14 pictures a second,
that of No Regret 15 to 18. Toonstruck has about 30 in its scenes and 15 in its
films. The Neverhood has about 20 in its rooms and 15 in its films. In its demo
the sound was late once, by about 20 ms, where a room loads. In the two runs of
the full game, 290 and 130 seconds, it was never late. Gabriel Knight 2 shows
its films at their own speed, 10 pictures a second, and is idle for 60% of that
time, in its heaviest film too. Its sound was never late.

Not tested:

- Gabriel Knight 2 after its first visit to Munich. The film with the heaviest
  second and the one with the highest average of its 763 films were shown on the
  badge, from the small set. Its longest film, nearly ten minutes, was shown on
  a PC from start to end. A gamepad alone was tried on a PC, the keys alone
  were not.
- The Neverhood after its first house and the hall with the texts. On a PC each
  of the full game's 241 places was loaded once with this port's code. On the
  badge it was played by hand with a mouse, with the keys alone and with a
  gamepad alone, each for a part of the start only.
- No scripted run of these games was longer than about five minutes, and most
  took one to two and a half. The later chapters, levels and films were not seen.
  On a PC, every scene of Toonstruck was loaded and drawn once.
- Gamepads other than the one that The Neverhood was played with on 2026-12-30.
  In the scripted runs of the other games no gamepad was in the USB port: the
  scripts told the app that a stick moved or a button went down.
- Saving from ScummVM's menu ran on the badge in Space Quest 5 and Gabriel
  Knight 2 only, of the later Sierra games. On a PC it was tried in ten more: Space
  Quest 1 (VGA), 4, 5 and 6, King's Quest V and VII, Quest for Glory 4, Police
  Quest 3 and 4, and Gabriel Knight. Every saved game was loaded again.
- The scripts put their keys straight into ScummVM. Crusader's walking,
  running, jumping and rolling from the badge's own keyboard is new in 0.9.0 and
  was not in these runs.
- The runs used test builds with a log. The release build has the same code
  without it. That of 0.9.0 was started on the badge: it loaded all engines and
  added 15 games to the list. With that of 0.9.2 Gabriel Knight 2 was played.
- On the badge not at all: The Savage Empire and Martian Dreams (these start and
  play their opening in the PC version), the full version of I Have No Mouth,
  Ultima VI and Inherit the Earth.

### Where to buy them

The app has no game data. These shops sell games that this port plays. Which
files of them go on the card is under [Game data](#game-data).

| Games | Shop |
|---|---|
| Monkey Island 1 and 2, the Special Editions (they hold the classic games) | GOG [1](https://www.gog.com/en/game/the_secret_of_monkey_island_special_edition), [2](https://www.gog.com/en/game/monkey_island_2_special_edition_lechucks_revenge); Steam [1](https://store.steampowered.com/app/32360/), [2](https://store.steampowered.com/app/32460/) |
| The Curse of Monkey Island | [GOG](https://www.gog.com/en/game/the_curse_of_monkey_island), [Steam](https://store.steampowered.com/app/730820/) |
| Day of the Tentacle Remastered (it holds the classic game and Maniac Mansion) | [GOG](https://www.gog.com/en/game/day_of_the_tentacle_remastered), [Steam](https://store.steampowered.com/app/388210/) |
| Indiana Jones and the Last Crusade | [GOG](https://www.gog.com/en/game/indiana_jones_and_the_last_crusade), [Steam](https://store.steampowered.com/app/32310/) |
| Indiana Jones and the Fate of Atlantis | [GOG](https://www.gog.com/en/game/indiana_jones_and_the_fate_of_atlantis), [Steam](https://store.steampowered.com/app/6010/) |
| Loom | [GOG](https://www.gog.com/en/game/loom), [Steam](https://store.steampowered.com/app/32340/) |
| The Dig | [GOG](https://www.gog.com/en/game/the_dig), [Steam](https://store.steampowered.com/app/6040/) |
| Sam & Max Hit the Road | [GOG](https://www.gog.com/en/game/sam_max_hit_the_road) |
| King's Quest | [Steam](https://store.steampowered.com/app/10100/), the collection; GOG [1 to 3](https://www.gog.com/en/game/kings_quest_1_2_3), [4 to 6](https://www.gog.com/en/game/kings_quest_4_5_6), [7 and 8](https://www.gog.com/en/game/kings_quest_7_8) (8 does not play here) |
| Space Quest | [Steam](https://store.steampowered.com/app/10110/), the collection; GOG [1 to 3](https://www.gog.com/en/game/space_quest_1_2_3), [4 to 6](https://www.gog.com/en/game/space_quest_4_5_6) |
| Police Quest | [Steam](https://store.steampowered.com/app/494740/), [GOG](https://www.gog.com/en/game/police_quest_collection) |
| Quest for Glory 1 to 5 (5 does not play here) | [GOG](https://www.gog.com/en/game/quest_for_glory) |
| Gabriel Knight: Sins of the Fathers | [Steam](https://store.steampowered.com/app/495700/), [GOG](https://www.gog.com/en/game/gabriel_knight_sins_of_the_fathers) |
| Gabriel Knight 2: The Beast Within | [Steam](https://store.steampowered.com/app/496760/), [GOG](https://www.gog.com/en/game/gabriel_knight_2_the_beast_within) |
| Zork | GOG: [Return to Zork](https://www.gog.com/en/game/return_to_zork), [Zork Nemesis](https://www.gog.com/en/game/zork_nemesis_the_forbidden_lands), [Grand Inquisitor](https://www.gog.com/en/game/zork_grand_inquisitor) |
| Waxworks | [GOG](https://www.gog.com/en/game/waxworks) |
| Eye of the Beholder 1 to 3 (3 does not play here) | [GOG](https://www.gog.com/en/game/forgotten_realms_the_archives_collection_one) |
| Kyrandia | GOG [1](https://www.gog.com/en/game/legend_of_kyrandia), [2](https://www.gog.com/en/game/legend_of_kyrandia_hand_of_fate), [3](https://www.gog.com/en/game/legend_of_kyrandia_malcolms_revenge) |
| Lands of Lore 1 and 2 (2 does not play here) | [GOG](https://www.gog.com/en/game/lands_of_lore_1_2) |
| Ultima VIII | [GOG](https://www.gog.com/en/game/ultima_8_gold_edition) |
| Crusader | GOG: [No Remorse](https://www.gog.com/en/game/crusader_no_remorse), [No Regret](https://www.gog.com/en/game/crusader_no_regret) |
| I Have No Mouth, and I Must Scream | [GOG](https://www.gog.com/en/game/i_have_no_mouth_and_i_must_scream), [Steam](https://store.steampowered.com/app/245390/) |
| Little Big Adventure | [Steam](https://store.steampowered.com/app/397330/), [GOG](https://www.gog.com/en/game/little_big_adventure); the Steam version was tried |
| Toonstruck | [GOG](https://www.gog.com/en/game/toonstruck) |

The Neverhood is in no shop that we know of.

### What is not there (yet)

- **Compressed sound**: MP3, Ogg Vorbis and FLAC, as in the `.so3`,
  `.sog` and `.sof` files of compressed SCUMM games and the CD version
  of Flight of the Amazon Queen (`queen.1c`). Use the original files.
  The libraries would cost the app about 200 KB.
- **MT-32 music**: AdLib and the other emulated synths only.
- **Mystery House** (`adl`) and the WAGE games: not built yet.
- **The freeware SLUDGE games, Broken Sword 2.5 and the Wintermute
  games**: they need PNG, JPEG, Lua or video libraries that the build
  leaves out.
- **Other ScummVM engines**: not built yet, for example
  `sword1` and `sword2` (Broken Sword) and `gob` (Gobliiins). Each one is
  a plugin of its own, but its detection goes into the app, and that is
  almost full (see [The size limit](#the-size-limit)).
- **Left out of ScummVM itself**, for room and speed: the anti-aliased
  GUI themes, the help text, two of the three OPL emulators (only
  DOSBox's), the scalers and OpenGL.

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
game it finds to its list. A game that is on the list already, in the
same folder or in a folder above or below it, is skipped. A second game
with the same name in a folder of its own is added under a new name, for
example `tentacle-1` for a ScummC game that ScummVM detects as Day of
the Tentacle.
That search takes a while with many games, so it runs only when the
folders in `/scummvm` changed: put a game in a new folder, and the next
start finds it. A game that is still missing can be added with Add Game...
in ScummVM's launcher.
Then ScummVM's own launcher opens: choose a game there. "Return to
Launcher" in ScummVM's menu comes back to that list, and Quit goes back to
the badge's launcher.

The app makes these files and folders in `/scummvm`:

- `engines/`: the engine plugins, when they are not next to the app.
- `saves/`: saved games.
- `scummvm.ini`: ScummVM's settings.
- `error.txt`: what the last game said that stopped with an error.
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

### Drascula's music

The freeware music of Drascula (`drascula-audio-2.0.zip`) is Ogg Vorbis,
which this build does not play. Make WAV files of it, and put them next
to `Packet.001` and `drascula.dat`:

```
for f in audio/track*.ogg; do
    ffmpeg -i "$f" -ar 22050 -c:a adpcm_ima_wav "$(basename "${f%.ogg}").wav"
done
```

### Little Big Adventure

Twinsen's Little Big Adventure Classic (Steam) holds the game more than
once. The version to use is the one from 1994, in `DotEmu/original`, with
the films of the new edition. The MP3 music of the new edition does not
play in this build: the nine CD tracks become WAV files, and the other
music comes from `MIDI_MI.HQR`. In the folder of the Steam game, with
ffmpeg:

```
mkdir -p lba/fla lba/vox
cp DotEmu/original/*.HQR lba/
cp DotEmu/original/VOX/EN_* lba/vox/
cp Common/Fla/* lba/fla/
for f in Common/Music/*.mp3; do
    ffmpeg -i "$f" -map_metadata -1 -ar 22050 -c:a adpcm_ima_wav "lba/$(basename "${f%.mp3}").wav"
done
```

Copy the folder `lba` (165 MB) to `/scummvm` on the card. Leave the
`.EXE` files out: with them ScummVM finds the same game twice.

### Kyrandia and Lands of Lore

From GOG, each game in a folder of its own, all with `kyra.dat` in
`/scummvm/data`:

- The Legend of Kyrandia: the files in the folder `DAT` (80 MB).
- The Hand of Fate and Malcolm's Revenge: the `.PAK`, `.TLK`, `.FDT`, `.AUD` and
  `.VQA` files and `WESTWOOD.001` of the game's folder (197 and 377 MB).
- Lands of Lore: `GAME.DAT` in the game's folder is the image of the CD. Take the
  folder `DATA` out of it. The card needs the files in `DATA` and its folder
  `ENG`; `FRE`, `GER` and `HARDRIVE` can stay out (250 MB):

```
7z x GAME.DAT DATA
```

### King's Quest VII

Steam's King's Quest Collection holds this game twice. The one that ran on the
badge is the DOS version, in `2016_KingsQuestCollection/kq7`: copy its files and
the folders `AVI` and `PATCHES`, without `DOSBOX` and the programs (482 MB). The
Windows version in the folder `kq7` was not tried.

### Gabriel Knight 2

It needs 3.3 GB on the card, of which 2.9 GB are films. From Steam's folder
`Gabriel Knight 2/GK2`, copy these to a folder of their own in `/scummvm`:

- the folders `MOVIES`, `PATCHES` and `ROBOT`;
- `RESMAP.000`, `RESSCI.000`, `RESMAP.PAT` and `RESSCI.PAT`;
- `RESOURCE.AUD` and `RESOURCE.SFX`.

`DOSBOX`, the programs, the drivers and the manual can stay out. ScummVM's table
of versions has the same files for GOG's version, but that one was not tried.

A click ends a film. ScummVM's menu can save in a room, but not during a film.
What you load during a film comes when the film ends.

### Films in the later Sierra games

The later Sierra games (SCI32) show many films larger than they are: all those of
Gabriel Knight 2, and the short ones in the DOS version of Gabriel Knight.
ScummVM can smooth them ("Use high-quality video scaling" in the game's options).
Up to 0.9.1 that was on. It is off now: counted on a PC it costs over 100 times
the work of plain doubling, by our estimate too much for the badge. Where you
switched it on yourself, it stays on.

### Crusader

GOG's folder of each game has only a part of the files. The rest is in
`GAME.GOG`, the image of the CD. Take four folders out of the image first, and
then put the three of the game's folder over them:

```
mkdir remorse && cd remorse
7z x ../GAME.GOG FLICS SOUND STATIC USECODE
cp -r ../SOUND ../STATIC ../USECODE .
```

The order matters for No Remorse: the image has version 1.01, which ScummVM finds
and then stops with at the start of a new game. GOG's folder has the files of
version 1.21. Each game is about 510 MB on the card, and needs `ultima8.dat` in
`/scummvm/data`.

### Toonstruck

From [GOG](https://www.gog.com/en/game/toonstruck). The game's folder has the
folders `ACT1`, `ACT2` and `MISC`: copy these three (945 MB) to a folder of their
own in `/scummvm`. `BURST` is not needed. GOG's `toon.dat` is of an older
ScummVM: the right one goes in `/scummvm/data`.

### The Neverhood

This game is in no shop that we know of. From the original CD, copy the seven
files in the folder `DATA` (`A.BLB`, `C.BLB`, `HD.BLB`, `I.BLB`, `M.BLB`, `S.BLB`
and `T.BLB`, 609 MB) to a folder of their own in `/scummvm`. The free demo has
`A.BLB` and `NEVDEMO.BLB`. Both need `neverhood.dat` in `/scummvm/data`.

Esc, or Y on a gamepad, opens the game's own menu. Its buttons for saving and
loading open ScummVM's list of saved games. The middle space bar, or B, skips a
film.

### Discworld

Put the files of the CD's `DISCWLD` folder in one folder (for Discworld 2,
the `DW2` folder of both CDs). Discworld 2 has its speech on both CDs
under the same name: rename `US.SMP`, `US.IDX` and `US.TXT` of CD 1 to
`US1.*` and those of CD 2 to `US2.*` (`ENGLISH*` in the European
version).

Some copies of Discworld 1 come with their speech compressed to FLAC by
ScummVM's `compress_tinsel`, which this build does not play: the game
then has music but no speech. `tools/tinsel-unflac.py` (needs ffmpeg)
makes the original `ENGLISH.smp` and `ENGLISH.idx` again:

```
tools/tinsel-unflac.py path/to/discworld new
cp new/ENGLISH.smp new/ENGLISH.idx path/to/discworld/
```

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
| Purple diamond (F6), or a short press of the power button | ScummVM's menu: save, load, options, quit |
| F1 to F5, Esc, Enter, Backspace, Tab | Same as on a PC keyboard |
| Letters, numbers | Typed text, for example names of saved games |
| Volume keys | Volume |

A USB mouse works too. A USB gamepad should, but only a script has tried it so far:

| Gamepad | Does |
|---|---|
| Left stick | Moves the pointer |
| D-pad | The badge's arrow keys: the pointer, or the arrow keys in the games below |
| A (bottom), B (right) | Left and right mouse button |
| Start | ScummVM's menu |
| Y (top) | Esc, in most games: skips a film |
| Left shoulder button | F5, in most games |

Some games have their own list. In Toonstruck Back is Esc, Y opens the options,
X stops a voice, and the shoulder buttons save and load. ScummVM shows the list
of a game in its options, under Keymaps, and there it can be changed.

ScummVM's menu can save and load in every game, with the keys or a gamepad
alone. A saved game needs no name: without one, ScummVM makes it.

In the Sierra games the menu can save when you can play on: not during a
film or a talk, and not while the inventory, a control panel, a message or the
bar of buttons is open. The menu then says so. (The bar opens when the pointer is
on it: move the pointer into the picture first.) Most of these games also save with F5 (the blue
cloud). Gabriel Knight, Police Quest 4, King's Quest V and VII do it in their own
control panel.

Some games walk with the arrow keys: Eye of the Beholder, Ultima IV and VI,
The Savage Empire, Martian Dreams, Another World, Little Big Adventure and the
two Crusader games. In those the arrows are arrow keys, and Alt with an arrow moves the pointer.
In every other game Alt with an arrow is the arrow key.

Eye of the Beholder turns with Home and Page Up on a PC. On the badge the
red cross (F1) turns left and the orange triangle (F2) turns right; the
left and right arrows step sideways.

In Crusader the up arrow walks, with Shift it runs, and left and right turn. Ctrl
with the up arrow jumps, with left or right it rolls, and with the down arrow it
crouches. C draws the weapon, the middle space bar fires, F1 is a quick save and
F7 loads.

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

### A test build

`make build TEST=1` makes a debug build that can stand next to an installed
ScummVM: its slug is `com.annejan.scummvm-test`, and it reads and writes only
`/scummvm-test` on the card. When that folder has an `autorun.txt`, the app
starts each game that the file names, presses the keys in it, saves
pictures and writes the lowest free memory to `results.txt`
(`components/scummvm/port/autorun.h` has the format). `tools/test_badge.sh`
uploads the app and its plugins, and fetches the results.
`tools/shot2png.py` makes PNG files of the pictures, and
`tools/autorun_pc.py` plays the same file with a ScummVM on a PC.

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
the backend: 3095 KB in a release build. Each engine is a file
`<engine>.plg`. When a game starts, the app reads its engine into a fixed
4 MB area of PSRAM, at `0x48000000`, and runs it from there. ScummVM
keeps one engine in memory at a time, so one area is enough. Files of
ScummVM's core that only one engine uses (film decoders, synths of one
platform) are in that engine's plugin, not in the app: `core_only_*` in
`components/scummvm/CMakeLists.txt`.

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
| `port/port_screen.h` (the start and error screens, from tanmatsu-grim) | MIT |
| `port/port_font.h` (unscii-16 by [Viznut](http://viznut.fi/unscii/)) | CC0-1.0 |
| `components/badge_hid` | Unlicense OR CC0-1.0 (Espressif), MIT (chegewara's drivers) |
| The plugin loader (`port/tanmatsu_plugins.cpp`, `components/scummvm/plugin/`) | GPL-3.0-or-later |
| `tools/pak.py`, `tools/xwb2tracks.py` | GPL-3.0-or-later |
| Icons (`metadata/icon*.png`, drawn by `tools/mkicon.py`) | CC0-1.0 |
| FreeType (Espressif's `espressif/freetype` component, linked into `zvision.plg` and `ultima.plg` only) | FTL OR GPL-2.0-or-later; used here under the GPL |
| Lua 5.1 (in ScummVM's tree, `common/lua`; in `ultima.plg` only) | MIT |

Beneath a Steel Sky, Monkey Island and the other games are not part of this
project, and their data is not in it.

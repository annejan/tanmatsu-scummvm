# Changelog

The versions before 0.8.0 are in the messages of their commits and on the
[releases page](https://github.com/annejan/tanmatsu-scummvm/releases).

## 0.9.2

New game: Gabriel Knight 2, The Beast Within (`sci.plg`, the DOS version from
Steam). It needs 3.3 GB on the card. A small set of 37 MB, made from the game,
ran on the badge by script: its heaviest films, the first room, saving and
loading. The whole game has not run on the badge yet, only its first part on a
PC. The README has the figures, and the list of files to copy.

Changed in the later Sierra games (SCI32):

- "Use high-quality video scaling" is off, unless you switched it on yourself. It
  smooths films that are shown larger than they are, and costs over 100 times
  the work of plain doubling (counted on a PC). This changes the films of
  Gabriel Knight 1 and 2 and of the Windows version of King's Quest VII. By
  ScummVM's source it also reaches Phantasmagoria 1 and 2, Lighthouse, Leisure
  Suit Larry 7, Police Quest: SWAT, RAMA, Shivers and Torin's Passage, where they
  enlarge a film. Those have not been tried here.

## 0.9.1

The full version of The Neverhood (the original CD, English) now ran on the
badge: twice by script, and played by hand with a USB mouse. Before, only its
free demo had run. The README has the figures and what was not tested.

Mended in The Neverhood:

- In each room the game loads the animation for the first step of a walk again,
  and stands still while it unpacks those 940 KB. Unpacking is now more than
  four times as fast (measured on a PC), for every room and in the demo too.
- A sound that started again before it had ended could play on from memory that
  was no longer its own, when the room closed.
- Loading a saved game kept the sounds of the room before it in memory.

## 0.9.0

There was no 0.8.1: what was meant for it is in this version. The README has
the figures of every game that ran on the badge, what was not tested, and which
files of a game go on the card.

New games, each engine in a file of its own:

- Toonstruck (`toon.plg`). It needs ScummVM's `toon.dat` in `/scummvm/data`: the
  one that GOG ships with the game is too old. Its voices are read from the card
  when they are spoken. ScummVM keeps them all in memory, which the badge does
  not have.
- The Neverhood (`neverhood.plg`), with `neverhood.dat` in `/scummvm/data`. Only
  the free demo has run. We have no full version, so that one was never tried.

Eleven games that had an engine already now ran on the badge by script: The
Legend of Kyrandia 1, 2 and 3, Lands of Lore, King's Quest VII, Space Quest 5
and 6, Gabriel Knight, Police Quest: Open Season, Crusader: No Remorse and
Crusader: No Regret.

Also new:

- The Sierra games in `sci.plg` can be saved from ScummVM's menu. Before, the
  menu only said that the game cannot be saved. It saves when you can play
  on, and otherwise says what is in the way. `gmm_save_enabled=false` in
  `/scummvm/scummvm.ini` turns it off.
- A USB gamepad moves the pointer with its left stick, clicks with A and B, and
  opens ScummVM's menu with Start. ScummVM's list of buttons for each game
  works too, in the game's options under Keymaps. Only a script has tried this
  so far, not a real gamepad.

Mended:

- The two Crusader games and Ultima VIII lost the first key after a menu or a
  film. A quick save (F1) as that first key saved nothing.
- Kyrandia said "This game cannot be saved at this time" when ScummVM's menu
  was opened while nothing was going on in the game. The menu now waits, half
  a second at most, for a moment in which the game can be saved. The same goes
  for Lands of Lore and Eye of the Beholder, which have the same engine.
- Crusader is faster: 14 to 18 pictures a second in the first level. No
  Remorse had 9.
- Crusader and Ultima VIII take less memory: they read the pictures of a shape
  when they need them, and let old ones go. Before, they kept everything that
  they had ever shown, and a long game of Crusader could have run out.
- Kyrandia 3 shows its first picture 17 seconds after the start of the app, not
  40.
- In the two Crusader games the arrows are arrow keys, and Alt with an arrow
  moves the pointer. Shift runs, and Ctrl jumps, rolls and crouches. Before,
  the badge's keyboard had no key for these.

## 0.8.0

New games, each engine in a file of its own:

- Eye of the Beholder 1 and 2, The Legend of Kyrandia 1 to 3 and Lands of
  Lore (`kyra.plg`).
- Ultima IV, VI and VIII, The Savage Empire, Martian Dreams, and the two
  Crusader games (`ultima.plg`).
- The later Sierra games in SCI32: Quest for Glory 4, King's Quest 7, Space
  Quest 6, Gabriel Knight, Police Quest 4 (in `sci.plg`).
- Another World, the DOS and Amiga versions (`awe.plg`).
- I Have No Mouth, and I Must Scream, and Inherit the Earth (`saga.plg`).
- Little Big Adventure (`twine.plg`).

Eye of the Beholder, Lands of Lore and Kyrandia need ScummVM's `kyra.dat` in
`/scummvm/data` on the SD card, the Ultima games `ultima.dat` or
`ultima8.dat`: see the README.

Also new:

- In games that walk with the arrow keys (Eye of the Beholder, Ultima IV and
  VI, The Savage Empire, Martian Dreams, Another World, Little Big
  Adventure), the arrows are arrow keys, and Alt with an arrow moves the
  pointer.
- The start screen shows the keys. An error shows the engine's own text and
  writes it to `/scummvm/error.txt`.
- Engine files of another version of the app are named on the screen, with
  what to do. Before, a game only said "Could not find suitable engine
  plugin".
- Every variant of a game in a folder of its own is found again at the start.
- The Savage Empire and Martian Dreams start in their original 320x200, and
  the keys of The Savage Empire work.
- A short press of the power button opens ScummVM's menu, as the purple
  diamond does.
- Keys also work while a game keeps the badge busy: the task that reads them
  now goes before the game.
- A file that a game opens again and again stays open: the two loads of Little
  Big Adventure (its demo) take 9 and 14 seconds, not 38 and 43.
- The watchdog of the bootloader is switched off at the start, should it
  still be on, and the app never erases the settings of the launcher.

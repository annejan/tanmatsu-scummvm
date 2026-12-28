# Changelog

The versions before 0.8.0 are in the messages of their commits and on the
[releases page](https://github.com/annejan/tanmatsu-scummvm/releases).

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

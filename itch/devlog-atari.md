# Delve! comes to the Atari 8-bit

Delve! started on a little handheld game board, then moved to the browser. Now it runs on a 1980s Atari XL/XE as well. Download **delve-atari8.zip** from the game page.

## What's in it

The full game: Brannoc, Sister Wyn, Quill and Maelis, ten dungeon levels rolled fresh every trip, and over 100 monster types with their specials. It also has dragons by age, hoards, traps, shrines, fountains, locked doors, Web, Mirror Image, Fireball and the rest, and the dragon's lair on level 10. Town has the Temple, the Enchanter and a new Supplies shop for torches.

## How it fits

An Atari has 64K of memory, and the game and its art come to over 500K. So Delve! uses the extended memory of a 130XE or a 1 MB upgrade, switching it in 16K at a time:

- **The game** is split into parts (town, exploring, fights, the level builder, the map) that take turns in the same spot in memory.
- **Monster portraits** were converted from the board's art to the Atari's 16-shade mode and kept in the banks, so a monster appears the moment you meet it.
- **On a 130XE** the portraits come straight off the disk instead.

## Two ways to load it

- **delve.atr** boots from an SD-card drive or disk emulator and **saves your hero** on the disk.
- **delve.xex** is a single program for .xex menus. It fills the extra memory while it loads, but can't save.

All the keys are in the README in the zip. Have fun, and bank often.

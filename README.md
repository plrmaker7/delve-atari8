# Delve! — Atari 8-bit

A solo old-school dungeon crawl for **Atari 8-bit computers** (Atari XL/XE, 130XE or
better). Pick a hero, go down, fight what you find, carry the treasure back to town and
spend it getting stronger. Then go deeper. Ten levels, over 100 monsters with their own
portraits, and an ancient red dragon waiting on level 10.

This repository is the native Atari 8-bit port: 6502 machine code built with
[cc65](https://cc65.github.io/), running on real Atari hardware (or an emulator like
[atari800](https://atari800.github.io/) or Altirra) — not an interpreter, not a
browser build.

## Download

Get the latest build from the [v1.0.0 release](https://github.com/plrmaker7/delve-atari8/releases/tag/v1.0.0):

- **[delve.atr](https://github.com/plrmaker7/delve-atari8/releases/download/v1.0.0/delve.atr)** — bootable disk image (saves your hero)
- **[delve.xex](https://github.com/plrmaker7/delve-atari8/releases/download/v1.0.0/delve.xex)** — single-file program (no saving)
- **[manual.pdf](https://github.com/plrmaker7/delve-atari8/releases/download/v1.0.0/manual.pdf)** — the printable player's manual (also on the web as [manual.html](itch/manual.html))

See [Which file?](#which-file) below for the difference, and [What you need](#what-you-need) for memory/emulator requirements.

### Play on PC

No real Atari or separate emulator needed — these bundle [Atari800](https://atari800.github.io/)
(or [Colleen](https://play.google.com/store/apps/details?id=cz.pstehlik.colleen) is the Android
equivalent, see below) preconfigured to boot straight into Delve!:

- **[Windows](https://github.com/plrmaker7/delve-atari8/releases/download/v1.0.0/delve-pc-windows.zip)** — unzip, double-click "Play Delve!.bat"
- **[Linux](https://github.com/plrmaker7/delve-atari8/releases/download/v1.0.0/delve-pc-linux.zip)** — unzip, run `./play-delve.sh` (AppImage, needs FUSE)
- **[Mac, Apple Silicon](https://github.com/plrmaker7/delve-atari8/releases/download/v1.0.0/delve-pc-mac-applesilicon.zip)** — unzip, double-click "Delve!.app". Unsigned, so macOS will likely refuse it the first time; run `xattr -cr "Delve!.app"` in Terminal to clear that (see the package's README.txt)
- **Android** — install [Colleen](https://play.google.com/store/apps/details?id=cz.pstehlik.colleen) from the Play Store, then open `delve.atr` from within it

## Screenshots

<table>
<tr>
<td><img src="itch/screenshots/01-title.png" width="320" alt="Title screen"></td>
<td><img src="itch/screenshots/08-town.png" width="320" alt="The town"></td>
</tr>
<tr>
<td><img src="itch/screenshots/02-two-foes.png" width="320" alt="Two groups of foes at once"></td>
<td><img src="itch/screenshots/03-fight.png" width="320" alt="A fight well underway"></td>
</tr>
<tr>
<td><img src="itch/screenshots/04-fountain.png" width="320" alt="A room with a fountain"></td>
<td><img src="itch/screenshots/05-stairs.png" width="320" alt="Stairs down"></td>
</tr>
<tr>
<td><img src="itch/screenshots/06-shrine.png" width="320" alt="A shrine room"></td>
<td><img src="itch/screenshots/07-map.png" width="320" alt="The dungeon map"></td>
</tr>
</table>

A full player's manual, Ultima-style, is in [itch/manual.html](itch/manual.html)
([PDF](itch/manual.pdf)).

## What you need

- An Atari XL or XE with extended memory: at least a 130XE (128K). With 256K or more
  the pictures stay in memory instead of coming off the disk; 1 MB holds all of them.
- A disk drive emulator or SD-card device (SIO2SD, SDrive-MAX, FujiNet, SIO2PC/
  RespeQt, an Ultimate 1MB/U1MB loader...), or an emulator (Altirra, atari800).
  The disk image is bigger than a floppy, so it won't fit on a real 5.25" disk.
- No BASIC, DOS or joystick needed.

## Which file?

- **`delve.atr`** — A bootable disk image (713 KB). Mount it as drive 1 and switch on.
  Saves your hero: keep the image writable (not write-protected). Works on 128K
  machines too (pictures are read from the disk as needed).
- **`delve.xex`** — The same game as a single program (663 KB) for menus that load
  `.xex` files. No saving: the hero lasts until you switch off. Needs 256K for the
  dungeon pictures and 1 MB for every full-size portrait; with less, some are left
  blank. Load it from a loader, not DOS.

Emulators: set the machine to an XL/XE with 1088K (or a 130XE) and boot `delve.atr`,
or run `delve.xex`. For atari800: `atari800 -1088xe -no-kbdjoy1 delve.atr`. If W, S or
D seem to do nothing, your emulator is using them as a joystick: turn off its keyboard
joystick (atari800: `-no-kbdjoy0 -no-kbdjoy1`).

## Building

```
make delve.atr   # disk image
make xex         # .xex program
make run         # build and boot in atari800 as a 1088XE
```

Needs [cc65](https://cc65.github.io/) (`brew install cc65`) and, for `make run`,
[atari800](https://atari800.github.io/).

## How to play

Every command is a key: the letter in front of the bracket, e.g. D)elve = press D.

In the dungeon everything is on one screen: your hero and what you face (a monster, or
the room itself) at the top, the adventure log on the left, a map of the rooms around
you on the right (your room is hatched, `?` marks a way you haven't been), and the keys
you can press at the bottom. A room's picture always looks north, like the map: its
doorways are on the back wall (N), the left (W), the right (E) and at your feet (S).

| Screen | Keys |
| --- | --- |
| Title | `1`-`4` pick a hero (Fighter, Cleric, Thief, Mage). `C` continues a saved hero. |
| Town | `D` go down (start on any level you've reached: `+`/`-` change it) · `T` Temple: potions of Healing (100 gp) and Extra Healing (300 gp) · `S` Supplies: torches, 6 for 1 gp · `E` Enchanter: weapon or armour to +1/+2/+3 · `R` Rules: wandering monsters and torches, on or off · `H` your hero's portrait · `Q` retire the hero · `X`/`Esc` leaves Temple, Supplies, Enchanter and Rules. |
| Dungeon | `N`/`E`/`S`/`W` walk through a door · `M` the map · `H` your hero · `R` rest a turn (1d3 hp) · `P` drink a potion · `C` Cure (Clerics) · `U` climb up to town (entrance) · `D` down the stairs (when you find them) · A locked door: walk into it to pick or force it. |
| Fights | `A` attack · `T` switch target (two groups) · `O` shoot or throw (round 1) · `P` potion · `R` run (they get a parting blow) · Clerics: `C`ure `B`less `S`erious `U`Turn undead · Mages: `S`leep `M`issile `W`eb `I`mages `F`ireball `L`ightning |

Gold you carry home is banked and counts as experience: that's how you level up. Fall
in the dungeon and you lose your hero for good. Slay the ancient red dragon in its lair
on level 10 to become a Champion.

### Tips

- Bank often. A full purse is one bad fight from being lost.
- Buy a potion before going deep.
- Mages: Sleep wins most early fights. Fireball wins most later ones.
- Some monsters can only be hurt by magic weapons (marked `*`). Visit the Enchanter.
- Trolls and vampires regenerate. Finish them fast.
- With the torches rule on, each torch burns 6 turns. Without one you fight at -4.

## Credits

Game rules and monster statistics are Open Game Content, used under the Open Game
License v1.0a (see `LICENSE-OGL.txt`). Monster portraits and the title picture were
made with the help of generative AI.

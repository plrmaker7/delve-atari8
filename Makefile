# Delve! for Atari 8-bit. Needs cc65 (brew install cc65) and, for `make run`, atari800.
# The Homebrew tools are named in full: ~/tools/fastbasic has its own ca65/ld65.
CC65 ?= /opt/homebrew/bin
CL65 = PATH=$(CC65):$$PATH $(CC65)/cl65

# make       -> delve.atr: a bootable disk image (an SD-card drive; it's bigger than a floppy)
# make run   -> boots it in atari800 as a 1088XE (64 KB + 1 MB extended)
# make xex   -> delve.xex: the same game as one executable (no saving); fills the banks as it loads
# make runxex -> runs delve.xex in atari800
# make itch  -> delve-atari8.zip for itch.io (both images, README, licence; empty save)

RESIDENT = xmem.s sound.s disk.s pmgnum.s main.c gfx.c
OVERLAYS = town.c dungeon.c level.c map.c combat.c
# explore.c calls across overlays, so its locals must stay on the (resident) stack: no -Cl
EXPLORE = explore.o

delve.atr: bootload.bin prog.xex gen/portraits.bin gen/panels.bin gen/descs.bin mkatr.py
	python3 -I mkatr.py bootload.bin prog.xex gen $@

prog.xex: $(RESIDENT) $(OVERLAYS) $(EXPLORE) detect.inc delve.h delve.cfg gen/gen_tables.h
	$(CL65) -t atari -C delve.cfg -O -Cl -m delve.map -o $@ $(RESIDENT) $(OVERLAYS) $(EXPLORE)

explore.o: explore.c delve.h gen/gen_tables.h
	$(CL65) -t atari -O -c -o $@ explore.c

gen/portraits.bin gen/panels.bin gen/descs.bin gen/gen_tables.h: mkassets.py rooms.py ../firmware/src/delve_monsters.cpp ../firmware/src/delve_rules.cpp
	python3 -I mkassets.py .. gen

xex: delve.xex

delve.xex: xexstub.bin prog.xex gen/portraits.bin gen/panels.bin gen/descs.bin mkxex.py delve.cfg
	python3 -I mkxex.py xexstub.bin prog.xex gen $@

xexstub.bin: xexstub.s xexstub.cfg detect.inc
	$(CL65) -t none -C xexstub.cfg -o $@ xexstub.s

bootload.bin: bootload.s bootload.cfg
	$(CL65) -t none -C bootload.cfg -o $@ bootload.s

# -no-kbdjoy1: an atari800 config may map W/A/S/D to a keyboard joystick, which would
# swallow the game's D(elve), A(ttack), S and W keys
run: delve.atr
	atari800 -1088xe -sound -no-kbdjoy1 $(CURDIR)/delve.atr

itch: delve-atari8.zip

delve-atari8.zip: delve.atr delve.xex mkitch.py itch/README.txt itch/itch-atari.md itch/devlog-atari.md itch/devlog-atari-2.md ../LICENSE-OGL.txt
	python3 -I mkitch.py delve.atr delve.xex $@

runxex: delve.xex
	atari800 -1088xe -sound -no-kbdjoy1 -run $(CURDIR)/delve.xex

clean:
	rm -rf delve-atari8.zip delve.xex xexstub.bin prog.xex prog.xex.? delve.map delve.atr bootload.bin gen *.o

.PHONY: run runxex xex itch clean

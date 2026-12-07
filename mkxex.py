#!/usr/bin/env python3
"""Builds delve.xex: the whole game as one Atari executable, for SD-card loaders.

The XEX fills the extended banks as it loads: xexstub.bin (at $9000) runs first and
finds the banks, then for each bank an INITAD call to the stub switches it in and the
assets that main.c packs there load at $4000 + offset. Last come the directory at $9700
("DLVX" + each part's size in sectors, which tells the game it's all in memory already),
the low-memory code (prog.xex.6) parked in the overlay region for main.c to copy down to
$0800, and prog.xex itself. The packing must match load_assets() and caches_init() in
main.c: parts in disk order, a part never split across banks; then the descriptions
(DESC_PER_BANK to a bank - this must come right after the parts and before the panels, the
same order main.c's load_assets() reserves banks in); then the dungeon panels, eleven to a
bank; then the portraits, four to a bank.

usage: mkxex.py <xexstub.bin> <prog.xex> <gen dir> <out.xex>
"""
import re, struct, sys

stub_p, xex_p, gen, out = sys.argv[1:5]
STUB, SETUP, NEXT, RESTORE, DIRADDR = 0x9000, 0x9000, 0x9003, 0x9006, 0x9700
PORT, PANEL, DESC = 3840, 1408, 512
OVL = int(re.search(r'__OVL_START__:\s*type = export, value = \$([0-9A-Fa-f]+)', open('delve.cfg').read()).group(1), 16)

def seg(addr, data):
    return struct.pack('<HH', addr, addr + len(data) - 1) + data

def init(addr):
    return seg(0x02E2, struct.pack('<H', addr))

stub = open(stub_p, 'rb').read()
assert STUB + len(stub) <= DIRADDR, 'xexstub.bin runs into the directory'
prog = open(xex_p, 'rb').read()
assert prog[:2] == b'\xff\xff'
parts = [open(xex_p + '.%d' % i, 'rb').read() for i in (1, 2, 3, 4, 5)]
for name in ('monsters.bin', 'title.bin'):
    parts.append(open('%s/%s' % (gen, name), 'rb').read())
descs = open('%s/descs.bin' % gen, 'rb').read()
assert len(descs) % DESC == 0
portraits = open('%s/portraits.bin' % gen, 'rb').read()
assert len(portraits) % PORT == 0
panels = open('%s/panels.bin' % gen, 'rb').read()
assert len(panels) % PANEL == 0
low = open(xex_p + '.6', 'rb').read()

banks = [[]]            # per bank: (offset, data)
used = 0
for p in parts:
    p = p.ljust((len(p) + 127) // 128 * 128, b'\0')
    if used + len(p) > 0x4000:
        banks.append([])
        used = 0
    banks[-1].append((used, p))
    used += len(p)
nd = len(descs) // DESC
per_desc = 0x4000 // DESC
for i in range(0, nd, per_desc):
    banks.append([(k * DESC, descs[(i + k) * DESC:(i + k + 1) * DESC]) for k in range(per_desc) if i + k < nd])
np = len(panels) // PANEL
for i in range(0, np, 11):
    banks.append([(k * PANEL, panels[(i + k) * PANEL:(i + k + 1) * PANEL]) for k in range(11) if i + k < np])
for i in range(0, len(portraits) // PORT, 4):
    banks.append([(k * PORT, portraits[(i + k) * PORT:(i + k + 1) * PORT])
                  for k in range(4) if i + k < len(portraits) // PORT])

x = b'\xff\xff' + seg(STUB, stub) + init(SETUP)
for b in banks:
    x += init(NEXT)
    for off, data in b:
        x += seg(0x4000 + off, data)
x += init(RESTORE)
counts = [len(p.ljust((len(p) + 127) // 128 * 128, b'\0')) // 128 for p in parts]
counts.insert(6, len(descs) // 128)   # A_DESC sits between monsters (5) and title (7)
counts += [len(portraits) // 128, (len(low) + 127) // 128, len(panels) // 128]
x += seg(DIRADDR, b'DLVX' + b''.join(struct.pack('<H', n) for n in counts))
x += seg(OVL, low)
x += prog[2:]
open(out, 'wb').write(x)
print('%s: %d KB, %d banks (%d KB of extended memory)' % (out, len(x) // 1024, len(banks), len(banks) * 16))

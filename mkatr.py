#!/usr/bin/env python3
"""Builds the bootable ATR (128-byte sectors, no DOS):

  sectors 1-3     the boot loader (bootload.bin), which loads the XEX that follows
  sectors 4-508   prog.xex, the resident program
  sector 509      the seen-monsters bitmap (written by the game; kept when rebuilt)
  sector 510      the top-heroes table (written by the game; kept when the image is rebuilt)
  sector 511      the saved hero (written by the game; kept when the image is rebuilt)
  sector 512      a directory: 11 entries of (first sector, sector count), 16-bit little-endian
  513 on          the overlays (prog.xex.1-5), monsters.bin, descs.bin, title.bin,
                  portraits.bin, the low-memory code (prog.xex.6), panels.bin, each starting
                  on a sector; descriptions are 4 sectors each (512 bytes), portraits 30
                  (3840 bytes), panels 11 (1408 bytes)

usage: mkatr.py <bootload.bin> <prog.xex> <gen dir> <out.atr>
"""
import struct, sys

boot_p, xex_p, gen, out = sys.argv[1:5]
DIR = 512
boot = bytearray(open(boot_p, 'rb').read())
xex = open(xex_p, 'rb').read()
assert len(boot) == 384, len(boot)
assert 3 + (len(xex) + 127) // 128 < DIR - 3, 'prog.xex is too big to fit before sector %d' % (DIR - 2)
boot[9:12] = struct.pack('<I', len(xex))[:3]
disk = bytearray(bytes(boot) + xex)
disk = disk.ljust(DIR * 128, b'\0')          # sector n is at (n - 1) * 128
parts = [open(xex_p + '.%d' % i, 'rb').read() for i in (1, 2, 3, 4, 5)]
for name in ('monsters.bin', 'descs.bin', 'title.bin', 'portraits.bin'):
    parts.append(open('%s/%s' % (gen, name), 'rb').read())
parts.append(open(xex_p + '.6', 'rb').read())
parts.append(open('%s/panels.bin' % gen, 'rb').read())
STREAMED = (6, 8, 10)   # descs, portraits, panels: read one entry at a time, never a whole bank
entries, sector, data = [], DIR + 1, b''
for i, p in enumerate(parts):
    n = (len(p) + 127) // 128
    assert n * 128 <= 16384 or i in STREAMED, 'a part is over 16 KB (one bank)'
    entries.append((sector, n))
    data += p.ljust(n * 128, b'\0')
    sector += n
directory = b''.join(struct.pack('<HH', s, n) for s, n in entries).ljust(128, b'\0')
disk = disk[:(DIR - 1) * 128] + directory + data
# Keep the seen-monsters bitmap (sector 509), the top-heroes table (510) and the saved hero
# (511) from the image being replaced, so a rebuild doesn't lose them; the game checks each
# one's version and ignores one it doesn't understand.
try:
    old = open(out, 'rb').read()
    disk[(DIR - 4) * 128:(DIR - 1) * 128] = old[16 + (DIR - 4) * 128:16 + (DIR - 1) * 128]
except (OSError, ValueError):
    pass
sectors = len(disk) // 128
para = len(disk) // 16
header = struct.pack('<HHHB', 0x0296, para & 0xFFFF, 128, para >> 16).ljust(16, b'\0')
open(out, 'wb').write(header + bytes(disk))
names = ('town', 'explore', 'combat', 'level', 'map', 'monsters', 'descs', 'title', 'portraits', 'low', 'panels')
print('%s: %d sectors (%d KB); %s' % (out, sectors, len(disk) // 1024,
      ', '.join('%s %d' % (nm, len(p)) for nm, p in zip(names, parts))))

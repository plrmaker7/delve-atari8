#!/usr/bin/env python3
"""Draft layouts for a combined Atari game screen, drawn under the hardware's rules.

ANTIC picks one display mode per scanline, so the screen is built from horizontal bands;
anything side by side within a band shares that band's mode and colours (a display-list
interrupt can change colours between bands). The bands used here:

  mode 9   GTIA, 80 x n, 16 shades of one hue (the game's portraits and title)
  mode E   160 x n, 4 colours (the game's map)
  mode F   320 x n, 1 hue in 2 shades (hi-res: crisp text drawn as graphics, line maps)
  mode 2   40-column text, 8 scanlines a row (the game's text screens)

Uses the game's real assets: portraits and title art from gen/, the Atari font and a map
from emulator memory dumps. usage: mockup.py <memory dump with the map> <out dir>
"""
import colorsys, os, struct, sys, zlib

dump_p, out = sys.argv[1], sys.argv[2]
HERE = os.path.dirname(os.path.abspath(__file__))
GEN = os.path.join(HERE, '..', 'gen')
mem = open(dump_p, 'rb').read()
FONT = mem[0xE000:0xE400]
PORT = open(os.path.join(GEN, 'portraits.bin'), 'rb').read()
TITLE = open(os.path.join(GEN, 'title.bin'), 'rb').read()

# --- palette (approximate NTSC) ------------------------------------------------------------
ANG = [0, 45, 32, 18, 355, 320, 285, 250, 228, 205, 188, 170, 135, 95, 70, 50]
def rgb(c):
    hue, lum = c >> 4, (c & 15) >> 1
    l = 0.13 + lum / 7 * 0.80
    if hue == 0:
        v = int(l * 255); return (v, v, v)
    r, g, b = colorsys.hls_to_rgb(ANG[hue] / 360, l, 0.55 if 0.1 < l < 0.9 else 0.4)
    return (int(r * 255), int(g * 255), int(b * 255))

# --- assets ---------------------------------------------------------------------------------
def nibbles(data, w, h):
    px = []
    for y in range(h):
        row = []
        for x in range(w // 2):
            b = data[y * (w // 2) + x]
            row += [b >> 4, b & 15]
        px.append(row)
    return px

def portrait(i):
    return nibbles(PORT[i * 3840:(i + 1) * 3840], 48, 160)

title = nibbles(TITLE, 80, 136)

import subprocess, tempfile
def jpg(name, w, h, hires_per_px):
    """a monster's source picture (sdcard/portraits) converted at panel size, as the real
    asset builder would: w x h pixels, each hires_per_px hi-res pixels wide; shades 0-15"""
    src = os.path.join(HERE, '..', '..', 'sdcard', 'portraits', name + '.jpg')
    pw, ph = w * hires_per_px, h
    side = max(pw, ph)
    with tempfile.TemporaryDirectory() as t:
        bmp = os.path.join(t, 'p.bmp')
        subprocess.run(['sips', '-s', 'format', 'bmp', '-z', str(side), str(side), src, '--out', bmp],
                       check=True, capture_output=True)
        d = open(bmp, 'rb').read()
    off, = struct.unpack_from('<I', d, 10)
    bw, bh, _, bpp = struct.unpack_from('<iiHH', d, 18)
    step, row = bpp // 8, (bw * (bpp // 8) + 3) & ~3
    def lum(x, y):
        sy = abs(bh) - 1 - y if bh > 0 else y
        i = off + sy * row + x * step
        return 0.299 * d[i + 2] + 0.587 * d[i + 1] + 0.114 * d[i]
    ox, oy = (side - pw) // 2, (side - ph) // 2      # crop the square to the panel's shape
    vals = [[sum(lum(ox + x * hires_per_px + k, oy + y) for k in range(hires_per_px)) / hires_per_px
             for x in range(w)] for y in range(h)]
    flat = sorted(v for r in vals for v in r)
    lo, hi = flat[len(flat) // 50], flat[-len(flat) // 50 - 1]
    return [[max(0, min(15, round(max(0.0, min(1.0, (v - lo) / max(1, hi - lo))) ** 0.85 * 15))) for v in r] for r in vals]

def scale(img, w, h):
    """area-averaged resize of a shade image"""
    sh, sw = len(img), len(img[0])
    out_ = []
    for y in range(h):
        y0, y1 = y * sh / h, (y + 1) * sh / h
        row = []
        for x in range(w):
            x0, x1 = x * sw / w, (x + 1) * sw / w
            tot = n = 0
            for yy in range(int(y0), max(int(y0) + 1, int(y1 + 0.999))):
                for xx in range(int(x0), max(int(x0) + 1, int(x1 + 0.999))):
                    tot += img[min(yy, sh - 1)][min(xx, sw - 1)]; n += 1
            row.append(round(tot / n))
        out_.append(row)
    return out_

def fit(img, w, h, bg=0):
    """scale to fit inside w x h keeping the picture's shape (a mode 9 pixel is 4 hi-res
    pixels wide), centred on bg"""
    sh, sw = len(img), len(img[0])
    if sw * h >= w * sh:
        nw, nh = w, max(1, round(sh * w / sw))
    else:
        nw, nh = max(1, round(sw * h / sh)), h
    s_ = scale(img, nw, nh)
    px, py = (w - nw) // 2, (h - nh) // 2
    canvas = [[bg] * w for _ in range(h)]
    for y in range(nh):
        canvas[py + y][px:px + nw] = s_[y]
    return canvas

def wrap(text, width):
    out_, line = [], ''
    for word in text.split(' '):
        if line and len(line) + 1 + len(word) > width:
            out_.append(line); line = word
        else:
            line = (line + ' ' + word).strip()
    if line: out_.append(line)
    return out_

def crop(img, x, y, w, h):
    return [r[x:x + w] for r in img[y:y + h]]

# the explored map (mode E: 0 rock, 1 floor, 2 walls, 3 the room you're in), as the game drew it
def map_line(y):
    a = 0x99C0 + y * 40 if y < 40 else 0xA000 + (y - 40) * 40 if y < 142 else 0xB000 + (y - 142) * 40
    return [(b >> (6 - 2 * k)) & 3 for b in mem[a:a + 40] for k in range(4)]
MAP = [map_line(y) for y in range(168)]
ys = [y for y in range(168) if any(MAP[y])]
xs = [x for x in range(160) if any(MAP[y][x] for y in range(168))]
MAP = [r[min(xs) - 2:max(xs) + 3] for r in MAP[min(ys) - 2:max(ys) + 3]]

# --- the screen: rows of 320 hi-res pixels ----------------------------------------------------
class Screen:
    def __init__(self):
        self.rows = []
    def band(self, h, bg):
        start = len(self.rows)
        self.rows += [[rgb(bg)] * 320 for _ in range(h)]
        return start
    def put9(self, top, x80, img, hue):          # mode 9: 4 hi-res pixels a pixel
        for y, r in enumerate(img):
            for x, v in enumerate(r):
                for k in range(4):
                    self.rows[top + y][(x80 + x) * 4 + k] = rgb(hue | v)
    def putE(self, top, x160, img, cols):        # mode E: 2 hi-res pixels a pixel
        for y, r in enumerate(img):
            for x, v in enumerate(r):
                for k in range(2):
                    self.rows[top + y][(x160 + x) * 2 + k] = rgb(cols[v])
    def putF(self, top, x, bits, on, off):       # mode F: bits[y][x] 0/1
        for y, r in enumerate(bits):
            for xx, v in enumerate(r):
                self.rows[top + y][x + xx] = rgb(on if v else off)
    def text(self, top, col, s, fg, bg, inverse=False):   # mode 2 or text drawn in mode F
        for i, ch in enumerate(s):
            c = ord(ch)
            code = c + 64 if c < 32 else c - 32 if c < 96 else c
            for sl in range(8):
                bits = FONT[code * 8 + sl]
                if inverse: bits ^= 0xFF
                for b in range(8):
                    self.rows[top + sl][(col + i) * 8 + b] = rgb(fg if bits >> (7 - b) & 1 else bg)
    def rule(self, y, c):
        self.rows[y] = [rgb(c)] * 320
    def save(self, path):
        h = len(self.rows)
        assert h <= 192, (path, h)
        raw = b''.join((b'\0' + b''.join(bytes(p) * 2 for p in r)) * 2 for r in self.rows)
        def chunk(t, d):
            return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
        open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 640, h * 2, 8, 2, 0, 0, 0))
                               + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))
        print('%s: %d scanlines' % (os.path.basename(path), h))

# map helpers
def map_bits(w, h):
    """the map as hi-res line art: room and passage outlines, dotted floor, the current
    room hatched"""
    mh, mw = len(MAP), len(MAP[0])
    k = min(w / mw, h / mh)
    ox, oy = (w - mw * k) / 2, (h - mh * k) / 2
    def v(x, y):
        mx, my = int((x - ox) / k), int((y - oy) / k)
        return MAP[my][mx] if 0 <= mx < mw and 0 <= my < mh and x >= ox and y >= oy else 0
    floor = lambda x, y: v(x, y) in (1, 3)
    bits = [[0] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            if not floor(x, y): continue
            edge = not all(floor(x + dx, y + dy) for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))
            if edge: bits[y][x] = 1
            elif v(x, y) == 3: bits[y][x] = (x + y) % 2
            else: bits[y][x] = 1 if x % 4 == 0 and y % 4 == 0 else 0
    return bits

def map_shades(w, h):
    """the map in one hue's shades (mode 9): rock dark, floor light, current room mid"""
    shade = {0: 1, 1: 13, 2: 4, 3: 9}
    return scale([[shade[v] for v in r] for r in MAP], w, h)

def mapE(w, h):
    mh, mw = len(MAP), len(MAP[0])
    return [[MAP[y * mh // h][x * mw // w] for x in range(w)] for y in range(h)]

def dither4(img):
    """16 shades -> 4 colours, error diffusion (mode E portraits)"""
    h, w = len(img), len(img[0])
    f = [[v * 3 / 15 for v in r] for r in img]
    out_ = [[0] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            q = max(0, min(3, round(f[y][x])))
            out_[y][x] = q
            e = f[y][x] - q
            for dx, dy, wt in ((1, 0, 7), (-1, 1, 3), (0, 1, 5), (1, 1, 1)):
                if 0 <= x + dx < w and y + dy < h:
                    f[y + dy][x + dx] += e * wt / 16
    return out_

def mapE(w, h):
    mh, mw = len(MAP), len(MAP[0])
    k = min(w / mw, h / mh)
    ox, oy = (w - mw * k) / 2, (h - mh * k) / 2
    return [[MAP[int((y - oy) / k)][int((x - ox) / k)] if 0 <= int((x - ox) / k) < mw and 0 <= int((y - oy) / k) < mh and x >= ox and y >= oy else 0
             for x in range(w)] for y in range(h)]

def bust(i):
    """head and shoulders: the top 60% of a portrait"""
    return portrait(i)[:96]

HERO, ORC, GOBLIN = 0, 13, 6
LOG_FIGHT = ['-- Round 2', 'Initiative: you 6, they 1', 'You strike at the Orc:',
             '18 vs 13, a hit (6).', 'The Orc falls!', 'A Goblin hits for 3.',
             'The other Goblin misses.']

LOG_ROOM = 'Room 3. Something moves in the dark ahead. An Orc and 2 Goblins!'
LOG_FIGHT = ['-- Round 2', 'You strike at the Orc: 18 vs 13, a hit (6). The Orc falls!',
             'A Goblin hits for 3.', 'The other Goblin misses.']
LOG_EXPLORE = ['Room 3 of 12. An empty chamber, dust thick on the floor.', 'Doors: N(1) E S',
               'Treasure: 120 gp.', 'You take it (120 gp carried).']
PROMPT_FIGHT = ' A)ttack T)arget O)Shoot P)otion R)un'
PROMPT_EXPLORE = ' Go N E S  M)ap  T)ake  R)est  U)p'
NAVY, GOLD = 0x90, 0x10

def log_lines(entries, width):
    rows = []
    for e in entries: rows += wrap(e, width)
    return rows

def gutter9(s, top, h, x80):
    for y in range(top, top + h):
        for k in range(4): s.rows[y][x80 * 4 + k] = rgb(0x00)

def text_and_map(s, h, entries, cols, mapw):
    """a mode F band: the log on the left (drawn as hi-res graphics), the map on the right"""
    lo = s.band(h, NAVY)
    rows = log_lines(entries, cols - 1)[-(h // 8):]
    for i, l in enumerate(rows):
        s.text(lo + i * 8, 0, ' ' + l, 0x0C, NAVY)
    s.putF(lo, 320 - mapw, map_bits(mapw - 4, h - 4), 0x0E, 0x92)
    for y in range(lo, lo + h):
        s.rows[y][320 - mapw - 2] = rgb(0x0A)
    return lo

def status(s, line):
    st = s.band(8, NAVY)
    assert len(line) <= 40, line
    s.text(st, 0, line.ljust(40), 0x0E, 0x94)

# A: four quadrants: hero | encounter over log | map ------------------------------------------
def option_a(explore):
    s = Screen()
    top = s.band(104, 0x00)
    s.put9(top, 3, fit(portrait(HERO), 34, 104), GOLD)
    if explore:   # the room's own picture (here: part of the title art as a stand-in)
        s.put9(top, 43, scale(crop(title, 14, 8, 48, 120), 34, 104), GOLD)
    else:
        s.put9(top, 43, jpg('orc', 34, 104, 4), GOLD)
    status(s, ' Brannoc L1  HP 10/16  AC 15  Pot 1+0')
    text_and_map(s, 72, LOG_EXPLORE if explore else [LOG_ROOM] + LOG_FIGHT, 26, 112)
    status(s, PROMPT_EXPLORE if explore else PROMPT_FIGHT)
    return s

# B: a strip of three pictures (hero and both groups), bigger map --------------------------------
def option_b():
    s = Screen()
    top = s.band(80, 0x00)
    s.put9(top, 2, fit(portrait(HERO), 24, 80), GOLD)
    s.put9(top, 28, jpg('orc', 24, 80, 4), GOLD)
    s.put9(top, 54, jpg('goblin', 24, 80, 4), GOLD)
    s.put9(top, 2 + 3 * 26 - 2, [[0] * 2] * 80, GOLD)
    status(s, ' Brannoc HP 10/16   Orc 0   Goblins 4 6')
    text_and_map(s, 96, [LOG_ROOM] + LOG_FIGHT, 24, 128)
    status(s, PROMPT_FIGHT)
    return s

# C: a colour picture band (mode E: portraits share the map's 4 colours) ----------------------
def option_c():
    s = Screen()
    COLS = [0x00, 0x14, 0x1A, 0x1E]       # black, brown, gold, cream
    top = s.band(104, 0x00)
    dbl = lambda img: [[v for v in r for _ in (0, 1)] for r in img]   # mode 9 shape -> mode E
    s.putE(top, 1, dither4(jpg('orc', 50, 104, 2)), COLS)
    wide = [[v for v in r for _ in (0, 1)] for r in portrait(HERO)]       # 96 x 160 in mode E pixels
    s.putE(top, 53, dither4(fit(scale(wide, 96, 160), 50, 104)), COLS)
    remap = {0: 0, 1: 3, 2: 1, 3: 2}      # rock black, floor cream, walls brown, you gold
    s.putE(top, 104, [[remap[v] for v in r] for r in mapE(56, 104)], COLS)
    t = s.band(80, NAVY)
    rows = log_lines([LOG_ROOM] + LOG_FIGHT, 38)
    for i, l in enumerate(rows[-10:]):
        s.text(t + i * 8, 0, ' ' + l, 0x0C, NAVY)
    status(s, PROMPT_FIGHT)
    return s

# D: big encounter, hero bust beside it, log and map below -------------------------------------
def option_d():
    s = Screen()
    top = s.band(120, 0x00)
    s.put9(top, 1, jpg('orc', 30, 120, 4), GOLD)
    s.put9(top, 32, jpg('goblin', 30, 120, 4), GOLD)
    s.put9(top, 63, scale(crop(portrait(HERO), 17, 4, 16, 120), 16, 120), GOLD)
    status(s, ' Brannoc L1  HP 10/16  AC 15  Pot 1+0')
    text_and_map(s, 56, [LOG_ROOM] + LOG_FIGHT, 27, 104)
    status(s, PROMPT_FIGHT)
    return s

os.makedirs(out, exist_ok=True)
option_a(False).save(os.path.join(out, 'A1-quadrants-fight.png'))
option_a(True).save(os.path.join(out, 'A2-quadrants-explore.png'))
option_b().save(os.path.join(out, 'B-picture-strip.png'))
option_c().save(os.path.join(out, 'C-colour-top.png'))
option_d().save(os.path.join(out, 'D-big-scene.png'))

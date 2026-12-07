#!/usr/bin/env python3
"""Builds the Atari game's data from the board's sources (no third-party packages):

  monsters.bin   64-byte records, one per MONSTERS[] entry of delve_monsters.cpp, with the
                 attack lines and specials already parsed (the board does this at run time
                 in delve_combat.cpp read_foe(); the same rules are applied here)
  descs.bin      DESC_WIDTH-byte strings, one per MONSTERS[] entry: its attack line plus its
                 "special" column verbatim (word-truncated), for the monster gallery —
                 DESC_WIDTH must match town.c's DESC_WIDTH
  portraits.bin  110 portraits, 48x160 GTIA mode 9 (3840 bytes each): the 4 heroes
                 (delve_portraits.cpp), the monsters with a picture on the SD card, and the
                 six dragon colours
  title.bin      the title painting, 80x136 mode 9 (5440 bytes)
  panels.bin     the dungeon screen's pictures, 32x88 mode 9 (1408 bytes each): the same
                 110 portraits cropped to a panel, then the room scenes (rooms.py)
  gen_tables.h   hero tables, Cleric turning, Thief trap skill, encounter and pick tables

usage: mkassets.py <repo root> <out dir> [preview dir]
"""
import os, re, struct, subprocess, sys, tempfile, zlib
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'bestiary.py')).read())

ROOT, OUT = sys.argv[1], sys.argv[2]
PREV = sys.argv[3] if len(sys.argv) > 3 else None
FW = os.path.join(ROOT, 'firmware/src')
PORTRAITS = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'assets/portraits')
DESC_WIDTH = 512   # must match town.c's DESC_WIDTH and main.c's DESC_PER_BANK (0x4000 / DESC_WIDTH
                   # must divide evenly: descriptions are packed N-per-bank like portraits/panels,
                   # never straddling a 16 KB bank boundary)

# --- image conversion (as before) ------------------------------------------------------------
W, H = 48, 160


def rgb565(b, i):
    v = b[i] | b[i + 1] << 8
    return (v >> 11 & 31) * 255 / 31, (v >> 5 & 63) * 255 / 63, (v & 31) * 255 / 31


def c_bytes(src, name):
    m = re.search(r'static const uint8_t %s\[\] = \{(.*?)\};' % name, src, re.S)
    return bytes(int(x, 16) for x in re.findall(r'0x([0-9a-fA-F]{2})', m.group(1)))


def hero_lum(src, name):
    b = c_bytes(src, name + '_px')
    px = []
    for i in range(0, 128 * 128 * 2, 2):
        r, g, bl = rgb565(b, i)
        px.append(0.299 * r + 0.587 * g + 0.114 * bl)
    return px, 128, 128


def jpg_lum(path, tmp, tw=128, th=128):
    bmp = os.path.join(tmp, 'p.bmp')
    subprocess.run(['sips', '-s', 'format', 'bmp', '-z', str(th), str(tw), path, '--out', bmp], check=True, capture_output=True)
    d = open(bmp, 'rb').read()
    off, = struct.unpack_from('<I', d, 10)
    w, h, _, bpp = struct.unpack_from('<iiHH', d, 18)
    step = bpp // 8
    row = (w * step + 3) & ~3
    px = []
    for y in range(abs(h)):
        sy = abs(h) - 1 - y if h > 0 else y
        base = off + sy * row
        for x in range(w):
            bl, g, r = d[base + x * step], d[base + x * step + 1], d[base + x * step + 2]
            px.append(0.299 * r + 0.587 * g + 0.114 * bl)
    return px, w, abs(h)


def rect_lum(path, tmp, x0, y0, x1, y1):
    """the luminance of path's x0:x1, y0:y1 pixel rectangle — convert() stretches it to fit
    the portrait/panel shape, same as it already does for any square photo"""
    bmp = os.path.join(tmp, 'full_' + os.path.basename(path) + '.bmp')
    subprocess.run(['sips', '-s', 'format', 'bmp', path, '--out', bmp], check=True, capture_output=True)
    d = open(bmp, 'rb').read()
    off, = struct.unpack_from('<I', d, 10)
    sw, sh, _, bpp = struct.unpack_from('<iiHH', d, 18)
    top_down = sh < 0
    sh = abs(sh)
    step = bpp // 8
    row = (sw * step + 3) & ~3
    px = []
    for y in range(y0, y1):
        sy = y if top_down else sh - 1 - y
        base = off + sy * row
        for x in range(x0, x1):
            bl, g, r = d[base + x * step], d[base + x * step + 1], d[base + x * step + 2]
            px.append(0.299 * r + 0.587 * g + 0.114 * bl)
    return px, x1 - x0, y1 - y0


def resample(px, sw, sh, tw, th):
    """plain bilinear resize, no normalisation — for building a composite before convert()"""
    out = []
    for y in range(th):
        fy = (y + 0.5) * sh / th - 0.5
        y0 = max(0, min(sh - 1, int(fy))); y1 = min(sh - 1, y0 + 1); ty = min(1, max(0, fy - y0))
        for x in range(tw):
            fx = (x + 0.5) * sw / tw - 0.5
            x0 = max(0, min(sw - 1, int(fx))); x1 = min(sw - 1, x0 + 1); tx = min(1, max(0, fx - x0))
            a = px[y0 * sw + x0] * (1 - tx) + px[y0 * sw + x1] * tx
            b = px[y1 * sw + x0] * (1 - tx) + px[y1 * sw + x1] * tx
            out.append(a * (1 - ty) + b * ty)
    return out


def convert(px, sw, sh, W=W, H=H, fade=0, gamma=0.85, levels=None):
    out = []
    for y in range(H):
        fy = (y + 0.5) * sh / H - 0.5
        y0 = max(0, min(sh - 1, int(fy))); y1 = min(sh - 1, y0 + 1); ty = min(1, max(0, fy - y0))
        for x in range(W):
            fx = (x + 0.5) * sw / W - 0.5
            x0 = max(0, min(sw - 1, int(fx))); x1 = min(sw - 1, x0 + 1); tx = min(1, max(0, fx - x0))
            a = px[y0 * sw + x0] * (1 - tx) + px[y0 * sw + x1] * tx
            b = px[y1 * sw + x0] * (1 - tx) + px[y1 * sw + x1] * tx
            out.append(a * (1 - ty) + b * ty)
    s = sorted(out)
    lo, hi = levels or (s[len(s) * 2 // 100], s[len(s) * 98 // 100])
    convert.levels = lo, hi
    v = [max(0.0, min(1.0, (p - lo) / max(1, hi - lo))) ** gamma * 15 for p in out]
    for y in range(H - fade, H):
        k = (H - y) / (fade + 1)
        for x in range(W):
            v[y * W + x] *= k
    q = []
    for y in range(H):
        for x in range(W):
            i = y * W + x
            n = max(0, min(15, int(round(v[i]))))
            e = v[i] - n
            q.append(n)
            if x + 1 < W: v[i + 1] += e * 7 / 16
            if y + 1 < H:
                if x > 0: v[i + W - 1] += e * 3 / 16
                v[i + W] += e * 5 / 16
                if x + 1 < W: v[i + W + 1] += e * 1 / 16
    return q


def pack(q):
    return bytes(q[i] << 4 | q[i + 1] for i in range(0, len(q), 2))


def png(path, q, W=W, H=H):
    rows = b''
    for y in range(H):
        rows += b'\0'
        for x in range(W):
            l = q[y * W + x] / 15
            rows += bytes((int(255 * l), int(215 * l), int(130 * l))) * 4
    ch = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', W * 4, H, 8, 2, 0, 0, 0))
                           + ch(b'IDAT', zlib.compress(rows)) + ch(b'IEND', b''))


def slug(n):
    s = ''
    for c in n.lower():
        if c.isalnum(): s += c
        elif s and not s.endswith('_'): s += '_'
    return s.rstrip('_')


# --- monsters ---------------------------------------------------------------------------------
msrc = open(os.path.join(FW, 'delve_monsters.cpp')).read()
MON = []
for m in re.finditer(r'\{ (\d+), (\d+), (\d+), "([^"]*)", "([^"]*)", (\d+), (\d+), (-?\d+), "([^"]*)", '
                     r'"((?:[^"\\]|\\.)*)", "([^"]*)", "([^"]*)", "([^"]*)", (\d+), (true|false) \}', msrc):
    g = m.groups()
    MON.append(dict(cl=int(g[0]), lo=int(g[1]), hi=int(g[2]), name=g[3], hd=g[4], dice=int(g[5]), sides=int(g[6]),
                    mod=int(g[7]), ac=g[8], attacks=g[9].replace('\\"', '"'), save=g[10], special=g[11], xp=int(g[13]),
                    dragon=g[14] == 'true'))
assert len(MON) == 103, len(MON)

EX_POISON, EX_DRAIN, EX_STONE, EX_STR, EX_NONLETHAL, EX_DRAIN2 = 1, 2, 4, 8, 16, 32
F = dict(UNDEAD=1, FEARLESS=2, MAGIC_ONLY=4, HALF_NONMAGIC=8, SLEEP_IMMUNE=16, PARALYSIS=32, BLOOD=64, HUG=128,
         BREATH=256, BERSERK=512, STONE_BREATH=1024, AVERTED=2048, PASSIVE=4096, DRAGON=8192, PLUS=16384)
POISON_NONE, POISON_LETHAL, POISON_WEAK, POISON_PLAIN = 0, 1, 2, 3
UNDEAD = ["Skeleton", "Zombie", "Ghoul", "Shadow", "Wight", "Wraith", "Mummy", "Spectre", "Vampire"]
has = lambda hay, needle: needle.lower() in hay.lower()


def parse_damage(p, hd):
    i = 0
    while i < len(p) and not p[i].isdigit(): i += 1
    if i == len(p): return None
    j = i
    while j < len(p) and p[j].isdigit(): j += 1
    first = int(p[i:j])
    if j < len(p) - 1 and p[j] == 'd' and p[j + 1].isdigit():
        k = j + 1
        while k < len(p) and p[k].isdigit(): k += 1
        n, sides = first, int(p[j + 1:k])
        q = k
        while q < len(p) and p[q] == ' ': q += 1
        mod = 0
        if q < len(p) - 1 and p[q] == '+' and p[q + 1].isdigit():
            r = q + 1
            while r < len(p) and p[r] == ' ': r += 1
            r0 = r
            while r < len(p) and p[r].isdigit(): r += 1
            mod = int(p[r0:r])
            if r < len(p) - 1 and p[r] == 'd' and p[r + 1].isdigit():  # "2d8 + 1d6 heat": average of the second die
                s2 = re.match(r'\d+', p[r + 1:]).group()
                mod = mod * (int(s2) + 1) // 2
        if has(p[k:], 'per HD'): n = max(1, hd)
        return [n, sides, mod]
    return [0, 0, first]


def parse_attacks(text, hd):
    s, start = text, 0
    while True:
        orpos = s.find(' or ', start)
        alt = s[start:] if orpos < 0 else s[start:orpos]
        if '(' in alt or orpos < 0:
            s = alt
            break
        start = orpos + 4
    s = s.replace(' and ', ',')
    out, pos = [], 0
    while pos <= len(s) and len(out) < 4:
        depth, end = 0, pos
        while end < len(s) and not (s[end] == ',' and depth == 0):
            if s[end] == '(': depth += 1
            if s[end] == ')': depth -= 1
            end += 1
        piece = s[pos:end].strip()
        pos = end + 1
        o = piece.find('(')
        if o < 0: continue
        cnt = max(1, int(re.match(r'\d+', piece).group())) if piece[:1].isdigit() else 1
        d = parse_damage(piece[o:], hd)
        if d is None: continue
        ex = 0
        if has(piece, 'non-lethal poison'): ex |= EX_NONLETHAL
        elif has(piece, 'poison'): ex |= EX_POISON
        if has(piece, 'level drain'): ex |= EX_DRAIN
        if has(piece, 'level drain x2'): ex |= EX_DRAIN2
        if has(piece, 'stone'): ex |= EX_STONE
        if has(piece, 'Str drain'): ex |= EX_STR
        out.append([cnt] + d + [ex])
    return out


tmp = tempfile.mkdtemp()
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rooms
files = set(f[:-4] for f in os.listdir(PORTRAITS))
DRAGON_COLORS = ['black', 'blue', 'green', 'red', 'white', 'gold']
portraits = []  # (name, quantized pixels)
sources = []    # (px, w, h): each portrait's source, for its panel
psrc = open(os.path.join(FW, 'delve_portraits.cpp')).read()
for h in ['fighter', 'cleric', 'thief', 'mage']:
    sources.append(hero_lum(psrc, h))
    portraits.append((h, convert(*sources[-1])))

recs = b''
desc_list = []          # unique flavor+mechanics text, in first-encountered order
desc_index = {}         # base name -> index into desc_list (variants at different power
                        # levels, e.g. "Hydra (5 heads)".."Hydra (8 heads)", share one entry)
for m in MON:
    name = m['name'].split(' (')[0]
    hd = 0 if has(m['hd'], 'hp') or not re.match(r'\d', m['hd']) else int(re.match(r'\d+', m['hd']).group())
    plus = '+' in m['hd']
    ac = int(re.search(r'\[(-?\d+)\]', m['ac']).group(1)) if '[' in m['ac'] else 10
    save = int(re.match(r'\d+', m['save']).group()) if m['save'][:1].isdigit() else 15
    atks = parse_attacks(m['attacks'], hd)
    sp, allt = m['special'], m['attacks'] + ' ' + m['special']
    fl = 0
    undead = UNDEAD.index(name) + 1 if name in UNDEAD else 0
    if undead: fl |= F['UNDEAD']
    if m['dice'] == 0 and not m['dragon']: fl |= F['PASSIVE']
    if m['dragon']: fl |= F['DRAGON']
    if plus: fl |= F['PLUS']
    if has(sp, 'aralysis'):
        fl |= F['PARALYSIS']
        if not atks: atks = [[1, 0, 0, 0, 0]]
    if has(sp, 'only by magic') or has(sp, 'only be hit by magic') or has(sp, 'Immune to non-magic'): fl |= F['MAGIC_ONLY']
    if has(sp, 'Half damage from non-magic'): fl |= F['HALF_NONMAGIC']
    if undead or has(sp, 'immune to sleep') or has(sp, 'Immunities'): fl |= F['SLEEP_IMMUNE']
    regen = 0
    if has(sp, 'egenerate'):
        r = re.search(r'egenerate[^0-9,]*(\d+)?', sp)
        regen = int(r.group(1)) if r and r.group(1) else 1
    if (has(sp, 'gaze') and (has(sp, 'stone') or has(sp, 'etrify'))) or has(sp, 'Invisible'): fl |= F['AVERTED']
    if has(sp, 'Breath turns to stone'): fl |= F['STONE_BREATH'] | F['BREATH']
    if has(sp, 'blood'): fl |= F['BLOOD']
    if has(sp, 'Hug'): fl |= F['HUG']
    if has(sp, 'Breathe fire'): fl |= F['BREATH']
    if has(sp, 'Berserk'): fl |= F['BERSERK']
    poison = POISON_NONE
    if has(allt, 'non-lethal'): poison = POISON_WEAK
    elif has(sp, 'Lethal poison') or has(sp, 'save or die') or has(sp, 'poison (save'): poison = POISON_LETHAL
    elif has(allt, 'poison'): poison = POISON_PLAIN
    if poison and not any(a[4] & (EX_POISON | EX_NONLETHAL) for a in atks):
        for a in atks: a[4] |= EX_NONLETHAL if poison == POISON_WEAK else EX_POISON
    psave = 0
    pl = sp.find('+')
    if poison and pl >= 0 and sp[pl + 1:pl + 2].isdigit() and has(sp[pl:], 'save'): psave = int(sp[pl + 1])
    mr = re.search(r'Magic resistance \((\d+)', sp)
    mres = int(mr.group(1)) if mr else 0
    surprise = 3 if has(sp, 'Surprise opponents on a 1-3') else 2
    if undead or (fl & (F['BERSERK'] | F['PASSIVE'])) or any(w in name for w in ('Ooze', 'Jelly', 'Cube', 'Piercer', 'Shrieker', 'Lemure', 'Manes')):
        fl |= F['FEARLESS']
    pidx = 255
    if slug(m['name']) in files:
        pidx = len(portraits)
        sources.append(jpg_lum(os.path.join(PORTRAITS, slug(m['name']) + '.jpg'), tmp))
        portraits.append((m['name'], convert(*sources[-1])))
    a = b''
    for k in range(4):
        c, n, s, mo, ex = atks[k] if k < len(atks) else (0, 0, 0, 0, 0)
        a += struct.pack('<BBBbB', c, n, s, mo, ex)
    if name not in desc_index:
        desc = (BESTIARY.get(name, '') + ' ' + m['attacks'] + ('. ' + sp if sp else '.')).strip()
        if len(desc) > DESC_WIDTH - 1:
            cut = desc.rfind(' ', 0, DESC_WIDTH - 1)
            desc = desc[:cut if cut > 0 else DESC_WIDTH - 1]
        desc_index[name] = len(desc_list)
        desc_list.append(desc)
    desc_idx = desc_index[name]
    rec = struct.pack('<20sBBBBBbBBBHB20sHBBBBBBBB', name.encode()[:19], m['cl'], m['lo'], m['hi'], m['dice'], m['sides'],
                      m['mod'], min(hd, 15), max(0, min(ac, 30)) if ac >= 0 else 0, save, m['xp'], len(atks), a, fl,
                      regen, poison, psave, mres, surprise, pidx, undead, desc_idx)
    if ac < 0:  # bulette: -2 [21] etc. are in brackets, so ac is ascending already
        pass
    recs += rec.ljust(64, b'\0')
descs = b''.join(d.encode().ljust(DESC_WIDTH, b'\0') for d in desc_list)
DRAGON_PORTRAIT = len(portraits)
for c in DRAGON_COLORS:
    sources.append(jpg_lum(os.path.join(PORTRAITS, c + '_dragon.jpg'), tmp))
    portraits.append((c + ' dragon', convert(*sources[-1])))
TOWN_PORTRAIT = len(portraits)
# the moon and the inn sit far apart in the source picture (the raven's between them, on the
# moon's side); one stretch across the whole width would shrink each past recognition, so the
# portrait is a composite: the moon (with the raven) on top, the inn — the larger subject —
# given most of the height below it
town_path = os.path.join(PORTRAITS, 'town.png')
moon_top = 56
moon_px = rect_lum(town_path, tmp, 340, 0, 800, 260)
inn_px = rect_lum(town_path, tmp, 1140, 0, 1448, 1086)
town_px = resample(*moon_px, W, moon_top) + resample(*inn_px, W, H - moon_top)
sources.append((town_px, W, H))
portraits.append(('town', convert(*sources[-1])))
assert len(portraits) == 112, len(portraits)   # bump with NPORT (main.c) when adding a portrait

os.makedirs(OUT, exist_ok=True)
open(os.path.join(OUT, 'monsters.bin'), 'wb').write(recs)
open(os.path.join(OUT, 'descs.bin'), 'wb').write(descs)
open(os.path.join(OUT, 'portraits.bin'), 'wb').write(b''.join(pack(q) for _, q in portraits))
# panels: each portrait's source cropped to the panel's shape (32 pixels of 4 hi-res = 128
# wide by 88 lines), keeping the top of the picture where the faces are; then the rooms
PW, PH = 32, 88
def panel(px, sw, sh, top=0.08, x0=0, cw=None):
    cw = cw or sw                                    # source columns used (heroes: zoomed in)
    ch = round(cw * PH / (PW * 4))                   # and rows, keeping the panel's shape
    y0 = min(sh - ch, round(sh * top))
    crop = [px[(y0 + y) * sw + x0 + x] for y in range(ch) for x in range(cw)]
    return convert(crop, cw, ch, W=PW, H=PH)
HERO_CROP = [(30, 96), (16, 96), (20, 96), (16, 96)]   # (left, width) around each hero's face
panels = [(n, panel(*src, **({'x0': HERO_CROP[i][0], 'cw': HERO_CROP[i][1], 'top': 0.06} if i < 4 else {})))
          for i, ((n, _), src) in enumerate(zip(portraits, sources))]
room_doors = []         # the same rooms with every door, converted at the plain one's levels
for name in rooms.NAMES:
    panels.append(('room ' + name, convert(rooms.scene(name), rooms.W, rooms.H, W=PW, H=PH, gamma=1.0)))
    room_doors.append(('room %s doors' % name, convert(rooms.scene(name, 'NESW'), rooms.W, rooms.H,
                                                       W=PW, H=PH, gamma=1.0, levels=convert.levels)))
panels += room_doors
open(os.path.join(OUT, 'panels.bin'), 'wb').write(b''.join(pack(q) for _, q in panels))

tsrc = open(os.path.join(FW, 'title_art.cpp')).read()
tb = c_bytes(tsrc, 'title_px')
tpx = []
for i in range(0, len(tb), 2):
    r, g, bl = rgb565(tb, i)
    tpx.append(0.65 * r + 0.35 * g)
title = convert(tpx, 480, 260, W=80, H=136, fade=36, gamma=0.75)
open(os.path.join(OUT, 'title.bin'), 'wb').write(pack(title))
if PREV:
    os.makedirs(PREV, exist_ok=True)
    for name, q in portraits:
        png(os.path.join(PREV, slug(name) + '.png'), q)
    for name, q in panels:
        png(os.path.join(PREV, 'panel_' + slug(name) + '.png'), q, W=PW, H=PH)

# --- tables for C -----------------------------------------------------------------------------
rsrc = open(os.path.join(FW, 'delve_rules.cpp')).read()
heroes = re.findall(r'\{ "([^"]+)", "([^"]+)", "[^"]*", 0x[0-9A-F]+, "d\d",\s*\{([^}]*)\}, \{([^}]*)\}, \{([^}]*)\}, "[^"]*\[(\d+)\]",\s*'
                    r'\{([^}]*)\},(.*?)\} \},?', rsrc, re.S)
assert len(heroes) == 4, len(heroes)
nums = lambda s: [int(x) for x in re.findall(r'-?\d+', s)]
abil = [re.findall(r'"((?:[^"\\]|\\.)*)"', h[7]) for h in heroes]
clr = abil[1][-10:]
thief = abil[2][-10:]


def turn_need(text, name):
    m = re.search(name + r' (T|D|\d+)', text)
    if not m: return 0
    return {'T': 254, 'D': 255}.get(m.group(1), None) or int(m.group(1))


L = []
L.append('/* Generated by mkassets.py from firmware/src (Open Game Content, see LICENSE-OGL.txt). */')
L.append('#define DRAGON_PORTRAIT %d' % DRAGON_PORTRAIT)
L.append('#define TOWN_PORTRAIT %d' % TOWN_PORTRAIT)
L.append('#define MONSTER_COUNT %d' % len(MON))
L.append('#define NDESC %d' % len(desc_list))
L.append('#define NPANEL %d' % len(panels))
L.append('#define PANEL_ROOM %d   /* the room scenes: %s */' % (len(portraits), ', '.join(rooms.NAMES)))
L.append('#define PANEL_DOORS %d   /* the same with all four doors */' % (len(portraits) + len(rooms.NAMES)))
L.append('/* per door N E S W: rows y0-y1, panel bytes b0-b1 to copy from the PANEL_DOORS one */')
L.append('#define DOOR_RECTS { %s }' % ', '.join('{ %d, %d, %d, %d }' % r for r in rooms.DOOR_RECTS))
for i, name in enumerate(rooms.NAMES):
    L.append('#define ROOM_%s %d' % (name.upper(), i))
L.append('#ifdef WANT_HERO')
for key, idx, typ in (('HERO_HP', 2, 'unsigned char'), ('HERO_TOHIT', 3, 'signed char'), ('HERO_SAVE', 4, 'unsigned char')):
    L.append('static const %s %s[4][10] = { %s };' % (typ, key, ', '.join('{ %s }' % ', '.join(map(str, nums(h[idx]))) for h in heroes)))
L.append('#pragma rodata-name (push, "OV1RODATA")   /* read only by main.c\'s level_for_xp()/xp_next(), already OV1CODE */')
L.append('static const unsigned long HERO_XP[4][10] = { %s };' % ', '.join('{ %s }' % ', '.join('%dUL' % v for v in nums(h[6])) for h in heroes))
L.append('#pragma rodata-name (pop)')
L.append('static const unsigned char HERO_AC[4] = { %s };' % ', '.join(h[5] for h in heroes))
L.append('#endif')
L.append('#ifdef WANT_TURN')
L.append('/* Cleric turning by level (1-10) and undead (Skeleton..Vampire): need on 2d10; 254 turned, 255 destroyed, 0 no. */')
L.append('static const unsigned char TURN[10][9] = { %s };' % ', '.join('{ %s }' % ', '.join(str(turn_need(t, u)) for u in UNDEAD) for t in clr))
L.append('#endif')
L.append('#ifdef WANT_TRAPS')
L.append('static const unsigned char THIEF_TRAPS[10] = { %s };' % ', '.join(re.search(r'Traps (\d+)%', t).group(1) for t in thief))
L.append('static const unsigned char THIEF_LOCKS[10] = { %s };' % ', '.join(re.search(r'Open Locks (\d+)%', t).group(1) for t in thief))
L.append('#endif')
e = rsrc[rsrc.index('static const EncRow ENCOUNTERS'):]
e = e[:e.index('};\n') + 2].replace('NONE', 'P(0, 0, 0, 0)').replace('CL_A', '0').replace('CL_B', '1')
e = re.sub(r'CLN\((\d+)\)', lambda m: str(int(m.group(1)) + 1), e)
parts = re.findall(r'P\((\d+), (\d+), (\d+), (\d+)\)', e)
assert len(parts) == 400, len(parts)
L.append('#ifdef WANT_ENCOUNTERS')
L.append('/* Tables 50-51: per level, 10 rows of 4 parts (a, b, alt a, alt b) of n, sides, mult, cl. */')
br = lambda xs: '{ ' + ', '.join(xs) + ' }'
L.append('static const unsigned char ENC[10][10][4][4] = %s;' % br([br([br([br(parts[(lv * 10 + r) * 4 + k]) for k in range(4)])
                                                                       for r in range(10)]) for lv in range(10)]))
pick = []
for cl in range(13):
    for r in range(1, 21):
        idx = next((i for i, m in enumerate(MON) if m['cl'] == cl and m['lo'] <= r <= m['hi']), 0)
        pick.append(idx)
L.append('/* Which monster a d20 roll gives on each Challenge Level list (0 = A, 1 = B, n + 1 = CL n). */')
L.append('static const unsigned char PICK[13][20] = %s;' % br([br([str(v) for v in pick[cl * 20:cl * 20 + 20]]) for cl in range(13)]))
L.append('#endif')
open(os.path.join(OUT, 'gen_tables.h'), 'w').write('\n'.join(L) + '\n')
print('monsters %d (%d bytes), descs %d (%d bytes), portraits %d, panels %d, title %d bytes' %
      (len(MON), len(recs), len(desc_list), len(descs), len(portraits), len(panels), len(pack(title))))

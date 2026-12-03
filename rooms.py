"""Room scenes for the Atari dungeon screen's encounter panel, drawn in code (there's no
room art yet): a torch-lit stone room in perspective, with what the room holds.

scene(name, doors) -> 128 x 88 brightness values (0-255), row by row; mkassets.py converts
them to 32 x 88 GTIA mode 9 panels like the portraits. Replace a scene by drawing a better
one here, or by loading a picture instead of calling scene().

scene_rgb(name, doors, S) draws the same scene S times larger, in colour (each part has a
tint: torch-lit stone, gold, water, daylight...), for the browser version (web/tools/
mkscenes.py). Drawing is in the 128 x 88 coordinates either way; at S = 1 the result is
exactly what the Atari has always had.

The view always faces north, like the map: the back wall is north, the left wall west, the
right wall east, and a south door is an opening at the bottom edge. Each scene is made
twice: with no doors, and with all four (doors='NESW'). The game shows the first, then
copies in the DOOR_RECTS of the second for each wall the room really has a door in.
"""
import math, random

W, H = 128, 88
NAMES = ['entrance', 'empty1', 'empty2', 'empty3', 'stairs', 'treasure', 'trap', 'shrine', 'fountain', 'lurking']

# the room: back wall and vanishing point
BX0, BX1, BY0, BY1 = 38, 90, 18, 56
VX, VY = 64, 37


# tints (r, g, b multipliers of the brightness) for the colour version
STONE, FLAME, DAY, WOOD, IRON, GOLD, WATER, CANDLE, EYE = (
    (1.08, 0.88, 0.66), (1.30, 0.85, 0.35), (1.00, 0.97, 0.88), (0.95, 0.66, 0.40), (0.80, 0.82, 0.88),
    (1.25, 1.00, 0.35), (0.55, 0.85, 1.15), (1.15, 1.08, 0.85), (1.45, 0.40, 0.15))


class Canvas:
    """S pixels to each unit of the 128 x 88 drawing coordinates"""
    def __init__(self, S=1):
        self.S, self.w, self.h = S, W * S, H * S
        self.p = [0.0] * (self.w * self.h)
        self.t = [STONE] * (self.w * self.h)
        self.tint = STONE

    def get(self, x, y):
        x, y = int(x * self.S), int(y * self.S)
        return self.p[y * self.w + x] if 0 <= x < self.w and 0 <= y < self.h else 0

    def put(self, px, py, v):
        if 0 <= px < self.w and 0 <= py < self.h:
            i = py * self.w + px
            self.p[i] = v
            self.t[i] = self.tint

    def poly(self, pts, f):
        """fill a polygon; f(x, y) gives each pixel's value"""
        S = self.S
        ys = [p[1] for p in pts]
        for py in range(max(0, int(min(ys) * S)), min(self.h, int(max(ys) * S) + 1)):
            yc = (py + 0.5) / S
            xs = []
            for i in range(len(pts)):
                (x0, y0), (x1, y1) = pts[i], pts[(i + 1) % len(pts)]
                if (y0 <= yc < y1) or (y1 <= yc < y0):
                    xs.append(x0 + (yc - y0) * (x1 - x0) / (y1 - y0))
            xs.sort()
            for a, b in zip(xs[::2], xs[1::2]):
                for px in range(max(0, int(round(a * S))), min(self.w, int(round(b * S)))):
                    self.put(px, py, f(px / S, py / S))

    def rect(self, x0, y0, x1, y1, f):
        self.poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], f)

    def ellipse(self, cx, cy, rx, ry, f):
        S = self.S
        for py in range(int((cy - ry) * S), int((cy + ry) * S) + 1):
            for px in range(int((cx - rx) * S), int((cx + rx) * S) + 1):
                x, y = px / S, py / S
                if ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1:
                    self.put(px, py, f(x, y))

    def light(self, lx, ly, power, reach):
        S = self.S
        for py in range(self.h):
            for px in range(self.w):
                d = math.hypot((px / S - lx) * 0.8, py / S - ly)
                self.p[py * self.w + px] *= 1 + power * max(0, 1 - d / reach) ** 2


def noise(seed):
    r = random.Random(seed)
    return lambda: r.random()


# per door (N, E, S, W): rows y0-y1 and panel bytes b0-b1 (8 canvas pixels each), inclusive.
# They must not overlap, and must cover everything doors() draws.
DOOR_RECTS = [(23, 57, 6, 9), (12, 82, 12, 14), (76, 87, 6, 9), (12, 82, 1, 3)]


def room(c, seed, doors=''):
    n = noise(seed)
    grain = [n() for _ in range(W * H)]
    g = lambda x, y: grain[(int(y) % H) * W + (int(x) % W)]

    def back(x, y):                                  # stone blocks, staggered
        row = (y - BY0) // 6
        off = 7 if row % 2 else 0
        mortar = (y - BY0) % 6 < 1 or (x - BX0 + off) % 14 < 1
        return (32 if mortar else 62 + 14 * g(x // 3, y // 2)) * (0.92 + 0.12 * g(x, y))

    def side(x, y, left):
        # rows of blocks follow lines from the vanishing point; columns get closer to it
        t = (BX0 - x) / BX0 if left else (x - BX1) / (W - BX1)
        t = max(0.0, min(1.0, t))
        yb0 = BY0 + (0 - BY0) * t
        yb1 = BY1 + (H - BY1) * t
        k = (y - yb0) / max(1, yb1 - yb0)
        row = int(k * 6.33)
        col = int((math.log(1 + 6 * t)) * 5)
        mortar = abs(k * 6.33 - round(k * 6.33)) < 0.06 + 0.04 * t or abs(math.log(1 + 6 * t) * 5 - round(math.log(1 + 6 * t) * 5)) < 0.12
        base = 46 + 16 * g(col * 3 + row, row) - 22 * t
        return (22 if mortar else base) * (0.92 + 0.12 * g(x, y))

    def floor(x, y):
        t = (y - BY1) / (H - BY1)
        u = (x - VX) / max(1, (y - VY))              # flagstones along lines to the VP
        lane = abs(u * 3 - round(u * 3)) < 0.08
        ring = abs(math.log(1 + 8 * t) * 4 - round(math.log(1 + 8 * t) * 4)) < 0.1
        return (18 if lane or ring else 34 + 26 * t + 10 * g(x // 2, y)) * (0.92 + 0.12 * g(x, y))

    def ceil(x, y):
        return 12 + 10 * g(x // 4, y // 2)

    c.poly([(0, 0), (W, 0), (BX1, BY0), (BX0, BY0)], ceil)
    c.poly([(0, H), (BX0, BY1), (BX1, BY1), (W, H)], floor)
    c.poly([(0, 0), (BX0, BY0), (BX0, BY1), (0, H)], lambda x, y: side(x, y, True))
    c.poly([(W, 0), (BX1, BY0), (BX1, BY1), (W, H)], lambda x, y: side(x, y, False))
    c.rect(BX0, BY0, BX1, BY1, back)
    if 'N' in doors:                                 # a dark doorway in the back wall, framed
        c.rect(55, 32, 73, BY1, lambda x, y: 120)
        c.ellipse(64, 32, 9, 8, lambda x, y: 120 if y <= 32 else c.get(x, y))
        c.rect(57, 32, 71, BY1, lambda x, y: 6)
        c.ellipse(64, 32, 7, 6, lambda x, y: 6 if y <= 32 else c.get(x, y))
    if 'S' in doors:                                 # the doorway behind you: a gap in the near wall
        c.poly([(49, H), (51, 78), (77, 78), (79, H)], lambda x, y: 120)
        c.poly([(52, H), (55, 80), (73, 80), (76, H)], lambda x, y: 4)
    for left, on in zip((True, False), ('W' in doors, 'E' in doors)):
        if on:                                       # a doorway in a side wall
            xs = (12, 26) if left else (W - 26, W - 12)
            def door(x, y, xs=xs):
                return 5
            t0 = (BX0 - xs[0]) / BX0 if left else (xs[0] - BX1) / (W - BX1)
            t1 = (BX0 - xs[1]) / BX0 if left else (xs[1] - BX1) / (W - BX1)
            top = lambda t: BY0 + (0 - BY0) * t * 0.55 + 6
            bot = lambda t: BY1 + (H - BY1) * t
            f0, f1 = (xs[0] - 3, xs[1] + 3) if left else (xs[0] - 3, xs[1] + 3)
            g0 = (BX0 - f0) / BX0 if left else (f0 - BX1) / (W - BX1)
            g1 = (BX0 - f1) / BX0 if left else (f1 - BX1) / (W - BX1)
            c.poly([(f0, top(g0) - 4), (f1, top(g1) - 4), (f1, bot(g1)), (f0, bot(g0))], lambda x, y: 110)   # the frame
            c.poly([(xs[0], top(t0)), (xs[1], top(t1)), (xs[1], bot(t1)), (xs[0], bot(t0))], door)
    # a torch on the left wall, clear of the west door, and its light
    c.tint = WOOD
    c.rect(30, 30, 32, 38, lambda x, y: 70)
    c.tint = FLAME
    c.ellipse(31, 27, 2.5, 3.5, lambda x, y: 255)
    c.tint = STONE
    c.light(31, 27, 0.9, 60)


def stairs_down(c):
    for i in range(7):                               # steps dropping away into the floor
        y0, y1 = 60 + i * 4, 60 + (i + 1) * 4
        w0, w1 = 20 + i * 3, 20 + (i + 1) * 3
        lum = 150 - i * 20
        c.poly([(64 - w0, y0), (64 + w0, y0), (64 + w1, y1), (64 - w1, y1)], lambda x, y, l=lum: l if (y - 60) % 4 > 1 else 5)
    pass


def stairs_up(c):
    """in the back wall, left of the north door"""
    c.tint = DAY
    c.rect(40, 22, 54, BY1, lambda x, y: 230 - (y - 22) * 2)   # daylight down the stairway
    for i in range(8):
        y = BY1 - i * 4
        w = 7 - i * 0.35
        c.rect(47 - w, y - 4, 47 + w, y, lambda x, yy, i=i: 150 - i * 6 if yy > y - 3.2 else 60)
    c.tint = STONE
    c.light(47, 26, 0.8, 46)


def chest(c):
    c.tint = WOOD
    c.poly([(36, 62), (92, 62), (98, 84), (30, 84)], lambda x, y: 120 if (x // 7) % 2 else 140)  # body
    c.poly([(36, 62), (92, 62), (86, 50), (42, 50)], lambda x, y: 170)                         # lid
    c.tint = IRON
    c.rect(29, 70, 99, 73, lambda x, y: 220)                                                   # iron band
    c.tint = GOLD
    c.rect(60, 61, 68, 69, lambda x, y: 255)                                                   # lock
    r = random.Random(5)
    for _ in range(26):                                                                        # spilled coins
        x, y = r.randint(22, 106), r.randint(80, 87)
        c.ellipse(x, y, 2.5, 1.2, lambda xx, yy: 210 + r.randint(0, 45))
    for _ in range(10):                                                                        # gold heaped in the lid
        x, y = r.randint(46, 82), r.randint(46, 52)
        c.ellipse(x, y, 3, 1.5, lambda xx, yy: 230 + r.randint(0, 25))
    c.tint = STONE
    c.light(64, 66, 0.7, 34)


def spikes(c):
    c.poly([(36, 64), (92, 64), (102, 86), (26, 86)], lambda x, y: 8)                          # the pit
    c.tint = IRON
    for i in range(9):
        x = 34 + i * 7.5
        for row, (yb, h, w) in enumerate(((84, 13, 3.2), (74, 8, 2.2))):
            xx = x + (row * 3.5)
            if row and i == 8: continue
            c.poly([(xx - w, yb), (xx + w, yb), (xx, yb - h)], lambda x_, y_: 190 + (x_ - xx) * 20)
    c.tint = STONE


def altar(c):
    c.tint = DAY
    c.rect(46, 52, 82, 76, lambda x, y: 125 if (y - 52) % 8 >= 1 else 70)                    # altar block
    c.rect(40, 47, 88, 53, lambda x, y: 185)                                                   # slab
    for x in (46, 82):                                                                         # candles
        c.tint = CANDLE
        c.rect(x - 1.5, 38, x + 1.5, 47, lambda xx, yy: 215)
        c.tint = FLAME
        c.ellipse(x, 35, 2, 3, lambda xx, yy: 255)
    c.tint = GOLD
    c.rect(62, 4, 66, 20, lambda x, y: 200)                                                    # a holy sign above
    c.rect(56, 8, 72, 11, lambda x, y: 200)
    c.tint = STONE
    c.light(64, 40, 1.3, 46)


def fountain(c):
    c.ellipse(46, 30, 7, 7, lambda x, y: 140 if math.hypot(x - 46, y - 30) > 4 else 35)       # a carved mouth
    c.tint = WATER
    for k in range(12):                                                                        # the stream
        y = 36 + k * 2.3
        c.ellipse(46 + k * 0.9, y, 2, 1.8, lambda x, yy: 235)
    c.tint = STONE
    c.ellipse(64, 66, 38, 10, lambda x, y: 170)                                                # basin rim
    c.tint = WATER
    c.ellipse(64, 65, 33, 7, lambda x, y: 200 + 55 * ((x + 3 * y) % 9 < 2))                    # water
    c.tint = STONE
    c.rect(26, 66, 102, 82, lambda x, y: 110 if (x // 8) % 2 else 130)                         # basin side
    c.ellipse(64, 82, 38, 3, lambda x, y: 95)
    c.light(64, 62, 0.6, 36)


def eyes(c):
    for i in range(len(c.p)):
        c.p[i] *= 0.18                                                                         # the light dies away
    c.tint = EYE
    for x, y in ((52, 44), (60, 44), (78, 52), (85, 52), (34, 58), (40, 58)):
        c.ellipse(x, y, 2.2, 1.2, lambda xx, yy: 255)
        c.ellipse(x, y, 4.5, 2.5, lambda xx, yy, x=x, y=y: max(c.get(xx, yy), 90) if math.hypot(xx - x, (yy - y) * 1.6) > 2 else 255)


def puddle(c):
    c.tint = WATER
    c.ellipse(70, 74, 16, 3.5, lambda x, y: 70 + 60 * ((x + 2 * y) % 7 < 2))
    c.tint = STONE


def draw(name, doors='', S=1):
    c = Canvas(S)
    seed = NAMES.index(name)
    room(c, seed, doors)
    if name == 'entrance':
        stairs_up(c)
    elif name == 'empty2':
        puddle(c)
    elif name == 'empty3':
        r = random.Random(3)                         # rubble and bones
        for _ in range(14):
            x, y = r.randint(30, 98), r.randint(68, 86)
            c.ellipse(x, y, r.randint(2, 5), r.randint(1, 2), lambda xx, yy: 60 + r.randint(0, 60))
        for x, y in ((48, 80), (82, 76)):
            c.ellipse(x, y, 3.5, 3, lambda xx, yy: 170 if math.hypot(xx - x, yy - y) > 1.5 else 40)   # a skull
    elif name == 'stairs':
        stairs_down(c)
    elif name == 'treasure':
        chest(c)
    elif name == 'trap':
        spikes(c)
    elif name == 'shrine':
        altar(c)
    elif name == 'fountain':
        fountain(c)
    elif name == 'lurking':
        eyes(c)
    return c


def scene(name, doors=''):
    """the Atari's: 128 x 88 brightness values"""
    return [max(0, min(255, v)) for v in draw(name, doors).p]


def scene_rgb(name, doors='', S=3):
    """the browser's: (W * S) x (H * S) pixels as RGB bytes"""
    c = draw(name, doors, S)
    out = bytearray()
    for v, t in zip(c.p, c.t):
        out += bytes(max(0, min(255, int(v * k))) for k in t)
    return bytes(out)

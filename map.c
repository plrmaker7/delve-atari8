/* The level map (explore overlay): graph paper in ANTIC mode E, drawn into gfx.c's screen.
 * Each square is drawn from a 4x6 pattern, scaled to the largest size that fits the level:
 * 4 to 8 pixels wide by 1.5x that in lines (square on screen). The edge rows and columns
 * stay 1 pixel (walls, doors); the middle stretches. Floors are ruled into squares. Plain rock is the
 * cleared background and isn't drawn. */
#include <string.h>
#include "delve.h"
#pragma code-name ("OV5CODE")
#pragma rodata-name ("OV5RODATA")
#pragma data-name ("OV5DATA")
#pragma bss-name ("OV5BSS")

#define LINES GFX_LINES
#define line gfx_line
/* What's been seen: 2 + N for room N's floor (rooms entered), 1 for passages out of them. */
static unsigned char seen[DGRID][DGRID];
#define PIX(a, b, c, e) (((a) << 6) | ((b) << 4) | ((c) << 2) | (e))
static const unsigned char QMARK[6] = { PIX(0,1,1,0), PIX(0,0,0,1), PIX(0,0,1,0), PIX(0,0,1,0), 0, PIX(0,0,1,0) };

static unsigned char ox, oy, cw, ch, colsrc[8], rowsrc[12];

/* Square (x, y) of the map window from its 6 rows of 4 pixels (2 bits each). */
static void put_cell(unsigned char x, unsigned char y, const unsigned char *b) {
  unsigned char r, c, bits, sx, sy, sh, *p, *q;
  if (!(b[0] | b[1] | b[2] | b[3] | b[4] | b[5])) return;
  sy = oy + y * ch;
  sx = ox + x * cw;
  for (r = 0; r < ch; r++) {
    bits = b[rowsrc[r]];
    p = line(sy + r);
    for (c = 0; c < cw; c++) {
      q = p + ((sx + c) >> 2);
      sh = 6 - 2 * ((sx + c) & 3);
      *q = (*q & ~(3 << sh)) | (((bits >> (6 - 2 * colsrc[c])) & 3) << sh);
    }
  }
}

/* Graph-paper ruling on a floor square: dotted dark lines along its top and left edges,
 * only over floor of colour c (so door bars and walls stay solid). Dotted, they read
 * lighter than the solid walls, which share the colour. */
static void px_dark(unsigned char x, unsigned char y, unsigned char c) {
  unsigned char *q = line(y) + (x >> 2), sh = 6 - 2 * (x & 3);
  if (((*q >> sh) & 3) == c) *q = (*q & ~(3 << sh)) | (2 << sh);
}
static void grid_cell(unsigned char x, unsigned char y, unsigned char c) {
  unsigned char i, sx = ox + x * cw, sy = oy + y * ch;
  for (i = 0; i < cw; i += 2) px_dark(sx + i, sy, c);
  for (i = 2; i < ch; i += 2) px_dark(sx, sy + i, c);
}

static unsigned char seen_at(signed char x, signed char y) {
  return (unsigned char)x < DGRID && (unsigned char)y < DGRID ? seen[y][x] : 0;
}

void draw_map(const char *l1, const char *l2, const char *l3) {
  signed char x0 = DGRID, y0 = DGRID, x1 = 0, y1 = 0, x, y, nx, ny;
  unsigned char i, k, n, r, v, c, b[6], h, w, ht;
  Room *rm;
  Exit *e;
  gfx_begin_map(l1, l2, l3);
  gfx_show();   /* the fill below is slow (DGRID^2 cells): show it drawing in, not a blank screen */

  /* the level's whole extent, so the map doesn't shift as it fills in */
  for (i = 0; i < room_count; i++) {
    rm = &rooms[i];
    if (rm->x < x0) x0 = rm->x;
    if (rm->y < y0) y0 = rm->y;
    if (rm->x + rm->w - 1 > x1) x1 = rm->x + rm->w - 1;
    if (rm->y + rm->h - 1 > y1) y1 = rm->y + rm->h - 1;
    for (k = 0; k < rm->nexit; k++)
      for (n = passage(rm, &rm->ex[k]); n--;) {
        if (px[n] < x0) x0 = px[n];
        if (py[n] < y0) y0 = py[n];
        if (px[n] > x1) x1 = px[n];
        if (py[n] > y1) y1 = py[n];
      }
  }
  if (x0) x0--;
  if (y0) y0--;
  if (x1 < DGRID - 1) x1++;
  if (y1 < DGRID - 1) y1++;
  w = x1 - x0 + 1;
  ht = y1 - y0 + 1;
  for (cw = 8; cw > 4; cw--)
    if (w * cw <= 160 && ht * (cw * 3 / 2) <= LINES) break;
  ch = cw * 3 / 2;
  for (c = 0; c < cw; c++) colsrc[c] = !c ? 0 : c == cw - 1 ? 3 : 1 + (c - 1) * 2 / (cw - 2);
  for (r = 0; r < ch; r++) rowsrc[r] = !r ? 0 : r == ch - 1 ? 5 : 1 + (r - 1) * 4 / (ch - 2);
  ox = (160 - w * cw) / 2;
  oy = (LINES - ht * ch) / 2;

  /* what's been seen: rooms entered (2 + N) and the passages out of them (1) */
  memset(seen, 0, sizeof(seen));
  for (i = 0; i < room_count; i++) {
    rm = &rooms[i];
    if (!rm->visited) continue;
    for (y = rm->y; y < rm->y + rm->h; y++)
      for (x = rm->x; x < rm->x + rm->w; x++) seen[y][x] = i + 2;
  }
  for (i = 0; i < room_count; i++) {
    rm = &rooms[i];
    if (!rm->visited) continue;
    for (k = 0; k < rm->nexit; k++)
      for (n = passage(rm, &rm->ex[k]); n--;)
        if (!seen[py[n]][px[n]]) seen[py[n]][px[n]] = 1;
  }

  for (y = y0; y <= y1; y++)
    for (x = x0; x <= x1; x++) {
      v = seen[y][x];
      if (v) {
        c = v == cur + 2 ? 3 : 1;
        b[0] = PIX(c, c, c, c);
        b[1] = b[2] = b[3] = b[4] = b[5] = PIX(c, c, c, c);
        if (v == 1) {                                /* a door where a passage meets a room */
          if (seen_at(x, y - 1) >= 2) b[0] = PIX(c, 2, 2, c);
          if (seen_at(x, y + 1) >= 2) b[5] = PIX(c, 2, 2, c);
          if (seen_at(x - 1, y) >= 2) { b[2] = b[3] = PIX(2, c, c, c); }
          if (seen_at(x + 1, y) >= 2) { b[2] = b[3] = PIX(c, c, c, 2); }
        }
      } else {
        memset(b, 0, 6);
        if (seen_at(x, y - 1)) b[0] = 0xAA;               /* walls where rock meets floor */
        if (seen_at(x, y + 1)) b[5] = 0xAA;
        if (seen_at(x - 1, y)) for (r = 0; r < 6; r++) b[r] |= 0x80;
        if (seen_at(x + 1, y)) for (r = 0; r < 6; r++) b[r] |= 0x02;
        if (seen_at(x, y - 1) || seen_at(x, y + 1) || seen_at(x - 1, y) || seen_at(x + 1, y)) {
          h = (unsigned char)(x * 37 + y * 11);      /* a fleck of rubble, same every time */
          b[1 + h % 4] |= 0x10 >> ((h >> 2) & 2);
        }
      }
      put_cell(x - x0, y - y0, b);
      if (v) grid_cell(x - x0, y - y0, c);
    }

  /* a "?" where a seen passage reaches a room not yet entered */
  for (i = 0; i < room_count; i++) {
    rm = &rooms[i];
    if (!rm->visited) continue;
    for (k = 0; k < rm->nexit; k++) {
      e = &rm->ex[k];
      if (rooms[e->to].visited) continue;
      n = passage(rm, e) - 1;
      nx = px[n] + DX[e->sd[e->segc - 1]];
      ny = py[n] + DY[e->sd[e->segc - 1]];
      put_cell(nx - x0, ny - y0, QMARK);
    }
  }

  /* the stairs down, once found (Rules may hide them; the final lair has none to mark) */
  if (!(rules & RULE_NOSTAIRS) && rooms[stairs_room].visited && !(rc[stairs_room].flags & R_LAIR)) {
    rm = &rooms[stairs_room];
    x = rm->x + rm->w / 2;
    y = rm->y + rm->h / 2;
    c = stairs_room == cur ? 3 : 1;
    b[0] = b[1] = PIX(2, 2, c, c);
    b[2] = b[3] = PIX(c, 2, 2, c);
    b[4] = b[5] = PIX(c, c, 2, 2);
    put_cell(x - x0, y - y0, b);
  }

  /* the ladder up to town: only worth marking on level 1, where it's a landmark separate
   * from the stairs down (deeper levels' entry room is just wherever the last stairs left you) */
  if (!(rules & RULE_NOSTAIRS) && dlevel == 1 && rooms[start_room].visited) {
    rm = &rooms[start_room];
    x = rm->x + rm->w / 2;
    y = rm->y + rm->h / 2;
    c = start_room == cur ? 3 : 1;
    b[0] = PIX(2, c, c, 2);
    b[1] = PIX(2, 2, 2, 2);
    b[2] = b[3] = PIX(2, c, c, 2);
    b[4] = PIX(2, 2, 2, 2);
    b[5] = PIX(2, c, c, 2);
    put_cell(x - x0, y - y0, b);
  }
  gfx_show();
}

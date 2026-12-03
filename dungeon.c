/* Procedural dungeon: a C port of firmware/src/dungeon.cpp for cc65 (same rules: rooms
 * grown from the entrance by corridors of rolled length that turn now and then, a square
 * of rock round every room, dead ends filled back in, a few loops, one room of stairs). */
#include <string.h>
#include "delve.h"
#pragma code-name ("OV4CODE")
#pragma rodata-name ("OV4RODATA")
#pragma data-name ("OV4DATA")
#pragma bss-name ("OV4BSS")

unsigned char dfloor[DGRID][DGRID];   /* 0 rock, 1 corridor, 2+N room N (rooms[] is resident) */


static void roll_content(Room *r) {
  unsigned char roll = rnd(100);
  r->content = roll < 45 ? DC_EMPTY : roll < 65 ? DC_MONSTER : roll < 80 ? DC_TRAP : DC_TREASURE;
  r->line = r->content * 5 + rnd(5);
}

#define IN(x, y) ((unsigned char)(x) < DGRID && (unsigned char)(y) < DGRID)

typedef struct { signed char x, y, dir, from; } Frontier;
#define MAX_FRONTIER 80
static Frontier queue[MAX_FRONTIER];
static unsigned char qhead, qtail;

static void push(signed char x, signed char y, signed char dir, signed char from) {
  if (qtail < MAX_FRONTIER && IN(x, y)) {
    queue[qtail].x = x; queue[qtail].y = y; queue[qtail].dir = dir; queue[qtail].from = from;
    qtail++;
  }
}

static unsigned char has_dir(const Room *r, signed char dir) {
  unsigned char k;
  for (k = 0; k < r->nexit; k++) if (r->ex[k].dir == dir) return 1;
  return 0;
}

static signed char door_off(const Room *r, signed char dir, signed char x, signed char y) {
  return (dir == 0 || dir == 2) ? x - r->x : y - r->y;
}

static Exit *add_exit(Room *r, signed char dir, signed char to, signed char off) {
  Exit *e;
  if (r->nexit >= 4) return 0;
  e = &r->ex[r->nexit++];
  memset(e, 0, sizeof(Exit));
  e->dir = dir; e->to = to; e->off = off;
  return e;
}

/* A path being dug: legs of (direction, length). */
static unsigned char pc;
static signed char pd[DMAX_SEGS], pl[DMAX_SEGS];
static void step(signed char dir) {
  if (pc && pd[pc - 1] == dir) pl[pc - 1]++;
  else if (pc < DMAX_SEGS) { pd[pc] = dir; pl[pc] = 1; pc++; }
  else pl[pc - 1]++;
}

static void set_path(Exit *e, unsigned char reverse) {
  static signed char cells[32];
  signed char sd[DMAX_SEGS], sl[DMAX_SEGS];
  unsigned char n = 0, i, k, c = pc;
  if (reverse) {
    for (i = 0; i < pc; i++)
      for (k = 0; k < pl[i] && n < 32; k++) cells[n++] = pd[i];
    memcpy(sd, pd, sizeof(sd)); memcpy(sl, pl, sizeof(sl));
    pc = 0;
    step((cells[n - 1] + 2) & 3);
    for (i = 1; i < n; i++) step((cells[n - i] + 2) & 3);
  }
  e->segc = pc;
  memcpy(e->sd, pd, DMAX_SEGS);
  memcpy(e->sl, pl, DMAX_SEGS);
  if (reverse) { pc = c; memcpy(pd, sd, sizeof(sd)); memcpy(pl, sl, sizeof(sl)); }
}

static unsigned char can_dig(signed char x, signed char y, signed char dir) {
  signed char sx, sy;
  unsigned char side;
  if (!IN(x, y) || dfloor[y][x]) return 0;
  for (side = 1; side <= 3; side += 2) {
    sx = x + DX[(dir + side) & 3]; sy = y + DY[(dir + side) & 3];
    if (IN(sx, sy) && dfloor[sy][sx]) return 0;
  }
  return 1;
}

static signed char place_room(signed char cx, signed char cy, signed char dir) {
  signed char size, rw, rh, rx, ry, xx, yy;
  unsigned char ok;
  Room *r;
  for (size = 2; size >= 1; size--) {
    rw = size + rnd(2); rh = size + rnd(2);
    switch (dir) {
      case 0: rx = cx - rnd(rw); ry = cy - rh; break;
      case 1: rx = cx + 1; ry = cy - rnd(rh); break;
      case 2: rx = cx - rnd(rw); ry = cy + 1; break;
      default: rx = cx - rw; ry = cy - rnd(rh); break;
    }
    if (rx < 0 || ry < 0 || rx + rw > DGRID || ry + rh > DGRID) continue;
    ok = 1;
    for (yy = ry - 1; yy <= ry + rh && ok; yy++)
      for (xx = rx - 1; xx <= rx + rw; xx++)
        if (IN(xx, yy) && dfloor[yy][xx] && !(xx == cx && yy == cy)) { ok = 0; break; }
    if (!ok) continue;
    r = &rooms[room_count];
    memset(r, 0, sizeof(Room));
    r->x = rx; r->y = ry; r->w = rw; r->h = rh;
    roll_content(r);
    for (yy = ry; yy < ry + rh; yy++)
      for (xx = rx; xx < rx + rw; xx++) dfloor[yy][xx] = room_count + 2;
    return room_count++;
  }
  return -1;
}

/* A new door on some room's wall that faces untouched rock. */
static signed char wall_door(Room *r, signed char side, signed char *ex, signed char *ey) {
  *ex = r->x + (side == 1 ? r->w : side == 3 ? -1 : rnd(r->w));
  *ey = r->y + (side == 2 ? r->h : side == 0 ? -1 : rnd(r->h));
  return door_off(r, side, *ex, *ey);
}

static unsigned char regrow(void) {
  unsigned char tries, idx;
  signed char side, ex, ey, off;
  Room *r;
  for (tries = 0; tries < 40; tries++) {
    idx = rnd(room_count);
    r = &rooms[idx];
    if (r->nexit >= 4) continue;
    side = rnd(4);
    if (has_dir(r, side)) continue;
    off = wall_door(r, side, &ex, &ey);
    if (!can_dig(ex, ey, side)) continue;
    add_exit(r, side, -1, off);
    push(ex, ey, side, idx);
    return 1;
  }
  return 0;
}

static void drop_door(Room *r, signed char dir) {
  unsigned char k, j;
  for (k = 0; k < r->nexit; k++) {
    if (r->ex[k].dir != dir || r->ex[k].to >= 0) continue;
    for (j = k; j + 1 < r->nexit; j++) r->ex[j] = r->ex[j + 1];
    r->nexit--;
    return;
  }
}

static unsigned char linked(const Room *r, signed char to) {
  unsigned char k;
  for (k = 0; k < r->nexit; k++) if (r->ex[k].to == to) return 1;
  return 0;
}

#define JOINED -2
static signed char dig(signed char from, signed char x, signed char y, signed char dir,
                       unsigned char len, unsigned char turn_pct, unsigned char new_room) {
  signed char origin = dir, cx = x, cy = y, nx, ny, bx, by, ax, ay, idx = -1, t, back_dir;
  signed char dug[8][2];
  unsigned char ndug = 0, s, k, ahead;
  Exit *out = 0, *back;
  if (!can_dig(x, y, dir)) { drop_door(&rooms[from], origin); return -1; }
  dfloor[cy][cx] = 1;
  dug[ndug][0] = cx; dug[ndug++][1] = cy;
  pc = 0;
  step(dir);
  for (s = 1; s < len; s++) {
    nx = cx + DX[dir]; ny = cy + DY[dir];
    if (!can_dig(nx, ny, dir)) break;
    dfloor[ny][nx] = 1;
    dug[ndug][0] = nx; dug[ndug++][1] = ny;
    cx = nx; cy = ny;
    step(dir);
    if (s < len - 1 && rnd(100) < turn_pct) {
      bx = cx + DX[dir]; by = cy + DY[dir];
      if (!IN(bx, by) || !dfloor[by][bx]) dir = rnd(2) ? (dir + 1) & 3 : (dir + 3) & 3;
    }
  }
  ax = cx + DX[dir]; ay = cy + DY[dir];
  ahead = IN(ax, ay) ? dfloor[ay][ax] : 0;
  if (ahead >= 2) {
    t = ahead - 2; back_dir = (dir + 2) & 3;
    if (t != from && rooms[t].nexit < 4 && !has_dir(&rooms[t], back_dir) && !linked(&rooms[from], t)) idx = t;
  } else if (!ahead && new_room && room_count < DMAX_ROOMS) {
    idx = place_room(cx, cy, dir);
  }
  if (idx < 0) {
    for (s = 0; s < ndug; s++) dfloor[dug[s][1]][dug[s][0]] = 0;
    drop_door(&rooms[from], origin);
    return -1;
  }
  for (k = 0; k < rooms[from].nexit; k++)
    if (rooms[from].ex[k].dir == origin && rooms[from].ex[k].to < 0) {
      out = &rooms[from].ex[k];
      out->to = idx;
      break;
    }
  if (!out) out = add_exit(&rooms[from], origin, idx, door_off(&rooms[from], origin, x, y));
  if (out) set_path(out, 0);
  back_dir = (dir + 2) & 3;
  back = add_exit(&rooms[idx], back_dir, from, door_off(&rooms[idx], back_dir, cx, cy));
  if (back) set_path(back, 1);
  return ahead >= 2 ? JOINED : idx;
}

static void add_loops(unsigned char wanted) {
  unsigned tries;
  unsigned char from;
  signed char side, ex, ey, off;
  Room *r;
  for (tries = 0; tries < 60u * wanted && wanted; tries++) {
    from = rnd(room_count);
    r = &rooms[from];
    side = rnd(4);
    if (r->nexit >= 4 || has_dir(r, side)) continue;
    off = wall_door(r, side, &ex, &ey);
    if (!IN(ex, ey)) continue;
    add_exit(r, side, -1, off);
    if (dig(from, ex, ey, side, 6, 0, 0) == JOINED) wanted--;
  }
}

static unsigned char generate_once(unsigned char target) {
  signed char sx = DGRID / 2 - 1, sy = DGRID / 2 - 1, dir, ex, ey, off, idx, side;
  unsigned char i, k, exits, tries, more;
  unsigned guard = 0;
  Room *r;
  Frontier f;
  memset(dfloor, 0, sizeof(dfloor));
  memset(rooms, 0, sizeof(rooms));
  r = &rooms[0];
  r->x = sx; r->y = sy; r->w = 2; r->h = 2;
  r->line = 23;
  dfloor[sy][sx] = dfloor[sy][sx + 1] = dfloor[sy + 1][sx] = dfloor[sy + 1][sx + 1] = 2;
  room_count = 1;
  qhead = qtail = 0;
  exits = 2 + rnd(2);
  for (i = 0; i < exits; i++) {
    tries = 0;
    do dir = rnd(4); while (has_dir(r, dir) && ++tries < 8);
    if (has_dir(r, dir)) continue;
    off = wall_door(r, dir, &ex, &ey);
    add_exit(r, dir, -1, off);
    push(ex, ey, dir, 0);
  }
  while (room_count < target && guard++ < 1500) {
    if (qhead == qtail) {
      qhead = qtail = 0;
      if (!regrow()) break;
    }
    f = queue[qhead++];
    idx = dig(f.from, f.x, f.y, f.dir, 2 + rnd(4), 25, 1);
    if (idx < 0) continue;
    more = rnd(3);
    for (i = 0; i < more && rooms[idx].nexit < 4 && room_count < target; i++) {
      r = &rooms[idx];
      tries = 0;
      do side = rnd(4); while (has_dir(r, side) && ++tries < 8);
      if (has_dir(r, side)) continue;
      off = wall_door(r, side, &ex, &ey);
      add_exit(r, side, -1, off);
      push(ex, ey, side, idx);
    }
  }
  for (i = 0; i < room_count; i++)
    for (k = rooms[i].nexit; k-- > 0;)
      if (rooms[i].ex[k].to < 0) drop_door(&rooms[i], rooms[i].ex[k].dir);
  add_loops(1 + room_count / 8);
  return room_count;
}

void dungeon_generate(unsigned char target) {
  unsigned char attempt, si;
  for (attempt = 0; attempt < 8; attempt++)
    if (generate_once(target) >= target) break;
  start_room = 0;
  stairs_room = 0;
  if (room_count > 1) {
    si = 1 + rnd(room_count - 1);
    rooms[si].content = DC_STAIRS;
    rooms[si].line = 20 + rnd(3);
    stairs_room = si;
  }
}

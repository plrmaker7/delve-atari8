/* Building a level (level overlay): the dungeon generator (dungeon.c) and stocking its
 * rooms as on the board (delve_rules.cpp delve_stock_room: encounter Tables 50-51 with the
 * solo house rules, dragons, hoards with their trade-outs, traps, shrines and fountains).
 * The deepest level's stairs room is the final lair (house): an ancient red dragon.
 *
 * Mechanics are Open Game Content (OGL 1.0a, see LICENSE-OGL.txt). */
#include <string.h>
#include "delve.h"
#define WANT_ENCOUNTERS
#pragma code-name ("OV4CODE")
#pragma rodata-name ("OV4RODATA")
#pragma data-name ("OV4DATA")
#pragma bss-name ("OV4BSS")
#include "gen/gen_tables.h"

#define SOLO_PARTY 4      /* house (Normal): a lone hero meets a quarter of the table's numbers */
#define SOLO_SHIFT 2      /* drawn from two Challenge Levels lower */
#define SOLO_TREASURE 6   /* and lair hoards x6 to make up for it */

static MonRec m;

/* --- stocking --------------------------------------------------------------------------- */
static void fill_group(Group *g, const unsigned char *p) {
  unsigned n;
  unsigned char i, cl = p[3] > SOLO_SHIFT ? p[3] - SOLO_SHIFT : 0;
  int hp;
  memset(g, 0, sizeof(Group));
  g->id = PICK[cl][d(20) - 1];
  mon_get(g->id, &m);
  n = p[1] ? roll(p[0], p[1]) * p[2] : p[0];
  n = (n + SOLO_PARTY - 1) / SOLO_PARTY;
  g->count = n > GMAX ? GMAX : n ? n : 1;
  for (i = 0; i < g->count; i++) {
    hp = m.hd_n ? roll(m.hd_n, m.hd_s) + m.hd_mod : 0;
    g->hp[i] = hp < 1 ? (m.hd_n ? 1 : 0) : hp;
  }
}

static unsigned char band(void) {  /* the dragon table's six d20 bands */
  unsigned char r = d(20);
  return r <= 4 ? 0 : r <= 8 ? 1 : r <= 12 ? 2 : r <= 16 ? 3 : r <= 19 ? 4 : 5;
}

static void dragon_group(Group *g, unsigned char type, unsigned char hd, unsigned char age, unsigned char count) {
  unsigned char i;
  memset(g, 0, sizeof(Group));
  g->id = DRAGON;
  g->dtype = type; g->dhd = hd; g->dage = age;
  g->count = count > GMAX ? GMAX : count;
  for (i = 0; i < g->count; i++) g->hp[i] = hd * age;  /* hit points per die = age */
}

static void roll_dragons(Contents *c) {
  static const unsigned char AGE_BY_BAND[6] = { 2, 3, 4, 5, 1, 8 };
  unsigned char type = band(), age = AGE_BY_BAND[band()], number = band();
  unsigned char hd = DRAGON_HD[type] + rnd(3);
  if (number >= 4 && age != 4 && d(8) <= 4) age = 4;  /* nests and weyrs: adults */
  dragon_group(&c->g[0], type, hd, age, number <= 2 ? 1 : 2);
  c->ng = 1;
  if (number >= 4) {
    dragon_group(&c->g[1], type, DRAGON_HD[type], d(2), number == 4 ? d(4) : d(6));  /* hatchlings */
    c->ng = 2;
  }
}

static void roll_encounter(Contents *c, unsigned char level) {
  const unsigned char (*row)[4] = ENC[level - 1][rnd(10)];
  unsigned char alt = row[2][0] && d(2) == 1, tries;
  const unsigned char *a = alt ? row[2] : row[0], *b = alt ? row[3] : row[1];
  c->ng = 1;
  fill_group(&c->g[0], a);
  if (m.flags & F_DRAGON) { roll_dragons(c); return; }
  if (!b[0]) return;
  for (tries = 0; tries < 8; tries++) {
    fill_group(&c->g[1], b);
    if (!(m.flags & F_DRAGON) && !(b[3] == a[3] && c->g[1].id == c->g[0].id)) { c->ng = 2; return; }
  }
}

static unsigned long room_xp(Contents *c) {
  unsigned long xp = 0;
  unsigned char i;
  Group *g;
  for (i = 0; i < c->ng; i++) {
    g = &c->g[i];
    if (g->id == DRAGON) dragon_rec(g->dtype, g->dhd, g->dage, &m);
    else mon_get(g->id, &m);
    xp += (unsigned long)m.xp * g->count;
  }
  return xp;
}

/* Tables 79-81: one gem or piece of jewelry, in gp. */
static unsigned long gem(unsigned char tier) {
  unsigned char r = d(4);
  if (tier == 0) return r == 1 ? d(6) : r == 2 ? d(100) + 25 : r == 3 ? d(100) + 75 : d(100) * 10u;
  if (tier == 1) return r == 1 ? d(100) : r == 2 ? d(6) * 200u : r == 3 ? d(6) * 300u : d(100) * 100ul;
  return r == 1 ? d(100) * 10u : r == 2 ? d(100) * 80ul : r == 3 ? d(100) * 120ul : d(100) * 200ul;
}

/* A magic item (Tables 82-84), kept only when it's something the hero can use here:
 * potions of Healing / Extra Healing, magic weapons and armour (item codes in main.h). */
static void magic_item(Contents *c, unsigned char tier) {
  unsigned char r;
  switch (d(4)) {
    case 1:
      r = d(100);
      if (r > 75) c->item = 1;
      else if (r > 64) c->item = 2;
      break;
    case 3:
      switch (d(6) + tier * 6) {
        case 3: case 5: c->item = 6; break;         /* shield or armour +1 */
        case 4: case 12: c->item = 3; break;        /* weapon +1 */
        case 8: case 10: c->item = 7; break;        /* +2 */
        case 9: case 11: c->item = 4; break;
        case 14: c->item = 5; break;                /* +3 */
        case 15: case 16: c->item = 8; break;
      }
      break;
  }
}

/* The hoard (worth `hoard` gp): trade-outs to gems and magic, Tables 78-94. */
static void roll_hoard(Contents *c, unsigned long hoard) {
  static const unsigned STEP[3] = { 100, 1000, 5000 };
  unsigned long traded = 0, gems = 0, k, n;
  unsigned char tier;
  for (tier = 0; tier < 3; tier++) {
    n = hoard / STEP[tier];
    for (k = 0; k < n; k++) {
      if (d(10) != 1) continue;
      traded += STEP[tier];
      if (d(20) <= 19) gems += gem(tier);
      else magic_item(c, tier);
    }
  }
  c->hoard = (traded <= hoard ? hoard - traded : hoard) + gems;
  if (d(4) == 1) c->torches = d(6);              /* a bundle of torches among the loot */
}

static void stock_room(unsigned char i) {
  Contents *c = &rc[i];
  unsigned char r;
  memset(c, 0, sizeof(Contents));
  rooms[i].line = rnd(5);                        /* an empty room's description */
  if (i == start_room) { rooms[i].line = 23; return; }
  if (i == stairs_room) {
    rooms[i].line = 20 + rnd(3);
    if (dlevel == MAX_LEVEL) {                   /* the final lair */
      dragon_group(&c->g[0], 3, DRAGON_HD[3] + rnd(3), 8, 1);
      c->ng = 1;
      c->flags = R_LAIR;
      roll_hoard(c, room_xp(c) * 4 * SOLO_TREASURE);
      return;
    }
  }
  if (d(2) == 1) {
    if (d(100) <= 12) c->special = 1 + rnd(2);
    else if (d(10) == 1) c->torches = d(3);       /* left in a wall sconce */
    return;
  }
  r = rnd(100);
  if (r < 60) {
    roll_encounter(c, dlevel);
    if (i != stairs_room) rooms[i].line = 5 + rnd(5);
    if (d(2) == 1)  /* about half are in their lair, on a hoard */
      roll_hoard(c, room_xp(c) * (c->g[0].id == DRAGON ? 4 : d(3) + 1) * SOLO_TREASURE);
  } else if (r < 85) {
    c->trap = 1 + rnd(8);
  } else if (d(100) <= 40) {
    c->special = 1 + rnd(2);
  } else {
    c->feature = 1 + rnd(8);
  }
}

void level_build(unsigned char level) {
  unsigned char i, k, j;
  Exit *e;
  Room *o;
  dlevel = level;
  if (level > hero.deepest) hero.deepest = level;
  dungeon_generate(DMAX_ROOMS);
  for (i = 0; i < room_count; i++) stock_room(i);
  /* Locked doors (house): about 1 passage in 8, locked from both sides. A Thief picks
   * them, anyone can force one, and a try can always be made again. */
  memset(locked, 0, DMAX_ROOMS);
  for (i = 0; i < room_count; i++)
    for (k = 0; k < rooms[i].nexit; k++) {
      e = &rooms[i].ex[k];
      if (e->to <= i || rnd(8)) continue;               /* each passage once */
      o = &rooms[e->to];
      for (j = 0; j < o->nexit; j++)
        if (o->ex[j].to == i) {
          locked[i] |= 1 << e->dir;
          locked[e->to] |= 1 << o->ex[j].dir;
          break;
        }
    }
  cur = prev = start_room;
  rooms[cur].visited = 1;
}

/* A wandering encounter arrives in room r, in place of whatever was beaten there. */
void level_wander(unsigned char r) {
  unsigned long hoard = rc[r].hoard;
  unsigned char item = rc[r].item;
  roll_encounter(&rc[r], dlevel);
  rc[r].flags &= ~(R_DEFEATED | R_CALM);
  rc[r].hoard = hoard;
  rc[r].item = item;
}


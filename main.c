/* Delve! for Atari 8-bit: the resident part.
 *
 * Ten dungeon levels, the full monster list and the board's rules (firmware/src: the
 * fight engine in delve_combat.cpp, stocking and treasure in delve_rules.cpp, the town in
 * delve_ui.cpp), with the board's house rules for a lone hero.
 *
 * Here: the hero, the screen and log, dice and sound, monster records and dragons, and
 * the asset manager: the three overlays, the monster records, the title painting and
 * 110 portraits come from the disk (sector 512 on, see mkatr.py) into extended memory:
 * the five overlays, the records and the title are packed into the first banks, and the
 * banks after them cache the dungeon screen's panels (eleven to a bank) and portraits (four
 * to a bank). Needs a 130XE at least; when there's no bank left over, pictures are read
 * from the disk each time they're shown. gfx.c is loaded once into low memory ($0800).
 *
 * Game mechanics and monster statistics are Open Game Content used under the Open Game
 * License v1.0a (see LICENSE-OGL.txt at the repository root). */
#include <conio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <peekpoke.h>
#define WANT_HERO
#include "gen/gen_tables.h"
#include "delve.h"

/* --- dice and sound -------------------------------------------------------------------- */
unsigned char d(unsigned char sides) {
  unsigned char r, lim = 256 - (256 % sides);  /* no modulo bias */
  do r = PEEK(0xD20A); while (r >= lim && lim);  /* POKEY RANDOM */
  return r % sides + 1;
}
int roll(unsigned char n, unsigned char sides) {
  int t = 0;
  while (n--) t += d(sides);
  return t;
}
void sfx(unsigned char n) {
  sfx_play(n);
  while (sfx_busy) ;
}

/* --- the hero -------------------------------------------------------------------------- */
HeroState hero;
const char *const HERO_NAME[4] = { "Brannoc", "Sister Wyn", "Quill", "Maelis" };
const char *const HERO_CLASS[4] = { "Fighter", "Cleric", "Thief", "Magic-User" };
const char *const HERO_WEAPON[4] = { "long sword", "mace", "short sword", "staff" };
const unsigned char WEAPON_DIE[4] = { 8, 6, 6, 6 };
/* spells per day by level (Tables 8 and 12), the ones usable in a fight */
static const unsigned char SPELLS[2][3][10] = {
  { { 0, 1, 2, 2, 2, 2, 2, 2, 3, 3 }, { 0, 0, 0, 1, 2, 2, 2, 2, 3, 3 }, { 0, 0, 0, 0, 0, 1, 1, 2, 2, 3 } },  /* Cleric */
  { { 1, 2, 3, 3, 4, 4, 4, 4, 4, 4 }, { 0, 0, 1, 2, 2, 2, 3, 3, 3, 4 }, { 0, 0, 0, 0, 1, 2, 2, 3, 3, 3 } },  /* Magic-User */
};

unsigned char hero_ac(void) { return HERO_AC[hero.cls] + hero.armor; }
signed char hero_tohit(void) { return HERO_TOHIT[hero.cls][hero.level - 1]; }
unsigned char hero_save(void) { return HERO_SAVE[hero.cls][hero.level - 1]; }
unsigned char hero_hp_for(unsigned char level) { return HERO_HP[hero.cls][level - 1] * 2; }  /* house: x2 solo */
#pragma code-name (push, "OV1CODE")   /* town.c is the only caller of these two */
unsigned char level_for_xp(void) {
  unsigned char l = 1;
  while (l < MAX_LEVEL && hero.xp >= HERO_XP[hero.cls][l]) l++;
  return l;
}
unsigned long xp_next(void) { return hero.level < MAX_LEVEL ? HERO_XP[hero.cls][hero.level] : 0; }
#pragma code-name (pop)
void hero_rest(void) {
  unsigned char k;
  hero.hp = hero.hp_max = hero_hp_for(hero.level);
  for (k = 0; k < 3; k++)
    hero.spells[k] = hero.cls == CLERIC ? SPELLS[0][k][hero.level - 1] : hero.cls == MAGE ? SPELLS[1][k][hero.level - 1] : 0;
  hero.drained = 0;
}

/* --- monsters and dragons -------------------------------------------------------------- */
unsigned char nbanks;
/* where each asset sits in extended memory (filled by load_assets); A_DESC must stay 6 to
 * match delve.h's DESC_ASSET. Unlike A_MON/A_TITLE (one bank each), descriptions now span
 * several banks, so A_DESC is skipped by the simple a_bank[]/a_off[] loop in load_assets()
 * and instead cached in its own banks (cdesc, below) exactly like portraits/panels, read
 * through desc_bank()/desc_stream(). */
enum { A_OV1, A_OV2, A_OV3, A_OV4, A_OV5, A_MON, A_DESC, A_TITLE, A_PORT, A_LOW, A_PANEL };
#define NDIR 11
#define NASSET 8
unsigned char a_bank[NASSET];
unsigned a_off[NASSET];
void mon_get(unsigned char idx, MonRec *m) {
  xmem_read(a_bank[A_MON], a_off[A_MON] + idx * 64u, sizeof(MonRec));
  memcpy(m, XBUF, sizeof(MonRec));
}

const char *const DRAGON_COLOR[6] = { "Black", "Blue", "Green", "Red", "White", "Gold" };
const unsigned char DRAGON_HD[6] = { 6, 8, 7, 9, 5, 10 };
static const unsigned char DRAGON_CLAW[6] = { 4, 6, 6, 8, 4, 8 };           /* 2 claws, 1dX */
static const unsigned char DRAGON_BITE[6][2] = { { 3, 6 }, { 2, 12 }, { 2, 10 }, { 3, 10 }, { 2, 8 }, { 3, 12 } };
static const unsigned char DRAGON_SAVE[6][3] = { { 11, 9, 8 }, { 8, 6, 5 }, { 9, 8, 6 }, { 6, 5, 4 }, { 12, 11, 9 }, { 5, 4, 3 } };
static const char *const AGE[9] = { "", "very young", "young", "immature", "adult", "old", "very old", "aged", "ancient" };

unsigned xp_for_cl(unsigned char cl) {
  static const unsigned XP[15] = { 15, 30, 60, 120, 240, 400, 600, 800, 1100, 1400, 1700, 2000, 2300, 2600, 2900 };
  if (cl < 1) return 15;
  if (cl <= 15) return XP[cl - 1];
  return 2900 + 300 * (cl - 15);
}

void dragon_rec(unsigned char type, unsigned char hd, unsigned char age, MonRec *m) {
  unsigned char k = hd - DRAGON_HD[type];
  memset(m, 0, sizeof(MonRec));
  strcpy(m->name, DRAGON_COLOR[type]);
  strcat(m->name, " Dragon");
  m->hd = hd > 15 ? 15 : hd;
  m->ac = 17;
  m->save = DRAGON_SAVE[type][k > 2 ? 2 : k];
  m->xp = xp_for_cl(hd * age / 4 + 2);
  m->natk = 2;
  m->atk[0].count = 2; m->atk[0].n = 1; m->atk[0].sides = DRAGON_CLAW[type];
  m->atk[1].count = 1; m->atk[1].n = DRAGON_BITE[type][0]; m->atk[1].sides = DRAGON_BITE[type][1];
  m->flags = F_DRAGON | F_BREATH;
  m->surprise = 2;
  m->portrait = DRAGON_PORTRAIT + type;
}

/* --- the expedition -------------------------------------------------------------------- */
unsigned char dlevel, cur, prev, start_level;
unsigned char rules, torch_turns, dark;
unsigned char locked[DMAX_ROOMS];
unsigned long carried_gold, carried_xp;
Room rooms[DMAX_ROOMS];
Contents rc[DMAX_ROOMS];
unsigned char room_count, start_room, stairs_room;
const char DIRS[4] = { 'N', 'E', 'S', 'W' };
const signed char DX[4] = { 0, 1, 0, -1 };
const signed char DY[4] = { -1, 0, 1, 0 };
signed char px[32], py[32];

/* The squares of a passage, from the door outward, into px/py (the generator and the
 * map both need this, so it's resident). */
unsigned char passage(const Room *r, const Exit *e) {
  signed char x, y;
  unsigned char n = 0, s, l, first = 1;
  x = e->dir == 0 || e->dir == 2 ? r->x + e->off : (e->dir == 1 ? r->x + r->w : r->x - 1);
  y = e->dir == 1 || e->dir == 3 ? r->y + e->off : (e->dir == 2 ? r->y + r->h : r->y - 1);
  for (s = 0; s < e->segc; s++)
    for (l = 0; l < e->sl[s]; l++) {
      if (!first) { x += DX[e->sd[s]]; y += DY[e->sd[s]]; }
      first = 0;
      if (n < 32) { px[n] = x; py[n] = y; n++; }
    }
  return n;
}

char gbase[2][20];
unsigned char gac[2];

void group_info(Contents *c) {
  static MonRec m;
  unsigned char i;
  Group *g;
  for (i = 0; i < c->ng; i++) {
    g = &c->g[i];
    if (g->id == DRAGON) {
      strcpy(gbase[i], DRAGON_COLOR[g->dtype]);
      strcat(gbase[i], " Dragon");
      gac[i] = 17;
    } else {
      mon_get(g->id, &m);
      strcpy(gbase[i], m.name);
      gac[i] = m.ac;
    }
  }
}

/* English plurals for the monster list. */
void plural(char *dst, const char *name, unsigned char n) {
  unsigned char l = strlen(name);
  char last = name[l - 1];
  strcpy(dst, name);
  if (n < 2 || !strcmp(name, "Manes") || !strcmp(name, "Erinyes") || !strcmp(name, "Djinni")) return;
  if (l > 3 && !strcmp(name + l - 3, "man")) { strcpy(dst + l - 3, "men"); return; }
  if (l > 2 && !strcmp(name + l - 2, "us")) { strcpy(dst + l - 2, "i"); return; }
  if (last == 'f') { strcpy(dst + l - 1, "ves"); return; }
  if (last == 'y' && !strchr("aeiou", name[l - 2])) { strcpy(dst + l - 1, "ies"); return; }
  if (last == 's' || last == 'x' || (last == 'h' && (name[l - 2] == 'c' || name[l - 2] == 's'))) { strcat(dst, "es"); return; }
  strcat(dst, "s");
}

void group_name(unsigned char gi, Contents *c) {
  char t[24];
  Group *g = &c->g[gi];
  if (g->count > 1) { ln(g->count); ls(" "); }
  plural(t, gbase[gi], g->count);
  ls(t);
  if (g->id == DRAGON) { ls(", "); ls(AGE[g->dage]); }
}

/* --- screen ------------------------------------------------------------------------------ */
#define LOGY 10
#define LOGN 11
#define LOGW 38
static char log_lines[LOGN][LOGW + 1];
char lb[100];
unsigned char dun;   /* the dungeon screen is up (gfx.c): the log and prompt go there */

void at(unsigned char x, unsigned char y, const char *s) { gotoxy(x, y); cputs(s); }
void clear_line(unsigned char y) { gotoxy(0, y); cclear(y < 23 ? 40 : 39); }  /* never the very last cell: it scrolls */
void ls(const char *s) { strcat(lb, s); }
void lsi(const char *s) {   /* in inverse video: a label in the log ("Room 5") */
  char *p = lb + strlen(lb);
  while (*s) *p++ = *s++ | 0x80;
  *p = 0;
}
void ln(int n) { char t[7]; itoa(n, t, 10); strcat(lb, t); }
void lul(unsigned long n) { char t[11]; ultoa(n, t, 10); strcat(lb, t); }
void rule(unsigned char y) { gotoxy(0, y); chline(40); }

void draw_log(void) {
  unsigned char i;
  if (dun) { ds_log(log_lines[LOGN - 9], LOGW + 1); return; }
  for (i = 0; i < LOGN; i++) {
    clear_line(LOGY + i);
    at(1, LOGY + i, log_lines[i]);
  }
}
void clear_log(void) { memset(log_lines, 0, sizeof(log_lines)); }
/* a new last row of the log; on the dungeon screen a message's later rows are indented */
static void log_push(const char *s, unsigned char n, unsigned char indent) {
  char *row = log_lines[LOGN - 1];
  memmove(log_lines[0], log_lines[1], (LOGN - 1) * (LOGW + 1));
  if (indent) *row++ = ' ';
  memcpy(row, s, n);
  row[n] = 0;
}
/* Cuts s to at most w at a space; returns the length of the first line. strlen(s) has to
 * stay a full unsigned here (not truncated to unsigned char) until it's known to be <= w:
 * the old 254-char-max descriptions never came close to 256, but the new ~500-char gallery
 * entries do - a remaining length that's an exact multiple of 256 truncated to 0, which
 * print_wrapped() took as "nothing left to cut", so it never advanced and looped forever. */
static unsigned char cut(const char *s, unsigned char w) {
  unsigned char n;
  if (strlen(s) <= w) return (unsigned char)strlen(s);
  n = w;
  while (n && s[n] != ' ') n--;
  return n ? n : w;
}
void say(void) {
  char *s = lb;
  unsigned char n, more = 0;
  while (*s) {
    n = cut(s, dun ? 25 - more : LOGW);
    log_push(s, n, more);
    more = dun;
    s += n;
    while (*s == ' ') s++;
  }
  lb[0] = 0;
  draw_log();
}
void sayf(const char *s) { strcpy(lb, s); say(); }

unsigned char print_wrapped(unsigned char y, const char *s) {
  unsigned char n, rows = 0;
  char t[LOGW + 1];
  while (*s) {
    n = cut(s, LOGW);
    memcpy(t, s, n);
    t[n] = 0;
    at(1, y + rows++, t);
    s += n;
    while (*s == ' ') s++;
  }
  return rows;
}

/* Rows a prompt() of s would wrap to, without drawing it: lets a caller check a long
 * menu fits the two-row prompt area before committing to it. */
unsigned char prompt_rows(const char *s) {
  unsigned char n, rows = 0;
  while (*s) {
    n = cut(s, LOGW);
    s += n;
    rows++;
    while (*s == ' ') s++;
  }
  return rows;
}

void prompt(const char *s) {
  if (dun) { ds_prompt(s); return; }
  clear_line(22); clear_line(23);
  print_wrapped(22, s);
}

char key(const char *allowed) {
  char k;
  for (;;) {
    k = toupper(cgetc());
    if (k == 27 && strchr(allowed, 'X')) return 'X';   /* Esc leaves wherever X does */
    if (k && strchr(allowed, k)) return k;
  }
}
void wait_key(void) { prompt("Press any key."); cgetc(); prompt(""); }

/* --- assets: the directory at sector 512, overlays, portraits ---------------------------- */
#define DIR_SECTOR 512
static unsigned dir_start[NDIR], dir_count[NDIR];
static unsigned char first_cache_bank;
extern unsigned char _OVL_START__[];
static unsigned char loaded_ov = 255;
/* 1 when delve.xex loaded everything into the banks itself (mkxex.py): no disk at all */
unsigned char xex_mode;
#define XEX_DIR ((unsigned char *)0x9700)

static void fail(const char *what) {
  clrscr();
  at(2, 10, what);
  for (;;) ;
}

/* sectors [s, s + n) into a bank at offset off */
static void to_bank(unsigned s, unsigned n, unsigned char bank, unsigned off) {
  while (n--) {
    if (disk_read(s++) != 1) fail("Disk read error.");
    xmem_write(bank, off, 128);
    off += 128;
  }
}

/* Packs the overlays, records and title into banks (first fit, in disk order) and loads them.
 * Its locals (-Cl statics) are parked in OV1BSS too, for the same reason as caches_init()'s:
 * pure scratch, read back only within this one early call, before the first ov_load(). */
#pragma bss-name (push, "OV1BSS")
static void load_assets(void) {
  unsigned char i, b = 0;
  unsigned used = 0, size;
  if (!memcmp(XEX_DIR, "DLVX", 4)) {
    xex_mode = 1;
    for (i = 0; i < NDIR; i++) dir_count[i] = XEX_DIR[4 + i * 2] | XEX_DIR[5 + i * 2] << 8;
    XEX_DIR[0] = 0;   /* the overlays go here next */
  } else {
    if (disk_read(DIR_SECTOR) != 1) fail("Can't read the disk directory.");
    for (i = 0; i < NDIR; i++) {
      dir_start[i] = XBUF[i * 4] | XBUF[i * 4 + 1] << 8;
      dir_count[i] = XBUF[i * 4 + 2] | XBUF[i * 4 + 3] << 8;
    }
  }
  for (i = 0; i < NASSET; i++) {
    if (i == DESC_ASSET) continue;   /* too big for one bank now: cached like portraits/panels */
    size = dir_count[i] * 128u;
    if (used + size > 0x4000) { b++; used = 0; }
    if (b >= nbanks) fail("DELVE! needs 128K: a 130XE or more.");
    a_bank[i] = xmem_banks[b];
    a_off[i] = used;
    used += size;
    if (xex_mode) continue;
    lb[0] = 0; ls("Loading "); ln(i + 1); ls(" of "); ln(NASSET); ls("...");
    clear_line(12); at(12, 12, lb);
    to_bank(dir_start[i], dir_count[i], a_bank[i], a_off[i]);
  }
  first_cache_bank = b + 1;
  lb[0] = 0;
}
#pragma bss-name (pop)

/* gfx.c's code and data (prog.xex.6) into low memory, once: from the disk, or from where
 * delve.xex left it (the overlay region, before any overlay is loaded there). */
extern unsigned char _LOBSS_RUN__[], _LOBSS_SIZE__[];
static void load_low(void) {
  unsigned char *dst = (unsigned char *)0x0800;
  unsigned s = dir_start[A_LOW], n = dir_count[A_LOW];
  if (xex_mode) memcpy(dst, _OVL_START__, n * 128u);
  else
    while (n--) {
      if (disk_read(s++) != 1) fail("Disk read error.");
      memcpy(dst, XBUF, 128);
      dst += 128;
    }
  memset(_LOBSS_RUN__, 0, (unsigned)_LOBSS_SIZE__);
}

void ov_load(unsigned char n) {
  unsigned off = a_off[n], left = dir_count[A_OV1 + n] * 128u;
  unsigned char *dst = _OVL_START__, c;
  if (loaded_ov == n) return;
  while (left) {
    c = left > 128 ? 128 : left;
    xmem_read(a_bank[n], off, c);
    memcpy(dst, XBUF, c);
    dst += c; off += c; left -= c;
  }
  loaded_ov = n;
}

unsigned char fight(unsigned char room) {
  unsigned char r;
  ov_load(OV_COMBAT);
  r = combat_run(room);
  ov_load(OV_EXPLORE);
  return r;
}
void build_level(unsigned char level) {
  ov_load(OV_LEVEL);
  level_build(level);
  ov_load(OV_EXPLORE);
}
void wander(unsigned char room) {
  ov_load(OV_LEVEL);
  level_wander(room);
  ov_load(OV_EXPLORE);
}
void show_map(const char *l1, const char *l2, const char *l3) {
  ov_load(OV_MAP);
  draw_map(l1, l2, l3);
  cgetc();
  gfx_end();
  ov_load(OV_EXPLORE);
}

/* Pictures cached in the banks after the assets: the dungeon screen's panels first (all
 * 120 fit in 11 banks), then portraits (idx 0-3 heroes, then monsters, then the six dragons;
 * the panels use the same numbers, then the room scenes). */
#define NPORT 112
#define PANEL_BANKS ((NPANEL + 10) / 11)
#define DESC_PER_BANK (0x4000u / DESC_WIDTH)
#define DESC_BANKS ((NDESC + DESC_PER_BANK - 1) / DESC_PER_BANK)
typedef struct {
  unsigned char *slot, *own;        /* picture -> cache slot, slot -> picture (255: none) */
  unsigned char n, next, first, per, sect, total, dir;
  unsigned size;
} Cache;
/* dslot/downer, like slot_of/owner/pslot/powner, have to stay resident, not in an overlay's
 * BSS: unlike code, this cache state must survive across overlay switches (a fight happens
 * in other overlays between two gallery visits), and an overlay's BSS memory gets overwritten
 * by whichever overlay loads next - it's only safe for scratch that never needs to outlive
 * the call that wrote it (see caches_init()'s own locals, below). */
static unsigned char slot_of[NPORT], owner[NPORT], pslot[NPANEL], powner[NPANEL];
static unsigned char dslot[NDESC], downer[NDESC];
static Cache cport = { slot_of, owner, 0, 0, 0, 4, 30, NPORT, A_PORT, 3840 };
static Cache cpanel = { pslot, powner, 0, 0, 0, 11, 11, NPANEL, A_PANEL, 1408 };
static Cache cdesc = { dslot, downer, 0, 0, 0, DESC_PER_BANK, DESC_WIDTH / 128, NDESC, DESC_ASSET, DESC_WIDTH };

/* Where picture idx is in extended memory, loading it from the disk if it isn't; 0 if
 * there are no banks to cache it in (a 130XE: read it straight from the disk instead). */
static unsigned char cache_get(Cache *k, unsigned char idx, unsigned *off) {
  unsigned char s;
  if (!k->n) return 0;
  s = k->slot[idx];
  if (s == 255) {
    if (xex_mode) return 0;                        /* not loaded: too few banks */
    if (k->n >= k->total) s = idx;
    else {
      s = k->next;
      k->next = (k->next + 1) % k->n;
      if (k->own[s] != 255) k->slot[k->own[s]] = 255;
      k->own[s] = idx;
    }
    to_bank(dir_start[k->dir] + idx * k->sect, k->sect, xmem_banks[k->first + s / k->per], (s % k->per) * k->size);
    k->slot[idx] = s;
  }
  *off = (s % k->per) * k->size;
  return xmem_banks[k->first + s / k->per];
}
unsigned char portrait_bank(unsigned char idx, unsigned *off) { return cache_get(&cport, idx, off); }
unsigned char panel_bank(unsigned char idx, unsigned *off) { return cache_get(&cpanel, idx, off); }

/* For a 130XE: a picture straight from the disk, sector by sector, into put(). */
static void stream(unsigned s, unsigned char n, void (*put)(unsigned char *p, unsigned char n)) {
  if (xex_mode) return;
  while (n--) {
    if (disk_read(s++) != 1) fail("Disk read error.");
    put(XBUF, 128);
  }
}
void portrait_stream(unsigned char idx, void (*put)(unsigned char *p, unsigned char n)) {
  stream(dir_start[A_PORT] + idx * 30u, 30, put);
}
void panel_stream(unsigned char idx, void (*put)(unsigned char *p, unsigned char n)) {
  stream(dir_start[A_PANEL] + idx * 11u, 11, put);
}

/* A monster's description: cached in the banks exactly like a portrait/panel (cache_get's
 * "everything fits" branch applies whenever there's room, since NDESC is small - 3 banks or
 * so - next to the portrait/panel pools), else streamed from disk one description at a time.
 * town.c is the only caller (the Monster Gallery), and by the time it's running OV1 is
 * already the active bank, so this is as safe to bank there as save_game/load_game are. */
#pragma code-name (push, "OV1CODE")
#pragma bss-name (push, "OV1BSS")
unsigned char desc_bank(unsigned char idx, unsigned *off) { return cache_get(&cdesc, idx, off); }
static char *desc_dst;
static void desc_put(unsigned char *p, unsigned char n) { memcpy(desc_dst, p, n); desc_dst += n; }
void desc_stream(unsigned char idx, char *dst) {
  desc_dst = dst;
  stream(dir_start[DESC_ASSET] + (unsigned)idx * (DESC_WIDTH / 128u), DESC_WIDTH / 128, desc_put);
  if (xex_mode) dst[0] = 0;   /* stream() no-ops there: leave a terminated, blank description */
}
#pragma bss-name (pop)
#pragma code-name (pop)

/* Splits the free banks: descriptions first (few banks needed), then panels, then portraits
 * (in delve.xex, where they're already loaded, too). Its locals (-Cl statics) are parked in
 * OV1BSS: pure scratch, read back only within this one early call (before the first
 * ov_load()), so it doesn't matter that OV1 isn't the loaded overlay yet. */
#pragma bss-name (push, "OV1BSS")
static void caches_init(void) {
  unsigned char f = nbanks - first_cache_bank, db = f < DESC_BANKS ? f : DESC_BANKS, pb, i;
  cdesc.first = first_cache_bank;
  cdesc.n = db * DESC_PER_BANK < NDESC ? db * DESC_PER_BANK : NDESC;
  f -= db;
  pb = f < PANEL_BANKS ? f : PANEL_BANKS;
  cpanel.first = first_cache_bank + db;
  cpanel.n = pb * 11 < NPANEL ? pb * 11 : NPANEL;
  cport.first = first_cache_bank + DESC_BANKS + PANEL_BANKS;
  if (!xex_mode) cport.first = first_cache_bank + db + pb;
  cport.n = (f - pb) * 4 < NPORT ? (f - pb) * 4 : NPORT;
  memset(slot_of, 255, sizeof(slot_of)); memset(owner, 255, sizeof(owner));
  memset(pslot, 255, sizeof(pslot)); memset(powner, 255, sizeof(powner));
  memset(dslot, 255, sizeof(dslot)); memset(downer, 255, sizeof(downer));
  if (xex_mode) {   /* everything the XEX had banks for is in place */
    for (i = 0; i < NDESC && i / DESC_PER_BANK < db; i++) dslot[i] = i;
    for (i = 0; i < NPANEL && i / 11 < pb; i++) pslot[i] = i;
    for (i = 0; i < NPORT && cport.first + i / 4 < nbanks; i++) slot_of[i] = i;
    cdesc.n = NDESC;
    cpanel.n = NPANEL;
    cport.n = NPORT;
  }
}
#pragma bss-name (pop)

/* --- the saved hero: sector 511, just below the directory (mkatr.py leaves it empty) ------ */
/* Only town.c calls these, and only while its own overlay bank is already active (that's what
   let town.c's code run in the first place), so it's safe to bank them there too and save the
   room in MAIN, which is packed tight against STARTADDRESS. */
#pragma code-name (push, "OV1CODE")
#pragma rodata-name (push, "OV1RODATA")
#define SAVE_SECTOR 511
#define SAVE_VERSION 2   /* 2: torches carried */
static unsigned char sum(void) {
  unsigned char i, t = 0x5A;
  for (i = 0; i < 127; i++) t += XBUF[i];
  return t;
}
unsigned char save_game(unsigned char keep) {
  if (xex_mode) return 0;
  memset(XBUF, 0, 128);
  if (keep) {
    memcpy(XBUF, "DLVS", 4);
    XBUF[4] = SAVE_VERSION;
    XBUF[5] = rules;
    XBUF[6] = start_level;
    memcpy(XBUF + 8, &hero, sizeof(hero));
    XBUF[127] = sum();
  }
  return disk_write(SAVE_SECTOR) == 1;
}
unsigned char load_game(void) {
  if (xex_mode) return 0;
  if (disk_read(SAVE_SECTOR) != 1 || memcmp(XBUF, "DLVS", 4) || XBUF[4] != SAVE_VERSION || XBUF[127] != sum()) return 0;
  rules = XBUF[5];
  start_level = XBUF[6];
  memcpy(&hero, XBUF + 8, sizeof(hero));
  return 1;
}
#pragma code-name (pop)
#pragma rodata-name (pop)

unsigned char title_bank(void) { return a_bank[A_TITLE]; }
unsigned title_off(void) { return a_off[A_TITLE]; }

/* --- main ------------------------------------------------------------------------------- */
int main(void) {
  unsigned char start, res;
  POKE(710, 0x90);  /* background: deep blue */
  POKE(712, 0x90);  /* border */
  POKE(709, 0x0C);  /* text */
  cursor(0);
  clrscr();
  at(13, 8, "D E L V E !");
  sound_init();
  nbanks = xmem_detect();
  if (nbanks < 4) fail("DELVE! needs 128K: a 130XE or more.");
  load_assets();
  load_low();
  caches_init();
  pmg_init();

  for (;;) {
    ov_load(OV_TOWN);
    if (!town_title()) continue;
    for (;;) {
      ov_load(OV_TOWN);
      start = town_menu();
      if (!start) break;
      ov_load(OV_EXPLORE);
      res = expedition(start);
      gfx_end();                                   /* the dungeon screen off: back to town */
      if (res != EXP_HOME) {
        ov_load(OV_TOWN);
        town_end(res);
        break;
      }
    }
  }
  return 0;
}

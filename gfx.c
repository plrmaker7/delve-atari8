/* Graphics screens: the dungeon screen (below), the level map (ANTIC mode E, 160x168,
 * 4 colours) and portraits (GTIA mode 9, 80x168, 16 shades of gold), each with 3 lines of
 * text underneath. This file lives in low memory ($0800 on, see delve.cfg), loaded once at
 * start-up, so it's always there but takes no room from the program.
 *
 * Memory (all above the program, up against the C stack at $B420):
 *   $9800  display list      $98D0-$99AB  text lines (3, or the title's big line + 5)
 *   $99C0-$9FFF  graphics lines 0-39, $A000-$AFEF lines 40-141, $B000-$B40F lines 142-167
 *   (ANTIC can't read a line across a 4K boundary, so each block starts with an LMS.)
 * The program must end below $9800 (see delve.map).
 * A display-list interrupt on the last graphics line (dli_text in xmem.s) switches the
 * text lines back to plain colours and normal GTIA mode.
 * The title screen instead has 136 lines of painting, one big-letter line (ANTIC mode 7)
 * and 5 text lines; its painting comes from one bank (see mkassets.py). */
#include <string.h>
#include <stdlib.h>
#include <peekpoke.h>
#include "delve.h"
#pragma code-name ("LOCODE")
#pragma rodata-name ("LORODATA")
#pragma data-name ("LODATA")
#pragma bss-name ("LOBSS")
#include "gen/gen_tables.h"

#define DL    ((unsigned char *)0x9800)
#define TXT   ((unsigned char *)0x98D0)
#define LINES 168
#define SDMCTL 0x22F
#define SDLSTL 0x230
#define GPRIOR 0x26F
#define VDSLST 0x200
#define NMIEN  0xD40E
#define GRACTL 0xD01D
#define RTCLOK 0x14

static unsigned saved_dl;
static unsigned char saved_col[5], on;
unsigned char ds_on;                    /* the dungeon screen is up (combat.c's effects check it) */

static unsigned char *line(unsigned char y) {
  return (unsigned char *)(y < 40 ? 0x99C0 + y * 40 : y < 142 ? 0xA000 + (y - 40) * 40 : 0xB000 + (y - 142) * 40);
}

/* n graphics lines of ANTIC `mode`: an LMS where each 4K block starts, a DLI on the last. */
static unsigned char *dl_lines(unsigned char *p, unsigned char mode, unsigned char n) {
  unsigned char i, m;
  unsigned a;
  for (i = 0; i < n; i++) {
    m = i == n - 1 ? mode | 0x80 : mode;
    if (i == 0 || i == 40 || i == 142) {
      a = (unsigned)line(i);
      *p++ = m | 0x40; *p++ = (unsigned char)a; *p++ = a >> 8;
    } else *p++ = m;
  }
  *p++ = 0x00;              /* a blank line, where the DLI switches modes and colours unseen */
  return p;
}

static unsigned char *dl_end(unsigned char *p) {
  *p++ = 0x41; *p++ = (unsigned char)(unsigned)DL; *p++ = (unsigned)DL >> 8;
  return p;
}

static void wait_frame(void) {
  unsigned char t = PEEK(RTCLOK);
  while (PEEK(RTCLOK) == t) ;
}

/* the text lines' colours, for every DLI on the screen */
static void dli_set(unsigned char pf0, unsigned char pf1, unsigned char bg) {
  unsigned char k;
  for (k = 0; k < 12; k += 4) {
    dli_cols[k] = pf0; dli_cols[k + 1] = pf1; dli_cols[k + 2] = dli_cols[k + 3] = bg;
  }
}

static void put_text(unsigned char *p, unsigned char width, const char *s) {
  unsigned char c, i = 1, inv;
  memset(p, 0, width);
  while ((c = *s++) && i < width) {
    inv = c & 0x80;                            /* inverse video kept */
    c &= 0x7F;
    p[i++] = (c < 32 ? c + 64 : c < 96 ? c - 32 : c) | inv;
  }
}
static void text_line(unsigned char row, const char *s) { put_text(TXT + row * 40, 40, s); }

/* mode: ANTIC 0x0E (map) or 0x0F (portrait); prior: 0 or 0x40 (GTIA 9). */
static void begin(unsigned char mode, unsigned char prior, const unsigned char *colors,
                  const char *l1, const char *l2, const char *l3) {
  unsigned char *p = DL, i;
  if (!on) {
    saved_dl = PEEKW(SDLSTL);
    memcpy(saved_col, (void *)708, 5);
  }
  POKE(SDMCTL, 0);
  wait_frame();
  POKE(NMIEN, 0x40);
  *p++ = 0x70; *p++ = 0x70; *p++ = 0x60;   /* 23 blank lines: dl_lines adds the 24th */
  p = dl_lines(p, mode, LINES);
  *p++ = 0x42; *p++ = (unsigned char)(unsigned)TXT; *p++ = (unsigned)TXT >> 8; *p++ = 0x02; *p++ = 0x02;
  dl_end(p);
  for (i = 0; i < LINES; i++) memset(line(i), 0, 40);
  text_line(0, l1); text_line(1, l2); text_line(2, l3);
  memcpy((void *)708, colors, 5);
  dli_set(0x0E, 0x0C, 0x90);
  POKE(GPRIOR, prior);
  POKEW(VDSLST, (unsigned)dli_text);
  POKEW(SDLSTL, (unsigned)DL);
  on = 1;
  ds_on = dun = 0;
}

static void show(void) {
  wait_frame();
  POKE(NMIEN, 0xC0);
  POKE(SDMCTL, 0x2A);   /* 0x22 (normal) | 0x08: player DMA, for the floating combat numbers */
}

void gfx_end(void) {
  if (!on) return;
  POKE(GRACTL, 0);     /* players off: nothing else clears this, and a frozen (unrefreshed once
                        * DMACTL's player-DMA bit drops) or still-updating player shape would
                        * otherwise go on showing at its last HPOSP position forever */
  POKE(SDMCTL, 0);
  wait_frame();
  POKE(NMIEN, 0x40);
  POKE(GPRIOR, 0);
  POKEW(SDLSTL, saved_dl);
  memcpy((void *)708, saved_col, 5);
  wait_frame();
  POKE(SDMCTL, 0x22);
  on = ds_on = dun = 0;
}

/* --- title (resident: low memory is full) --- */
#pragma code-name (push, "CODE")
#pragma rodata-name (push, "RODATA")
#define TITLE_LINES 136
static const unsigned char TITLE_COLS[5] = { 0, 0, 0, 0, 0x10 };   /* gold-tinted shades */
unsigned char title_bank(void);
unsigned title_off(void);

void gfx_title(const char *big, const char *const *lines) {
  unsigned char *p = DL + 3, i, k, b = title_bank();
  begin(0x0F, 0x41, TITLE_COLS, "", "", "");
  /* the display list again, shorter: painting, a mode 7 line, 5 text lines */
  p = dl_lines(p, 0x0F, TITLE_LINES);
  *p++ = 0x47; *p++ = (unsigned char)(unsigned)TXT; *p++ = (unsigned)TXT >> 8;   /* DELVE! */
  for (k = 0; k < 5; k++) *p++ = 0x02;
  dl_end(p);
  dli_set(0x1C, 0x0A, 0x00);
  for (i = 0; i < TITLE_LINES; i++) {
    xmem_read(b, title_off() + i * 40, 40);
    memcpy(line(i), XBUF, 40);
  }
  put_text(TXT - 1, 21, big);                /* mode 7: 20 columns (put_text skips one) */
  for (k = 0; k < 5; k++) put_text(TXT + 20 + k * 40, 40, lines[k]);
  show();
}

#pragma code-name (pop)
#pragma rodata-name (pop)

/* --- portraits ----------------------------------------------------------------------- */
/* 48x160 pixels, 24 bytes a line, centred. Mode 9 colour = background hue + pixel shade. */
static const unsigned char PORTRAIT_COLS[5] = { 0, 0, 0, 0, 0x10 };
unsigned char portrait_bank(unsigned char idx, unsigned *off);
void portrait_stream(unsigned char idx, void (*put)(unsigned char *p, unsigned char n));
static unsigned char sy, sx;

/* a 130XE: bytes straight from the disk into the picture's lines */
static void put_bytes(unsigned char *p, unsigned char n) {
  while (n--) {
    line(sy + 4)[8 + sx] = *p++;
    if (++sx == 24) { sx = 0; sy++; }
  }
}

void gfx_portrait(unsigned char idx, const char *l1, const char *l2, const char *l3) {
  unsigned off;
  unsigned char bank, y;
  begin(0x0F, 0x41, PORTRAIT_COLS, l1, l2, l3);
  if (idx != 255) {
    bank = portrait_bank(idx, &off);
    if (bank)
      for (y = 0; y < 160; y++, off += 24) {
        xmem_read(bank, off, 24);
        memcpy(line(y + 4) + 8, XBUF, 24);
      }
    else {
      sy = sx = 0;
      portrait_stream(idx, put_bytes);
    }
  }
  show();
}

/* --- the map (drawn by map.c in the explore overlay) ----------------------------------- */
/* Colours: 0 rock (blue), 1 floor (white), 2 walls (dark blue), 3 the room you're in (gold). */
static const unsigned char MAP_COLS[5] = { 0x0E, 0x80, 0x1C, 0, 0x86 };
void gfx_begin_map(const char *l1, const char *l2, const char *l3) { begin(0x0E, 0x01, MAP_COLS, l1, l2, l3); }
unsigned char *gfx_line(unsigned char y) { return line(y); }
void gfx_show(void) { show(); }

/* --- the dungeon screen --------------------------------------------------------------------
 *   lines 0-87     GTIA mode 9: the hero's panel (bytes 2-17) and the encounter panel (22-37):
 *                  32x88 pictures from panels.bin (a monster, or the room itself)
 *   2 text rows    captions: the hero (left half) and what's here (right half)
 *   lines 88-159   hi-res (mode F): the log, drawn with the ROM font (bytes 1-25), a rule,
 *                  and a map of the rooms around you (bytes 27-39, 8x6-pixel squares)
 *   2 text rows    the prompt
 * The DLI after line 87 turns GTIA mode 9 off and sets the colours for everything below. */
#define PIC_LINES 88
#define TP_LINES  72
#define HERO_X 2
#define ENC_X  22
#define MAP_X  27
#define MAP_W  13
#define MAP_H  12
#define FONT ((unsigned char *)0xE000)
unsigned char panel_bank(unsigned char idx, unsigned *off);
void panel_stream(unsigned char idx, void (*put)(unsigned char *p, unsigned char n));

const char *room_extra;
static unsigned char *tp[TP_LINES];               /* the hi-res band's lines */
static unsigned char hero_pic, enc_pic, enc_doors, focus, pic_g, px0, dfilter;   /* focus: the target; pic_g: the group pictured */
static const unsigned char DOOR_R[4][4] = DOOR_RECTS;
static char cond[12];
/* the bands below the pictures: captions (lighter blue), log (navy), prompt (dark gold) */
static const unsigned char DS_COLS[12] = { 0x0E, 0x0E, 0x94, 0x94, 0x0E, 0x0C, 0x90, 0x90, 0x0E, 0x0E, 0x14, 0x14 };

static void ds_open(void) {
  unsigned char *p = DL, i;
  unsigned a;
  if (ds_on) return;
  pmg_init();   /* re-zero the floating-number sprites: the OS screen they share shows through
                 * otherwise, since nothing else writes there while this screen is up */
  begin(0x0F, 0x41, PORTRAIT_COLS, "", "", "");    /* saves the OS screen, sets the DLI */
  p = dl_lines(p + 3, 0x0F, PIC_LINES);
  *p++ = 0x42; *p++ = (unsigned char)(unsigned)TXT; *p++ = (unsigned)TXT >> 8; *p++ = 0x82;
  for (i = PIC_LINES; i < PIC_LINES + TP_LINES; i++) {
    tp[i - PIC_LINES] = line(i);
    if (i == PIC_LINES || i == 142) {
      a = (unsigned)line(i);
      *p++ = 0x4F; *p++ = (unsigned char)a; *p++ = a >> 8;
    } else *p++ = i == PIC_LINES + TP_LINES - 1 ? 0x8F : 0x0F;
    line(i)[26] = 0x18;                            /* the rule between the log and the map */
  }
  *p++ = 0x42; *p++ = (unsigned char)(unsigned)(TXT + 80); *p++ = (unsigned)(TXT + 80) >> 8; *p++ = 0x02;
  dl_end(p);
  memset(TXT, 0, 160);
  memcpy(dli_cols, DS_COLS, 12);
  hero_pic = enc_pic = 255;
  ds_on = dun = 1;
  show();
}

/* a 32x88 picture into a panel (from the bank cache, or the disk on a 130XE) */
static unsigned char in_door(void) {             /* is (sx, sy) in a door dfilter asks for? */
  unsigned char k;
  const unsigned char *r = DOOR_R[0];
  for (k = 1; k < 16; k <<= 1, r += 4)
    if ((dfilter & k) && sy >= r[0] && sy <= r[1] && sx >= r[2] && sx <= r[3]) return 1;
  return 0;
}
static void put_panel(unsigned char *p, unsigned char n) {
  while (n--) {
    if (!dfilter || in_door()) line(sy)[px0 + sx] = *p;
    ++p;
    if (++sx == 16) { sx = 0; sy++; }
  }
}
/* dfilter: 0 = the whole picture, else only the doors (bit per N E S W) in DOOR_R */
static void panel(unsigned char x, unsigned char idx) {
  unsigned off;
  unsigned char bank, y;
  if (!dfilter) for (y = 0; y < PIC_LINES; y++) memset(line(y) + x, 0, 16);
  if (idx == 255) return;
  bank = panel_bank(idx, &off);
  if (bank)
    for (sy = 0; sy < PIC_LINES; sy++, off += 16) {
      xmem_read(bank, off, 16);
      for (sx = 0; sx < 16; sx++)
        if (!dfilter || in_door()) line(sy)[x + sx] = XBUF[sx];
    }
  else {
    sy = sx = 0;
    px0 = x;
    panel_stream(idx, put_panel);
  }
}

/* What the encounter panel shows: the monsters (the targeted group first), or the room. */
static unsigned char pic_for(Contents *c) {
  static MonRec m;
  Group *g;
  unsigned char i, k;
  if (c->ng && !(c->flags & R_DEFEATED))
    for (i = 0; i < 2; i++) {
      k = (pic_g + i) & 1;
      if (k >= c->ng) continue;
      g = &c->g[k];
      if (!g->count) continue;
      if (g->id == DRAGON) return DRAGON_PORTRAIT + g->dtype;
      mon_get(g->id, &m);
      return m.portrait == 255 ? PANEL_ROOM + ROOM_LURKING : m.portrait;
    }
  if (dark) return PANEL_ROOM + ROOM_LURKING;
  if (cur == start_room) return PANEL_ROOM + ROOM_ENTRANCE;
  if (cur == stairs_room && !(c->flags & R_LAIR)) return PANEL_ROOM + ROOM_STAIRS;
  if (c->special == 1) return PANEL_ROOM + ROOM_SHRINE;
  if (c->special == 2) return PANEL_ROOM + ROOM_FOUNTAIN;
  if (c->hoard || c->item || c->torches) return PANEL_ROOM + ROOM_TREASURE;
  if (c->trap && (c->flags & R_TRAPDONE)) return PANEL_ROOM + ROOM_TRAP;
  return PANEL_ROOM + ROOM_EMPTY1 + cur % 3;
}

/* The encounter panel: a room scene gets the doors its room has (the view faces north).
 * (Resident: low memory is full.) */
#pragma code-name (push, "CODE")
static void enc(unsigned char i) {
  unsigned char d = 0, k;
  Room *r = &rooms[cur];
  if (i >= PANEL_ROOM && i < PANEL_ROOM + ROOM_LURKING)
    for (k = 0; k < r->nexit; k++) d |= 1 << r->ex[k].dir;
  if (i == enc_pic && d == enc_doors) return;
  panel(ENC_X, enc_pic = i);
  if (enc_doors = dfilter = d) {
    panel(ENC_X, i + PANEL_DOORS - PANEL_ROOM);
    dfilter = 0;
  }
}
#pragma code-name (pop)

/* text into a caption row (0-1) or the prompt (2-3), from column col, at most n characters */
static void tput(unsigned char row, unsigned char col, unsigned char n, const char *s) {
  unsigned char *p = TXT + row * 40 + col, c;
  memset(p, 0, n);
  while ((c = *s++) && n--) {
    c &= 0x7F;
    *p++ = c < 32 ? c + 64 : c < 96 ? c - 32 : c;
  }
}

static void captions(void) {
  Contents *c = &rc[cur];
  Room *r = &rooms[cur];
  unsigned char i, k, row = 0, two;
  char t[8];
  lb[0] = 0;
  ls(HERO_NAME[hero.cls]); ls(" L"); ln(hero.level);
  if (rules & RULE_TORCH) {
    if (dark) ls(" DARK");
    else { ls(" T"); ln(torch_turns); ls("/"); ln(hero.torches); }
  }
  tput(0, 1, 19, lb);
  lb[0] = 0;
  ls("HP "); ln(hero.hp < 0 ? 0 : hero.hp); ls("/"); ln(hero.hp_max); ls(" AC"); ln(hero_ac());
  if (cond[0]) { ls(" "); ls(cond); }
  else { ls(" P"); ln(hero.potions[0]); ls("+"); ln(hero.potions[1]); }
  tput(1, 1, 19, lb);
  /* the right half: the monsters, or where you are */
  tput(0, 21, 19, ""); tput(1, 21, 19, "");
  two = c->ng > 1 && c->g[0].count && c->g[1].count;
  if (c->ng && !(c->flags & R_DEFEATED))
    for (i = 0; i < c->ng; i++) {
      if (!c->g[i].count) continue;
      lb[0] = 0;
      if (two) ls(i == focus ? ">" : " ");
      group_name(i, c);
      if (!two) {
        ls(" AC"); ln(gac[i]);
        tput(row++, 21, 19, lb);
        lb[0] = 0;
        ls("HP");
      }
      for (k = 0; k < c->g[i].count; k++) {         /* too many to fit: "HP 4 2 5 +3" */
        itoa(c->g[i].hp[k], t, 10);
        if (strlen(lb) + 1 + strlen(t) + (k + 1 < c->g[i].count ? 4 : 0) > 19) {
          ls(" +"); ln(c->g[i].count - k);
          break;
        }
        ls(" "); ls(t);
      }
      tput(row++, 21, 19, lb);
      if (row > 1) break;
    }
  if (!row) {
    lb[0] = 0;
    ls("Level "); ln(dlevel); ls(", room "); ln(cur + 1); ls("/"); ln(room_count);
    tput(0, 21, 19, lb);
    lb[0] = 0;
    ls("Doors");
    for (k = 0; k < r->nexit; k++) {
      t[0] = ' '; t[1] = DIRS[r->ex[k].dir]; t[2] = locked[cur] & (1 << r->ex[k].dir) ? '*' : 0; t[3] = 0;
      ls(t);
    }
    tput(1, 21, 19, lb);
  }
  lb[0] = 0;
}

/* --- the log: the last 9 rows of main.c's log, 25 columns, in the hi-res band --- */
void ds_log(const char *rows, unsigned char stride) {
  unsigned char r, col, k, c, inv, *f, **q;
  for (r = 0; r < 9; r++, rows += stride) {
    q = tp + r * 8;
    for (col = 0; col < 25; col++) {
      c = rows[col];
      if (!c) break;
      inv = c & 0x80 ? 0xFF : 0;
      c &= 0x7F;
      f = FONT + ((c < 32 ? c + 64 : c < 96 ? c - 32 : c) << 3);
      for (k = 0; k < 8; k++) q[k][1 + col] = f[k] ^ inv;
    }
    for (; col < 25; col++)
      for (k = 0; k < 8; k++) q[k][1 + col] = 0;
  }
}

/* --- the map: graph paper around the room you're in --- */
static signed char wx, wy;
static const unsigned char FLOOR[6] = { 0xAA, 0x7F, 0xFF, 0x7F, 0xFF, 0x7F };
static const unsigned char HERE[6] = { 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55 };
static void cell(signed char x, signed char y, const unsigned char *b) {
  unsigned char k, **q;
  x -= wx; y -= wy;
  if ((unsigned char)x >= MAP_W || (unsigned char)y >= MAP_H) return;
  q = tp + y * 6;
  for (k = 0; k < 6; k++) q[k][MAP_X + x] = b[k];
}
static void map_panel(void) {
  Room *rm;
  Exit *e;
  unsigned char i, k, n;
  signed char x, y;
  for (i = 0; i < TP_LINES; i++) memset(tp[i] + MAP_X, 0, MAP_W);
  rm = &rooms[cur];
  wx = rm->x + rm->w / 2 - MAP_W / 2;
  wy = rm->y + rm->h / 2 - MAP_H / 2;
  for (i = 0; i < room_count; i++) {
    rm = &rooms[i];
    if (!rm->visited) continue;
    for (k = 0; k < rm->nexit; k++) {
      e = &rm->ex[k];
      for (n = passage(rm, e); n--;) cell(px[n], py[n], FLOOR);
      if (!rooms[e->to].visited) {                 /* a "?" where it leads somewhere new */
        n = passage(rm, e) - 1;
        cell(px[n] + DX[e->sd[e->segc - 1]], py[n] + DY[e->sd[e->segc - 1]], FONT + ('?' - 32) * 8 + 1);
      }
    }
  }
  for (i = 0; i < room_count; i++) {
    rm = &rooms[i];
    if (!rm->visited) continue;
    for (y = rm->y; y < rm->y + rm->h; y++)
      for (x = rm->x; x < rm->x + rm->w; x++) cell(x, y, i == cur ? HERE : FLOOR);
  }
}

/* --- what explore.c and combat.c call --- */
void draw_hero(void) { if (ds_on) captions(); }
void draw_foes(Contents *c) { (void)c; if (ds_on) captions(); }

/* The whole dungeon screen for rooms[cur] (re-opening it after a full-screen picture). */
void draw_room(void) {
  ds_open();
  focus = pic_g = 0;
  cond[0] = 0;
  if (hero_pic != hero.cls) panel(HERO_X, hero_pic = hero.cls);
  enc(pic_for(&rc[cur]));
  captions();
  map_panel();
  draw_log();
}

/* In a fight: which group is targeted, and the hero's condition ("Bless 2img"). */
void ds_fight(unsigned char target, const char *condition) {
  if (focus != target) pic_g = target;   /* a new target is shown; else the picture stays */
  focus = target;
  strncpy(cond, condition, sizeof(cond) - 1);
  enc(pic_for(&rc[cur]));
  captions();
}

/* In a fight: picture group g (the one attacking, or being attacked), if it's in memory
 * (on a 130XE pictures come off the disk, too slow to swap every blow). Resident: low
 * memory is full. */
#pragma code-name (push, "CODE")
void ds_show(unsigned char g) {
  unsigned off;
  unsigned char i;
  if (!ds_on || g == pic_g) return;
  i = pic_g; pic_g = g;
  if (panel_bank(pic_for(&rc[cur]), &off)) enc(pic_for(&rc[cur]));
  else pic_g = i;
}
#pragma code-name (pop)

/* The prompt: two rows, wrapped at a space. (Resident: low memory is full.) */
#pragma code-name (push, "CODE")
void ds_prompt(const char *s) {
  unsigned char n = strlen(s);
  tput(2, 0, 40, ""); tput(3, 0, 40, "");
  if (n > 38) {
    n = 38;
    while (n && s[n] != ' ') n--;
    if (!n) n = 38;
  }
  tput(2, 1, n, s);
  s += n;
  while (*s == ' ') s++;
  tput(3, 1, 38, s);
}
#pragma code-name (pop)

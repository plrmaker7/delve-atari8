/* Delve! for Atari 8-bit: shared declarations.
 *
 * The program is a resident part (main.c, gfx.c and the .s files) and three overlays that
 * take turns in one region of memory: town (town.c), exploring (explore.c, dungeon.c,
 * map.c) and fighting (combat.c). Overlays, monster records, the title painting and the
 * portraits are read from the disk (see mkatr.py) and kept in extended memory.
 *
 * State that must outlive an overlay switch lives in the resident part. Overlays keep no
 * writable statics across a switch: their data is reloaded as it was on disk, and their
 * BSS is whatever the last overlay left there. */
#ifndef DELVE_H
#define DELVE_H

#define MAX_LEVEL 10

/* --- dice (main.c) ------------------------------------------------------------------ */
unsigned char d(unsigned char sides);       /* 1..sides */
#define rnd(n) (d(n) - 1)                    /* 0..n-1 */
int roll(unsigned char n, unsigned char sides);

/* --- extended memory (xmem.s) -------------------------------------------------------- */
extern unsigned char xmem_banks[64];
unsigned char xmem_detect(void);
void __fastcall__ xmem_read(unsigned char portb, unsigned offset, unsigned char len);
void __fastcall__ xmem_write(unsigned char portb, unsigned offset, unsigned char len);
void dli_text(void);
extern unsigned char dli_cols[12];  /* text lines under graphics: 3 sets of PF0, PF1, PF2, BK (xmem.s) */
#define XBUF ((unsigned char *)0x0600)

/* --- disk (disk.s): one 128-byte sector into XBUF; returns the SIO status (1 = ok) ---- */
unsigned char __fastcall__ disk_read(unsigned sector);
unsigned char __fastcall__ disk_write(unsigned sector);
/* main.c: the hero in sector 511 (saved in town). save_game(0) erases it. */
unsigned char save_game(unsigned char keep);
unsigned char load_game(void);

/* --- sound (sound.s) ------------------------------------------------------------------ */
enum { SFX_DICE, SFX_HIT, SFX_MISS, SFX_HURT, SFX_MAGIC, SFX_TRAP, SFX_GOLD, SFX_WIN, SFX_DIE };
extern volatile unsigned char sfx_busy;
void sound_init(void);
void __fastcall__ sfx_play(unsigned char n);
void music_on(void);
void music_off(void);
void sfx(unsigned char n);                   /* main.c: play and wait */

/* --- monsters: 64-byte records made by mkassets.py ----------------------------------- */
enum { EX_POISON = 1, EX_DRAIN = 2, EX_STONE = 4, EX_STR = 8, EX_NONLETHAL = 16, EX_DRAIN2 = 32 };
#define F_UNDEAD        0x0001
#define F_FEARLESS      0x0002
#define F_MAGIC_ONLY    0x0004
#define F_HALF_NONMAGIC 0x0008
#define F_SLEEP_IMMUNE  0x0010
#define F_PARALYSIS     0x0020
#define F_BLOOD         0x0040
#define F_HUG           0x0080
#define F_BREATH        0x0100
#define F_BERSERK       0x0200
#define F_STONE_BREATH  0x0400
#define F_AVERTED       0x0800
#define F_PASSIVE       0x1000
#define F_DRAGON        0x2000
#define F_PLUS          0x4000
enum { POISON_NONE, POISON_LETHAL, POISON_WEAK, POISON_PLAIN };
typedef struct { unsigned char count, n, sides; signed char mod; unsigned char extra; } Atk;
typedef struct {
  char name[20];
  unsigned char cl, lo, hi, hd_n, hd_s;
  signed char hd_mod;
  unsigned char hd, ac, save;
  unsigned int xp;
  unsigned char natk;
  Atk atk[4];
  unsigned int flags;
  unsigned char regen, poison, psave, mres, surprise, portrait, undead, desc;
} MonRec;                                    /* 62 bytes */
void mon_get(unsigned char idx, MonRec *m);  /* main.c, from extended memory */
/* a monster's description, keyed by MonRec.desc (variants at different power levels share
 * one entry): town.c's gallery fetches it via desc_bank()/desc_stream() below - DESC_ASSET
 * must match main.c's asset enum's A_DESC (6) */
#define DESC_ASSET 6
#define DESC_WIDTH 512   /* must match mkassets.py's DESC_WIDTH */
unsigned char desc_bank(unsigned char idx, unsigned *off);  /* 0 if not resident: use the below */
void desc_stream(unsigned char idx, char *dst);              /* DESC_WIDTH bytes, from disk */

/* Dragons are rolled on their own table (type, hit dice, age); see main.c. */
#define DRAGON 255
extern const char *const DRAGON_COLOR[6];
extern const unsigned char DRAGON_HD[6];
void dragon_rec(unsigned char type, unsigned char hd, unsigned char age, MonRec *m);
unsigned xp_for_cl(unsigned char cl);

/* --- the hero (main.c) --------------------------------------------------------------- */
enum { FIGHTER, CLERIC, THIEF, MAGE };
typedef struct {
  unsigned char cls, level, drained;
  int hp, hp_max;
  unsigned char spells[3];    /* Cleric: Cure Light, Bless, Cure Serious; Mage: 1st, 2nd, 3rd */
  unsigned char potions[2];   /* Healing, Extra Healing */
  signed char weapon, armor;  /* magic bonuses */
  unsigned long xp, gold;     /* banked */
  unsigned char deepest;
  unsigned char torches;      /* carried, besides the one burning (see TORCH_TURNS) */
} HeroState;
extern HeroState hero;
extern const char *const HERO_NAME[4], *const HERO_CLASS[4], *const HERO_WEAPON[4];
extern const unsigned char WEAPON_DIE[4];
unsigned char hero_ac(void);
signed char hero_tohit(void);
unsigned char hero_save(void);
unsigned char hero_hp_for(unsigned char level);
unsigned char level_for_xp(void);
unsigned long xp_next(void);                 /* XP for the next level, 0 at the top */
void hero_rest(void);                        /* full hit points and spells for the level */

/* --- the expedition (main.c) --------------------------------------------------------- */
#define GMAX 12
typedef struct {
  unsigned char id;                          /* monster index, or DRAGON */
  unsigned char count, dtype, dhd, dage;
  unsigned char hp[GMAX];
} Group;
#define R_DEFEATED 1
#define R_CALM     2
#define R_TRAPDONE 4
#define R_USED     8
#define R_LAIR     16
typedef struct {
  Group g[2];
  unsigned char ng, trap, special, feature, item, flags, torches;
  unsigned long hoard;
} Contents;
extern unsigned char dlevel, cur, prev, start_level;
/* rule options (town, R): wandering monsters, torches, hiding the stairs on the map */
#define RULE_WANDER   1
#define RULE_TORCH    2
#define RULE_NOSTAIRS 4
extern unsigned char rules;
#define TORCH_TURNS 6      /* a torch burns 6 turns (an hour) */
#define TORCHES_START 6    /* a new hero's kit */
#define TORCHES_MAX 30     /* house: as many as a pack holds */
extern unsigned char torch_turns, dark;
extern unsigned char locked[];               /* per room, a bit per wall (1 << dir) */
extern unsigned long carried_gold, carried_xp;
extern char gbase[2][20];                    /* the groups' names (singular) */
extern unsigned char gac[2];                 /* and armour class */
void group_info(Contents *c);                /* fills gbase/gac */
void group_name(unsigned char gi, Contents *c); /* "3 Orcs" onto lb */
void plural(char *dst, const char *name, unsigned char n);

/* --- dungeon (dungeon.c, explore overlay; rooms[] are resident in main.c) ------------- */
#define DGRID 28
#define DMAX_ROOMS 12
#define DMAX_SEGS 6
typedef struct {
  signed char dir, to, off;
  unsigned char segc;
  signed char sd[DMAX_SEGS], sl[DMAX_SEGS];
} Exit;
typedef struct {
  signed char x, y, w, h;
  unsigned char content, line, visited, calm, nexit;
  Exit ex[4];
} Room;
enum { DC_EMPTY, DC_MONSTER, DC_TRAP, DC_TREASURE, DC_STAIRS };
extern Room rooms[DMAX_ROOMS];
extern Contents rc[DMAX_ROOMS];
extern unsigned char room_count, start_room, stairs_room;
extern unsigned char dfloor[DGRID][DGRID];
void dungeon_generate(unsigned char target);
const char *room_text(unsigned char i);
extern const signed char DX[4], DY[4];
extern const char DIRS[4];
extern signed char px[32], py[32];
unsigned char passage(const Room *r, const Exit *e);

/* --- screen (main.c) ------------------------------------------------------------------ */
extern char lb[100];
void at(unsigned char x, unsigned char y, const char *s);
void clear_line(unsigned char y);
void ls(const char *s);
void lsi(const char *s);                     /* inverse video: a log label */
void ln(int n);
void lul(unsigned long n);
void say(void);
void sayf(const char *s);
void clear_log(void);
void draw_log(void);
unsigned char print_wrapped(unsigned char y, const char *s);  /* returns rows used */
unsigned char prompt_rows(const char *s);    /* rows a prompt(s) would wrap to, undrawn */
void rule(unsigned char y);
void prompt(const char *s);                  /* rows 22-23, word-wrapped */
char key(const char *allowed);
void wait_key(void);
/* the dungeon screen (gfx.c, in low memory): pictures, captions, log, map, prompt */
extern unsigned char dun;                    /* it's up: say() and prompt() go there */
void draw_hero(void);                        /* the hero's caption */
void draw_foes(Contents *c);                 /* the monsters' caption */
extern const char *room_extra;               /* explore: a line about the room's contents */
void draw_room(void);                        /* the whole screen for rooms[cur] (opens it) */
void ds_show(unsigned char g);               /* combat: picture group g (attacker or target) */
void ds_fight(unsigned char target, const char *condition);  /* combat: target, "Bless 2img" */
void ds_log(const char *rows, unsigned char stride);
void ds_prompt(const char *s);

/* --- overlays and assets (main.c) ----------------------------------------------------- */
enum { OV_TOWN, OV_EXPLORE, OV_COMBAT, OV_LEVEL, OV_MAP };
void ov_load(unsigned char n);
enum { FIGHT_WON, FIGHT_FLED, FIGHT_DIED, FIGHT_PEACE };
/* from explore: each swaps in another overlay and comes back */
unsigned char fight(unsigned char room);
void build_level(unsigned char level);
void wander(unsigned char room);
void show_map(const char *l1, const char *l2, const char *l3);

/* overlay entry points */
unsigned char town_title(void);              /* town.c: 0 = nothing chosen */
unsigned char town_menu(void);               /* town.c: start level, 0 = quit */
void town_end(unsigned char result);         /* town.c: fallen / victorious */
enum { EXP_DIED, EXP_HOME, EXP_VICTORY };
unsigned char expedition(unsigned char level); /* explore.c */
unsigned char combat_run(unsigned char room);  /* combat.c */
void level_build(unsigned char level);         /* level.c */
void level_wander(unsigned char room);
void draw_map(const char *l1, const char *l2, const char *l3);  /* map.c */

/* --- graphics (gfx.c) ------------------------------------------------------------------ */
extern unsigned char nbanks;
extern unsigned char xex_mode;   /* delve.xex: everything preloaded, no saving */
void gfx_portrait(unsigned char idx, const char *l1, const char *l2, const char *l3);
void gfx_title(const char *big, const char *const *lines);
void gfx_end(void);
void gfx_begin_map(const char *l1, const char *l2, const char *l3);
unsigned char *gfx_line(unsigned char y);
void gfx_show(void);
#define GFX_LINES 168
void pmg_init(void);                                 /* once at start-up (pmgnum.s) */
/* a floating combat number over a dungeon-screen panel (x: FX_HERO/FX_ENC in combat.c);
 * n negative shows red (damage), positive shows green (heal); clamped to +-99 */
void __fastcall__ gfx_fxnum(unsigned char x, int n);

#endif

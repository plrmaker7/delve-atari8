/* Town (town overlay): the title screen, a new hero, and the town between expeditions, as
 * on the board (delve_ui.cpp): banked gold is experience, levels are gained at home, the
 * temple sells potions (house prices) and the enchanter improves weapon and armour. One
 * life: a fallen hero is gone. */
#include <string.h>
#include <conio.h>
#include "delve.h"
#pragma code-name ("OV1CODE")
#pragma rodata-name ("OV1RODATA")
#pragma data-name ("OV1DATA")
#pragma bss-name ("OV1BSS")
#include "gen/gen_tables.h"

#define POTION_MAX 5
static const unsigned POTION_GP[2] = { 100, 300 };
static const unsigned ENCHANT_GP[4] = { 0, 1000, 4000, 10000 };   /* weapon to +1, +2, +3 */
static const unsigned ARMOR_GP[4] = { 0, 1500, 6000, 15000 };     /* armour to +1, +2, +3 */

/* --- top heroes: sector 510, just above the saved hero (mkatr.py leaves it empty) -------- */
#define HISCORE_SECTOR 510
#define HISCORE_VERSION 1
#define HISCORE_MAX 9
enum { HI_DIED, HI_VICTORY, HI_RETIRED };
static const char *const HI_TAG[3] = { "fallen", "legend", "retired" };
typedef struct {
  unsigned char cls, level, deepest, outcome;
  unsigned long xp, gold;
} HiEntry;                                     /* 12 bytes: no struct padding on this target */
static unsigned char hi_count;
static HiEntry hi[HISCORE_MAX];

static unsigned char hi_sum(void) {
  unsigned char i, t = 0x5A;
  for (i = 0; i < 127; i++) t += XBUF[i];
  return t;
}
static void hi_load(void) {
  hi_count = 0;
  if (disk_read(HISCORE_SECTOR) != 1 || memcmp(XBUF, "DLHS", 4) || XBUF[4] != HISCORE_VERSION || XBUF[127] != hi_sum()) return;
  hi_count = XBUF[5];
  if (hi_count > HISCORE_MAX) hi_count = HISCORE_MAX;
  memcpy(hi, XBUF + 8, hi_count * sizeof(HiEntry));
}
static void hi_save(void) {
  memset(XBUF, 0, 128);
  memcpy(XBUF, "DLHS", 4);
  XBUF[4] = HISCORE_VERSION;
  XBUF[5] = hi_count;
  memcpy(XBUF + 8, hi, hi_count * sizeof(HiEntry));
  XBUF[127] = hi_sum();
  disk_write(HISCORE_SECTOR);
}
/* true if a outranks b: higher XP, then deepest, then gold */
static unsigned char hi_better(const HiEntry *a, const HiEntry *b) {
  if (a->xp != b->xp) return a->xp > b->xp;
  if (a->deepest != b->deepest) return a->deepest > b->deepest;
  return a->gold > b->gold;
}
static void hiscore_record(unsigned char outcome) {
  HiEntry e;
  unsigned char pos, i;
  if (xex_mode) return;   /* delve.xex has no disk to save to */
  e.cls = hero.cls; e.level = level_for_xp(); e.deepest = hero.deepest;
  e.outcome = outcome; e.xp = hero.xp; e.gold = hero.gold;
  hi_load();
  for (pos = 0; pos < hi_count && hi_better(&hi[pos], &e); pos++) ;
  if (pos >= HISCORE_MAX) return;              /* doesn't make the list */
  i = hi_count < HISCORE_MAX ? hi_count : HISCORE_MAX - 1;
  for (; i > pos; i--) hi[i] = hi[i - 1];
  hi[pos] = e;
  if (hi_count < HISCORE_MAX) hi_count++;
  hi_save();
}
static void show_hiscores(void) {
  unsigned char i;
  hi_load();
  clrscr();
  at(2, 0, "TOP HEROES");
  rule(1);
  if (!hi_count) at(2, 3, "No heroes recorded yet.");
  for (i = 0; i < hi_count; i++) {
    lb[0] = 0;
    ln(i + 1); ls(". "); ls(HERO_NAME[hi[i].cls]); ls(" the "); ls(HERO_CLASS[hi[i].cls]);
    ls(" - "); ls(HI_TAG[hi[i].outcome]);
    at(1, 2 + i * 2, lb);
    lb[0] = 0;
    ls("   L"); ln(hi[i].level); ls("  D"); ln(hi[i].deepest); ls("  "); lul(hi[i].xp); ls(" XP  "); lul(hi[i].gold); ls(" gp");
    at(1, 3 + i * 2, lb);
    lb[0] = 0;
  }
  prompt("Press any key.");
  cgetc();
  prompt("");
}

/* --- monster gallery: sector 509's "seen" bitmap, set by combat.c's mark_seen -------------- */
#define SEEN_SECTOR 509
#define SEEN_TOTAL (MONSTER_COUNT + 6)   /* 103 monsters + 6 dragon colours */
#define GPAGE 9
static unsigned char seen[(SEEN_TOTAL + 7) / 8];
static const char *const DRAGON_DESC[6] = {
  "Breathes a line of acid.",
  "Breathes a bolt of lightning.",
  "Breathes a cloud of poisonous gas.",
  "Breathes a cone of fire.",
  "Breathes a cone of cold.",
  "Breathes a cloud of weakening gas.",
};

static unsigned char sm_sum(void) {
  unsigned char i, t = 0x5A;
  for (i = 0; i < 127; i++) t += XBUF[i];
  return t;
}
static void seen_load(void) {
  memset(seen, 0, sizeof(seen));
  if (disk_read(SEEN_SECTOR) != 1 || memcmp(XBUF, "DLSM", 4) || XBUF[127] != sm_sum()) return;
  memcpy(seen, XBUF + 8, sizeof(seen));
}
static unsigned char is_seen(unsigned char idx) { return seen[idx >> 3] & (1 << (idx & 7)); }

static void gallery_name(unsigned char idx) {
  MonRec m;
  if (idx < MONSTER_COUNT) { mon_get(idx, &m); ls(m.name); }
  else { ls(DRAGON_COLOR[idx - MONSTER_COUNT]); ls(" Dragon"); }
}

static void show_monster(unsigned char idx) {
  MonRec m;
  char desc[DESC_WIDTH];
  if (idx < MONSTER_COUNT) {
    unsigned off;
    unsigned char bank;
    mon_get(idx, &m);
    bank = desc_bank(m.desc, &off);
    if (bank) {
      unsigned char n = DESC_WIDTH / 128, i;
      for (i = 0; i < n; i++) { xmem_read(bank, off + i * 128u, 128); memcpy(desc + i * 128, XBUF, 128); }
    } else desc_stream(m.desc, desc);
  } else {
    unsigned char c = idx - MONSTER_COUNT;
    dragon_rec(c, DRAGON_HD[c], 4, &m);
    strcpy(desc, DRAGON_DESC[c]);
  }
  if (m.portrait != 255) {
    gfx_portrait(m.portrait, m.name, "", "Press any key.");
    cgetc();
    gfx_end();
  }
  clrscr();
  at(2, 0, m.name);
  rule(1);
  lb[0] = 0;
  ls("AC "); ln(m.ac); ls("   HD "); ln(m.hd);
  if (m.hd_mod > 0) { ls("+"); ln(m.hd_mod); } else if (m.hd_mod < 0) ln(m.hd_mod);
  at(2, 3, lb);
  if (desc[0]) print_wrapped(5, desc);
  wait_key();
}

static void show_gallery(unsigned char all) {
  unsigned char page = 0, total, n, i, j, k, idx[GPAGE];
  char allowed[16];
  seen_load();
  total = 0;
  for (i = 0; i < SEEN_TOTAL; i++) if (all || is_seen(i)) total++;
  if (!total) {
    clrscr();
    at(2, 0, "MONSTER GALLERY");
    rule(1);
    at(2, 3, "No monsters encountered yet.");
    prompt("Press any key.");
    cgetc();
    prompt("");
    return;
  }
  for (;;) {
    clrscr();
    at(2, 0, "MONSTER GALLERY");
    rule(1);
    n = 0; j = 0;
    for (i = 0; i < SEEN_TOTAL && n < GPAGE; i++) {
      if (!(all || is_seen(i))) continue;
      if (j++ < page * GPAGE) continue;
      idx[n] = i;
      lb[0] = 0;
      ln(n + 1); ls(") ");
      gallery_name(i);
      at(1, 2 + n, lb);
      n++;
    }
    memcpy(allowed, "123456789", n);
    allowed[n] = 0;
    strcat(allowed, "X");
    if (page > 0) strcat(allowed, "P");
    if ((unsigned)(page + 1) * GPAGE < total) strcat(allowed, "N");
    lb[0] = 0;
    ls("Page "); ln(page + 1); ls("  X)exit");
    if (page > 0) ls("  P)rev");
    if ((unsigned)(page + 1) * GPAGE < total) ls("  N)ext");
    prompt(lb);
    lb[0] = 0;
    k = key(allowed);
    prompt("");
    if (k == 'X') return;
    if (k == 'N') { page++; continue; }
    if (k == 'P') { page--; continue; }
    show_monster(idx[k - '1']);
  }
}

unsigned char town_title(void) {
  static const char *lines[5];
  static char ram[40], cont[40];
  static HeroState saved;
  unsigned char cls, have = load_game();
  char k;
  if (have) saved = hero;
  lb[0] = 0;
  ls("  10 levels deep  -  "); ln(nbanks * 16); ls("K RAM");
  strcpy(ram, lb);
  lb[0] = 0;
  if (have) {
    ls("  \xC3 Continue: "); ls(HERO_NAME[saved.cls]); ls(", level "); ln(saved.level);   /* inverse C */
    strcpy(cont, lb);
    lb[0] = 0;
  }
  lines[0] = ram;
  lines[1] = have ? cont : xex_mode ? "  (No saving here: use the ATR disk.)" : "";
  lines[2] = "  \xB1 Brannoc, Fighter   \xB3 Quill, Thief";   /* inverse digits */
  lines[3] = "  \xB2 Sister Wyn, Cleric \xB4 Maelis, Mage";
  lines[4] = "  T)op heroes  G)allery";
  music_on();
  gfx_title("    D E L V E !", lines);
  k = key(have ? "1234CTGM" : "1234TGM");   /* M: hidden - the full bestiary, seen or not */
  music_off();
  gfx_end();
  if (k == 'T') { show_hiscores(); return 0; }
  if (k == 'G') { show_gallery(0); return 0; }
  if (k == 'M') { show_gallery(1); return 0; }
  if (k == 'C') {
    hero = saved;
    hero_rest();
    lb[0] = 0;
    ls("Level "); ln(hero.level); ls(" "); ls(HERO_CLASS[hero.cls]); ls(", "); lul(hero.gold); ls(" gp");
    strcpy(ram, lb);
    lb[0] = 0;
    gfx_portrait(hero.cls, HERO_NAME[hero.cls], ram, "Welcome back. Press any key.");
    cgetc();
    gfx_end();
    gfx_portrait(TOWN_PORTRAIT, "THE TOWN", "Between delves, you rest here.", "Press any key.");
    cgetc();
    gfx_end();
    return 1;
  }
  cls = k - '1';
  memset(&hero, 0, sizeof(hero));
  hero.cls = cls;
  hero.level = 1;
  hero.deepest = 1;
  hero.potions[0] = 1;
  hero.torches = TORCHES_START;
  hero_rest();
  start_level = 1;
  lb[0] = 0;
  ls("HP "); ln(hero.hp_max); ls("  AC "); ln(hero_ac()); ls("  "); ls(HERO_WEAPON[cls]);
  strcpy(ram, lb);
  lb[0] = 0;
  gfx_portrait(cls, HERO_CLASS[cls], ram, "Press any key to go to town.");
  cgetc();
  gfx_end();
  gfx_portrait(TOWN_PORTRAIT, "THE TOWN", "Between delves, you rest here.", "Press any key.");
  cgetc();
  gfx_end();
  return 1;
}

static void line_at(unsigned char y) { at(1, y, lb); lb[0] = 0; }

static void sheet(void) {
  clrscr();
  lb[0] = 0;
  ls("TOWN  -  "); ls(HERO_NAME[hero.cls]); ls(", level "); ln(hero.level); ls(" "); ls(HERO_CLASS[hero.cls]);
  line_at(0);
  rule(1);
  ls("HP "); ln(hero.hp_max); ls("   AC "); ln(hero_ac()); ls("   to hit +"); ln(hero_tohit());
  ls("   save "); ln(hero_save());
  line_at(3);
  ls(HERO_WEAPON[hero.cls]); if (hero.weapon) { ls(" +"); ln(hero.weapon); }
  ls(",  armour"); if (hero.armor) { ls(" +"); ln(hero.armor); }
  line_at(4);
  ls("Gold "); lul(hero.gold); ls(" gp     XP "); lul(hero.xp);
  if (xp_next()) { ls(" / "); lul(xp_next()); }
  line_at(5);
  ls("Potions: "); ln(hero.potions[0]); ls(" Healing, "); ln(hero.potions[1]); ls(" Extra Healing");
  line_at(6);
  if (hero.cls == CLERIC || hero.cls == MAGE) {
    ls("Spells: "); ln(hero.spells[0]); ls("/"); ln(hero.spells[1]); ls("/"); ln(hero.spells[2]);
    ls(hero.cls == CLERIC ? " (Cure, Bless, Serious)" : " (Sleep/Missile, -, Fire/Bolt)");
    line_at(7);
  }
  ls("Torches: "); ln(hero.torches); ls("     Deepest level reached: "); ln(hero.deepest);
  line_at(8);
  ls("Rules: wander "); ls(rules & RULE_WANDER ? "on" : "off"); ls(" torch "); ls(rules & RULE_TORCH ? "on" : "off");
  ls(" stairs "); ls(rules & RULE_NOSTAIRS ? "off" : "on");
  line_at(2);
  rule(9);
  rule(21);
  draw_log();
}

/* The hero is saved in town: on coming home, and after buying or changing the rules. */
static unsigned char save_ok = 1;
static void autosave(void) {
  if (xex_mode) return;   /* delve.xex has no disk to save to */
  if (save_game(1)) { save_ok = 1; return; }
  if (save_ok) sayf("Couldn't save: is the disk write-protected?");
  save_ok = 0;
}

static void temple(void) {
  unsigned char k;
  prompt("Temple: H)ealing 100 gp, E)xtra 300 gp, or X to leave.");
  k = key("HEX");
  prompt("");
  if (k == 'X') return;
  k = k == 'E';
  if (hero.potions[k] >= POTION_MAX) { sayf("You can't carry more of those."); return; }
  if (hero.gold < POTION_GP[k]) { sayf("The priests want more gold than you have."); return; }
  hero.gold -= POTION_GP[k];   /* banked gold only: the XP it earned stays */
  hero.potions[k]++;
  sayf(k ? "You buy a potion of Extra Healing." : "You buy a potion of Healing.");
  sfx(SFX_GOLD);
  autosave();
}

/* Supplies: torches in bundles of 6 for 1 gp (ordinary equipment in the book), up to a pack's worth. */
static void supplies(void) {
  unsigned char n;
  for (;;) {
    lb[0] = 0;
    ls("Supplies: B)uy 6 torches for 1 gp (you have "); ln(hero.torches); ls("), X to leave.");
    prompt(lb);
    lb[0] = 0;
    if (key("BX") == 'X') { prompt(""); autosave(); return; }
    if (hero.torches >= TORCHES_MAX) { sayf("Your pack can't hold more torches."); continue; }
    if (!hero.gold) { sayf("You haven't a gold piece to spare."); continue; }
    n = TORCHES_MAX - hero.torches < 6 ? TORCHES_MAX - hero.torches : 6;
    hero.gold--;
    hero.torches += n;
    ls("You buy "); ln(n); ls(" torches."); say();
    sfx(SFX_GOLD);
    sheet();
  }
}

/* Optional rules (as on the board), for a harder, classic game. */
static void rules_menu(void) {
  unsigned char k;
  sayf("Wandering: 1 in 6 when you go back through rooms, rest, or rattle a locked door.");
  sayf("Torches: each burns 6 turns; buy them at Supplies. In the dark: -4 to hit, surprised on 1-4.");
  sayf("Stairs: whether a level's map marks the stairs down, once you've found them.");
  for (;;) {
    lb[0] = 0;
    ls("Rules: W)andering "); ls(rules & RULE_WANDER ? "ON" : "off"); ls("  T)orches "); ls(rules & RULE_TORCH ? "ON" : "off");
    ls("  S)tairs "); ls(rules & RULE_NOSTAIRS ? "off" : "ON"); ls("  X to leave");
    prompt(lb);
    lb[0] = 0;
    k = key("WTSX");
    prompt("");
    if (k == 'X') { autosave(); return; }
    rules ^= k == 'W' ? RULE_WANDER : k == 'T' ? RULE_TORCH : RULE_NOSTAIRS;
    sheet();
  }
}

static void enchanter(void) {
  unsigned char k, have;
  unsigned price;
  lb[0] = 0;
  ls("Enchanter: W)eapon");
  if (hero.weapon < 3) { ls(" to +"); ln(hero.weapon + 1); ls(" "); ln(ENCHANT_GP[hero.weapon + 1]); ls(" gp"); }
  ls(", A)rmour");
  if (hero.armor < 3) { ls(" to +"); ln(hero.armor + 1); ls(" "); ln(ARMOR_GP[hero.armor + 1]); ls(" gp"); }
  ls(", X to leave.");
  prompt(lb);
  lb[0] = 0;
  k = key("WAX");
  prompt("");
  if (k == 'X') return;
  have = k == 'W' ? hero.weapon : hero.armor;
  if (have >= 3) { sayf("It's as strong as magic makes it."); return; }
  price = k == 'W' ? ENCHANT_GP[have + 1] : ARMOR_GP[have + 1];
  if (hero.gold < price) { sayf("The enchanter wants more gold than you have."); return; }
  hero.gold -= price;
  if (k == 'W') hero.weapon++; else hero.armor++;
  sayf(k == 'W' ? "Your weapon hums with new power." : "Your armour gleams with new power.");
  sfx(SFX_MAGIC);
  autosave();
}

unsigned char town_menu(void) {
  unsigned char l = level_for_xp(), k;
  if (l > hero.level + hero.drained) {
    lb[0] = 0;
    ls("You are now level "); ln(l); ls("!"); say();
    sfx(SFX_WIN);
  }
  hero.level = l;   /* levels drained below come back with rest */
  hero_rest();
  if (start_level > hero.deepest) start_level = hero.deepest;
  if (!start_level) start_level = 1;
  autosave();
  for (;;) {
    sheet();
    lb[0] = 0;
    ls("D)elve from level "); ln(start_level);
    if (hero.deepest > 1) ls(" (+/- to change)");
    ls("  T)emple  S)upplies  E)nchanter  R)ules  H)ero  Q)uit");
    prompt(lb);
    lb[0] = 0;
    k = key("DTSERHQ+-=_");
    prompt("");
    switch (k) {
      case 'D': clear_log(); return start_level;
      case 'T': temple(); break;
      case 'E': enchanter(); break;
      case 'R': rules_menu(); break;
      case 'S': supplies(); break;
      case '+': case '=': if (start_level < hero.deepest) start_level++; break;
      case '-': case '_': if (start_level > 1) start_level--; break;
      case 'H':
        lb[0] = 0; ls("Level "); ln(hero.level); ls(" "); ls(HERO_CLASS[hero.cls]);
        gfx_portrait(hero.cls, HERO_NAME[hero.cls], lb, "Press any key.");
        lb[0] = 0;
        cgetc();
        gfx_end();
        break;
      case 'Q':
        prompt("Retire this hero? Y)es N)o");
        if (key("YN") == 'Y') { hiscore_record(HI_RETIRED); save_game(0); clear_log(); return 0; }
        prompt("");
        break;
    }
  }
}

void town_end(unsigned char result) {
  static char line1[40], line3[40];
  hiscore_record(result == EXP_VICTORY ? HI_VICTORY : HI_DIED);
  save_game(0);   /* one life: a fallen hero's tale ends; a legend retires */
  if (result != EXP_VICTORY) {
    lb[0] = 0;
    ls(HERO_NAME[hero.cls]); ls(", level "); ln(level_for_xp()); ls(" "); ls(HERO_CLASS[hero.cls]);
    strcpy(line1, lb);
    lb[0] = 0;
    ls("Deepest "); ln(hero.deepest); ls("  "); lul(hero.xp); ls(" XP  "); lul(hero.gold); ls(" gp");
    strcpy(line3, lb);
    lb[0] = 0;
    gfx_portrait(hero.cls, line1, "The dungeon has claimed another.", line3);
    cgetc();
    gfx_end();
  }
  clrscr();
  lb[0] = 0;
  if (result == EXP_VICTORY) {
    sfx(SFX_WIN);
    at(2, 8, "The deepest lair is cleared.");
    ls(HERO_NAME[hero.cls]); ls(" the "); ls(HERO_CLASS[hero.cls]); ls(" is a legend.");
  } else {
    at(2, 8, "Fallen in the dark.");
    ls(HERO_NAME[hero.cls]); ls(", level "); ln(level_for_xp()); ls(" "); ls(HERO_CLASS[hero.cls]);
  }
  at(2, 10, lb);
  lb[0] = 0;
  ls("Deepest level "); ln(hero.deepest); ls(", "); lul(hero.xp); ls(" XP");
  at(2, 11, lb);
  lb[0] = 0;
  lul(hero.gold); ls(" gp banked");
  at(2, 12, lb);
  lb[0] = 0;
  clear_log();
  wait_key();
}

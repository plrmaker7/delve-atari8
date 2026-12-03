/* Fighting (combat overlay): the board's fight engine (firmware/src/delve_combat.cpp) for
 * up to two groups. Surprise 1-2 on d6 (1-3 for some), 2d6 reaction, d6 initiative a side,
 * heroes hit on d20 + to-hit >= [AC], monsters on d20 + HD >= [AC]; Sleep by hit dice,
 * Magic Missile, Fireball, Lightning Bolt, Cure Light and Serious Wounds, Bless, turning
 * the undead, potions. Monster specials: several attacks, breath, poison, paralysis, level
 * drain, stone, strength and blood drain, hugs, regeneration, magic-only and half damage,
 * magic resistance. House rules: at most 2 monsters reach the hero, morale at a group's
 * first loss and below half (1-2 on d6 and they flee), death at 0 hp, and a few details of
 * the specials (as the board).
 *
 * The groups' numbers and hit points stay in rc[] (resident), so a hero who runs finds
 * the room as it was left. Mechanics are Open Game Content (OGL 1.0a). */
#include <string.h>
#include <stdlib.h>
#include <conio.h>
#include <ctype.h>
#include <peekpoke.h>
#include "delve.h"
#define WANT_TURN
#pragma code-name ("OV3CODE")
#pragma rodata-name ("OV3RODATA")
#pragma data-name ("OV3DATA")
#pragma bss-name ("OV3BSS")
#include "gen/gen_tables.h"

/* --- monster gallery: mark a monster index (0-102) or MONSTER_COUNT+dragon-colour (103-108)
 * as seen, in a bitmap at sector 509 (town.c's gallery reads it back; same manual-layout +
 * checksum convention as the save and top-heroes sectors). */
#define SEEN_SECTOR 509
static unsigned char seen_sum(void) {
  unsigned char i, t = 0x5A;
  for (i = 0; i < 127; i++) t += XBUF[i];
  return t;
}
static void mark_seen(unsigned char idx) {
  unsigned char byte = idx >> 3, bit = 1 << (idx & 7);
  if (xex_mode) return;   /* delve.xex has no disk to save to */
  if (disk_read(SEEN_SECTOR) != 1 || memcmp(XBUF, "DLSM", 4) || XBUF[127] != seen_sum()) {
    memset(XBUF, 0, 128);
    memcpy(XBUF, "DLSM", 4);
    XBUF[4] = 1;
  }
  if (XBUF[8 + byte] & bit) return;   /* already known: skip the write */
  XBUF[8 + byte] |= bit;
  XBUF[127] = seen_sum();
  disk_write(SEEN_SECTOR);
}

#define REACH 2
static Contents *c;
static MonRec fr[2];
static unsigned char maxhp[2][GMAX], start_count[2], lost_one[2], first_ck[2], half_ck[2], breaths[2], webbed[2];
static unsigned char nf, target, round_no, blessed, helpless, weakness, str_loss, turned, backstab, images, shooting;
/* round 1's missile: the Fighter's bow (2 arrows), slings, the Magic-User's thrown dagger */
static const unsigned char MISSILE_DIE[4] = { 6, 4, 4, 4 };

#define G(i) (&c->g[i])
#define ALIVE(i) (G(i)->count)

/* --- effects on the dungeon screen's pictures (GTIA mode 9: 2 pixels a byte, 16 shades of
 * the hue in COLBK, shadow 712). The hero's panel is bytes 2-17 of lines 0-87, the monster's
 * 22-37, with black on either side (0-1, 18-21, 38-39), so a panel can slide a byte or two
 * and back without losing anything. Each effect runs while its sound plays. --- */
#define FX_LINES 88
#define FX_HERO  2
#define FX_ENC   22
#define COLOR4   712
#define RTCLOK   0x14
#define SFX_WAIT() while (sfx_busy)
extern unsigned char ds_on;
static unsigned char under[2][76];                 /* what the slash covers */

static void frames(unsigned char n) {
  unsigned char t;
  while (n--) { t = PEEK(RTCLOK); while (PEEK(RTCLOK) == t) ; }
}

/* slides a panel from byte offset `from` to `to` (each -2..1), clearing what it uncovers */
static void fx_move(unsigned char x, signed char from, signed char to) {
  unsigned char y, *p;
  for (y = 0; y < FX_LINES; y++) {
    p = gfx_line(y) + x;
    memmove(p + to, p + from, 16);
    if (to > from) memset(p + from, 0, to - from);
    else memset(p + to + 16, 0, from - to);
  }
}

/* a shudder: right, left, back */
static void fx_shake(unsigned char x) {
  fx_move(x, 0, 1); frames(2);
  fx_move(x, 1, -1); frames(2);
  fx_move(x, -1, 0);
}

/* the hero's blow: a bright diagonal slash drawn across the monster, then it shudders */
static void fx_slash(void) {
  unsigned char y, px, *p, *b;
  if (!ds_on) return;
  for (y = 0; y < 76; y++) {
    p = gfx_line(y + 6) + FX_ENC;
    px = 28 - (unsigned char)((unsigned)y * 25 / 75);   /* top right to bottom left */
    b = p + (px >> 1);
    under[0][y] = b[0]; under[1][y] = b[1];
    if (px & 1) { b[0] |= 0x0F; b[1] |= 0xF0; } else b[0] = 0xFF;
    if ((y & 15) == 15) frames(1);
  }
  frames(5);
  for (y = 0; y < 76; y++) {
    b = gfx_line(y + 6) + FX_ENC + ((28 - (unsigned char)((unsigned)y * 25 / 75)) >> 1);
    b[0] = under[0][y]; b[1] = under[1][y];
  }
  fx_shake(FX_ENC);
}

static void fx_invert(void) {
  unsigned char y, k, *p;
  for (y = 0; y < FX_LINES; y++)
    for (p = gfx_line(y) + FX_ENC, k = 16; k--; ) p[k] ^= 0xFF;
}

/* Fireball or Lightning Bolt: the monster flickers to its negative, the band flashes */
static void fx_blast(unsigned char hue) {
  unsigned char old = PEEK(COLOR4), i;
  if (!ds_on) return;
  POKE(COLOR4, hue);
  for (i = 0; i < 4; i++) { fx_invert(); frames(i & 1 ? 2 : 4); }
  POKE(COLOR4, old);
}

/* a monster attacks: its picture lunges at the hero and back */
static void fx_lunge(void) {
  if (!ds_on) return;
  fx_move(FX_ENC, 0, -1); frames(1);
  fx_move(FX_ENC, -1, -2); frames(4);
  fx_move(FX_ENC, -2, -1); frames(1);
  fx_move(FX_ENC, -1, 0);
}

/* the hero is hurt: the picture band and border flash red (orange for fire), the hero reels */
static void fx_hurt(unsigned char hue) {
  unsigned char old = PEEK(COLOR4);
  if (!ds_on) return;
  POKE(COLOR4, hue);
  fx_shake(FX_HERO);
  frames(4);
  POKE(COLOR4, old);
}

/* A floating damage/heal number over the hero or encounter panel (pmgnum.s, Player/Missile
 * graphics): red for damage (n<0), green for heal (n>0), fading away on its own. */
static void fx_number(unsigned char x, int n) {
  if (!ds_on) return;
  gfx_fxnum(x, n);
}

/* The captions and encounter panel: the targeted group's picture, the hero's condition. */
static void status(void) {
  lb[0] = 0;
  if (blessed) ls("Bless ");
  if (images) { ln(images); ls("img "); }
  if (helpless) ls("Para ");
  if (weakness) { ls("Wk-"); ln(weakness); ls(" "); }
  if (str_loss) { ls("St-"); ln(str_loss); }
  ds_fight(target, lb);
  lb[0] = 0;
}

static unsigned char any_left(void) {
  unsigned char g;
  for (g = 0; g < nf; g++)
    if (ALIVE(g) && !(fr[g].flags & F_PASSIVE)) return 1;
  return 0;
}

static void pick_target(void) {
  if (!ALIVE(target) || (fr[target].flags & F_PASSIVE)) target = target ^ 1;
  if (target >= nf) target = 0;
}

static void the(unsigned char g) { ls("the "); ls(gbase[g]); }

/* Removes slot s of group g (slain, slept, routed or turned: all count as defeated). */
static void kill(unsigned char g, unsigned char s) {
  Group *gr = G(g);
  memmove(&gr->hp[s], &gr->hp[s + 1], GMAX - 1 - s);
  memmove(&maxhp[g][s], &maxhp[g][s + 1], GMAX - 1 - s);
  gr->count--;
  lost_one[g] = 1;
  carried_xp += fr[g].xp;
}

/* Damage to group g's front creature; true if it fell. Adds to lb. */
static unsigned char hurt_foe(unsigned char g, int dmg) {
  Group *gr = G(g);
  fx_number(FX_ENC, -dmg);
  if (dmg >= gr->hp[0]) {
    ls(": "); the(g); ls(" falls.");
    kill(g, 0);
    return 1;
  }
  gr->hp[0] -= dmg;
  ls(".");
  return 0;
}

static unsigned char save_vs(unsigned char bonus) {
  unsigned char need = hero_save() > bonus + 2 ? hero_save() - bonus : 2, r = d(20);
  ls(" Save "); ln(r); ls(" vs "); ln(need);
  if (r >= need) { ls(": made it."); return 1; }
  ls(": failed.");
  return 0;
}

static unsigned char resisted(unsigned char g) {
  if (fr[g].mres && d(100) <= fr[g].mres) {
    ls("The "); ls(gbase[g]); ls(" shrugs the spell off."); say();
    return 1;
  }
  return 0;
}

/* --- the hero's actions -------------------------------------------------------------------- */
static unsigned char small(unsigned char g) { return fr[g].hd < 1 || (fr[g].hd == 1 && !(fr[g].flags & F_PLUS)); }

static void attack(void) {
  unsigned char g = target, n, i, r;
  int need, dmg, bonus;
  MonRec *f = &fr[g];
  ds_show(g);
  if (shooting) n = hero.cls == FIGHTER ? 2 : 1;          /* a bow looses 2 arrows a round */
  else n = hero.cls == FIGHTER && small(g) ? hero.level : 1;  /* Fighters: 1 attack a level vs weak foes */
  for (i = 0; i < n && ALIVE(g); i++) {
    r = d(20);
    bonus = hero_tohit() + (shooting ? 0 : hero.weapon) + blessed - weakness + (backstab ? 4 : 0)
            - (f->flags & F_AVERTED ? 4 : 0) + (webbed[g] ? 2 : 0) - (dark ? 4 : 0);
    need = (int)f->ac - bonus;
    if (need < 2) need = 2;
    ls(shooting ? (hero.cls == MAGE ? "You throw a dagger at " : "You shoot at ") : "You strike at ");
    the(g); ls(": "); ln(r); ls(" vs "); ln(need);
    if (r < need) { ls(", a miss."); say(); sfx(SFX_MISS); continue; }
    dmg = shooting ? d(MISSILE_DIE[hero.cls]) - str_loss : d(WEAPON_DIE[hero.cls]) + hero.weapon - str_loss;
    if (dmg < 1) dmg = 1;
    if (backstab) { dmg *= 2; ls(", backstab!"); }
    else ls(", a hit");
    if ((f->flags & F_MAGIC_ONLY) && (!hero.weapon || shooting)) { ls(", but it passes harmlessly through."); say(); sfx(SFX_MISS); continue; }
    if ((f->flags & F_HALF_NONMAGIC) && (!hero.weapon || shooting)) dmg = dmg > 1 ? dmg / 2 : 1;
    ls(" ("); ln(dmg); ls(")");
    hurt_foe(g, dmg);
    say();
    sfx_play(SFX_HIT);
    fx_slash();
    SFX_WAIT();
  }
  backstab = 0;
  shooting = 0;
}

/* Web: the target group is stuck for 1d4+1 rounds (halved for 7 HD and more), and +2 to hit. */
static char nm[24];
static void cast_web(void) {
  unsigned char n = d(4) + 1;
  hero.spells[1]--;
  sfx(SFX_MAGIC);
  if (resisted(target)) return;
  if (fr[target].hd >= 7) n = (n + 1) / 2;
  webbed[target] = n;
  plural(nm, gbase[target], G(target)->count);
  ls("Web: the "); ls(nm); ls(G(target)->count > 1 ? " are" : " is"); ls(" stuck for "); ln(n); ls(" rounds."); say();
}

static void cast_mirror(void) {
  hero.spells[1]--;
  images = d(4);
  sfx(SFX_MAGIC);
  ls("Mirror Image: "); ln(images); ls(images == 1 ? " copy of you shimmers about." : " copies of you shimmer about."); say();
}

static void cast_sleep(void) {
  unsigned char g = target, n;
  MonRec *f = &fr[g];
  hero.spells[0]--;
  sfx(SFX_MAGIC);
  if (resisted(g)) return;
  if (f->flags & F_SLEEP_IMMUNE) { ls("The "); ls(gbase[g]); ls(" can't be put to sleep."); say(); return; }
  n = small(g) ? roll(2, 8) : f->hd <= 2 ? roll(2, 6) : f->hd == 3 ? d(6) : f->hd == 4 ? 1 : 0;
  if (!n) { ls("The "); ls(gbase[g]); ls(" is too mighty to sleep."); say(); return; }
  if (n > G(g)->count) n = G(g)->count;
  ls("Sleep: "); ln(n); ls(n == 1 ? " drops" : " drop"); ls(" asleep, and you finish them.");
  while (n--) kill(g, 0);
  say();
}

static void cast_missile(void) {
  unsigned char k, n = 1 + 2 * (hero.level / 5);
  int dmg = 0;
  hero.spells[0]--;
  ds_show(target);
  sfx(SFX_MAGIC);
  if (resisted(target)) return;
  for (k = 0; k < n; k++) dmg += d(4) + 1;
  ln(n); ls(n == 1 ? " magic missile strikes" : " magic missiles strike"); ls(" ("); ln(dmg); ls(")");
  hurt_foe(target, dmg);
  say();
  fx_slash();
}

/* Fireball (every foe) or Lightning Bolt (the target group): 1d6 a level, save for half. */
static void cast_blast(unsigned char all) {
  unsigned char g, s, caught = 0, fell = 0;
  int dmg;
  hero.spells[2]--;
  if (!all) ds_show(target);
  sfx(SFX_MAGIC);
  for (g = 0; g < nf; g++) {
    if (!all && g != target) continue;
    if (!ALIVE(g) || resisted(g)) continue;
    for (s = 0; s < G(g)->count;) {
      dmg = roll(hero.level, 6);
      if (d(20) >= fr[g].save) dmg /= 2;
      caught++;
      if (dmg >= G(g)->hp[s]) { kill(g, s); fell++; }
      else G(g)->hp[s++] -= dmg;
    }
  }
  fx_blast(all ? 0x20 : 0x00);         /* orange fire, white lightning */
  ls(all ? "The fireball" : "The bolt"); ls(" catches "); ln(caught); ls(caught == 1 ? " foe; " : " foes; "); ln(fell); ls(" fall.");
  say();
}

static void heal(int n, const char *what) {
  hero.hp += n;
  if (hero.hp > hero.hp_max) hero.hp = hero.hp_max;
  ls(what); ls(": +"); ln(n); ls(" hp."); say();
  sfx(SFX_MAGIC);
  fx_number(FX_HERO, n);
}

static void turn_undead(void) {
  unsigned char g = target, need, n, r;
  if (!(fr[g].flags & F_UNDEAD)) g ^= 1;
  turned = 1;
  need = TURN[hero.level - 1][fr[g].undead - 1];
  sfx(SFX_MAGIC);
  ls("You raise your holy symbol against "); the(g);
  if (!need) { ls(": it is too strong to turn."); say(); return; }
  if (need < 254) {
    r = roll(2, 10);
    ls(": "); ln(r); ls(" vs "); ln(need);
    if (r < need) { ls(". It comes on."); say(); return; }
  }
  n = roll(2, 6);
  if (n > G(g)->count) n = G(g)->count;
  ls(". "); ln(n); ls(need == 255 ? " crumble to dust!" : " flee!");
  while (n--) kill(g, 0);
  say();
}

static void drink(void) {
  unsigned char k = hero.potions[0] ? 0 : 1;
  if (hero.potions[0] && hero.potions[1]) {
    prompt("Drink H)ealing or E)xtra Healing?");
    k = key("HE") == 'E';
  }
  hero.potions[k]--;
  heal(k ? roll(3, 8) + 3 : d(8) + 1, k ? "Extra Healing" : "Healing");
}

static unsigned char undead_here(void) {
  unsigned char g;
  for (g = 0; g < nf; g++)
    if (ALIVE(g) && (fr[g].flags & F_UNDEAD)) return 1;
  return 0;
}

/* Builds the hero's turn menu. shrt uses abbreviated labels, for when the full labels
 * would overflow the two-row prompt (a level 5+ Mage with every spell and a potion, in
 * round 1 or against two foes, needs more room than "A)ttack T)arget ... R)un" allows). */
static void build_menu(char *menu, char *allowed, unsigned char shrt) {
  unsigned char n = 1;
  strcpy(menu, shrt ? "A)tk" : "A)ttack");
  strcpy(allowed, "A");
  if (nf > 1 && ALIVE(0) && ALIVE(1)) { strcat(menu, shrt ? " T)gt" : " T)arget"); allowed[n++] = 'T'; }
  if (hero.cls == CLERIC) {
    if (hero.spells[0] && hero.hp < hero.hp_max) { strcat(menu, " C)ure"); allowed[n++] = 'C'; }
    if (hero.spells[1] && !blessed) { strcat(menu, " B)less"); allowed[n++] = 'B'; }
    if (hero.spells[2] && hero.hp < hero.hp_max) { strcat(menu, shrt ? " S)er" : " S)erious"); allowed[n++] = 'S'; }
    if (!turned && undead_here()) { strcat(menu, " U)Turn"); allowed[n++] = 'U'; }
  }
  if (round_no == 1) {
    strcat(menu, hero.cls == MAGE ? (shrt ? " O)Thr" : " O)Throw") : (shrt ? " O)Sht" : " O)Shoot"));
    allowed[n++] = 'O';
  }
  if (hero.cls == MAGE) {
    if (hero.spells[0]) { strcat(menu, shrt ? " S)lp M)sl" : " S)leep M)issile"); allowed[n++] = 'S'; allowed[n++] = 'M'; }
    if (hero.spells[1]) {
      strcat(menu, " W)eb"); allowed[n++] = 'W';
      if (!images) { strcat(menu, shrt ? " I)mg" : " I)mages"); allowed[n++] = 'I'; }
    }
    if (hero.spells[2]) { strcat(menu, shrt ? " F)ire L)tng" : " F)ireball L)ightning"); allowed[n++] = 'F'; allowed[n++] = 'L'; }
  }
  if (hero.potions[0] + hero.potions[1]) { strcat(menu, shrt ? " P)ot" : " P)otion"); allowed[n++] = 'P'; }
  strcat(menu, " R)un");
  allowed[n++] = 'R';
  allowed[n] = 0;
}

/* The hero's turn; returns 0 if the hero ran. */
static unsigned char hero_act(void) {
  char menu[100], allowed[16], k;
  if (helpless) {
    helpless--;
    sayf(helpless ? "You're paralysed and can't move." : "You can move again.");
    return 1;
  }
  for (;;) {
    pick_target();
    status();
    build_menu(menu, allowed, 0);
    if (prompt_rows(menu) > 2) build_menu(menu, allowed, 1);
    prompt(menu);
    k = key(allowed);
    prompt("");
    if (k != 'T') break;
    target ^= 1;
  }
  switch (k) {
    case 'A': attack(); break;
    case 'O': shooting = 1; backstab = 0; attack(); break;
    case 'W': cast_web(); break;
    case 'I': cast_mirror(); break;
    case 'C': hero.spells[0]--; heal(d(6) + 1, "Cure Light Wounds"); break;
    case 'B': hero.spells[1]--; blessed = 1; sayf("Bless: +1 to hit this fight."); sfx(SFX_MAGIC); break;
    case 'U': turn_undead(); break;
    case 'S':
      if (hero.cls == MAGE) cast_sleep();
      else { hero.spells[2]--; heal(roll(2, 6) + 2, "Cure Serious Wounds"); }
      break;
    case 'M': cast_missile(); break;
    case 'F': cast_blast(1); break;
    case 'L': cast_blast(0); break;
    case 'P': drink(); break;
    case 'R': return 0;
  }
  backstab = 0;
  status();
  return 1;
}

/* --- the monsters' turn ------------------------------------------------------------------- */
static void drain(void) {
  hero.drained++;
  if (hero.level <= 1) { hero.hp = 0; ls(" The last of your life drains away."); return; }
  hero.level--;
  hero.hp_max = hero_hp_for(hero.level);
  if (hero.hp > hero.hp_max) hero.hp = hero.hp_max;
  ls(" A level drains away (now "); ln(hero.level); ls(").");
}

static void one_attacker(unsigned char g, unsigned char s, unsigned char single) {
  MonRec *f = &fr[g];
  unsigned char k, cnt, r, hits = 0, swings = 0, top = 0, ex = 0, clr = hero.cls == CLERIC ? 2 : 0, bonus, popped = 0;
  int dmg = 0, x;
  Atk *a;
  ds_show(g);                                       /* picture the attacker */
  /* breath: dragons 3 a day each, likely to open with it; hell hounds 1-2 in 6 (house) */
  if ((f->flags & F_BREATH) && !single &&
      ((f->flags & F_DRAGON) ? breaths[g] && (round_no == 1 || d(6) <= 3) : d(6) <= 2)) {
    if (f->flags & F_DRAGON) breaths[g]--;
    the(g);
    if (f->flags & F_STONE_BREATH) {
      ls(" breathes a grey cloud!");
      if (!save_vs(0)) { ls(" You turn to stone."); hero.hp = 0; }
    } else {
      dmg = G(g)->hp[s];
      ls(" breathes for "); ln(dmg); ls("!");
      if (save_vs(0)) dmg /= 2;
      hero.hp -= dmg;
    }
    lb[0] = toupper(lb[0]);
    say();
    sfx_play(SFX_HURT);
    fx_lunge();
    fx_hurt(0x20);
    fx_number(FX_HERO, -dmg);
    SFX_WAIT();
    return;
  }
  bonus = f->hd + (f->flags & F_BERSERK ? 2 : 0);
  for (k = 0; k < f->natk; k++) {
    a = &f->atk[k];
    for (cnt = 0; cnt < a->count; cnt++) {
      r = d(20);
      if (r > top) top = r;
      swings++;
      if (!helpless && r + bonus >= hero_ac() && images && d(images + 1) <= images) {
        images--;                                    /* an image takes the blow and vanishes */
        popped++;
      } else if (helpless || r + bonus >= hero_ac()) {
        hits++;
        x = a->n ? roll(a->n, a->sides) + a->mod : a->mod;
        dmg += x < 1 && a->n ? 1 : x;
        ex |= a->extra;
      }
      if (single) break;
    }
    if (single) break;
  }
  if (hits && (f->flags & F_BLOOD)) dmg += d(4);             /* blood drain (house) */
  if (hits && (f->flags & F_HUG) && top >= 18) dmg += roll(2, 8);
  the(g);
  if (!hits) ls(popped ? " strikes an image, which vanishes." : " misses.");
  else if (swings == 1) { ls(" hits for "); ln(dmg); ls("."); }
  else { ls(": "); ln(hits); ls(" of "); ln(swings); ls(" hit for "); ln(dmg); ls("."); }
  if (hits && popped) { ls(" "); ln(popped); ls(popped == 1 ? " image is gone." : " images are gone."); }
  hero.hp -= dmg;
  if (hits && hero.hp > 0) {
    if (ex & EX_STR) { str_loss++; ls(" Your strength ebbs."); }
    if (ex & EX_DRAIN) drain();
    if ((ex & EX_DRAIN2) && hero.hp > 0) drain();
    if (hero.hp > 0) {
      if (ex & EX_STONE) { ls(" Stone creeps over you!"); if (!save_vs(0)) { ls(" You turn to stone."); hero.hp = 0; } }
      else if ((ex & EX_POISON) && f->poison == POISON_LETHAL) {
        ls(" Poison!");
        if (!save_vs(clr + f->psave)) { ls(" It kills you."); hero.hp = 0; }
      } else if ((ex & EX_NONLETHAL) || ((ex & EX_POISON) && f->poison == POISON_WEAK)) {
        ls(" Poison!");
        if (!save_vs(clr + f->psave)) { weakness += 2; ls(" You weaken (-2 to hit)."); }
      } else if ((ex & EX_POISON) && f->poison == POISON_PLAIN) {
        ls(" Poison!");
        if (!save_vs(clr)) { x = d(6); hero.hp -= x; ls(" It burns for "); ln(x); ls(" more."); }
      } else if ((f->flags & F_PARALYSIS) && !helpless) {
        ls(" Paralysis!");
        if (!save_vs(clr)) { helpless = d(6); ls(" You can't move."); }
      }
    }
  }
  lb[0] = toupper(lb[0]);
  say();
  sfx_play(hits ? SFX_HURT : SFX_MISS);
  fx_lunge();
  if (hits && dmg > 0) { fx_hurt(0x40); fx_number(FX_HERO, -dmg); }
  SFX_WAIT();
  status();
}

/* Up to REACH monsters attack (single: one swing each, at a hero running away). */
static void monsters_attack(unsigned char single) {
  unsigned char g, s, n = 0;
  for (g = 0; g < nf && hero.hp > 0; g++) {
    if ((fr[g].flags & F_PASSIVE) || !fr[g].natk || webbed[g]) continue;
    for (s = 0; s < G(g)->count && n < REACH && hero.hp > 0; s++, n++) one_attacker(g, s, single);
  }
}

static void morale(void) {
  static char menu_t[24];
  unsigned char g, half, first, r;
  for (g = 0; g < nf; g++) {
    if (!ALIVE(g) || (fr[g].flags & F_FEARLESS)) continue;
    half = !half_ck[g] && G(g)->count * 2 < start_count[g];
    first = lost_one[g] && !first_ck[g];
    if (!half && !first) continue;
    first_ck[g] |= lost_one[g];
    if (half) half_ck[g] = 1;
    r = d(6);
    ls("Morale "); ln(r);
    if (r <= 2) {
      plural(menu_t, gbase[g], G(g)->count);
      ls(": the "); ls(menu_t); ls(G(g)->count > 1 ? " break and flee!" : " flees!");
      while (ALIVE(g)) kill(g, 0);
    } else ls(": they fight on.");
    say();
  }
}

static void end_round(void) {
  unsigned char g, s;
  for (g = 0; g < nf; g++)
    if (webbed[g] && !--webbed[g] && ALIVE(g)) {
      plural(nm, gbase[g], G(g)->count);
      ls("The "); ls(nm); ls(G(g)->count > 1 ? " tear" : " tears"); ls(" free of the web."); say();
    }
  for (g = 0; g < nf; g++)
    if (fr[g].regen)
      for (s = 0; s < G(g)->count; s++)
        if (G(g)->hp[s] < maxhp[g][s]) {
          G(g)->hp[s] += fr[g].regen;
          if (G(g)->hp[s] > maxhp[g][s]) G(g)->hp[s] = maxhp[g][s];
        }
  morale();
}

/* --- the fight ------------------------------------------------------------------------------- */
unsigned char combat_run(unsigned char room) {
  unsigned char g, v, m, hero_caught, them_caught, surprise = 2, fearless = 0, r, hi, mi;
  Group *gr;
  c = &rc[room];
  nf = c->ng;
  target = 0;
  round_no = 1;
  blessed = helpless = weakness = str_loss = turned = backstab = images = shooting = 0;
  for (g = 0; g < nf; g++) {
    gr = G(g);
    if (gr->id == DRAGON) { dragon_rec(gr->dtype, gr->dhd, gr->dage, &fr[g]); mark_seen(MONSTER_COUNT + gr->dtype); }
    else { mon_get(gr->id, &fr[g]); mark_seen(gr->id); }
    memcpy(maxhp[g], gr->hp, GMAX);
    start_count[g] = gr->count;
    lost_one[g] = first_ck[g] = half_ck[g] = 0;
    breaths[g] = 3 * gr->count;
    webbed[g] = 0;
    if (fr[g].surprise > surprise) surprise = fr[g].surprise;
    if (fr[g].flags & F_FEARLESS) fearless = 1;
  }
  group_info(c);
  if (!any_left()) {
    sayf("Yellow mold covers the walls. You keep well clear of it.");
    return FIGHT_PEACE;
  }
  pick_target();
  status();

  v = d(6); m = d(6);
  if (dark && surprise < 4) surprise = 4;     /* in the dark they find you first */
  hero_caught = v <= surprise;
  them_caught = m <= 2;
  sfx(SFX_DICE);
  ls("Surprise: you "); ln(v); if (hero_caught) ls(" (caught off guard)");
  ls(", they "); ln(m); ls(them_caught ? " (caught off guard)." : "."); say();
  if (!fearless) {
    r = roll(2, 6);
    ls("Reaction "); ln(r); ls(r <= 6 ? ": hostile!" : r <= 9 ? ": wary, waiting." : ": friendly enough."); say();
    if (r > 6) {
      prompt("A)ttack or S)lip past?");
      if (key("AS") == 'S') { prompt(""); sayf("You edge past; they let you be."); return FIGHT_PEACE; }
      prompt("");
      hero_caught = 0;
    }
  }
  if (them_caught && !hero_caught) {
    backstab = hero.cls == THIEF;
    sayf(backstab ? "You have the drop on them: backstab!" : "You have the drop on them.");
    if (!hero_act()) goto run;
  } else if (hero_caught && !them_caught) {
    sayf("They're on you before you can act!");
    monsters_attack(0);
  }
  while (hero.hp > 0 && any_left()) {
    do { hi = d(6); mi = d(6); } while (hi == mi);   /* ties are rolled again */
    sfx(SFX_DICE);
    strcpy(nm, "Round ");
    itoa(round_no, nm + 6, 10);
    lsi(nm); ls(" you "); ln(hi); ls(", they "); ln(mi); ls("."); say();
    if (hi >= mi) {
      if (!hero_act()) goto run;
      if (any_left()) monsters_attack(0);
    } else {
      monsters_attack(0);
      if (hero.hp > 0 && !hero_act()) goto run;
    }
    if (hero.hp > 0 && any_left()) end_round();
    round_no++;
  }
  status();
  if (hero.hp <= 0) { hero.hp = 0; return FIGHT_DIED; }
  ls("Victory! You now carry "); lul(carried_xp); ls(" XP."); say();
  sfx(SFX_WIN);
  return FIGHT_WON;

run:
  sayf("You turn and run! They get a parting blow.");
  monsters_attack(1);
  if (hero.hp <= 0) { hero.hp = 0; return FIGHT_DIED; }
  return FIGHT_FLED;
}

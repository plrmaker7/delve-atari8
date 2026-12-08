/* Exploring (explore overlay): walking a level room by room (built by level.c): monsters,
 * traps (a Thief may find them; they spring on 1-2 in 6), shrines and fountains, treasure.
 * Stairs lead down; the entrance of any level climbs home, banking what's carried.
 *
 * This overlay calls the others (fights, building levels, the map) through main.c, which
 * swaps it out and back: so it's compiled without static locals (-Cl), keeping its locals
 * on the resident stack.
 *
 * Mechanics are Open Game Content (OGL 1.0a, see LICENSE-OGL.txt). */
#include <string.h>
#include <stdlib.h>
#include <conio.h>
#include <ctype.h>
#include <peekpoke.h>
#include "delve.h"
#define WANT_TRAPS
#pragma code-name ("OV2CODE")
#pragma rodata-name ("OV2RODATA")
#pragma data-name ("OV2DATA")
#pragma bss-name ("OV2BSS")
#include "gen/gen_tables.h"


enum { GO_ON, GO_DIED, GO_HOME, GO_WIN };

static const char *const LINES[] = {
  /* 0-4 empty */
  "An empty chamber, dust thick on the floor.",
  "Bare stone walls; nothing here but echoes.",
  "A quiet room, long since picked clean.",
  "Rubble and old bones, otherwise empty.",
  "Nothing of note, just cold stone and silence.",
  /* 5-9 monster */
  "Something is moving in the dark ahead.",
  "A low growl answers your footsteps.",
  "Claw marks score the walls: a lair.",
  "Eyes catch the light here, and do not blink.",
  "The air smells wrong; something lives here.",
  /* 10-14 trap */
  "The floor here looks wrong: a trap.",
  "A faint click sounds underfoot as you enter.",
  "Thin wires glint across the doorway.",
  "The ceiling looks lower than it should.",
  "Scorch marks warn of an old mechanism here.",
  /* 15-19 treasure */
  "A locked chest sits against the far wall.",
  "Coins glint in a crack in the floor.",
  "An old offering, forgotten and unguarded.",
  "Something valuable was left behind here.",
  "A dusty strongbox, half-buried in rubble.",
  /* 20-22 stairs, 23 entrance */
  "A stairway spirals down into darkness.",
  "Worn steps lead further below.",
  "Cold air rises from a stairwell here.",
  "The entrance. A way in, and a way further.",
};
const char *room_text(unsigned char i) { return LINES[rooms[i].line]; }

/* --- room text ------------------------------------------------------------------------- */
static const char *const FEATURES[8] = {
  "A cracked altar, stained dark.", "A still pool of black water.", "A statue with jeweled eyes (glass).",
  "Faded murals of a forgotten war.", "Rusted chains hang on the walls.", "A dry fountain full of bones.",
  "A ring of standing stones in the floor.", "Strange runes glow faintly.",
};
static const char *const TRAPS[8] = {
  "pit", "arrow trap", "scything blade", "falling block", "poison needle", "teleporter", "set of shifting walls", "gas vent",
};

static void set_extra(void) {
  Contents *c = &rc[cur];
  room_extra = 0;
  if (cur == start_room) room_extra = dlevel == 1 ? "Stairs climb up to town." : "Stairs climb back toward town.";
  else if (c->special == 1) room_extra = c->flags & R_USED ? "A small shrine; you have prayed here." : "A small shrine to a forgotten god.";
  else if (c->special == 2) room_extra = c->flags & R_USED ? "A fountain; you have drunk here." : "A fountain bubbles from the wall.";
  else if (c->feature) room_extra = FEATURES[c->feature - 1];
  else if (c->flags & R_LAIR) room_extra = c->flags & R_DEFEATED ? "The lair's master lies dead." : "The deepest lair.";
}

static void redraw(void) {
  set_extra();
  group_info(&rc[cur]);
  draw_room();
}

/* --- taking treasure and using things ----------------------------------------------------- */
static void take_torches(Contents *c) {
  unsigned char n = c->torches;
  if (!n) return;
  if (hero.torches + n > TORCHES_MAX) n = TORCHES_MAX - hero.torches;
  c->torches = 0;
  if (!n) { sayf("There are torches here, but your pack is full."); return; }
  hero.torches += n;
  ls("You find "); ln(n); ls(n == 1 ? " torch (" : " torches ("); ln(hero.torches); ls(" carried)."); say();
  if (rules & RULE_TORCH) draw_room();
}

static void take_treasure(Contents *c) {
  take_torches(c);
  if (c->hoard) {
    carried_gold += c->hoard;
    ls("Treasure: "); lul(c->hoard); ls(" gp (carrying "); lul(carried_gold); ls(")."); say();
    c->hoard = 0;
    sfx(SFX_GOLD);
  }
  if (c->item) {
    if (c->item <= 2) {
      hero.potions[c->item - 1]++;
      sayf(c->item == 1 ? "You find a potion of Healing." : "You find a potion of Extra Healing.");
    } else if (c->item <= 5) {
      ls("A magic "); ls(HERO_WEAPON[hero.cls]); ls(" +"); ln(c->item - 2);
      if (c->item - 2 > hero.weapon) { hero.weapon = c->item - 2; ls(": yours now."); }
      else ls(", no better than yours.");
      say();
    } else {
      ls("Magic armour +"); ln(c->item - 5);
      if (c->item - 5 > hero.armor) { hero.armor = c->item - 5; ls(": you put it on."); }
      else ls(", no better than yours.");
      say();
    }
    c->item = 0;
    sfx(SFX_GOLD);
    draw_hero();
  }
}

static void heal(int n) {
  hero.hp += n;
  if (hero.hp > hero.hp_max) hero.hp = hero.hp_max;
}

static unsigned char save_roll(unsigned char bonus) {
  unsigned char need = hero_save() > bonus + 2 ? hero_save() - bonus : 2, r = d(20);
  ls(" Save "); ln(r); ls(" vs "); ln(need);
  ls(r >= need ? ": made it." : ": failed.");
  return r >= need;
}

/* --- traps ----------------------------------------------------------------------------- */
static unsigned char trap(Contents *c) {
  unsigned char t = c->trap - 1, dev = hero.cls == THIEF ? 2 : 0, r;
  int dmg = 0;
  c->flags |= R_TRAPDONE;
  if (hero.cls == THIEF && d(100) <= THIEF_TRAPS[hero.level - 1]) {
    ls("You find a "); ls(TRAPS[t]); ls(" and disarm it."); say();
    return GO_ON;
  }
  if (d(6) > 2) return GO_ON;  /* it doesn't spring this time */
  ls(strchr("aeiou", TRAPS[t][0]) ? "An " : "A "); ls(TRAPS[t]); ls("!");
  sfx(SFX_TRAP);
  switch (t) {
    case 0: if (!save_roll(dev)) dmg = roll(dlevel, 6); break;  /* 1d6 per 10 ft, 10 ft a level */
    case 1: if (d(20) + 2 >= hero_ac()) dmg = d(6); break;
    case 2: if (!save_roll(dev)) dmg = roll(dlevel, 8); break;
    case 3: if (!save_roll(dev)) dmg = roll(2, 6); break;
    case 4:
      if (!save_roll(dev)) { ls(" The poison kills you."); hero.hp = 0; }
      break;
    case 5:
      do r = rnd(room_count); while (r == cur);
      prev = cur; cur = r;
      rooms[cur].visited = 1;
      ls(" You're somewhere else."); say();
      return 99;                                     /* the caller enters the new room */
    case 6: ls(" The walls grind; the doors look different."); break;
    case 7:
      if (!save_roll(dev)) {
        ls(" You sleep.");
        if (d(6) == 1) { say(); return 98; }         /* something finds you */
      }
      break;
  }
  if (dmg) { ls(" It does "); ln(dmg); ls("."); hero.hp -= dmg; if (hero.hp > 0) sfx(SFX_HURT); }
  if (hero.hp <= 0) { hero.hp = 0; say(); return GO_DIED; }
  say();
  draw_hero();
  return GO_ON;
}

/* --- entering a room ------------------------------------------------------------------- */
/* The room in the log: its number and description, and anything notable. */
static void describe(void) {
  char t[8];
  memset(lb, 0x12, 25); lb[25] = 0; say();  /* a rule: CH_HLINE, the dungeon log's width */
  strcpy(t, "Room ");
  itoa(cur + 1, t + 5, 10);
  lsi(t); ls(" "); ls(room_text(cur)); say();
  if (room_extra) sayf(room_extra);
}

static void article(unsigned char gi, Contents *c) {
  if (c->g[gi].count == 1) ls(strchr("AEIOU", gbase[gi][0]) ? "an " : "a ");
}

/* Monsters: the encounter panel shows them, the log names them, and the fight begins. */
static unsigned char meet(Contents *c) {
  static MonRec mr;
  unsigned char res, k;
  Group *g = &c->g[0];
  group_info(c);
  redraw();
  lb[0] = 0;
  article(0, c);
  group_name(0, c);
  if (c->ng > 1 && c->g[1].count) {
    ls(" and ");
    article(1, c);
    group_name(1, c);
    ls("!");
  } else {
    if (g->id == DRAGON) dragon_rec(g->dtype, g->dhd, g->dage, &mr);
    else mon_get(g->id, &mr);
    ls("! AC "); ln(mr.ac); ls(", "); ln(mr.xp); ls(" XP each.");
  }
  lb[0] = toupper(lb[0]);
  say();
  sfx(SFX_DICE);
  res = fight(cur);
  redraw();
  if (res == FIGHT_DIED) return GO_DIED;
  if (res == FIGHT_FLED) {
    k = cur; cur = prev; prev = k;
    redraw();
    ls("You flee back to room "); ln(cur + 1); ls("."); say();
    return GO_ON;
  }
  if (res == FIGHT_PEACE) { c->flags |= R_CALM; return GO_ON; }
  c->flags |= R_DEFEATED;
  if (c->flags & R_LAIR) return GO_WIN;
  take_treasure(c);
  return GO_ON;
}

static unsigned char use_special(Contents *c) {
  unsigned char r;
  prompt(c->special == 1 ? "Pray at the shrine? Y)es N)o" : "Drink from the fountain? Y)es N)o");
  if (key("YN") == 'N') { prompt(""); return GO_ON; }
  prompt("");
  c->flags |= R_USED;
  r = d(6);
  sfx(SFX_MAGIC);
  if (r == 1) {
    r = d(6);
    ls(c->special == 1 ? "A cold wind answers: " : "The water is foul: "); ln(r); ls(" damage.");
    hero.hp = hero.hp > r ? hero.hp - r : 1;   /* house: never below 1 */
  } else if (r <= 3) {
    ls("Nothing happens.");
  } else if (r <= 5) {
    r = c->special == 1 ? d(6) + hero.level : roll(2, 6);
    ls("You feel better: +"); ln(r); ls(" hp."); heal(r);
  } else if (c->special == 1 && hero.cls != FIGHTER && hero.cls != THIEF) {
    hero_rest();
    ls("A blessing: your spells and strength return.");
  } else {
    heal(hero.hp_max);
    ls("You are made whole.");
  }
  say();
  draw_hero();
  return GO_ON;
}

static unsigned char enter_room(void) {
  Contents *c;
  unsigned char res;
  for (;;) {
    c = &rc[cur];
    rooms[cur].visited = 1;
    redraw();
    describe();
    if (c->ng && (c->g[0].count || c->g[1].count) && !(c->flags & (R_DEFEATED | R_CALM))) {
      res = meet(c);
      if (res != GO_ON || cur != (unsigned char)(c - rc)) return res;  /* fled: elsewhere now */
    } else if (c->flags & R_CALM) sayf("The creatures here watch you pass.");
    if (c->trap && !(c->flags & R_TRAPDONE)) {
      res = trap(c);
      if (res == 99) continue;                       /* teleported */
      if (res == 98) {                               /* a wandering encounter finds you */
        wander(cur);
        res = meet(c);
        if (res != GO_ON || cur != (unsigned char)(c - rc)) return res;  /* fled: elsewhere now */
      } else if (res != GO_ON) return res;
    }
    if (c->torches && !(c->ng && (c->g[0].count || c->g[1].count) && !(c->flags & R_DEFEATED))) take_torches(c);
    if (c->special && !(c->flags & R_USED)) use_special(c);
    return GO_ON;
  }
}

/* --- turns: torches and wandering monsters (rule options, as on the board) -------------------- */
/* A turn passes (a move, a rest, a try at a lock): the torch burns down. */
static void pass_turn(void) {
  if (!(rules & RULE_TORCH) || dark) return;
  if (--torch_turns > 0) {
    if (torch_turns == 1 && !hero.torches) sayf("Your last torch is guttering.");
    return;
  }
  if (hero.torches) {
    hero.torches--;
    torch_turns = TORCH_TURNS;
    ls("You light a fresh torch ("); ln(hero.torches); ls(" left)."); say();
  } else {
    dark = 1;
    sayf("Your last torch goes out. Darkness!");
    sfx(SFX_TRAP);
  }
}

/* 1 in 6: monsters wander into this room (unless some are already here). */
static unsigned char wanderers(const char *why) {
  Contents *c = &rc[cur];
  if (!(rules & RULE_WANDER) || (c->flags & R_LAIR)) return 0;
  if (c->ng && (c->g[0].count || c->g[1].count) && !(c->flags & R_DEFEATED)) return 0;
  if (d(6) != 1) return 0;
  wander(cur);
  ls("Wandering monsters "); ls(why); ls("!"); say();
  sfx(SFX_TRAP);
  return 1;
}

/* A locked door (house): a Thief picks it (Open Locks, or forces it like anyone if that's
 * better); anyone else forces it on 1-2 in 6. A failed try is a turn, and noise. */
static unsigned char open_lock(unsigned char dir) {
  static const char *const THE[4] = { "north", "east", "south", "west" };
  unsigned char need = 33, pick = 0, r = d(100);
  if (hero.cls == THIEF && THIEF_LOCKS[hero.level - 1] > need) { need = THIEF_LOCKS[hero.level - 1]; pick = 1; }
  if (r <= need) {
    ls(pick ? "You pick the lock on the " : "You force open the "); ls(THE[dir]); ls(" door (");
    ln(r); ls(" vs "); ln(need); ls("%)."); say();
    return 1;
  }
  ls("You can't "); ls(pick ? "pick" : "force"); ls(" the "); ls(THE[dir]); ls(" door (");
  ln(r); ls(" vs "); ln(need); ls("%)."); say();
  pass_turn();
  return 0;
}

static void unlock(unsigned char dir, unsigned char next) {
  unsigned char j;
  locked[cur] &= ~(1 << dir);
  for (j = 0; j < rooms[next].nexit; j++)
    if (rooms[next].ex[j].to == cur) locked[next] &= ~(1 << rooms[next].ex[j].dir);
}

/* Monsters arrived in this room: fight them here. */
static unsigned char ambush(void) {
  redraw();
  return meet(&rc[cur]);
}

/* --- the expedition ------------------------------------------------------------------------ */
static void bank(void) {
  hero.gold += carried_gold;
  hero.xp += carried_gold + carried_xp;  /* gold is experience, once it's home */
}

static void show_hero(void) {
  char l2[40];
  lb[0] = 0;
  ls("Level "); ln(hero.level); ls("  HP "); ln(hero.hp); ls("/"); ln(hero.hp_max); ls("  AC "); ln(hero_ac());
  strcpy(l2, lb);
  lb[0] = 0;
  ls("Carrying "); lul(carried_gold); ls(" gp, "); lul(carried_xp); ls(" XP");
  gfx_portrait(hero.cls, HERO_NAME[hero.cls], l2, lb);
  lb[0] = 0;
  cgetc();
  gfx_end();
}

unsigned char expedition(unsigned char level) {
  Room *r;
  Contents *c;
  unsigned char k, n, res;
  char allowed[16], ch, l1[40];
  unsigned char back;
  carried_gold = carried_xp = 0;
  /* light one from the pack as you go down (with the Torches rule) */
  torch_turns = TORCH_TURNS;
  dark = 0;
  if (rules & RULE_TORCH) {
    if (hero.torches) hero.torches--;
    else { dark = 1; torch_turns = 0; }
  }
  clear_log();
  clrscr();
  at(8, 11, "Mapping the dungeon...");
  build_level(level);
  redraw();
  ls("You climb down to level "); ln(level); ls("."); say();
  if (dark) sayf("You have no torch. You go down in the dark!");
  describe();
  for (;;) {
    r = &rooms[cur];
    c = &rc[cur];
    lb[0] = 0;
    strcpy(allowed, "MH");
    ls("Go");
    n = 2;
    for (k = 0; k < r->nexit; k++) {
      ch = DIRS[r->ex[k].dir];
      ls(" "); lb[strlen(lb) + 1] = 0; lb[strlen(lb)] = ch;
      allowed[n++] = ch;
    }
    ls("  M)ap H)ero R)est");
    allowed[n++] = 'R';
    if (hero.potions[0] + hero.potions[1] && hero.hp < hero.hp_max) { ls(" P)otion"); allowed[n++] = 'P'; }
    if (hero.cls == CLERIC && hero.spells[0] && hero.hp < hero.hp_max) { ls(" C)ure"); allowed[n++] = 'C'; }
    if (cur == start_room) { ls(" U)p"); allowed[n++] = 'U'; }
    if (cur == stairs_room && !(c->flags & R_LAIR)) { ls(" D)own"); allowed[n++] = 'D'; }
    allowed[n] = 0;
    prompt(lb);
    lb[0] = 0;
    ch = key(allowed);
    prompt("");
    switch (ch) {
      case 'M':
        lb[0] = 0;
        ls("Level "); ln(dlevel); ls(", room "); ln(cur + 1); ls(" (gold). ? unexplored");
        strcpy(l1, lb);
        lb[0] = 0;
        show_map(l1, "Press any key.", "");
        redraw();
        continue;
      case 'H': show_hero(); redraw(); continue;
      case 'P':
        k = hero.potions[0] ? 0 : 1;
        if (hero.potions[0] && hero.potions[1]) {
          prompt("Drink H)ealing or E)xtra Healing?");
          k = key("HE") == 'E';
          prompt("");
        }
        hero.potions[k]--;
        n = k ? roll(3, 8) + 3 : d(8) + 1;
        heal(n);
        ls("You drink the potion: +"); ln(n); ls(" hp."); say();
        sfx(SFX_MAGIC);
        draw_hero();
        continue;
      case 'C':
        hero.spells[0]--;
        n = d(6) + 1;
        heal(n);
        ls("Cure Light Wounds: +"); ln(n); ls(" hp."); say();
        sfx(SFX_MAGIC);
        draw_hero();
        continue;
      case 'U':
        bank();
        ls("You climb out with "); lul(carried_gold); ls(" gp and "); lul(carried_xp); ls(" XP."); say();
        sfx(SFX_WIN);
        wait_key();
        return EXP_HOME;
      case 'D':
        prompt("Mapping the dungeon...");
        build_level(dlevel + 1);
        redraw();
        ls("You climb down to level "); ln(dlevel); ls("."); say();
        describe();
        continue;
      case 'R':                                    /* house: a turn's rest, 1d3 hp */
        n = d(3);
        heal(n);
        ls("You rest a while: +"); ln(n); ls(" hp."); say();
        draw_hero();
        pass_turn();
        res = wanderers("find you resting") ? ambush() : GO_ON;
        break;
      default:
        for (k = 0; k < r->nexit; k++)
          if (DIRS[r->ex[k].dir] == ch) break;
        if (locked[cur] & (1 << r->ex[k].dir)) {
          if (!open_lock(r->ex[k].dir)) {
            res = wanderers("come at the noise") ? ambush() : GO_ON;
            break;
          }
          unlock(r->ex[k].dir, r->ex[k].to);
        }
        prev = cur;
        cur = r->ex[k].to;
        back = rooms[cur].visited;
        pass_turn();
        if (back) wanderers("find you");        /* going back through cleared rooms isn't safe */
        res = enter_room();
    }
    if (res == GO_DIED) {
      unsigned char h, t, rt;
      sayf("You fall. The dungeon claims another.");
      sfx(SFX_DIE);
      /* GTIA mode 9's whole picture is 16 luminances of COLOR4's hue (712): stepping just
       * that nibble re-tints the already-drawn dungeon screen red, frame by frame, for free. */
      for (h = 2; h <= 4; h++) {
        POKE(712, h << 4);
        for (t = 0; t < 16; t++) { rt = PEEK(0x14); while (PEEK(0x14) == rt) ; }
      }
      wait_key();
      return EXP_DIED;
    }
    if (res == GO_WIN) {
      take_treasure(c = &rc[cur]);
      bank();
      sayf("The lair's master is dead. The deepest dungeon is yours!");
      sfx(SFX_WIN);
      wait_key();
      return EXP_VICTORY;
    }
  }
}

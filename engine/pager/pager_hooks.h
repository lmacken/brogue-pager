// pager_hooks.h - what Brogue's own files call in place of their 100x34 letters
//
// Every call is between #ifdef PAGER and #endif there: without those lines the
// files are upstream's, byte for byte (tests/run engine looks after that).
//
// Copyright (C) 2026 Luke Macken
// GNU Affero General Public License version 3 or later; see COPYING.
#ifndef PAGER_HOOKS_H
#define PAGER_HOOKS_H

#include "Rogue.h"

// in the dungeon (pager_play.c, pager_view.c)
extern boolean pager_sidebar;                   // the list of what is in sight is wanted
void pager_main_loop(void);
boolean pager_choose_target(pos *at, short maxDistance, enum autoTargetMode mode, const item *theItem);
void pager_message(const char *msg, unsigned long flags);
void pager_silence(void);                       // what was said until now is not shown any more: a game begins
void pager_prompt(const char *msg);
void pager_more(void);
void pager_alert(const char *msg, int ms, const color *fore, const color *back);
void pager_flavor(const char *msg);
void pager_fade(const color *to, int ms, boolean invert);
// (these two only with GREEN's advice: without it they say no, and nothing)
boolean pager_too_far_out(short x, short y, unsigned long is);  // over lava or water, for as long as the magic lasts
int pager_reluctance(short x, short y);         // what a step there costs more: an eel is near, or whom no weapon hurts
void pager_level(void);                         // on a level that one was not on a moment ago

// screens (pager_menu.c, pager_ui.c, pager_title.c)
char pager_inventory(unsigned short categories, unsigned long required, unsigned long forbidden, boolean look, boolean act);
short pager_text_box(const char *text, const brogueButton *buttons, short count);
boolean pager_text(char *text, const char *prompt, short most, const char *before, boolean numbers);
void pager_log(void);
void pager_help(void);
void pager_feats(boolean over);                 // over: what is still kept is won
void pager_discoveries(void);
void pager_scores(boolean latest);
void pager_seed(void);
void pager_stats(void);
boolean pager_choose_file(char *path, const char *suffix, const char *prompt);
void pager_next(void);                          // which Brogue the next game is of
uint64_t pager_title_start(void);                // a seed for the flames
void pager_logo(unsigned char mask[COLS][ROWS]);                // 100 where its letters are
boolean pager_title(signed short flames[COLS][ROWS + 2][3]);    // a frame of it; false: something was chosen
void pager_epitaph(const char *text);
void pager_triumph(boolean super, unsigned long total);
void pager_loading(long done, long all);        // all 0: that is over
extern boolean pager_quiet;                     // upstream's screens for the end are not shown

// sounds (pager_feel.c)
enum pagerSounds {
    FX_TICK, FX_CLICK, FX_NO, FX_STEP, FX_HIT, FX_MISS, FX_HURT, FX_KILL, FX_DOOR, FX_PICKUP, FX_GOLD, FX_KEY,
    FX_EAT, FX_DRINK, FX_READ, FX_EQUIP, FX_ZAP, FX_THROW, FX_BOOM, FX_FIRE, FX_ALARM, FX_DOWN, FX_UP,
    FX_SECRET, FX_ALLY, FX_LEVER, FX_SPLASH, FX_HEART, FX_STRONGER, FX_COUNT
};
void pager_fx(enum pagerSounds fx);
void pager_refused(pos at);                     // the pack was too full for what lies there
void pager_feature(short x, short y, const dungeonFeature *feat);        // something appears there

// saved games (pager_save.c)
boolean pager_resume(const char *path);         // from its snapshot, if that is good
// a saved game may be damaged: it is then loaded up to where it is good, if one likes
void pager_load_begins(void);
long pager_load_limit(long length);             // no further than that
boolean pager_load_failed(void);                // what comes makes no sense; false: this is no saved game
boolean pager_load_is_over(void);               // that happened
boolean pager_load_again(void);                 // it is through, or not: once more, please
void pager_cut(const char *path, long length);   // what comes after that was never finished
boolean pager_append(const unsigned char *data, unsigned long n);       // to the recording; false: not now
void pager_leave(void);                         // save, and out
void pager_ended(void);                         // this game goes on no more
extern unsigned long pager_whole;                // so much of what is recorded are whole commands
void pagerWhole(void);                          // Recordings.c: all of it is, now: a button is waited for, or a step begins
long pagerRecorded(void);                       // Recordings.c: writes what is recorded; how long the file is
void pagerContinue(long from);                  // Recordings.c: play the rest of it

// the rest of them, in their own files
boolean pagerCanTarget(const creature *monst, const item *theItem, enum autoTargetMode mode);
void pagerFree(void *p);                         // what the engine allocated

#endif

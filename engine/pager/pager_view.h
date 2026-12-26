// pager_view.h - what the screens of the dungeon share (pager_view.c, pager_play.c, pager_save.c)
//
// Copyright (C) 2026 Luke Macken
// GNU Affero General Public License version 3 or later; see COPYING.
#ifndef PAGER_VIEW_H
#define PAGER_VIEW_H

#include "Rogue.h"
#include "GlobalsBase.h"
#include "Globals.h"
#include "pager_gfx.h"

#define BAR_H 16                                // the status bar
#define VIEW_H (SCREEN_H - BAR_H)

// ---- the dungeon (pager_view.c) --------------------------------------------------------------

void view_plot(enum displayGlyph g, short x, short y, short fr, short fg, short fb, short br, short bg, short bb);
void view_all_new(void);
int view_dance(void);                           // lets the colours of water and fire change; in how many ms again
void view_open(void);                           // the dungeon is what is seen
void view_close(void);
void view_snap(void);                           // the camera is there at once
void view_look(pos at);                         // the camera follows this; INVALID_POS: the player
void view_cursor(pos at, const pos *path, int n, rgb c);        // INVALID_POS: none
void view_hint(const char *green, const char *red);     // what the buttons do now; NULL: nothing
void view_note(const char *title, const char *text);    // at the bottom, while looking around; NULL: none
void view_read(void);                   // all of that
void view_map(int x, int y, pos cursor);        // the whole level, small
void view_buttons(int right, int y, const char *green, const char *red);
rgb view_color(const color *c);
int view_tile(enum displayGlyph g);
void view_forget_messages(void);
void view_gone(int yes);                        // he is out of the dungeon, with the Amulet: nobody in it is drawn
void view_capital(char *s);                     // the first letter, after its colours
const char *view_prompt(void);                  // what is asked
void view_no_more(void);                        // the next "more" has had its answer
void gfx_wash(rgb c, int of16);
void settings_apply(void);
boolean hostile(const creature *monst);         // awake or not, and in sight

// ---- the buttons in it (pager_play.c) -----------------------------------------------------------

extern int play_auto;                           // for the tests
extern int title_stays;                         // the same: Quit does not
int play_hurries(void);                         // a button is held: no time for animations
int play_waits(void);                          // for a command, and not for an answer
void play_stop(void);                           // the Pager wants to end this: save
int play_watching(int button);                  // a key for a recording that is being watched
const char *play_action(void);                  // what GREEN would do
void play_travel(pos to);
void play_stairs(int up);                       // Brogue's > or <
void play_do(int key);                          // one of Brogue's keys
void play_explore(void);
void play_search(void);                         // well
int play_besieged(void);
void play_heard(const char *msg);                // what is said, before it is written with a capital
int play_can_blink(const item *it);
void play_look(void);
int pager_asleep(void);

// ---- the menu (pager_menu.c) ----------------------------------------------------------------------

void menu_open(void);
int menu_quick(void);                           // something to throw or zap; 0: nothing was chosen
int menu_ranged(void);                          // is there anything?
int menu_helps(item *it);                 // how much, where no weapon does
int menu_magic(int now);                        // is there anything that may help when no weapon does? now: open the pack at it
void menu_make_room(void);                      // the pack, for dropping something
int menu_eat(int now);                          // is somebody hungry, with something to eat? now: then eat it
void settings_screen(void);

// ---- lists and texts (pager_ui.c) --------------------------------------------------------------------

struct row { char text[120]; const char *right; int tile; rgb tint; rgb color; int off; };
void ui_page(const char *title, const char *where);             // an empty screen
void ui_rows(const struct row *r, int n, int at, int *top, int x, int y, int w, int lines, int step);
int ui_move(int *at, int n, int key);           // 1: it was a key for that
int ui_wrap(const struct font *f, int x, int y, int w, rgb c, const char *text, int from, int lines, int draw);   // how many lines
int ui_list(const char *title, const char *where, const struct row *r, int n, int at, int covers);     // -1: RED
void ui_verb(const char *s);                     // what GREEN does in the next list, if not "Take"
void ui_text(const char *title, const char *text);
int ui_ask(const char *text, const char *yes, const char *no);
void ui_say(const char *text);

// ---- snapshots (pager_save.c) ---------------------------------------------------------------------------

void save_loading(long at);                     // a command of a saved game begins there
extern int save_slow;
void save_soon(void);                           // when there is time
void save_now(int whole);                       // the recording; whole: and a snapshot
int save_possible(void);                        // is there room for a new game? (It asks.)
void save_last(char name[], int most);          // which game was played last
void save_run(int idle);                        // ms that nobody did anything
void save_wait(void);                           // until it is on the disk
void save_forget(const char *path);             // a game that was deleted

#endif

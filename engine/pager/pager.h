// pager.h - Brogue CE on the WiFi Pineapple Pager: who does what
//
//   pager_main.c      start, the loop, layers of screens, the settings
//   pager_gfx.c       drawing: boxes, text, tiles
//   pager_view.c      the dungeon: camera, status bar, messages, the map
//   pager_play.c      the buttons in the dungeon, looking around, aiming
//   pager_menu.c      the menu: pack, actions, hero, log
//   pager_ui.c        lists, texts, questions, a keyboard
//   pager_title.c     the title, saved games, scores, the end of a game
//   pager_feel.c      lights, motor and sounds, out of what happens
//   pager_sound.c     the sounds themselves, for a buzzer
//   pager_save.c      snapshots of a game, so that it resumes at once
//   pager_radio.c     names of networks out of what a radio hears
//   pager_input.c     buttons, held and repeated; a USB keyboard
//   pager_hooks.h     what Brogue's own files call
//   and one of two backends:
//   pager_device.c    the Pager's panel, buttons, lights, buzzer and motor
//   pager_headless.c  none of them, and a clock of its own: for the tests
//
// Copyright (C) 2026 Luke Macken
// GNU Affero General Public License version 3 or later; see COPYING.
#ifndef PAGER_H
#define PAGER_H

#include <stdint.h>

// The panel is 222x480 in RGB565, and mounted on its side: it is looked at as
// 480x222. A row of it is a column as seen, from the bottom up.
#define PANEL_W 222
#define PANEL_H 480
#define SCREEN_W PANEL_H
#define SCREEN_H PANEL_W

typedef uint16_t panel_image[PANEL_H][PANEL_W];

enum { PB_UP, PB_DOWN, PB_LEFT, PB_RIGHT, PB_RED, PB_GREEN, PB_POWER, PB_COUNT };

// ---- a backend -----------------------------------------------------------------------

int backend_args(int argc, char **argv);        // takes its own options out
void backend_init(void);
void backend_exit(void);                        // also from a signal: system calls only
uint64_t backend_usec(void);
void backend_sleep(unsigned usec);
void backend_poll(int now);                     // calls pager_event; now: even if it was asked only just
panel_image *backend_frame(void);               // to draw into
void backend_present(void);                     // show that
void backend_vibrate(int ms);
int backend_sound_init(void);                   // starts asking for periods
void backend_sound_exit(void);
uint64_t backend_seed(void);                    // for a new dungeon
long backend_day(void);                         // days since 1970, by the clock
long backend_date(long at);                     // that time, for people to read
void backend_lights(const uint8_t pad[4], int green, int red);  // pad: up, down, left, right: L_*
void backend_backlight(int level);              // 0 (off) to 10; -1: as it was
int backend_battery(int *charging);             // percent, or -1
int backend_networks(char names[][33], int most, int ms);      // that the radio hears by itself
int backend_told_to_stop(void);                 // a signal came: save and end

enum { L_RED = 1, L_GREEN = 2, L_BLUE = 4 };

// ---- what it calls --------------------------------------------------------------------

void pager_event(int code, int on);             // Linux's number for a key
const char *pager_state(void);                  // where the game is, for logs and tests

#define SND_RATE   16000        // every sample is an interrupt: no more than needed
#define SND_PERIOD 128          // samples, 8 ms
int pager_sound_period(int16_t *out);           // 0: there is nothing to hear
void pager_sound_wait(void);                    // until there may be again

// ---- the loop (pager_main.c) ------------------------------------------------------------

struct layer {                                  // a screen, on top of others
	void (*draw)(void *);
	void *with;
	int covers;                             // nothing under it is seen
	struct layer *under;
};
void layer_push(struct layer *l);
void layer_pop(void);
int layer_top(const struct layer *l);
void pager_dirty(void);                         // there is something new to show
void pager_animate(void);                       // draw again soon: something moves
void pager_tick(unsigned ms);                   // polls, draws, and takes that long; less if a button comes
int pager_now(void);                            // in ms

struct settings {
	int zoom;                               // 0 small, 1 normal, 2 large
	int volume;                             // 0 to 4
	int vibrate, lights;
	int bright;                             // 1 to 10
	int dim;                                // 0 never, else index of a time
	int alive;                              // colours that dance
	int letters;                            // Brogue's letters, not tiles
	int stealth;                            // show how far one is heard
	int easy;                               // 1 easy, 2 wizard
	int hints;                              // 0: what the buttons do is known by now
	int advice;                             // 0: GREEN is Brogue's own keys; 1: it plays for you
};
extern struct settings set;
void settings_load(void);
void settings_save(void);

// ---- buttons (pager_input.c) --------------------------------------------------------------

struct press { signed char button, on; };       // button -1: a key of a keyboard,
extern int input_letter;                        // which is this one
int input_get(struct press *p);                 // 0: nothing new
int input_waiting(void);                        // something was pressed that nobody has taken
int input_held(int button);                     // for how many ms, or 0
void input_forget(void);                        // what is down now counts no more
void input_lost(void);
int input_repeat(void);                         // a direction that is held, once more; or -1
int ui_key(int ms);                             // the next button, for menus; -1: none in that time
extern int input_wanted;                        // it is waiting in there right now
#define UI_LETTER 100                           // (from a keyboard: input_letter)

// ---- lights, motor, sound (pager_feel.c, pager_sound.c) -----------------------------------------

void sound_init(void);
void sound_exit(void);
void sound_fx(int fx);
void sound_tune(int which);
enum { TUNE_NONE, TUNE_TITLE, TUNE_DEATH, TUNE_VICTORY, TUNE_COUNT };
void feel_run(void);                            // once a frame
void feel_reset(void);                          // another game
void feel_buttons(int green, int red);          // which of them do something

// ---- a radio (pager_radio.c) ---------------------------------------------------------------------

int radio_name(const uint8_t *frame, int n, char name[33]);    // of the network that sent this, or 0

#endif

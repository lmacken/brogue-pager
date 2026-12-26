// pager_main.c - Brogue CE on the WiFi Pineapple Pager: start and loop
//
// Brogue waits for buttons in many places, deep inside of what it is doing. So
// nothing here calls the game: the game calls, and pager_tick() is where all of
// its waiting ends up. It listens to the buttons, draws what is new, and minds
// the lights and the backlight.
//
//   --tiles FILE      where the tiles are (tiles.dat, beside the program)
//   --saves DIR       where games, scores and settings are kept (.)
//   --new SEED        begin a game at once (0: any), with --variant 0, 1, 2
//   --open FILE       go on with this one
//   --watch FILE      watch this recording
//   --slow-load       though there is a snapshot of it, play it all again
//   --auto            the game plays by itself, for the tests
//   --stay            Quit does not, for the monkeys of the tests
//   --catalog N       no game: what is in dungeons 1 to N, as upstream prints it
//
// Copyright (C) 2026 Luke Macken
// GNU Affero General Public License version 3 or later; see COPYING.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "Rogue.h"
#include "platform.h"
#include "pager.h"
#include "pager_gfx.h"
#include "pager_hooks.h"
#include "pager_view.h"

// ---- what the engine wants to know (platform/main.c upstream) ------------------------------

struct brogueConsole currentConsole;
char dataDirectory[BROGUE_FILENAME_MAX] = ".";
boolean serverMode = false;
boolean nonInteractivePlayback = false;
boolean hasGraphics = true;
enum graphicsModes graphicsMode = TILES_GRAPHICS;
boolean isCsvFormat = false;

boolean tryParseUint64(char *str, uint64_t *num)
{
	char *end;

	if (!*str || strspn(str, "0123456789") != strlen(str) || strlen(str) > 20) return false;
	if (strlen(str) == 20 && strcmp(str, "18446744073709551615") > 0) return false;
	*num = strtoull(str, &end, 10);
	return true;
}

// ---- settings ---------------------------------------------------------------------------------

struct settings set = { .zoom = 1, .volume = 3, .vibrate = 1, .lights = 1, .bright = 8, .dim = 2, .alive = 1, .hints = 1 };

static const struct { const char *name; int *value, most; } names[] = {
	{ "zoom", &set.zoom, 2 }, { "volume", &set.volume, 4 }, { "vibrate", &set.vibrate, 1 }, { "lights", &set.lights, 1 },
	{ "bright", &set.bright, 10 }, { "dim", &set.dim, 4 }, { "alive", &set.alive, 1 }, { "letters", &set.letters, 1 },
	{ "stealth", &set.stealth, 1 }, { "mode", &set.easy, 2 }, { "hints", &set.hints, 1 }, { "advice", &set.advice, 1 },
};
#define NAMES (int)(sizeof(names) / sizeof(*names))
#define SETTINGS "pager.cfg"

void settings_load(void)
{
	FILE *f = fopen(SETTINGS, "r");
	char name[32], row[100];
	int i, v;

	while (f && fgets(row, sizeof(row), f)) {
		if (sscanf(row, "%31s = %d", name, &v) != 2) continue;
		for (i = 0; i < NAMES; i++)
			if (!strcmp(name, names[i].name) && v >= 0 && v <= names[i].most) *names[i].value = v;
	}
	if (f) fclose(f);
	if (!set.bright) set.bright = 1;
}

void settings_save(void)
{
	FILE *f = fopen(SETTINGS ".new", "w");
	int i, bad;

	if (!f) return;
	for (i = 0; i < NAMES; i++) fprintf(f, "%s = %d\n", names[i].name, *names[i].value);
	bad = ferror(f);
	if (fclose(f) || bad) return;
	rename(SETTINGS ".new", SETTINGS);
}

// ---- layers --------------------------------------------------------------------------------------

static struct layer *top;
static int dirty = 1, moving;

void layer_push(struct layer *l) { l->under = top; top = l; dirty = 1; }
void layer_pop(void) { if (top) top = top->under; dirty = 1; }
int layer_top(const struct layer *l) { return top == l; }
void pager_dirty(void) { dirty = 1; }
void pager_animate(void) { moving = 1; }

static void draw(const struct layer *l)
{
	if (l->under && !l->covers) draw(l->under);
	l->draw(l->with);
}

// ---- the loop --------------------------------------------------------------------------------------

#define FRAME_US 33000

int pager_now(void) { return backend_usec() / 1000; }

// Nobody is there: darker, and then dark, which saves half of the battery.
static int asleep;

static void mind_the_light(int pressed)
{
	static const int after[] = { 0, 30, 60, 120, 300 };     // seconds
	static int last, level = -1;
	int now = pager_now(), want = set.bright;

	if (pressed) last = now;
	if (after[set.dim]) {
		if (now - last > after[set.dim] * 2000) want = 0;
		else if (now - last > after[set.dim] * 1000) want = set.bright > 2 ? 2 : 1;
	}
	if (!want && !asleep) asleep = 1;
	if (want && asleep) {
		asleep = 0;
		input_forget();         // that button was for the light
		dirty = 1;
	}
	if (want != level) backend_backlight(level = want);
}

int pager_asleep(void) { return asleep; }

void pager_tick(unsigned ms)
{
	static uint64_t frame;
	uint64_t end = backend_usec() + ms * 1000ull, now;

	do {
		backend_poll(0);
		// (somebody watches a recording, too)
		mind_the_light(input_waiting() || (rogue.playbackMode && !rogue.playbackPaused));
		if (backend_told_to_stop()) {
			play_stop();
			exit(0);        // (which saves the settings)
		}
		feel_run();
		now = backend_usec();
		if (dirty && top && !asleep && now - frame >= FRAME_US) {
			frame = now;
			dirty = moving = 0;
			draw(top);
			backend_present();
			if (moving) dirty = 1;
		}
		if (input_waiting()) break;
		now = backend_usec();
		if (asleep) backend_sleep(50000);       // (whoever wants it back sooner: nobody sees that)
		else if (now < end) backend_sleep(end - now < 10000 ? end - now : 10000);
	} while (backend_usec() < end);
}

// ---- Brogue's platform -------------------------------------------------------------------------------

static void game_loop(void) { exit(rogueMain()); }

static boolean pause_for(short ms, PauseBehavior behavior)
{
	(void)behavior;
	pager_tick(ms > 0 ? ms : 0);
	return input_waiting() || play_hurries();
}

static void next_event(rogueEvent *e, boolean text, boolean dance)
{
	static const long keys[PB_COUNT] = {
		UP_ARROW, DOWN_ARROW, LEFT_ARROW, RIGHT_ARROW, ESCAPE_KEY, ACKNOWLEDGE_KEY, TAB_KEY };
	int b;

	memset(e, 0, sizeof(*e));
	e->eventType = KEYSTROKE;
	do b = ui_key(dance ? view_dance() : 1000); while (b < 0 && !rogue.gameHasEnded);
	if (rogue.playbackMode && !text) e->param1 = play_watching(b);
	else e->param1 = b == UI_LETTER ? input_letter : b < 0 ? ESCAPE_KEY : text && b == PB_GREEN ? RETURN_KEY : keys[b];
}

static boolean modifier(int which) { (void)which; return false; }
static enum graphicsModes graphics(enum graphicsModes mode) { view_all_new(); return mode; }

static const struct brogueConsole console = {
	.gameLoop = game_loop, .pauseForMilliseconds = pause_for, .nextKeyOrMouseEvent = next_event,
	.plotChar = view_plot, .modifierHeld = modifier, .setGraphicsMode = graphics,
};

static void at_exit(void)
{
	settings_save();
	sound_exit();
	backend_exit();
}

int main(int argc, char **argv)
{
	const char *tiles = "tiles.dat", *saves = NULL;
	static const char *const dirs[] = { "tiles.dat", "assets/tiles.dat" };
	char where[600];
	int i, catalog = 0;

	argc = backend_args(argc, argv);
	currentConsole = console;
	rogue.nextGame = NG_NOTHING;
	for (i = 1; i < argc; i++) {
		const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;

		if (!strcmp(a, "--auto")) { play_auto = 1; continue; }
		if (!strcmp(a, "--slow-load")) { save_slow = 1; continue; }
		if (!strcmp(a, "--stay")) { title_stays = 1; continue; }
		if (!v) goto usage;
		if (!strcmp(a, "--tiles")) tiles = v;
		else if (!strcmp(a, "--saves")) saves = v;
		else if (!strcmp(a, "--variant")) gameVariant = atoi(v) % 3;
		else if (!strcmp(a, "--new")) {
			if (!tryParseUint64(argv[i + 1], &rogue.nextGameSeed)) goto usage;
			rogue.nextGame = rogue.nextGameSeed ? NG_NEW_GAME_WITH_SEED : NG_NEW_GAME;
		} else if (!strcmp(a, "--open")) {
			snprintf(rogue.nextGamePath, sizeof(rogue.nextGamePath), "%s", v);
			rogue.nextGame = NG_OPEN_GAME;
		} else if (!strcmp(a, "--catalog")) {
			catalog = atoi(v);
		} else if (!strcmp(a, "--watch")) {
			snprintf(rogue.nextGamePath, sizeof(rogue.nextGamePath), "%s", v);
			rogue.nextGame = NG_VIEW_RECORDING;
		} else {
usage:
			fprintf(stderr, "brogue: %s? See engine/pager/pager_main.c\n", a);
			return 2;
		}
		i++;
	}
	if (catalog) {
		// (upstream's lists go that deep, further than the Amulet)
		static const int depths[] = { 40, 10, 5 };

		nonInteractivePlayback = true;
		rogue.nextGame = NG_NOTHING;
		initializeGameVariant();
		return printSeedCatalog(1, catalog, depths[gameVariant], false, where);
	}
	// (the tiles beside the program, wherever that was started from)
	if (!tiles_load(tiles)) {
		int found = 0;
		const char *slash = strrchr(argv[0], '/');

		for (i = 0; i < 2 && !found && slash; i++) {
			snprintf(where, sizeof(where), "%.*s/%s", (int)(slash - argv[0]), argv[0], dirs[i]);
			found = tiles_load(where);
		}
		if (!found) {
			fprintf(stderr, "brogue: no tiles in %s\n", tiles);
			return 1;
		}
	}
	if (saves && chdir(saves)) {
		perror(saves);
		return 1;
	}
	settings_load();
	settings_apply();
	backend_init();
	sound_init();
	atexit(at_exit);
	currentConsole.gameLoop();
	return 0;
}

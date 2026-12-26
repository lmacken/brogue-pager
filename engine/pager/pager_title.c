// pager_title.c - the title, saved games, scores, and how a game ends
//
// Copyright (C) 2026 Luke Macken
// GNU Affero General Public License version 3 or later; see COPYING.

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "platform.h"
#include "pager.h"
#include "pager_hooks.h"
#include "pager_view.h"

boolean pager_quiet;

// ---- saved games and recordings --------------------------------------------------------------

struct game { int variant, depth, mode; unsigned long turns; uint64_t seed; };
struct saved { char name[200]; struct timespec at; struct game g; };
static const char *const variant_names[] = { "", "Rapid", "Bullet" };

static uint64_t number(const uint8_t *p, int n)
{
	uint64_t v = 0;

	while (n--) v = v << 8 | *p++;
	return v;
}

// What the first bytes of a file say (Recordings.c, writeHeaderInfo); 0: it is not one
static int look_into(const char *path, struct game *g)
{
	uint8_t h[36];
	FILE *f = fopen(path, "rb");
	int n = f ? fread(h, 1, sizeof(h), f) : 0;

	if (f) fclose(f);
	if (n != sizeof(h)) return 0;
	if (!memcmp(h, "CE ", 3)) g->variant = VARIANT_BROGUE;
	else if (!memcmp(h, "RB ", 3)) g->variant = VARIANT_RAPID_BROGUE;
	else if (!memcmp(h, "BB ", 3)) g->variant = VARIANT_BULLET_BROGUE;
	else return 0;
	g->mode = h[15];
	g->seed = number(h + 16, 8);
	g->turns = number(h + 24, 4);
	g->depth = number(h + 28, 4);
	return 1;
}

static int newer(const void *a, const void *b)
{
	const struct saved *x = a, *y = b;

	if (x->at.tv_sec != y->at.tv_sec) return x->at.tv_sec < y->at.tv_sec ? 1 : -1;
	if (x->at.tv_nsec != y->at.tv_nsec) return x->at.tv_nsec < y->at.tv_nsec ? 1 : -1;
	return strcmp(y->name, x->name);
}

static struct saved *find(const char *suffix, int *n)
{
	DIR *d = opendir(".");
	struct saved *all = NULL, *more;
	struct dirent *e;
	struct stat st;
	int len;

	*n = 0;
	while (d && (e = readdir(d))) {
		len = strlen(e->d_name) - strlen(suffix);
		if (len <= 0 || strcmp(e->d_name + len, suffix) || strlen(e->d_name) >= sizeof(all->name) || stat(e->d_name, &st)) continue;
		if (!strcmp(suffix, GAME_SUFFIX) && st.st_size < 38) {
			remove(e->d_name);      // (switched off before the first turn: nothing is in it)
			continue;
		}
		more = realloc(all, (*n + 1) * sizeof(*all));
		if (!more) break;
		all = more;
		memset(&all[*n], 0, sizeof(*all));
		strcpy(all[*n].name, e->d_name);
		all[*n].at = st.st_mtim;
		if (look_into(e->d_name, &all[*n].g)) ++*n;
	}
	if (d) closedir(d);
	if (all) qsort(all, *n, sizeof(*all), newer);
	return all;
}

static void when(char s[20], time_t at)
{
	struct tm *t;

	at = backend_date(at);
	t = localtime(&at);
	if (!t || !strftime(s, 20, "%b %e, %H:%M", t)) s[0] = 0;
}

boolean pager_choose_file(char *path, const char *suffix, const char *title)
{
	int n, i, at = 0, got, games = !strcmp(suffix, GAME_SUFFIX), chosen = 0;
	struct saved *all;
	struct row *r, can[2];
	char (*dates)[20];

	(void)title;
	path[0] = 0;
	while (!chosen) {
		all = find(suffix, &n);
		if (!n) {
			free(all);
			ui_say(games ? "There is no saved game." : "There are no recordings yet. Every game becomes one when it ends.");
			return false;
		}
		if (n > 300) n = 300;
		r = calloc(n, sizeof(*r));
		dates = calloc(n, sizeof(*dates));
		for (i = 0; i < n; i++) {
			const struct saved *s = &all[i];

			if (games) snprintf(r[i].text, sizeof(r[i].text), "%s%sDepth %d, turn %lu, dungeon %llu", variant_names[s->g.variant],
			                    s->g.variant ? ": " : "", s->g.depth, s->g.turns, (unsigned long long)s->g.seed);
			else snprintf(r[i].text, sizeof(r[i].text), "%s%s%.*s", variant_names[s->g.variant], s->g.variant ? ": " : "",
			              (int)(strlen(s->name) - strlen(suffix)), s->name);
			when(dates[i], s->at.tv_sec);
			r[i].right = dates[i];
		}
		got = ui_list(games ? "Saved games" : "Recordings", NULL, r, n, at < n ? at : n - 1, 1);
		if (got >= 0) {
			memset(can, 0, sizeof(can));
			strcpy(can[0].text, games ? "Go on" : "Watch");
			if (!games) can[0].right = "UP, DOWN: speed.  LEFT, RIGHT: level.  POWER: see all";      // (play_watching: nothing else says it)
			strcpy(can[1].text, "Delete");
			at = got;
			i = ui_list(r[got].text, NULL, can, 2, 0, 0);
			if (i == 0) {
				snprintf(path, BROGUE_FILENAME_MAX, "%s", all[got].name);
				chosen = 1;
			} else if (i == 1 && ui_ask(games ? "Delete this game for good?" : "Delete this recording for good?", "Delete", "Keep")) {
				remove(all[got].name);
				save_forget(all[got].name);
			}
		}
		free(all);
		free(r);
		free(dates);
		if (got < 0) break;
	}
	return chosen;
}

// Before a game begins or goes on: which Brogue it is (MainMenu.c, mainBrogueJunction)
void pager_next(void)
{
	struct game g;

	pager_quiet = false;
	view_gone(0);
	// (upstream has this from its settings on a PC)
	if (!rogue.playbackDelayPerTurn) rogue.playbackDelayPerTurn = DEFAULT_PLAYBACK_DELAY;
	if ((rogue.nextGame == NG_OPEN_GAME || rogue.nextGame == NG_VIEW_RECORDING) && rogue.nextGamePath[0] && look_into(rogue.nextGamePath, &g))
		gameVariant = g.variant;
	if (rogue.nextGame == NG_NEW_GAME || rogue.nextGame == NG_NEW_GAME_WITH_SEED) {
		// (upstream's own seed is the clock's second, too)
		if (!rogue.nextGameSeed) rogue.nextGameSeed = backend_seed();
		rogue.nextGame = NG_NEW_GAME_WITH_SEED;
	}
}

// ---- the title -----------------------------------------------------------------------------------

#define FIRE_W 320              // the letters and flames; the menu is to the right of them
#define LOGO_X ((FIRE_W - LOGO_W) / 2)
#define LOGO_Y 42

enum { E_CONTINUE, E_NEW, E_DAILY, E_OTHER, E_GAMES, E_WATCH, E_SCORES, E_STATS, E_SETTINGS, E_HELP, E_QUIT };
static const char *const entries[] = {
	"Continue", "New game", "Dungeon of the day", "Other dungeons", "Saved games", "Recordings", "Scores", "Statistics",
	"Settings", "Buttons", "Quit" };

static struct {
	signed short (*flames)[ROWS + 2][3];
	struct row rows[12];
	int what[12], n, at;
	struct saved last;
	int games, started;
} t;

static void add(int what)
{
	memset(&t.rows[t.n], 0, sizeof(t.rows[0]));
	snprintf(t.rows[t.n].text, sizeof(t.rows[0].text), "%s", entries[what]);
	t.what[t.n++] = what;
}

static void fill_menu(void)
{
	struct saved *all = find(GAME_SUFFIX, &t.games);
	char last[BROGUE_FILENAME_MAX];
	int i;

	t.n = 0;
	if (t.games) {
		t.last = all[0];
		save_last(last, sizeof(last));
		for (i = 0; i < t.games; i++)
			if (!strcmp(all[i].name, last)) t.last = all[i];
		add(E_CONTINUE);
	}
	free(all);
	add(E_NEW), add(E_DAILY), add(E_OTHER);
	if (t.games > 1) add(E_GAMES);
	add(E_WATCH), add(E_SCORES), add(E_STATS), add(E_SETTINGS), add(E_HELP), add(E_QUIT);
	if (t.at >= t.n) t.at = 0;
}

// (Howard Hinnant's days_from_civil, backwards)
static void date(long day, int *y, int *m, int *d)
{
	long era, doe, yoe, doy, mp;

	day += 719468;
	era = day / 146097;
	doe = day - era * 146097;
	yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	mp = (5 * doy + 2) / 153;
	*d = doy - (153 * mp + 2) / 5 + 1;
	*m = mp < 10 ? mp + 3 : mp - 9;
	*y = yoe + era * 400 + (*m <= 2);
}

static void explain(char *s, int most)
{
	static const char *const months[] = { "January", "February", "March", "April", "May", "June", "July", "August", "September",
		"October", "November", "December" };
	int y, m, d;

	s[0] = 0;
	switch (t.what[t.at]) {
	case E_CONTINUE:
		snprintf(s, most, "%s%sDepth %d, turn %lu", variant_names[t.last.g.variant], t.last.g.variant ? ". " : "", t.last.g.depth, t.last.g.turns);
		break;
	case E_NEW: snprintf(s, most, set.easy == 1 ? "Easy mode: see Settings" : set.easy ? "Wizard mode: see Settings" : "Down to depth 26, and back up"); break;
	case E_DAILY:
		date(backend_day(), &y, &m, &d);
		snprintf(s, most, "%d %s. It is the same for everybody", d, months[m - 1]);
		break;
	case E_OTHER: snprintf(s, most, "Short ones, one from the air, or one by its number"); break;
	case E_WATCH: snprintf(s, most, "Games that have ended, to look at again"); break;
	}
}

// How black it is there, of 15
static int logo_at(int x, int y)
{
	int n;

	x -= LOGO_X, y -= LOGO_Y;
	if (x < 0 || x >= LOGO_W || y < 0 || y >= LOGO_H) return 0;
	n = x * LOGO_H + LOGO_H - 1 - y;
	return logo_dots[n >> 1] >> (n & 1) * 4 & 15;
}

// Which of the cells that the flames have are in the letters
void pager_logo(unsigned char mask[COLS][ROWS])
{
	int i, j, x, y, n, sum;

	for (i = 0; i < COLS; i++)
		for (j = 0; j < ROWS; j++) {
			sum = n = 0;
			for (x = i * FIRE_W / COLS; x < (i + 1) * FIRE_W / COLS; x++)
				for (y = j * SCREEN_H / (ROWS - 1); y < (j + 1) * SCREEN_H / (ROWS - 1); y++)
					sum += logo_at(x, y), n++;
			mask[i][j] = sum * 5 >= n * 15 ? 100 : 0;
		}
}

// Brogue's flames are 100 x 36 cells: these are the colours in between, too
static void draw_flames(void)
{
	static const uint8_t grain[4] = { 0, 20, 30, 10 };
	panel_image *p = backend_frame();
	int x, y, j, k, c[ROWS][3];

	for (x = 0; x < FIRE_W; x++) {
		int fx = x * COLS * 32 / FIRE_W, a = fx >> 5, b = a + 1 < COLS ? a + 1 : a, f = fx & 31;
		uint16_t *to = (*p)[x];

		for (j = 0; j < ROWS; j++)
			for (k = 0; k < 3; k++) {
				int v = (t.flames[a][j][k] * (32 - f) + t.flames[b][j][k] * f) >> 5;

				c[j][k] = v > 960 ? 960 : v < 0 ? 0 : v;
			}
		for (y = 0; y < SCREEN_H; y++) {
			int fy = y * (ROWS - 1) * 32 / SCREEN_H, i = fy >> 5, g = grain[(x & 1) * 2 + (y & 1)];
			int r[3];

			f = fy & 31;
			for (k = 0; k < 3; k++) r[k] = ((c[i][k] * (32 - f) + c[i + 1][k] * f) >> 5) + g;
			to[SCREEN_H - 1 - y] = r[0] >> 5 << 11 | r[1] >> 4 << 5 | r[2] >> 5;
		}
	}
}

static void draw_logo(void)
{
	panel_image *p = backend_frame();
	const uint8_t *from = logo_dots;
	int x, y, n;

	for (x = 0; x < LOGO_W; x++) {
		uint16_t *to = (*p)[LOGO_X + x] + SCREEN_H - LOGO_Y - LOGO_H;

		for (y = 0; y < LOGO_H; y++) {
			n = from[y >> 1] >> (y & 1) * 4 & 15;
			if (n) to[y] = n == 15 ? C_BLACK : gfx_mix(to[y], C_BLACK, n);
		}
		from += LOGO_H / 2;
	}
}

static void draw_title(void *with)
{
	char s[120];
	int none = 0, lines, y = 8;

	(void)with;
	draw_flames();
	draw_logo();
	gfx_fill(FIRE_W, 0, SCREEN_W - FIRE_W, SCREEN_H, RGB(12, 8, 14));
	gfx_fill(FIRE_W, 0, 1, SCREEN_H, RGB(90, 40, 16));
	ui_rows(t.rows, t.n, t.at, &none, FIRE_W + 6, y, SCREEN_W - FIRE_W - 10, t.n, 16);
	explain(s, sizeof(s));
	lines = ui_wrap(&font_small, 0, 0, SCREEN_W - FIRE_W - 20, C_GREY, s, 0, 2, 0);
	ui_wrap(&font_small, FIRE_W + 12, SCREEN_H - 6 - lines * font_small.h, SCREEN_W - FIRE_W - 20, C_GREY, s, 0, 2, 1);
	gfx_shadow(&font_small, 4, SCREEN_H - 14, RGB(120, 100, 90), gameConst->versionString);
}

static struct layer title = { .draw = draw_title, .covers = 1 };

uint64_t pager_title_start(void)
{
	view_close();
	rogue.gameInProgress = false;   // (after "Save and leave" it still is)
	feel_reset();
	t.at = 0;                       // (which is "Continue", if there is something)
	fill_menu();
	settings_apply();
	input_forget();
	if (!t.started) sound_tune(TUNE_TITLE);
	t.started = 1;
	return backend_seed();
}

static void new_game(int variant, uint64_t seed)
{
	if (!save_possible()) return;
	gameVariant = variant;
	rogue.nextGame = NG_NEW_GAME_WITH_SEED;
	rogue.nextGameSeed = seed ? seed : backend_seed();
}

static void draw_listening(void *with)
{
	(void)with;
	gfx_box(SCREEN_W / 2 - 80, 92, 160, 32);
	gfx_center(&font_normal, SCREEN_W / 2, 101, C_WHITE, "Listening" DOTS);
}

static void out_of_the_air(void)
{
	static char names[40][33];
	static struct row r[40];
	static char numbers[40][16];
	struct layer l = { .draw = draw_listening };
	uint32_t seed[40];
	int n, i, got;

	layer_push(&l);
	pager_dirty();
	pager_tick(60);
	n = backend_networks(names, 40, 1500);
	layer_pop();
	input_forget();
	if (n <= 0) {
		ui_say("No network is heard here. (The Pager's radio only listens for this; it sends nothing.)");
		return;
	}
	memset(r, 0, sizeof(r));
	for (i = 0; i < n; i++) {
		const char *s;

		seed[i] = 2166136261u;
		for (s = names[i]; *s; s++) seed[i] = (seed[i] ^ (uint8_t)*s) * 16777619u;
		if (!seed[i]) seed[i] = 1;
		snprintf(r[i].text, sizeof(r[i].text), "%s", names[i]);
		snprintf(numbers[i], sizeof(numbers[i]), "%u", seed[i]);
		r[i].right = numbers[i];
	}
	ui_verb("Go there");
	got = ui_list("Every network has a dungeon of its own", NULL, r, n, 0, 1);
	if (got >= 0) new_game(VARIANT_BROGUE, seed[got]);
}

static void other_dungeons(void)
{
	static const char *const names[4][2] = {
		{ "Rapid Brogue", "the Amulet is on depth 6" }, { "Bullet Brogue", "on depth 3" },
		{ "Out of the air", "one for each network near you" }, { "By its number", "" } };
	struct row r[4];
	char s[30] = "";
	uint64_t seed;
	int i;

	memset(r, 0, sizeof(r));
	for (i = 0; i < 4; i++) {
		snprintf(r[i].text, sizeof(r[i].text), "%s", names[i][0]);
		r[i].right = names[i][1];
	}
	i = ui_list("Other dungeons", NULL, r, 4, 0, 0);
	if (i == 0) new_game(VARIANT_RAPID_BROGUE, 0);
	else if (i == 1) new_game(VARIANT_BULLET_BROGUE, 0);
	else if (i == 2) out_of_the_air();
	else if (i == 3) {
		// (Upstream's "New Seeded Game" is of the Brogue that is chosen, and 0 is any dungeon. The last game's number
		// is proposed, so its Brogue is, too.)
		static const char *const which[NUMBER_VARIANTS] = { "Brogue", "Rapid Brogue", "Bullet Brogue" };
		struct row v[NUMBER_VARIANTS];

		if (previousGameSeed) snprintf(s, sizeof(s), "%llu", (unsigned long long)previousGameSeed);
		if (!pager_text(s, "The number of the dungeon", 20, s, true) || !s[0]) return;
		if (!tryParseUint64(s, &seed)) seed = 18446744073709551615ULL;
		memset(v, 0, sizeof(v));
		for (i = 0; i < NUMBER_VARIANTS; i++) snprintf(v[i].text, sizeof(v[i].text), "%s", which[i]), v[i].right = i ? names[i - 1][1] : "the Amulet is on depth 26";
		i = ui_list("In which Brogue", NULL, v, NUMBER_VARIANTS, gameVariant < NUMBER_VARIANTS ? gameVariant : 0, 0);
		if (i >= 0) new_game(i, seed);
	}
}

int title_stays;

boolean pager_title(signed short flames[COLS][ROWS + 2][3])
{
	int key, y, m, d;

	t.flames = flames;
	if (play_auto) {                // (the tests have seen enough)
		rogue.nextGame = NG_QUIT;
		return false;
	}
	if (!layer_top(&title)) layer_push(&title);
	feel_buttons(1, 0);
	pager_dirty();
	key = ui_key(50);
	if (ui_move(&t.at, t.n, key)) sound_fx(FX_TICK);
	if (key != PB_GREEN) return true;
	sound_fx(FX_CLICK);
	sound_tune(TUNE_NONE);
	switch (t.what[t.at]) {
	case E_CONTINUE:
		snprintf(rogue.nextGamePath, sizeof(rogue.nextGamePath), "%s", t.last.name);
		rogue.nextGame = NG_OPEN_GAME;
		break;
	case E_NEW: new_game(VARIANT_BROGUE, 0); break;
	case E_DAILY:
		date(backend_day(), &y, &m, &d);
		new_game(VARIANT_BROGUE, y * 10000 + m * 100 + d);
		break;
	case E_OTHER: other_dungeons(); break;
	case E_GAMES:
		if (pager_choose_file(rogue.nextGamePath, GAME_SUFFIX, "")) rogue.nextGame = NG_OPEN_GAME;
		fill_menu();
		break;
	case E_WATCH:
		if (pager_choose_file(rogue.nextGamePath, RECORDING_SUFFIX, "")) rogue.nextGame = NG_VIEW_RECORDING;
		break;
	case E_SCORES: pager_scores(false); break;
	case E_STATS: pager_stats(); break;
	case E_SETTINGS: settings_screen(); break;
	case E_HELP: pager_help(); break;
	case E_QUIT:
		if (!title_stays) rogue.nextGame = NG_QUIT;
		break;
	}
	if (rogue.nextGame == NG_NOTHING) return true;
	layer_pop();
	return false;
}

// ---- scores ------------------------------------------------------------------------------------------

static const char *const game_names[] = { "Brogue", "Rapid Brogue", "Bullet Brogue" };

// Each of the three games has its own scores. Which? Only asked if it is not clear.
static int which_game(const char *title)
{
	static struct row r[3];
	int v, n = 0, at = 0, is[3] = { VARIANT_BROGUE };
	struct stat st;

	memset(r, 0, sizeof(r));
	for (v = VARIANT_BROGUE; v <= VARIANT_BULLET_BROGUE; v++) {
		char file[60];

		snprintf(file, sizeof(file), "%sBrogueHighScores.txt", variant_names[v]);
		if (stat(file, &st) || !st.st_size) continue;
		snprintf(r[n].text, sizeof(r[n].text), "%s", game_names[v]);
		is[n++] = v;
	}
	if (n > 1 && (at = ui_list(title, NULL, r, n, 0, 1)) < 0) return 0;
	gameVariant = is[at];
	initializeGameVariant();
	return 1;
}

void pager_scores(boolean latest)
{
	static rogueHighScoresEntry list[HIGH_SCORES_COUNT];
	static struct row r[HIGH_SCORES_COUNT];
	static char points[HIGH_SCORES_COUNT][24];
	int n, at;
	char s[300];

	if (nonInteractivePlayback || play_auto || rogue.playbackMode) return;
	if (!latest && !which_game("Scores")) return;
	at = getHighScoresList(list);
	memset(r, 0, sizeof(r));
	for (n = 0; n < HIGH_SCORES_COUNT && list[n].score > 0; n++) {
		snprintf(r[n].text, sizeof(r[n].text), "%d. %s", n + 1, list[n].description);
		snprintf(points[n], sizeof(points[n]), "%ld", list[n].score);
		r[n].right = points[n];
		if (latest && n == at) r[n].color = C_YELLOW;
	}
	if (!n) {
		if (!latest) ui_say("There are no scores yet. What counts is the gold that you found.");
		return;
	}
	at = latest && at >= 0 && at < n ? at : 0;
	if (latest) {                   // a game has just ended: whatever is pressed leads on
		ui_verb("Go on");
		ui_list("Scores", "gold", r, n, at, 1);
		return;
	}
	while (ui_verb("Details"), (at = ui_list(gameVariant ? game_names[gameVariant] : "Scores", "gold", r, n, at, 1)) >= 0) {
		snprintf(s, sizeof(s), "%s\n\n%ld gold, %s", list[at].description, list[at].score, list[at].date);
		ui_say(s);
	}
}

void pager_stats(void)
{
	rogueRun *all, *run, *next;
	int games = 0, won = 0, best = 0, deepest = 0, i, n = 0;
	unsigned long gold = 0, turns = 0, levels = 0;
	static struct { char name[DCOLS]; int times; } by[60];
	char s[1200];

	if (!which_game("Statistics")) return;
	all = loadRunHistory();
	memset(by, 0, sizeof(by));
	for (run = all; run; run = next) {
		next = run->nextRun;
		if (run->seed) {
			games++;
			if (!strcmp(run->result, "Escaped") || !strcmp(run->result, "Mastered")) won++;
			if (run->score > best) best = run->score;
			if (run->deepestLevel > deepest) deepest = run->deepestLevel;
			gold += run->gold, turns += run->turns, levels += run->deepestLevel;
			for (i = 0; i < n && strcmp(by[i].name, run->killedBy); i++) { }
			if (i == n && n < 60 && strcmp(run->killedBy, "-")) snprintf(by[n++].name, sizeof(by[0].name), "%s", run->killedBy);
			if (i < n) by[i].times++;
		}
		pagerFree(run);
	}
	if (!games) {
		ui_say("No game has ended yet.");
		return;
	}
	i = snprintf(s, sizeof(s), "Games: %d, won: %d\nBest score: %d\nDeepest: depth %d, on average %lu.%lu\nGold found: %lu\nTurns: %lu\n",
	             games, won, best, deepest, levels / games, levels * 10 / games % 10, gold, turns);
	if (n) i += snprintf(s + i, sizeof(s) - i, "\nWho killed you:\n");
	while (n && i < (int)sizeof(s) - 200) {
		int j, most = 0;

		for (j = 1; j < n; j++)
			if (by[j].times > by[most].times) most = j;
		if (!by[most].times) break;
		i += snprintf(s + i, sizeof(s) - i, "%d" TIMES " %s\n", by[most].times, by[most].name);
		by[most].times = 0;
	}
	ui_text(gameVariant ? game_names[gameVariant] : "Statistics", s);
}

// ---- the end --------------------------------------------------------------------------------------------

struct stone { const char *text; char below[100]; };

static void draw_stone(void *with)
{
	struct stone *s = with;
	int i, y, lines;

	gfx_fill(0, 0, SCREEN_W, SCREEN_H, C_BLACK);
	gfx_tile_over(24, view_tile(G_BONES), SCREEN_W / 2 - 12, 14, C_WHITE);
	lines = ui_wrap(&font_big, 0, 0, SCREEN_W - 60, C_WHITE, s->text, 0, 3, 0);
	ui_wrap(&font_big, lines == 1 ? (SCREEN_W - gfx_width(&font_big, s->text)) / 2 : 30, 46, SCREEN_W - 60, C_WHITE, s->text, 0, 3, 1);
	y = 52 + lines * font_big.h;
	gfx_center(&font_small, SCREEN_W / 2, y, C_GREY, s->below);
	y += 20;
	for (i = 0; i < gameConst->numberFeats && y < SCREEN_H - 34; i++) {
		char row[300];

		if (!rogue.featRecord[i] || featTable[i].initialValue) continue;
		snprintf(row, sizeof(row), "%s: %s", featTable[i].name, featTable[i].description);
		gfx_center(&font_small, SCREEN_W / 2, y, C_GREEN, row);
		y += font_small.h + 2;
	}
	view_buttons(SCREEN_W - 6, SCREEN_H - 17, "Go on", "Your things");
}

void pager_epitaph(const char *text)
{
	struct stone s = { .text = text };
	struct layer l = { .draw = draw_stone, .with = &s, .covers = 1 };
	item *it;
	int key;

	if (nonInteractivePlayback || play_auto) return;
	snprintf(s.below, sizeof(s.below), "Turn %lu in dungeon %llu", rogue.absoluteTurnNumber, (unsigned long long)rogue.seed);
	assureCosmeticRNG;
	view_forget_messages();
	layer_push(&l);
	input_forget();
	do {
		feel_buttons(1, 1);
		key = ui_key(500);
		if (key != PB_RED && key != PB_POWER) continue;
		for (it = packItems->nextItem; it; it = it->nextItem) {
			identify(it);
			it->flags &= ~ITEM_MAGIC_DETECTED;
		}
		pager_inventory(ALL_ITEMS, 0, 0, true, false);
	} while (key != PB_GREEN);
	layer_pop();
	restoreRNG;
}

void pager_triumph(boolean super, unsigned long total)
{
	static struct row r[62];
	static char worth[62][16];
	item *it;
	int n = 0;

	if (nonInteractivePlayback || play_auto) return;
	assureCosmeticRNG;
	sound_tune(TUNE_VICTORY);
	view_forget_messages();
	view_hint(NULL, NULL);
	view_gone(1);
	pager_fade(super ? &superVictoryColor : &white, 1500, false);
	ui_say(super ? "Light streams through the portal, and you are out of the dungeon.\n\nYou have transcended the Dungeons of Doom! "
	               "You retire in splendor, forever renowned for your remarkable triumph."
	             : "You are bathed in sunlight as you throw open the heavy doors.\n\nYou have escaped from the Dungeons of Doom! "
	               "You sell your treasures and live out your days in fame and glory.");
	memset(r, 0, sizeof(r));
	snprintf(r[n].text, sizeof(r[n].text), "All of it");
	snprintf(worth[n], sizeof(worth[0]), "%lu", total);
	r[n].color = C_CYAN;
	r[n].right = worth[n], n++;
	snprintf(r[n].text, sizeof(r[n].text), "Gold");
	snprintf(worth[n], sizeof(worth[0]), "%lu", rogue.gold);
	r[n].tile = view_tile(G_GOLD);
	r[n].right = worth[n], n++;
	for (it = packItems->nextItem; it && n < 62; it = it->nextItem, n++) {
		char name[COLS * 3];
		int birthright = super && it->category == AMULET, value = itemValue(it) * (birthright ? 2 : 1);

		itemName(it, name, true, true, NULL);
		upperCase(name);
		snprintf(r[n].text, sizeof(r[n].text), "%s", birthright ? "The Birthright of Yendor" : name);
		r[n].tile = view_tile(it->displayChar);
		snprintf(worth[n], sizeof(worth[0]), "%d", value > 0 ? value : 0);
		r[n].right = worth[n];
	}
	ui_verb("Go on");
	ui_list("Your treasures", "gold", r, n, 0, 1);
	pager_feats(true);
	restoreRNG;
}

// ---- a game is played again ----------------------------------------------------------------------------------

static struct { long done, all; } loading;

static void draw_loading(void *with)
{
	(void)with;
	gfx_fill(0, 0, SCREEN_W, SCREEN_H, C_BLACK);
	gfx_center(&font_normal, SCREEN_W / 2, 84, C_WHITE, "Back to where you were" DOTS);
	gfx_frame(119, 107, 242, 10, C_LINE);
	gfx_bar(120, 108, 240, 8, loading.done, loading.all, C_VIOLET);
}

void pager_loading(long done, long all)
{
	static struct layer l = { .draw = draw_loading, .covers = 1 };
	static int up, last;

	save_loading(all ? done : -1);
	if (nonInteractivePlayback) return;
	loading.done = done, loading.all = all ? all : 1;
	if (all && !up) layer_push(&l), up = 1;
	if (!all && up) layer_pop(), up = 0;
	pager_dirty();
	// (to show it takes as long as a turn or two do)
	if (all && pager_now() - last < 300) return;
	last = pager_now();
	pager_tick(0);
}

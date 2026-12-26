// pager_view.c - the dungeon on a screen of 480 x 222
//
// Brogue draws 100 x 34 letters. It still does, into its own buffer: bolts,
// gas, light and flashes are all in there. This takes the part with the
// dungeon in it, shows as much as fits in tiles, and moves along with the
// player. What Brogue writes around the dungeon is shown in other ways.
//
// Copyright (C) 2026 Luke Macken
// GNU Affero General Public License version 3 or later; see COPYING.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform.h"
#include "pager.h"
#include "pager_hooks.h"
#include "pager_view.h"

// ---- what Brogue drew ---------------------------------------------------------------------------

static struct cell { rgb fore, back; short tile; } cells[COLS][ROWS];
static unsigned short glyphs[COLS][ROWS];

#define CELL(x, y) cells[(x) + STAT_BAR_WIDTH + 1][(y) + MESSAGE_LINES]

rgb view_color(const color *c) { return gfx_percent(c->red, c->green, c->blue); }

// (sdl2-platform.c, fontIndex: which of the tiles is a letter or a picture)
int view_tile(enum displayGlyph g)
{
	static const struct { unsigned code; unsigned char at; } signs[] = {
		{ U_MIDDLE_DOT, 0x80 }, { U_FOUR_DOTS, 0x81 }, { U_DIAMOND, 0x82 }, { U_FLIPPED_V, 0x83 }, { U_ARIES, 0x84 },
		{ U_ESZETT, 0xdf }, { U_ANKH, 0x85 }, { U_MUSIC_NOTE, 0x86 }, { U_CIRCLE, 0x87 }, { U_LIGHTNING_BOLT, 0x99 },
		{ U_FILLED_CIRCLE, 0x89 }, { U_NEUTER, 0x8a }, { U_U_ACUTE, 0xda }, { U_CURRENCY, 0xa4 }, { U_UP_ARROW, 0x90 },
		{ U_DOWN_ARROW, 0x91 }, { U_LEFT_ARROW, 0x92 }, { U_RIGHT_ARROW, 0x93 }, { U_OMEGA, 0x96 }, { U_CIRCLE_BARS, 0x8c },
		{ U_FILLED_CIRCLE_BARS, 0x8d }, { U_LEFT_TRIANGLE, 0x8e },
	};
	unsigned code, i;

	if (g == G_UP_ARROW) return 0x90;
	if (g == G_DOWN_ARROW) return 0x91;
	if (g == G_LEFT_TRIANGLE) return 0x8e;
	if (g <= ' ') return 0;
	if (g < 128) return g;
	if (graphicsMode == TILES_GRAPHICS || (graphicsMode == HYBRID_GRAPHICS && isEnvironmentGlyph(g))) return g + 128 - 2;
	code = glyphToUnicode(g);
	for (i = 0; i < sizeof(signs) / sizeof(*signs); i++)
		if (signs[i].code == code) return signs[i].at;
	return code < 256 ? code : '?';
}

void view_plot(enum displayGlyph g, short x, short y, short fr, short fg, short fb, short br, short bg, short bb)
{
	struct cell *c = &cells[x][y];

	glyphs[x][y] = g;
	c->fore = gfx_percent(fr, fg, fb);
	c->back = gfx_percent(br, bg, bb);
	c->tile = view_tile(g);
	pager_dirty();
}

void view_all_new(void)
{
	int x, y;

	for (x = 0; x < COLS; x++)
		for (y = 0; y < ROWS; y++) cells[x][y].tile = view_tile(glyphs[x][y]);
	pager_dirty();
}

int view_dance(void)
{
	if (!set.alive || pager_asleep()) return 250;
	shuffleTerrainColors(3, true);
	commitDraws();
	return 120;
}

void settings_apply(void)
{
	static const enum gameMode modes[] = { GAME_MODE_NORMAL, GAME_MODE_EASY, GAME_MODE_WIZARD };

	graphicsMode = set.letters ? TEXT_GRAPHICS : TILES_GRAPHICS;
	rogue.displayStealthRangeMode = set.stealth;
	if (!rogue.gameInProgress) rogue.mode = modes[set.easy];
	view_all_new();
}

boolean hostile(const creature *monst)
{
	return canSeeMonster(monst) && monstersAreEnemies(&player, monst) && !(monst->bookkeepingFlags & (MB_CAPTIVE | MB_IS_DYING))
		&& !(monst->info.flags & MONST_GETS_TURN_ON_ACTIVATION);
}

// ---- the camera -----------------------------------------------------------------------------------

static int size = 16, camx, camy, snap = 1;
static pos eye = { -1, -1 }, cursor = { -1, -1 };
static const pos *trail;
static int trail_n;
static rgb trail_color;

void view_snap(void) { snap = 1; pager_dirty(); }

void view_look(pos at)
{
	eye = at;
	pager_dirty();
}

void view_cursor(pos at, const pos *path, int n, rgb c)
{
	cursor = at;
	trail = path, trail_n = n, trail_color = c;
	view_look(at);
}

// Moves `at` so that `p` is no further than `free` from the middle of `see`
static int follow(int at, int p, int see, int all, int free)
{
	int want = at, middle = p - see / 2, d;

	if (middle - at > free) want = middle - free;
	if (at - middle > free) want = middle + free;
	if (want > all - see) want = all - see;
	if (want < 0) want = 0;
	d = want - at;
	if (snap || abs(d) > 14 * size) return want;
	if (d) pager_animate();
	return at + (abs(d) < 4 ? d : d * 2 / 5);
}

static void aim(void)
{
	static const int sizes[] = { 12, 16, 24 };
	pos p = isPosInMap(eye) ? eye : player.loc;

	if (size != sizes[set.zoom]) size = sizes[set.zoom], snap = 1;
	if (!isPosInMap(p)) return;
	if (snap) camx = p.x * size + size / 2 - SCREEN_W / 2, camy = p.y * size + size / 2 - VIEW_H / 2;
	camx = follow(camx, p.x * size + size / 2, SCREEN_W, DCOLS * size, 4 * size);
	camy = follow(camy, p.y * size + size / 2, VIEW_H, DROWS * size, size);
	snap = 0;
}

// ---- messages --------------------------------------------------------------------------------------

#define MESSAGES 4
static struct { char text[COLS * 2 + 40]; int born, times; } said[MESSAGES];
static int nsaid, waiting_for_more;
static char prompt[COLS * 3], flavor[COLS * 3];
static struct { char text[COLS]; int born, ms; rgb c; } alert;

void view_forget_messages(void) { nsaid = 0; prompt[0] = 0; alert.text[0] = 0; pager_dirty(); }

// (upstream empties its archive before it welcomes somebody: what his dagger and armor said before that is never seen)
void pager_silence(void)
{
	if (getenv("BROGUE_SAYS")) printf("silence\n");
	view_forget_messages();
}

void view_capital(char *s)
{
	while (*s == COLOR_ESCAPE && s[1] && s[2] && s[3]) s += 4;
	if (*s >= 'a' && *s <= 'z') *s -= 32;
}

void pager_message(const char *text, unsigned long flags)
{
	char msg[sizeof(said[0].text)];

	(void)flags;
	snprintf(msg, sizeof(msg), "%s", text);
	play_heard(msg);
	view_capital(msg);
	if (rogue.playbackFastForward || nonInteractivePlayback) return;
	if (getenv("BROGUE_SAYS")) printf("says %s\n", msg);        // (to look for something in many games)
	// (what it does is seen in the bar, and "touch anywhere" helps nobody here)
	if (strstr(msg, "touch anywhere to stop")) return;
	pager_dirty();
	prompt[0] = 0;
	if (nsaid && !strcmp(said[nsaid - 1].text, msg)) {
		said[nsaid - 1].times++;
		said[nsaid - 1].born = pager_now();
		return;
	}
	if (nsaid == MESSAGES) memmove(said, said + 1, sizeof(*said) * --nsaid);
	snprintf(said[nsaid].text, sizeof(said[0].text), "%s", msg);
	said[nsaid].times = 1;
	said[nsaid++].born = pager_now();
}

void pager_prompt(const char *msg)
{
	char *keys;

	snprintf(prompt, sizeof(prompt), "%s", msg);
	view_capital(prompt);
	keys = strstr(prompt, " (<");   // (a keyboard's: they are not here)
	if (keys) *keys = 0;
	pager_dirty();
}

const char *view_prompt(void) { return prompt; }

void pager_flavor(const char *msg)
{
	snprintf(flavor, sizeof(flavor), "%s", msg);
	pager_dirty();
}

void pager_alert(const char *msg, int ms, const color *fore, const color *back)
{
	(void)back;
	while (*msg == ' ' || *msg == '-') msg++;
	snprintf(alert.text, sizeof(alert.text), "%s", msg);
	alert.born = pager_now();
	alert.ms = ms < 900 ? 900 : ms;
	alert.c = view_color(fore);
	pager_dirty();
}

// The dungeon's own words come and go at the top; each stays for as long as it takes to read.
static void draw_messages(void)
{
	int i, y = 2, now = pager_now();

	while (nsaid && !waiting_for_more && now - said[0].born > 3500 + 35 * (int)strlen(said[0].text)) {
		memmove(said, said + 1, sizeof(*said) * --nsaid);
	}
	for (i = 0; i < nsaid + (prompt[0] != 0); i++) {
		const char *s = i < nsaid ? said[i].text : prompt;
		char line[sizeof(said[0].text) + 16];
		int lines;

		snprintf(line, sizeof(line), i < nsaid && said[i].times > 1 ? "%s (" TIMES "%d)" : "%s", s, i < nsaid ? said[i].times : 0);
		lines = ui_wrap(&font_normal, 6, y, SCREEN_W - 12, C_WHITE, line, 0, 9, 0);
		{
			int w = lines > 1 ? SCREEN_W - 4 : gfx_width(&font_normal, line) + 10;

			gfx_shade(2, y - 1, w, lines * (font_normal.h + 1) + 2, 13);
		}
		ui_wrap(&font_normal, 6, y, SCREEN_W - 12, C_WHITE, line, 0, 9, 1);
		y += lines * (font_normal.h + 1) + 3;
	}
	if (nsaid) pager_animate();
	if (waiting_for_more && now / 400 % 2 == 0) {
		gfx_shade(2, y - 1, 62, font_normal.h + 2, 13);
		gfx_disc(6, y + 2, 9, C_GREEN);
		gfx_text(&font_normal, 20, y, C_WHITE, "more");
	}
	if (alert.text[0]) {
		int age = now - alert.born, w = gfx_width(&font_big, alert.text);

		if (age > alert.ms) alert.text[0] = 0;
		else {
			gfx_shade(SCREEN_W / 2 - w / 2 - 8, 58, w + 16, font_big.h + 6, 12);
			gfx_center(&font_big, SCREEN_W / 2, 61, age / 120 % 2 && age < 700 ? C_WHITE : alert.c, alert.text);
		}
		pager_animate();
	}
}

static int answered;
void view_no_more(void) { answered = 1; }

void pager_more(void)
{
	int b, before = answered;

	answered = 0;
	if (before || pager_quiet || rogue.autoPlayingLevel || play_auto || nonInteractivePlayback || (rogue.playbackMode && !rogue.playbackOOS)) return;
	commitDraws();
	waiting_for_more = 1;
	view_hint("Go on", NULL);
	feel_buttons(1, 1);
	do {
		pager_dirty();
		b = ui_key(200);
	} while (b != PB_GREEN && b != PB_RED && b != UI_LETTER);
	waiting_for_more = 0;
	nsaid = 0;
	view_hint(NULL, NULL);
}

// ---- the bar at the bottom ----------------------------------------------------------------------------

static const char *hint_green, *hint_red;
static char note_title[COLS * 2], note_text[COLS * 20];

void view_hint(const char *green, const char *red)
{
	if (green != hint_green || red != hint_red) {
		pager_dirty();
		if (getenv("BROGUE_SAYS")) printf("bar %s, %s\n", green ? green : "-", red ? red : "-");
	}
	hint_green = green, hint_red = red;
}

void view_note(const char *title, const char *text)
{
	snprintf(note_title, sizeof(note_title), "%s", title ? title : "");
	snprintf(note_text, sizeof(note_text), "%s", text ? text : "");
	pager_dirty();
}

void view_read(void) { ui_text(note_title, note_text); }

static int button(int right, int y, const char *s, rgb c)
{
	int w = gfx_width(&font_normal, s);

	gfx_text(&font_normal, right - w, y, C_WHITE, s);
	gfx_disc(right - w - 12, y + 3, 9, c);
	return right - w - 20;
}

void view_buttons(int right, int y, const char *green, const char *red)
{
	if (red) right = button(right, y, red, C_RED);
	if (green) button(right, y, green, C_GREEN);
}

static const struct { short status; const char *name; rgb c; } effects[] = {
	{ STATUS_BURNING, "Burning", C_ORANGE }, { STATUS_POISONED, "Poison", C_GREEN }, { STATUS_PARALYZED, "Paralyzed", C_RED },
	{ STATUS_STUCK, "Stuck", C_ORANGE }, { STATUS_CONFUSED, "Confused", C_VIOLET }, { STATUS_NAUSEOUS, "Nausea", C_GREEN },
	{ STATUS_SLOWED, "Slow", C_ORANGE }, { STATUS_WEAKENED, "Weak", C_ORANGE }, { STATUS_DARKNESS, "Dark", C_BLUE },
	{ STATUS_HALLUCINATING, "Visions", C_VIOLET }, { STATUS_HASTED, "Fast", C_CYAN }, { STATUS_SHIELDED, "Shield", C_CYAN },
	{ STATUS_LEVITATING, "Flying", C_CYAN }, { STATUS_TELEPATHIC, "Telepathy", C_VIOLET }, { STATUS_INVISIBLE, "Unseen", C_CYAN },
	{ STATUS_IMMUNE_TO_FIRE, "Fireproof", C_YELLOW }, { STATUS_DONNING, "Dressing", C_GREY }, { STATUS_AGGRAVATING, "Loud", C_RED },
};

static int chip(int x, int most, const char *s, rgb c, long of, long all)
{
	int w = gfx_width(&font_small, s);

	if (x + w + 5 > most) return x;
	gfx_text(&font_small, x, SCREEN_H - BAR_H + 1, c, s);
	if (all) gfx_bar(x, SCREEN_H - 2, w, 1, of, all, c);
	return x + w + 6;
}

static int gone;                // he is out of the dungeon: nobody in it is drawn any more, and no depth is named

void view_gone(int yes)
{
	gone = yes;
}

static void draw_bar(void)
{
	int y = SCREEN_H - BAR_H, x, right = SCREEN_W - 4, charging = 0, power, food = player.status[STATUS_NUTRITION];
	static const char *const dead = "Dead";
	int hp = player.currentHP, most = player.info.maxHP;
	char s[40];
	unsigned i;
	rgb c;

	gfx_fill(0, y, SCREEN_W, BAR_H, C_PANEL);
	c = hp * 4 <= most ? C_RED : hp * 2 <= most ? RGB(200, 120, 20) : RGB(40, 130, 60);
	if (hp * 4 <= most && pager_now() / 300 % 2) c = RGB(140, 20, 20);
	if (hp * 4 <= most) pager_animate();
	gfx_bar(2, y + 2, 84, BAR_H - 4, hp, most, c);
	if (hp > 0) snprintf(s, sizeof(s), "%d/%d", hp, most);
	gfx_center(&font_small, 44, y + 2, C_WHITE, hp > 0 ? s : dead);
	snprintf(s, sizeof(s), "D%d", rogue.depthLevel);
	x = gfx_text(&font_normal, 92, y + 1, C_YELLOW, gone ? "" : s) + 8;

	if (hint_red) right = button(right, y + 1, hint_red, C_RED);
	if (hint_green) right = button(right, y + 1, hint_green, C_GREEN);
	power = backend_battery(&charging);
	if (power >= 0 && power <= 20 && !charging) {
		snprintf(s, sizeof(s), "%d%%", power);
		gfx_right(&font_small, right, y + 2, power <= 10 ? C_RED : C_ORANGE, s);
		right -= gfx_width(&font_small, s) + 6;
	}
	if (food <= 0) x = chip(x, right, "Starving", C_RED, 0, 0);
	else if (food <= FAINT_THRESHOLD) x = chip(x, right, "Fainting", C_RED, food, HUNGER_THRESHOLD);
	else if (food <= WEAK_THRESHOLD) x = chip(x, right, "Famished", C_ORANGE, food, HUNGER_THRESHOLD);
	else if (food <= HUNGER_THRESHOLD) x = chip(x, right, "Hungry", C_YELLOW, food, HUNGER_THRESHOLD);
	for (i = 0; i < sizeof(effects) / sizeof(*effects); i++) {
		int st = effects[i].status, v = player.status[st];

		if (v <= 0) continue;
		if (st == STATUS_POISONED && v * player.poisonAmount >= hp) x = chip(x, right, "Deadly poison", C_RED, v, player.maxStatus[st]);
		else x = chip(x, right, effects[i].name, effects[i].c, v, player.maxStatus[st]);
	}
}

// ---- all of it --------------------------------------------------------------------------------------------

// (it is somewhere in the dungeon; where on the screen?)
#define SX(x) ((x) * size - camx)
#define SY(y) ((y) * size - camy)

// Enemies that are in sight but not on the screen: at its edge, where they are
static void draw_outside(const creature *monst)
{
	int x = SX(monst->loc.x), y = SY(monst->loc.y), ex = x, ey = y;
	const struct cell *c = &CELL(monst->loc.x, monst->loc.y);

	if (x > -size / 2 && x < SCREEN_W - size / 2 && y > -size / 2 && y < VIEW_H - size / 2) return;
	if (ex < 2) ex = 2;
	if (ey < 2) ey = 2;
	if (ex > SCREEN_W - 18) ex = SCREEN_W - 18;
	if (ey > VIEW_H - 18) ey = VIEW_H - 18;
	gfx_fill(ex - 1, ey - 1, 18, 18, C_BLACK);
	gfx_frame(ex - 2, ey - 2, 20, 20, C_RED);
	gfx_tile(16, c->tile, ex, ey, c->fore, C_BLACK);
}

static void draw_creatures(void)
{
	if (gone) return;
	for (creatureIterator it = iterateCreatures(monsters); hasNextCreature(it);) {
		creature *m = nextCreature(&it);
		int x = SX(m->loc.x), y = SY(m->loc.y);

		if (!isPosInMap(m->loc) || !canSeeMonster(m) || (m->bookkeepingFlags & MB_IS_DYING)) continue;
		if (m->currentHP < m->info.maxHP && m->info.maxHP > 1 && !(m->info.flags & MONST_INVULNERABLE) && y < VIEW_H - 2 && y > -size)
			gfx_bar(x + 1, y + size - 2, size - 2, 2, m->currentHP, m->info.maxHP,
				m->creatureState == MONSTER_ALLY ? C_CYAN : C_RED);
		if (player.status[STATUS_HALLUCINATING]) continue;
		if (m->creatureState == MONSTER_SLEEPING && y < VIEW_H - size) gfx_shadow(&font_small, x + size - 6, y - 5, C_CYAN, "z");
		if (hostile(m)) draw_outside(m);
	}
}

#define NOTE 7                  // lines of it

static void draw_note(void)
{
	static const char more[] = " " DOTS " hold GREEN for all of it";
	int lines, h, y, w, all;

	if (!note_title[0] && !note_text[0]) return;
	all = note_text[0] ? ui_wrap(&font_small, 0, 0, SCREEN_W - 16, C_WHITE, note_text, 0, 100, 0) : 0;
	lines = all < NOTE ? all : NOTE;
	h = (note_title[0] ? font_normal.h + 2 : 0) + lines * font_small.h + 6;
	y = isPosInMap(cursor) && SY(cursor.y) + size > VIEW_H - h - 4 ? 2 : VIEW_H - h - 2;
	gfx_shade(2, y, SCREEN_W - 4, h, 14);
	gfx_frame(2, y, SCREEN_W - 4, h, C_LINE);
	if (note_title[0]) gfx_text(&font_normal, 8, y + 2, C_YELLOW, note_title);
	ui_wrap(&font_small, 8, y + (note_title[0] ? font_normal.h + 4 : 3), SCREEN_W - 16, C_WHITE, note_text, 0, NOTE, 1);
	if (all <= NOTE) return;
	w = gfx_width(&font_small, more);
	gfx_fill(SCREEN_W - 8 - w, y + h - 4 - font_small.h, w + 3, font_small.h, C_PANEL);
	gfx_right(&font_small, SCREEN_W - 8, y + h - 4 - font_small.h, C_GREY, more);
}

static void draw_view(void *with)
{
	int x, y, i;

	(void)with;
	aim();
	gfx_clip(0, 0, SCREEN_W, VIEW_H);
	for (x = camx / size; x < DCOLS && SX(x) < SCREEN_W; x++)
		for (y = camy / size; y < DROWS && SY(y) < VIEW_H; y++) {
			const struct cell *c = &CELL(x, y);

			gfx_tile(size, c->tile, SX(x), SY(y), c->fore, c->back);
		}
	for (i = 0; i < trail_n && trail; i++) {
		int d = size / 4, at = (size - d) / 2;

		if (posEq(trail[i], cursor) || SY(trail[i].y) > VIEW_H - size) continue;
		gfx_fill(SX(trail[i].x) + at, SY(trail[i].y) + at, d, d, trail_color);
	}
	gfx_clip(0, 0, 0, 0);
	draw_creatures();
	if (isPosInMap(cursor)) {
		int in = pager_now() / 250 % 2;

		gfx_frame(SX(cursor.x) - 1 + in, SY(cursor.y) - 1 + in, size + 2 - 2 * in, size + 2 - 2 * in, C_WHITE);
		pager_animate();
	}
	draw_note();
	draw_bar();
	draw_messages();
}

static struct layer dungeon = { .draw = draw_view, .covers = 1 };
static int is_open;

void view_open(void)
{
	if (!is_open) layer_push(&dungeon);
	is_open = 1;
	view_snap();
}

void view_close(void)
{
	if (is_open) layer_pop();
	is_open = 0;
	view_forget_messages();
}

// ---- the whole level ------------------------------------------------------------------------------------

#define MW 6
#define MH 7

// Not what it looks like, but what it is to somebody who wants to get
// somewhere. Only what the player knows, which may be out of date.
static rgb map_color(pos p)
{
	const pcell *c = pmapAt(p);
	unsigned long f;
	rgb is;

	if (!(c->flags & (DISCOVERED | MAGIC_MAPPED))) return C_BLACK;
	f = c->flags & ANY_KIND_OF_VISIBLE ? terrainFlags(p) : c->rememberedTerrainFlags;
	if (f & T_OBSTRUCTS_PASSABILITY) is = RGB(126, 112, 104);
	else if (f & T_LAVA_INSTA_DEATH) is = RGB(230, 80, 10);
	else if (f & T_AUTO_DESCENT) is = RGB(74, 20, 104);
	else if (f & T_IS_DEEP_WATER) is = RGB(20, 60, 190);
	else if (f & (T_IS_FIRE | T_CAUSES_DAMAGE | T_CAUSES_POISON)) is = RGB(200, 60, 30);
	else if ((f & T_OBSTRUCTS_VISION) && (f & T_OBSTRUCTS_GAS)) is = RGB(220, 140, 40);   // a door
	else is = RGB(48, 46, 66);
	if (!(c->flags & DISCOVERED)) is = gfx_mix(is, RGB(60, 60, 160), 7);
	return is;
}

static void map_dot(int x0, int y0, pos p, rgb c)
{
	gfx_fill(x0 + p.x * MW + 1, y0 + p.y * MH + 1, MW - 2, MH - 2, c);
}

void view_map(int x0, int y0, pos at)
{
	int x, y;

	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++) {
			const pcell *c = &pmap[x][y];

			gfx_fill(x0 + x * MW, y0 + y * MH, MW, MH, map_color((pos){ x, y }));
			if ((c->flags & ITEM_DETECTED) || (c->flags & ANY_KIND_OF_VISIBLE ? (c->flags & HAS_ITEM) != 0
			    : (c->flags & DISCOVERED) && c->rememberedItemCategory)) map_dot(x0, y0, (pos){ x, y }, C_YELLOW);
		}
	for (creatureIterator it = iterateCreatures(monsters); hasNextCreature(it);) {
		creature *m = nextCreature(&it);

		if (isPosInMap(m->loc) && canSeeMonster(m))
			map_dot(x0, y0, m->loc, m->creatureState == MONSTER_ALLY ? C_CYAN : m->bookkeepingFlags & MB_CAPTIVE ? C_VIOLET : C_RED);
	}
	for (x = 0; x < 2; x++) {
		pos p = x ? rogue.upLoc : rogue.downLoc;

		if (!isPosInMap(p) || !(pmapAt(p)->flags & (DISCOVERED | MAGIC_MAPPED))) continue;
		gfx_shadow(&font_normal, x0 + p.x * MW - 1, y0 + p.y * MH - 4, C_YELLOW, x ? "<" : ">");
	}
	if (pager_now() / 300 % 2) gfx_fill(x0 + player.loc.x * MW, y0 + player.loc.y * MH, MW, MH, C_WHITE);
	if (isPosInMap(at)) gfx_frame(x0 + at.x * MW - 2, y0 + at.y * MH - 2, MW + 4, MH + 4, C_YELLOW);
	pager_animate();
}

// ---- fades ------------------------------------------------------------------------------------------------

static struct { rgb c; int of16; } washed;

void gfx_wash(rgb c, int of16)
{
	rgb *p = &(*backend_frame())[0][0];
	int i;

	for (i = 0; i < PANEL_W * PANEL_H; i++) p[i] = gfx_mix(p[i], c, of16);
}

static void draw_wash(void *with) { (void)with; gfx_wash(washed.c, washed.of16); }

void pager_fade(const color *to, int ms, boolean invert)
{
	struct layer l = { .draw = draw_wash };
	int began = pager_now(), t;

	if (rogue.playbackFastForward || nonInteractivePlayback || play_auto) return;
	commitDraws();
	washed.c = view_color(to);
	layer_push(&l);
	while ((t = pager_now() - began) < ms) {
		washed.of16 = (invert ? ms - t : t) * 16 / ms;
		pager_dirty();
		pager_tick(20);
		if (input_waiting()) break;
	}
	washed.of16 = invert ? 0 : 16;
	pager_dirty();
	pager_tick(40);
	layer_pop();
}

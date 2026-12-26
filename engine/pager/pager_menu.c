// pager_menu.c - the menu: pack, things to do, map, hero, log
//
// Copyright (C) 2026 Luke Macken
// GNU Affero General Public License version 3 or later; see COPYING.

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pager.h"
#include "pager_hooks.h"
#include "pager_view.h"

#define TOP   22                // under the tabs
#define FOOT  (SCREEN_H - 17)
#define STEP  17

// ---- things in the pack -------------------------------------------------------------------------

struct pack { item *things[60]; struct row rows[60]; int n; };

static void add_thing(struct pack *p, item *it, unsigned short categories, unsigned long required, unsigned long forbidden)
{
	struct row *r = &p->rows[p->n];
	char name[COLS * 3];
	int detected = (it->flags & ITEM_MAGIC_DETECTED) && !(it->category & AMULET);     // (as upstream's pack has it, Items.c)
	int polarity = detected ? itemMagicPolarity(it) : 0;

	if (p->n >= 60) return;
	memset(r, 0, sizeof(*r));
	itemName(it, name, true, true, NULL);
	upperCase(name);
	snprintf(r->text, sizeof(r->text), "%s", name);
	r->tile = view_tile(it->displayChar);
	r->tint = polarity > 0 ? C_CYAN : polarity < 0 ? C_RED : 0;
	r->off = !(it->category & categories) || (~it->flags & required) || (it->flags & forbidden);
	r->right = it->flags & ITEM_EQUIPPED ? (it->category & WEAPON ? "in hand" : "worn") : polarity > 0 ? "good" : polarity < 0 ? "bad" : detected ? "no magic" : NULL;
	p->things[p->n++] = it;
}

// First what is worn, as Brogue has it
static void fill_pack(struct pack *p, unsigned short categories, unsigned long required, unsigned long forbidden)
{
	item *worn[4] = { rogue.weapon, rogue.armor, rogue.ringLeft, rogue.ringRight }, *it;
	int i;

	p->n = 0;
	for (i = 0; i < 4; i++)
		if (worn[i]) add_thing(p, worn[i], categories, required, forbidden);
	for (it = packItems->nextItem; it; it = it->nextItem)
		if (!(it->flags & ITEM_EQUIPPED)) add_thing(p, it, categories, required, forbidden);
}

static const char *verb_for(const item *it)
{
	switch (it->category) {
	case FOOD: return "Eat";
	case POTION: return "Drink";
	case SCROLL: return "Read";
	case WAND: case STAFF: return "Zap";
	case CHARM: return "Use";
	}
	return NULL;
}

// Runs one of Brogue's commands on it, with the game's own dice
static void with_item(void (*f)(item *), item *it)
{
	int was = rogue.RNG;

	view_hint(NULL, NULL);
	confirmMessages();
	rogue.RNG = RNG_SUBSTANTIVE;
	f(it);
	rogue.RNG = was;
}
static void throw_it(item *it) { throwCommand(it, false); }

// What can be done with a thing: 1 if something was
static int make_room;                   // it is about dropping something

static int item_menu(item *it)
{
	struct { const char *name; void (*f)(item *); } can[8];
	struct row r[8];
	char name[COLS * 3], *text;
	int n = 0, i, got, at = 0;

	if (verb_for(it)) can[n].name = verb_for(it), can[n++].f = apply;
	if (it->category & (ARMOR | WEAPON | RING)) {
		if (it->flags & ITEM_EQUIPPED) can[n].name = it->category & WEAPON ? "Put away" : "Take off", can[n++].f = unequip;
		else can[n].name = it->category & WEAPON ? "Take in hand" : "Put on", can[n++].f = equip;
	}
	can[n].name = "Throw", can[n++].f = throw_it;
	if (make_room) at = n;
	can[n].name = "Drop", can[n++].f = drop;
	if (itemCanBeCalled(it)) can[n].name = "Give it a name", can[n++].f = call;
	can[n].name = "Read all about it", can[n++].f = NULL;
	memset(r, 0, sizeof(r));
	for (i = 0; i < n; i++) snprintf(r[i].text, sizeof(r[i].text), "%s", can[i].name);
	itemName(it, name, false, true, NULL);
	upperCase(name);
	got = ui_list(name, NULL, r, n, at, 0);
	if (got < 0) return 0;
	if (can[got].f) {
		// (the menu is on top, but aiming needs to see the dungeon: the caller has closed it)
		with_item(can[got].f, it);
		return 1;
	}
	text = malloc(COLS * 100);
	itemDetails(text, it);
	ui_text(name, text);
	free(text);
	return 0;
}

// ---- the screens of the menu -----------------------------------------------------------------------

enum { T_PACK, T_DO, T_MAP, T_HERO, T_LOG, TABS };
static const char *const tab_names[TABS] = { "Pack", "Do", "Map", "Hero", "Log" };

enum { D_EXPLORE, D_DOWN, D_UP, D_REST, D_SEARCH, D_SHOOT, D_SWAP, D_LOOK, D_FOUND, D_FEATS, D_AUTO, D_EASY, D_SETTINGS, D_HELP, D_SEED, D_SAVE, D_QUIT, DOS };
static const struct { const char *name, *what; int tile; } dos[DOS] = {
	[D_EXPLORE] = { "Explore", "what GREEN does", G_FLOOR }, [D_DOWN] = { "Go to the stairs down", NULL, G_DOWN_STAIRS },
	[D_UP] = { "Go to the stairs up", NULL, G_UP_STAIRS }, [D_REST] = { "Rest until better", "hold RED when hurt", G_BEDROLL },
	[D_SEARCH] = { "Search well: five turns", "hold RED when well", G_LEVER }, [D_SHOOT] = { "Throw or zap", NULL, G_WEAPON },
	[D_SWAP] = { "Swap back what was swapped", NULL, G_ARMOR }, [D_LOOK] = { "Look around", "hold GREEN", G_ALTAR },
	[D_FOUND] = { "What is known of things", NULL, G_SCROLL }, [D_FEATS] = { "Feats", NULL, G_AMULET },
	[D_AUTO] = { "Let it play by itself", NULL, G_GOLEM }, [D_EASY] = { "Make this game easy", "a fifth of the harm", G_DEMON },
	[D_SETTINGS] = { "Settings", NULL, G_PIPES }, [D_HELP] = { "What the buttons do", NULL, G_CHARM },
	[D_SEED] = { "The seed of this dungeon", NULL, G_GEM }, [D_SAVE] = { "Save and leave", NULL, G_OPEN_DOOR },
	[D_QUIT] = { "Give up", "this game is lost", G_BONES },
};

static struct {
	int tab, at[TABS], top[TABS], open;
	struct pack pack;
	struct row todo[DOS];
	char details[COLS * 100], hero[COLS * 60], near[COLS * 40], *log;
	int loglines, choosing;         // choosing: a thing, for somebody (pager_inventory)
	const char *title;
	pos cursor;
	int moving;                     // the cursor on the map
} m;

static void add_line(char *to, int most, const char *form, ...)
{
	int n = strlen(to);
	va_list a;

	va_start(a, form);
	vsnprintf(to + n, most - n, form, a);
	va_end(a);
}

#define HERO(...) add_line(m.hero, sizeof(m.hero), __VA_ARGS__)
#define NEAR(...) add_line(m.near, sizeof(m.near), __VA_ARGS__)

static void fill_hero(void)
{
	char s[COLS * 3];
	int i, known = !rogue.armor || (rogue.armor->flags & ITEM_IDENTIFIED), n = 0;

	m.hero[0] = m.near[0] = 0;
	HERO("Health %d of %d\n", player.currentHP, player.info.maxHP);
	HERO("Strength %d%s\n", rogue.strength - player.weaknessAmount, player.weaknessAmount ? " (weakened)" : "");
	HERO("Armor %d%s\n", known ? (int)displayedArmorValue() : (int)armorValueIfUnenchanted(rogue.armor), known ? "" : "?");
	HERO("Gold %lu\n", rogue.gold);
	HERO("Stealth range %d\n", rogue.stealthRange);
	HERO("Food for %d turns\n", player.status[STATUS_NUTRITION]);
	HERO("Depth %d, deepest %d\nTurn %lu\n", rogue.depthLevel, rogue.deepestLevel, rogue.absoluteTurnNumber);
	for (i = 0; i < NUMBER_OF_STATUS_EFFECTS; i++) {
		if (i == STATUS_NUTRITION || player.status[i] <= 0 || !statusEffectCatalog[i].name[0]) continue;
		if (i == STATUS_WEAKENED) HERO("Weakened by %d: %d turns\n", player.weaknessAmount, player.status[i]);
		else if (i == STATUS_SHIELDED) HERO("Shielded: takes %d of the damage\n", (player.status[i] + 9) / 10);
		else if (i == STATUS_STUCK) HERO("Stuck\n");
		else HERO("%s: %d turns\n", statusEffectCatalog[i].name, player.status[i]);
	}
	// (What upstream's sidebar says of each, IO.c, in its order: a word for what it is about, and its health as
	// the bar there has it, which is no number. Who hallucinates is told nonsense, and nothing of a mutation.)
	for (creatureIterator it = iterateCreatures(monsters); hasNextCreature(it) && n < 14;) {
		static const char *const nonsense[10] = { "dancing", "singing", "pontificating", "skipping", "spinning", "crying", "laughing",
			"humming", "whistling", "quivering" };
		creature *c = nextCreature(&it);
		int mad = player.status[STATUS_HALLUCINATING] && !rogue.playbackOmniscience, led = (c->bookkeepingFlags & MB_FOLLOWER) && c->leader;
		const char *is = c->bookkeepingFlags & MB_CAPTIVE ? "captive"
			: (c->info.flags & MONST_RESTRICTED_TO_LIQUID) && !cellHasTMFlag(c->loc, TM_ALLOWS_SUBMERGING) ? "helpless"
			: c->creatureState == MONSTER_SLEEPING ? "asleep" : c->creatureState == MONSTER_ALLY ? "with you"
			: c->creatureState == MONSTER_FLEEING ? "flees"
			: c->creatureState == MONSTER_WANDERING ? led && (c->leader->info.flags & MONST_IMMOBILE) ? "worships"
				: led && (c->leader->bookkeepingFlags & MB_CAPTIVE) ? "guards" : "wanders"
			: c->ticksUntilTurn > max(0, player.ticksUntilTurn) + player.movementSpeed ? "off balance" : "hunts you";

		if (!canSeeMonster(c) || (c->info.flags & (MONST_INANIMATE | MONST_NOT_LISTED_IN_SIDEBAR))) continue;
		monsterName(s, c, false);
		if (c->mutationIndex >= 0 && !mad) snprintf(s + strlen(s), sizeof(s) - strlen(s), " (%s)", mutationCatalog[c->mutationIndex].title);
		upperCase(s);
		if (mad) {
			short rng = rogue.RNG;

			rogue.RNG = RNG_COSMETIC;       // (not the dungeon's numbers)
			is = nonsense[rand_range(0, 9)];
			rogue.RNG = rng;
		}
		if (c->info.maxHP > 1 && !(c->info.flags & MONST_INVULNERABLE)) NEAR("%s, %s: %d%%\n", s, is, max(1, 100 * c->currentHP / c->info.maxHP));
		else NEAR("%s, %s\n", s, is);
		n++;
	}
	if (!n) NEAR("Nobody is in sight.");
}

static void fill_log(void)
{
	size_t most = (MESSAGE_ARCHIVE_LINES + 2) * (COLS + 8);      // (as many as upstream's archive shows)
	int i, n;

	free(m.log);
	m.log = calloc(1, most);
	for (i = MESSAGE_ARCHIVE_ENTRIES - 1; m.log && i >= 1; i--) {
		const archivedMessage *a = &messageArchive[(messageArchivePosition + MESSAGE_ARCHIVE_ENTRIES - i) % MESSAGE_ARCHIVE_ENTRIES];

		if (i > MESSAGE_ARCHIVE_LINES || !a->message[0] || strstr(a->message, "touch anywhere")) continue;
		n = strlen(m.log);
		add_line(m.log, most, "%s", a->message);
		view_capital(m.log + n);
		if (a->count > 1) add_line(m.log, most, " (" TIMES "%d)", a->count);
		add_line(m.log, most, "\n");
	}
	m.loglines = m.log ? ui_wrap(&font_normal, 0, 0, SCREEN_W - 20, C_WHITE, m.log, 0, 1000, 0) : 0;
}

#define LOG_LINES ((FOOT - TOP - 4) / (font_normal.h + 1))

static void fill_details(void)
{
	m.details[0] = 0;
	if (m.pack.n) itemDetails(m.details, m.pack.things[m.at[T_PACK]]);
}

static void fill(void)
{
	int i;

	if (!m.choosing) fill_pack(&m.pack, ALL_ITEMS, 0, 0);
	if (m.at[T_PACK] >= m.pack.n) m.at[T_PACK] = m.pack.n ? m.pack.n - 1 : 0;
	fill_details();
	fill_hero();
	fill_log();
	m.top[T_LOG] = 10000;
	m.cursor = player.loc;
	m.moving = 0;
	memset(m.todo, 0, sizeof(m.todo));
	for (i = 0; i < DOS; i++) {
		snprintf(m.todo[i].text, sizeof(m.todo[i].text), "%s", dos[i].name);
		m.todo[i].right = dos[i].what;
		m.todo[i].tile = view_tile(dos[i].tile);
	}
	// (in upstream's wizard mode the keys for the stairs take them from anywhere)
	m.todo[D_DOWN].off = !D_WORMHOLING && !(pmapAt(rogue.downLoc)->flags & (DISCOVERED | MAGIC_MAPPED));
	m.todo[D_UP].off = !D_WORMHOLING && !(pmapAt(rogue.upLoc)->flags & (DISCOVERED | MAGIC_MAPPED));
	m.todo[D_SWAP].off = !rogue.swappedIn || !rogue.swappedOut;
	m.todo[D_EASY].off = rogue.mode != GAME_MODE_NORMAL;
}

static void draw_pack(void)
{
	char s[40];
	int lines = (FOOT - TOP - 2) / STEP, room = (FOOT - TOP - 24) / font_small.h;

	if (!m.pack.n) {
		gfx_center(&font_normal, SCREEN_W / 2, 90, C_GREY, "There is nothing in your pack.");
		return;
	}
	ui_rows(m.pack.rows, m.pack.n, m.at[T_PACK], &m.top[T_PACK], 2, TOP + 1, 256, lines, STEP);
	gfx_fill(261, TOP + 2, 1, FOOT - TOP - 4, C_LINE);
	if (ui_wrap(&font_small, 0, 0, SCREEN_W - 276, C_WHITE, m.details, 0, room + 1, 0) > room) {
		ui_wrap(&font_small, 268, TOP + 3, SCREEN_W - 276, C_WHITE, m.details, 0, room, 1);
		gfx_text(&font_small, 268, FOOT - 17, C_GREY, DOTS " more under GREEN");
	} else ui_wrap(&font_small, 268, TOP + 3, SCREEN_W - 276, C_WHITE, m.details, 0, room + 1, 1);
	snprintf(s, sizeof(s), "%d of %d places", numberOfItemsInPack(), MAX_PACK_ITEMS);
	gfx_text(&font_small, 8, FOOT + 2, C_GREY, s);
}

static void draw_menu(void *with)
{
	int i, x = 6;

	(void)with;
	gfx_fill(0, 0, SCREEN_W, SCREEN_H, m.tab == T_MAP ? C_BLACK : C_PANEL);
	gfx_fill(0, 0, SCREEN_W, TOP - 2, RGB(40, 34, 64));
	if (m.title) gfx_text(&font_normal, 8, 3, C_YELLOW, m.title);
	else {
		for (i = 0; i < TABS; i++) {
			int w = gfx_width(&font_normal, tab_names[i]) + 22;

			if (i == m.tab) gfx_fill(x, 0, w, TOP - 2, m.tab == T_MAP ? C_BLACK : C_PANEL), gfx_fill(x, 0, w, 2, C_YELLOW);
			gfx_center(&font_normal, x + w / 2, 4, i == m.tab ? C_WHITE : C_GREY, tab_names[i]);
			x += w;
		}
		{
			int charging, power = backend_battery(&charging);
			char s[24];

			if (power >= 0) {
				snprintf(s, sizeof(s), charging ? "%d%% +" : "%d%%", power);
				gfx_right(&font_small, SCREEN_W - 8, 4, power <= 20 && !charging ? C_RED : C_GREY, s);
			}
		}
	}
	switch (m.tab) {
	case T_PACK: draw_pack(); break;
	case T_DO:
		ui_rows(m.todo, DOS, m.at[T_DO], &m.top[T_DO], 60, TOP + 1, SCREEN_W - 120, (FOOT - TOP - 2) / STEP, STEP);
		break;
	case T_MAP:
		view_map(3, SCREEN_H - DROWS * 7, m.moving ? m.cursor : INVALID_POS);
		return;
	case T_HERO:
		ui_wrap(&font_normal, 10, TOP + 5, 220, C_WHITE, m.hero, 0, (FOOT - TOP) / (font_normal.h + 1), 1);
		gfx_fill(238, TOP + 2, 1, FOOT - TOP - 4, C_LINE);
		ui_wrap(&font_normal, 248, TOP + 5, 224, C_WHITE, m.near, 0, (FOOT - TOP) / (font_normal.h + 1), 1);
		break;
	case T_LOG:
		if (m.top[T_LOG] > m.loglines - LOG_LINES) m.top[T_LOG] = m.loglines - LOG_LINES;
		if (m.top[T_LOG] < 0) m.top[T_LOG] = 0;
		if (m.log) ui_wrap(&font_normal, 10, TOP + 3, SCREEN_W - 20, C_WHITE, m.log, m.top[T_LOG], LOG_LINES, 1);
		break;
	}
	view_buttons(SCREEN_W - 6, FOOT + 1, m.tab == T_PACK || m.tab == T_DO ? "Take" : NULL, "Back");
}

static struct layer menu = { .draw = draw_menu, .covers = 1 };

static void do_it(int what)
{
	int was = rogue.RNG;

	view_hint(what == D_SHOOT || what == D_SWAP || what == D_EASY || what == D_SAVE || what == D_QUIT ? NULL : "Stop", NULL);
	switch (what) {
	case D_EXPLORE: play_explore(); break;
	case D_DOWN: play_stairs(0); break;
	case D_UP: play_stairs(1); break;
	case D_REST: play_do(AUTO_REST_KEY); break;
	case D_SEARCH: play_search(); break;
	case D_SHOOT: menu_quick(); break;
	case D_SWAP: play_do(SWAP_KEY); break;
	case D_AUTO: play_do(AUTOPLAY_KEY); break;
	case D_EASY: play_do(EASY_MODE_KEY); break;
	case D_SAVE:
		rogue.RNG = RNG_SUBSTANTIVE;
		saveGame();
		rogue.RNG = was;
		break;
	case D_QUIT: play_do(QUIT_KEY); break;
	}
}

// (these come back to the menu)
static int stays(int what)
{
	switch (what) {
	case D_FOUND: pager_discoveries(); return 1;
	case D_FEATS: pager_feats(false); return 1;
	case D_SETTINGS: settings_screen(); return 1;
	case D_HELP: pager_help(); return 1;
	case D_SEED: pager_seed(); return 1;
	}
	return 0;
}

static void open_at(int tab)
{
	int key, go = -1;

	m.tab = tab;
	m.at[T_DO] = 0;
	m.choosing = 0;
	m.title = NULL;
	fill();
	layer_push(&menu);
	sound_fx(FX_CLICK);
	while (!rogue.gameHasEnded) {
		feel_buttons(m.tab == T_PACK || m.tab == T_DO || m.tab == T_MAP, 1);
		key = ui_key(500);
		if (key < 0) continue;
		pager_dirty();
		if (m.moving) {         // the cursor, on the map
			if (key == PB_RED || key == PB_POWER) m.moving = 0;
			else if (key == PB_GREEN) {
				if (!posEq(m.cursor, player.loc)) { go = 100; break; }
			} else if (key <= PB_RIGHT) {
				m.cursor.x = clamp(m.cursor.x + (key == PB_RIGHT) - (key == PB_LEFT), 0, DCOLS - 1);
				m.cursor.y = clamp(m.cursor.y + (key == PB_DOWN) - (key == PB_UP), 0, DROWS - 1);
			}
			continue;
		}
		if (key == PB_RED || key == PB_POWER) break;
		if (key == PB_LEFT || key == PB_RIGHT) {
			m.tab = (m.tab + (key == PB_RIGHT ? 1 : TABS - 1)) % TABS;
			sound_fx(FX_TICK);
		} else if (m.tab == T_PACK && ui_move(&m.at[T_PACK], m.pack.n, key)) fill_details(), sound_fx(FX_TICK);
		else if (m.tab == T_DO && ui_move(&m.at[T_DO], DOS, key)) sound_fx(FX_TICK);
		else if (m.tab == T_LOG && (key == PB_UP || key == PB_DOWN)) m.top[T_LOG] += key == PB_DOWN ? 2 : -2;
		else if (m.tab == T_MAP && key != UI_LETTER) m.moving = 1;
		else if (key == PB_GREEN && m.tab == T_PACK && m.pack.n) {
			item *it = m.pack.things[m.at[T_PACK]];

			layer_pop();            // (aiming wants to see the dungeon)
			if (item_menu(it)) { free(m.log); m.log = NULL; return; }
			layer_push(&menu);
			fill();
		} else if (key == PB_GREEN && m.tab == T_DO) {
			if (m.todo[m.at[T_DO]].off) sound_fx(FX_NO);
			else if (!stays(m.at[T_DO])) { go = m.at[T_DO]; break; }
		}
	}
	layer_pop();
	free(m.log);
	m.log = NULL;
	if (go == 100) play_travel(m.cursor);
	else if (go == D_LOOK) play_look();
	else if (go >= 0) do_it(go);
}

void menu_open(void) { open_at(T_PACK); }       // (so that the same buttons always lead to the same thing)

// Brogue asks for a thing (Items.c, promptForItemOfType), or shows what there is
char pager_inventory(unsigned short categories, unsigned long required, unsigned long forbidden, boolean look, boolean act)
{
	static char asked[COLS * 3];
	int key, got = -1;

	if (nonInteractivePlayback) return 0;
	if (rogue.playbackMode && !look) {      // the answer is in the recording
		do key = nextKeyPress(true); while (key != ESCAPE_KEY && (key < 'a' || key > 'z') && !rogue.gameHasEnded && !rogue.playbackOOS);
		return key;
	}
	if (look && act) {
		menu_open();
		return 0;
	}
	if (!packItems->nextItem) {
		message("Your pack is empty!", 0);
		return 0;
	}
	assureCosmeticRNG;
	fill_pack(&m.pack, categories, required, forbidden);
	m.choosing = 1;
	m.tab = T_PACK;
	snprintf(asked, sizeof(asked), "%s", view_prompt()[0] ? view_prompt() : "Which one?");
	m.title = look ? "What you had with you" : asked;
	for (m.at[T_PACK] = 0; m.at[T_PACK] < m.pack.n - 1 && m.pack.rows[m.at[T_PACK]].off; m.at[T_PACK]++) { }
	fill();
	layer_push(&menu);
	for (;;) {
		feel_buttons(!look, 1);
		key = ui_key(500);
		if (key < 0) continue;
		pager_dirty();
		if (key == PB_RED || key == PB_POWER || (look && key == PB_GREEN)) break;
		if (ui_move(&m.at[T_PACK], m.pack.n, key)) fill_details(), sound_fx(FX_TICK);
		else if (key == PB_GREEN && !m.pack.rows[m.at[T_PACK]].off) { got = m.at[T_PACK]; break; }
		else if (key == PB_GREEN) sound_fx(FX_NO);
	}
	layer_pop();
	free(m.log);
	m.log = NULL;
	m.choosing = 0;
	m.title = NULL;
	view_forget_messages();
	restoreRNG;
	return got < 0 ? ESCAPE_KEY : m.pack.things[got]->inventoryLetter;
}

// ---- something to throw or zap ---------------------------------------------------------------------

// An unknown staff may be one of blinking, and that has put somebody into the lava before him
static int may_drown(const item *it, const creature *c)
{
	pos way[DCOLS];
	int i, n;
	unsigned long is;

	if (it->category != STAFF || tableForItemCategory(STAFF)[it->kind].identified || player.status[STATUS_LEVITATING]) return 0;
	n = getLineCoordinates(way, player.loc, c->loc, &boltCatalog[BOLT_BLINKING]);
	for (i = 0; i < n && !posEq(way[i], c->loc); i++) {
		getLocationFlags(way[i].x, way[i].y, &is, NULL, NULL, true);
		if (is & (T_IS_DEEP_WATER | (player.status[STATUS_IMMUNE_TO_FIRE] ? 0 : T_LAVA_INSTA_DEATH))) return 1;
	}
	return 0;
}

static int reaches(item *it, enum autoTargetMode mode)
{
	for (creatureIterator i = iterateCreatures(monsters); hasNextCreature(i);) {
		creature *c = nextCreature(&i);

		// (spectral blades and the like are never offered as a target)
		if (hostile(c) && !(c->info.flags & MONST_NOT_LISTED_IN_SIDEBAR) && pagerCanTarget(c, it, mode) && !may_drown(it, c)) return 1;
	}
	return 0;
}

// (Items.c has this for itself: itemMagicPolarityIsKnown)
static int known_bad(const item *it)
{
	const itemTable *t = tableForItemCategory(it->category);

	return ((it->flags & (ITEM_MAGIC_DETECTED | ITEM_IDENTIFIED)) || t[it->kind].identified || t[it->kind].magicPolarityRevealed)
		&& itemMagicPolarity(it) == -1;
}

static enum autoTargetMode way_of(const item *it)
{
	if (it->category & (STAFF | WAND)) return it->charges > 0 || !(it->flags & (ITEM_IDENTIFIED | ITEM_MAX_CHARGES_KNOWN)) ? AUTOTARGET_MODE_USE_STAFF_OR_WAND : AUTOTARGET_MODE_NONE;
	if (it->category & WEAPON) return it->quiverNumber ? AUTOTARGET_MODE_THROW : AUTOTARGET_MODE_NONE;
	return it->category == POTION && known_bad(it) ? AUTOTARGET_MODE_THROW : AUTOTARGET_MODE_NONE;
}

int menu_ranged(void)
{
	item *it;

	for (it = packItems->nextItem; it; it = it->nextItem)
		if (way_of(it) != AUTOTARGET_MODE_NONE && reaches(it, way_of(it))) return 1;
	return 0;
}

int menu_eat(int now)
{
	item *it, *food = NULL;

	if (player.status[STATUS_NUTRITION] > HUNGER_THRESHOLD) return 0;
	for (it = packItems->nextItem; it; it = it->nextItem)   // (a mango first: it is the smaller meal)
		if ((it->category & FOOD) && STOMACH_SIZE - player.status[STATUS_NUTRITION] >= foodTable[it->kind].power
		    && (!food || foodTable[it->kind].power < foodTable[food->kind].power)) food = it;
	if (food && now) with_item(apply, food);
	return food != NULL;
}

// How much this may help against somebody whom no weapon hurts, or out of a closed room, as far as one knows; 0: not at all
int menu_helps(item *it)
{
	int known = tableForItemCategory(it->category) && tableForItemCategory(it->category)[it->kind].identified;

	switch (it->category) {
	case SCROLL:
		return !known ? 3 : it->kind == SCROLL_TELEPORT ? 9 : it->kind == SCROLL_SANCTUARY ? 1 : it->kind == SCROLL_NEGATION ? 7 : 0;
	case POTION:
		return !known ? known_bad(it) ? 0 : 2 : it->kind == POTION_DESCENT ? 8 : it->kind == POTION_HASTE_SELF ? 6 : 0;
	case CHARM:
		return it->charges ? 0 : it->kind == CHARM_TELEPORTATION ? 10 : it->kind == CHARM_NEGATION || it->kind == CHARM_HASTE || it->kind == CHARM_GUARDIAN ? 7 : 0;
	case STAFF:
		return it->charges > 0 && ((!known && reaches(it, AUTOTARGET_MODE_USE_STAFF_OR_WAND)) || (it->kind == STAFF_BLINKING && play_can_blink(it)) || it->kind == STAFF_OBSTRUCTION) ? 5 : 0;
	}
	return 0;
}

static void menu_open_at(const item *it)
{
	int i;

	m.choosing = 0;
	fill_pack(&m.pack, ALL_ITEMS, 0, 0);
	for (i = 0; i < m.pack.n; i++) if (m.pack.things[i] == it) m.at[T_PACK] = i;
	menu_open();
}

int menu_magic(int now)
{
	item *it, *best = NULL;

	for (it = packItems->nextItem; it; it = it->nextItem) if (menu_helps(it) > (best ? menu_helps(best) : 0)) best = it;
	if (best && now) menu_open_at(best);
	return best != NULL;
}

void menu_make_room(void)
{
	item *it, *spare = NULL;
	int worth, least = 9;

	for (it = packItems->nextItem; it; it = it->nextItem) {
		worth = (it->flags & ITEM_EQUIPPED) || (it->category & (KEY | AMULET | GEM)) ? 9
			: (it->category & (ARMOR | WEAPON)) && !it->quiverNumber ? 1 : known_bad(it) ? 2 : 3;
		if (worth < least) least = worth, spare = it;
	}
	make_room = 1;
	menu_open_at(spare);
	make_room = 0;
}

int menu_quick(void)
{
	static struct pack p;
	item *it;
	int pass, got, was = rogue.RNG;

	rogue.RNG = RNG_COSMETIC;
	p.n = 0;
	if (!menu_ranged()) {
		rogue.RNG = was;
		message("You have nothing that reaches an enemy in sight.", 0);
		return 0;
	}
	for (pass = 0; pass < 3; pass++)        // what was thrown last is first, then what can hit somebody
		for (it = packItems->nextItem; it; it = it->nextItem)
			if (way_of(it) != AUTOTARGET_MODE_NONE && (!reaches(it, way_of(it)) ? 2 : it != rogue.lastItemThrown) == pass) {
				add_thing(&p, it, ALL_ITEMS, 0, 0);
				p.rows[p.n - 1].right = way_of(it) == AUTOTARGET_MODE_THROW ? "throw" : "zap";
			}
	if (p.n == 1 && !play_besieged()) {     // no question then
		rogue.RNG = was;
		with_item(way_of(p.things[0]) == AUTOTARGET_MODE_THROW ? throw_it : apply, p.things[0]);
		return 1;
	}
	view_hint(NULL, NULL);
	if (p.n >= 58) p.n = 58;
	memset(&p.rows[p.n], 0, sizeof(p.rows[0]));
	snprintf(p.rows[p.n].text, sizeof(p.rows[0].text), "Explore, no matter what");
	p.rows[p.n].tile = view_tile(G_FLOOR);
	got = ui_list("Throw or zap", NULL, p.rows, p.n + 1, 0, 0);
	rogue.RNG = was;
	if (got < 0) return 0;
	if (got == p.n) do_it(D_EXPLORE);
	else with_item(way_of(p.things[got]) == AUTOTARGET_MODE_THROW ? throw_it : apply, p.things[got]);
	return 1;
}

// ---- pages to read ---------------------------------------------------------------------------------------

void pager_log(void)
{
	if (nonInteractivePlayback) return;
	open_at(T_LOG);
}

void pager_help(void)
{
	char s[1600], green[5] = "", red[5] = "", yellow_[5] = "", plain[5] = "";

	if (nonInteractivePlayback) return;
	encodeMessageColor(green, 0, &(color){ 35, 90, 40, 0, 0, 0, 0, false });
	encodeMessageColor(red, 0, &(color){ 95, 30, 25, 0, 0, 0, 0, false });
	encodeMessageColor(yellow_, 0, &yellow);
	encodeMessageColor(plain, 0, &white);
	snprintf(s, sizeof(s),
	         "%sD-pad%s  Walk. Two directions together go diagonally. Hold to go on. Walk into an enemy to attack it.\n"
	         "%sGREEN%s  %s\n"
	         "%sGREEN, held%s  Look around. GREEN then goes there, and held shows all of the text. POWER looks at the next thing.\n"
	         "%sRED%s  Rest for a turn: you are harder to notice then. %sHeld%s  Rest until better; if you are well, search: five turns.\n"
	         "%sPOWER%s  The menu: pack, things to do, map, hero, log.\n\n"
	         "Bring back the Amulet of Yendor from depth %d. What you find is unknown until you use it. "
	         "Death is final; the next dungeon is another.",
	         yellow_, plain, green, plain,
	         set.advice ? "What makes sense now: explore, attack, shoot, eat, rest, take the stairs. The bar at the bottom says which. \"Go and see\": something was left here, for it is up to you."
	         : "Explore, and fight whoever stands next to you. When all is explored: to the stairs. The bar at the bottom says which. All else is up to you: the menu has it.",
	         green, plain, red, plain, red, plain, yellow_, plain, (int)gameConst->amuletLevel);
	ui_text("What the buttons do", s);
}

void pager_seed(void)
{
	char s[200];

	if (nonInteractivePlayback) return;
	snprintf(s, sizeof(s), "Dungeon %llu, turn %lu%s.\n\nThe same number makes the same dungeon, here and in %s on a PC.",
	         (unsigned long long)rogue.seed, rogue.playerTurnNumber,
	         rogue.mode == GAME_MODE_EASY ? ", easy mode" : rogue.mode == GAME_MODE_WIZARD ? ", wizard mode" : "", gameConst->versionString);
	ui_say(s);
}

void pager_feats(boolean over)
{
	struct row r[40];
	int i;

	if (nonInteractivePlayback) return;
	memset(r, 0, sizeof(r));
	for (i = 0; i < gameConst->numberFeats && i < 40; i++) {
		int open = rogue.featRecord[i] == featTable[i].initialValue && !(over && rogue.featRecord[i]);

		snprintf(r[i].text, sizeof(r[i].text), "%s: %s", featTable[i].name, featTable[i].description);
		r[i].right = open ? "" : rogue.featRecord[i] ? "done" : "failed";
		r[i].color = open ? 0 : rogue.featRecord[i] ? C_GREEN : C_RED;
	}
	if (over) {                     // whatever is pressed leads on
		ui_verb("Go on");
		ui_list("Feats", NULL, r, i, 0, 1);
		return;
	}
	while (ui_verb("Details"), (i = ui_list("Feats", NULL, r, i, 0, 1)) >= 0) {
		ui_say(featTable[i].description);
		i = gameConst->numberFeats;
	}
}

void pager_discoveries(void)
{
	static const struct { short category; const char *name; int glyph; } kinds[] = {
		{ POTION, "Potions", G_POTION }, { SCROLL, "Scrolls", G_SCROLL }, { STAFF, "Staffs", G_STAFF },
		{ WAND, "Wands", G_WAND }, { RING, "Rings", G_RING } };     // (upstream's five, IO.c: a charm is never unknown)
	struct row *r = calloc(120, sizeof(*r));
	const itemTable **of = calloc(120, sizeof(*of));
	static char odds[120][12];
	int k, i, n = 0, got = 0;

	if (nonInteractivePlayback || !r || !of) goto out;
	for (k = 0; k < 5; k++) {
		const itemTable *t = tableForItemCategory(kinds[k].category);
		int count = kinds[k].category == RING ? NUMBER_RING_KINDS : itemKindCount(kinds[k].category, 0), all = 0;

		for (i = 0; i < count; i++)
			if (!t[i].identified) all += t[i].frequency;
		for (i = 0; i < count && n < 120; i++, n++) {
			// (an unknown kind that can only be good, or only bad, has upstream's mark for that in place of its picture)
			short magic = t[i].identified ? 0 : magicCharDiscoverySuffix(kinds[k].category, i);

			snprintf(r[n].text, sizeof(r[n].text), "%s", t[i].name);
			upperCase(r[n].text);
			r[n].tile = view_tile(magic > 0 ? G_GOOD_MAGIC : magic < 0 ? G_BAD_MAGIC : kinds[k].glyph);
			r[n].tint = magic > 0 ? C_CYAN : magic < 0 ? C_RED : !t[i].identified ? C_DARK
				: t[i].magicPolarity > 0 ? C_CYAN : t[i].magicPolarity < 0 ? C_RED : C_YELLOW;
			r[n].color = t[i].identified ? 0 : C_GREY;
			if (!t[i].identified && t[i].frequency > 0 && all > 0) {
				snprintf(odds[n], sizeof(odds[0]), "%d%%", t[i].frequency * 100 / all);
				r[n].right = odds[n];
			}
			of[n] = &t[i];
		}
	}
	while (ui_verb("Details"), (got = ui_list("What is known of things", "unknown ones: how likely", r, n, got, 1)) >= 0)
		ui_text(r[got].text, of[got]->identified ? of[got]->description : "You have not found out yet what this does.");
out:
	free(r);
	free(of);
}

// ---- settings ---------------------------------------------------------------------------------------------------

static const char *const zooms[] = { "small", "normal", "large" }, *const volumes[] = { "off", "quiet", "low", "normal", "loud" },
	*const switches[] = { "off", "on" }, *const dims[] = { "never", "30 s", "1 min", "2 min", "5 min" },
	*const drawings[] = { "tiles", "letters" }, *const modes[] = { "normal", "easy", "wizard" },
	*const greens[] = { "as in Brogue", "gives advice" };
static const struct { const char *name; int *value, least, most; const char *const *names; const char *help; } knobs[] = {
	{ "Size of the tiles", &set.zoom, 0, 2, zooms, "How much of the dungeon is seen at once" },
	{ "Drawn with", &set.letters, 0, 1, drawings, "Pictures, or the letters of old" },
	{ "Sound", &set.volume, 0, 4, volumes, "" },
	{ "Vibration", &set.vibrate, 0, 1, switches, "When you are hit, and when something blows up" },
	{ "Lights", &set.lights, 0, 1, switches, "Around the D-pad: where enemies are" },
	{ "Brightness", &set.bright, 1, 10, NULL, "Of the screen" },
	{ "Dark when nobody plays", &set.dim, 0, 4, dims, "Dimmed after this time, and off after twice that" },
	{ "Colors that move", &set.alive, 0, 1, switches, "Water, fire and crystal. Off saves some battery" },
	{ "Stealth range", &set.stealth, 0, 1, switches, "Show from how far you are noticed" },
	{ "GREEN", &set.advice, 0, 1, greens, "Brogue's keys: explore, fight, stairs. With advice it also shoots, eats, rests, flees" },
	{ "Next game", &set.easy, 0, 2, modes, "Easy: a fifth of the damage, a tenth of the score. Wizard: no score" },
};
#define KNOBS (int)(sizeof(knobs) / sizeof(*knobs))
static int knob, knob_top;

static void draw_settings(void *with)
{
	struct row r[KNOBS];
	char numbers[KNOBS][8];
	int i;

	(void)with;
	memset(r, 0, sizeof(r));
	for (i = 0; i < KNOBS; i++) {
		int v = *knobs[i].value;

		snprintf(r[i].text, sizeof(r[i].text), "%s", knobs[i].name);
		snprintf(numbers[i], sizeof(numbers[i]), "%d", v);
		r[i].right = knobs[i].names ? knobs[i].names[v] : numbers[i];
	}
	ui_page("Settings", "left, right: change");
	ui_rows(r, KNOBS, knob, &knob_top, 60, 25, SCREEN_W - 120, 10, 17);
	gfx_text(&font_small, 8, SCREEN_H - 15, C_GREY, knobs[knob].help);
	view_buttons(SCREEN_W - 6, SCREEN_H - 16, NULL, "Back");
}

void settings_screen(void)
{
	struct layer layer = { .draw = draw_settings, .covers = 1 };
	int key, *v;

	layer_push(&layer);
	for (;;) {
		feel_buttons(1, 1);
		key = ui_key(500);
		if (key == PB_RED || key == PB_POWER) break;
		v = knobs[knob].value;
		if (ui_move(&knob, KNOBS, key)) sound_fx(FX_TICK);
		else if (key == PB_LEFT && *v > knobs[knob].least) --*v, sound_fx(FX_CLICK);
		else if (key == PB_RIGHT && *v < knobs[knob].most) ++*v, sound_fx(FX_CLICK);
		else if (key == PB_GREEN) *v = *v < knobs[knob].most ? *v + 1 : knobs[knob].least, sound_fx(FX_CLICK);
		if (v == &set.vibrate && *v && (key == PB_RIGHT || key == PB_GREEN)) backend_vibrate(60);
		if (key >= 0) pager_dirty();
	}
	layer_pop();
	settings_apply();
	settings_save();
}

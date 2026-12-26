// pager_play.c - what the buttons do in the dungeon
//
//   D-pad         walk; two directions together: diagonally; held: go on, until
//                 something happens
//   GREEN         Brogue's x: explore, and fight whoever stands next to him; when
//                 all is explored, its > (with the Amulet: <). With the advice
//                 of the settings: what is sensible here. The bar says which.
//                 Held: look around, and travel
//   RED           rest for a turn. Held: rest until better, or search well
//   POWER         the menu
//
// Everything ends up in Brogue's own commands, so a game played here is
// recorded like any other, and goes the same way on a PC.
//
// Copyright (C) 2026 Luke Macken
// GNU Affero General Public License version 3 or later; see COPYING.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pager.h"
#include "pager_hooks.h"
#include "pager_view.h"

#define CHORD_MS 45             // for the second of two directions to come
#define HOLD_MS  330            // longer is held
#define AGAIN_MS 240            // held this long, one walks on,
#define STEP_MS  85             // this often
#define TURN_MS  150            // one of two directions was let go: the other one may follow

int play_auto;
boolean pager_sidebar = false;
static int running, resting;    // a direction is held; and: nothing of the game is going on right now

// ---- directions ---------------------------------------------------------------------------------

static int direction(int dx, int dy)
{
	int d;

	for (d = 0; d < DIRECTION_COUNT && (nbDirs[d][0] != dx || nbDirs[d][1] != dy); d++) { }
	return d < DIRECTION_COUNT ? d : NO_DIRECTION;
}

static int key_of(int dir)
{
	static const int keys[DIRECTION_COUNT] = {
		[UP] = UP_KEY, [DOWN] = DOWN_KEY, [LEFT] = LEFT_KEY, [RIGHT] = RIGHT_KEY,
		[UPLEFT] = UPLEFT_KEY, [DOWNLEFT] = DOWNLEFT_KEY, [UPRIGHT] = UPRIGHT_KEY, [DOWNRIGHT] = DOWNRIGHT_KEY };

	return keys[dir];
}

// Of the D-pad's buttons, each being a bit
static int direction_of(int buttons)
{
#define IS(b) (buttons >> (b) & 1)
	return direction(IS(PB_RIGHT) - IS(PB_LEFT), IS(PB_DOWN) - IS(PB_UP));
#undef IS
}

static int held(void)
{
	int b, all = 0;

	for (b = PB_UP; b <= PB_RIGHT; b++) all |= (input_held(b) != 0) << b;
	return all;
}

static int held_direction(void) { return direction_of(held()); }

int play_waits(void) { return resting; }
int play_hurries(void) { return running && held_direction() != NO_DIRECTION; }

// ---- doing things ----------------------------------------------------------------------------------

// The game's own dice are for the game: whatever only shows something uses the others.
static void in_earnest(void) { rogue.RNG = RNG_SUBSTANTIVE; }
static void just_looking(void) { rogue.RNG = RNG_COSMETIC; }

// Any button stops what takes many turns, and then that is all it was pressed for
static void stopped(void)
{
	if (input_waiting()) input_forget();
}

void play_do(int key)
{
	int was = rogue.RNG;

	in_earnest();
	executeKeystroke(key, false, false);
	if (key == AUTO_REST_KEY || key == AUTOPLAY_KEY) stopped();
	rogue.RNG = was;
	rogue.cursorLoc = INVALID_POS;
	pager_dirty();
}

// Brogue's keys for exploring and for the stairs show the way when they are pressed once,
// and go there when they are pressed again
static void play_twice(int key)
{
	int was = rogue.RNG;

	view_hint("Stop", NULL);
	in_earnest();
	rogue.cursorLoc = INVALID_POS;
	executeKeystroke(key, false, false);
	if (isPosInMap(rogue.cursorLoc) && !rogue.gameHasEnded) executeKeystroke(key, false, false);
	stopped();
	rogue.RNG = was;
	rogue.cursorLoc = INVALID_POS;
	pager_dirty();
}

// Upstream's way to a place: the path that its cursor shows there, which keeps away from
// what the hero avoids. It is all in mainInputLoop() (IO.c), which the port has a loop of
// its own for, so it is said again here. Returns the number of steps; *at is where they end,
// which is the nearest place that he can get to.
static int route(pos to, pos path[1000], pos *at)
{
	short **cost = allocGrid(), **map = allocGrid();
	int x, y, dir, steps, was, near = 10000, low = 10000;

	populateCreatureCostMap(cost, &player);
	fillGrid(map, 30000);
	map[player.loc.x][player.loc.y] = 0;
	dijkstraScan(map, cost, true);
	for (x = 0; x < DCOLS; x++)             // (processSnapMap)
		for (y = 0; y < DROWS; y++) {
			if (!cellHasTMFlag((pos){ x, y }, TM_INVERT_WHEN_HIGHLIGHTED)) continue;
			for (dir = 0; dir < 4; dir++) {
				pos p = posNeighborInDirection((pos){ x, y }, dir);

				if (isPosInMap(p) && map[p.x][p.y] >= 0 && map[p.x][p.y] < map[x][y]) map[x][y] = map[p.x][p.y];
			}
		}
	*at = to;
	if (map[to.x][to.y] < 0 || map[to.x][to.y] >= 30000) {  // (getClosestValidLocationOnMap)
		*at = INVALID_POS;
		for (x = 1; x < DCOLS - 1; x++)
			for (y = 1; y < DROWS - 1; y++) {
				int far = (x - to.x) * (x - to.x) + (y - to.y) * (y - to.y);

				if (map[x][y] < 0 || map[x][y] >= 30000 || far > near || (far == near && map[x][y] >= low)) continue;
				*at = (pos){ x, y }, near = far, low = map[x][y];
			}
	}
	steps = 0;
	if (isPosInMap(*at)) {
		fillGrid(map, 30000);
		map[at->x][at->y] = 0;
		was = cost[at->x][at->y];
		cost[at->x][at->y] = 1;
		dijkstraScan(map, cost, true);
		cost[at->x][at->y] = was;
		steps = getPlayerPathOnMap(path, map, player.loc);
		path[steps++] = *at;
	}
	freeGrid(cost), freeGrid(map);
	return steps;
}

// ... and going there, as upstream does when the place is chosen: with the mouse, or with
// the key for the stairs pressed twice
static void play_route(pos to)
{
	pos path[1000], at;
	int was = rogue.RNG, steps, dir;

	// (Upstream's cursor: if the place is not known or has no way to it, he goes as near to it as he gets, which route()
	// finds. What is not known is a wall for that, so nothing of it is given away. In its wizard mode he is there at once.)
	if (!isPosInMap(to)) return;
	view_hint("Stop", NULL);
	steps = route(to, path, &at);           // (as the cursor sees it: before anything is done)
	in_earnest();
	confirmMessages();
	if (D_WORMHOLING) travel(to, true);     // (upstream's wizard mode: he is there at once)
	else if (posEq(to, player.loc)) { }
	else if (abs(player.loc.x - to.x) + abs(player.loc.y - to.y) == 1
	         || (distanceBetween(player.loc, to) == 1
	             && (!diagonalBlocked(player.loc.x, player.loc.y, to.x, to.y, true)
	                 || ((pmapAt(to)->flags & HAS_MONSTER) && (monsterAtLoc(to)->info.flags & MONST_ATTACKABLE_THRU_WALLS))
	                 || ((terrainFlags(to) & T_OBSTRUCTS_PASSABILITY) && (terrainMechFlags(to) & TM_PROMOTES_ON_PLAYER_ENTRY))))) {
		for (dir = 0; dir < DIRECTION_COUNT && !posEq(posNeighborInDirection(player.loc, dir), to); dir++) { }
		playerMoves(dir);
	} else if (steps) travelRoute(path, steps);
	stopped();
	rogue.RNG = was;
	rogue.cursorLoc = INVALID_POS;
	pager_dirty();
}

// ---- whom one cannot hurt --------------------------------------------------------------------------------

#define UNHURT (MONST_IMMUNE_TO_WEAPONS | MONST_INVULNERABLE)

static int fruitless(void);

// Some explode when they die, and that costs half of the health that one can have. Who has
// not more than that left does not strike them down, for as long as he can keep away.
static int explodes(const creature *m)
{
	return (m->info.abilityFlags & MA_DF_ON_DEATH) && m->info.DFType && (tileCatalog[dungeonFeatureCatalog[m->info.DFType].tile].flags & T_CAUSES_EXPLOSIVE_DAMAGE);
}

static int hands_off(const creature *m)
{
	return (m->info.flags & UNHURT) || (explodes(m) && !player.status[STATUS_EXPLOSION_IMMUNITY] && player.currentHP <= max(20, player.info.maxHP / 2) && !fruitless());
}

// The nearest who hunts him, and whom no weapon hurts: a revenant, the Warden of Yendor
static creature *untouchable(void)
{
	creature *best = NULL;

	for (creatureIterator it = iterateCreatures(monsters); hasNextCreature(it);) {
		creature *m = nextCreature(&it);

		if (!hands_off(m) || (m->info.flags & (MONST_IMMOBILE | MONST_GETS_TURN_ON_ACTIVATION)) || !hostile(m)
		    || m->creatureState != MONSTER_TRACKING_SCENT || distanceBetween(m->loc, player.loc) > 12) continue;
		if (!best || distanceBetween(m->loc, player.loc) < distanceBetween(best->loc, player.loc)) best = m;
	}
	return best;
}

// In a safe room, a sacred glyph in the only doorway keeps all of them out. But whom no weapon
// hurts waits in front of it for ever, so nobody who has him after him goes in there.
static int no_haven(void)
{
	int x, y, room = pmapAt(player.loc)->machineNumber;

	if (cellHasTerrainFlag(player.loc, T_SACRED) || (!numberOfMatchingPackItems(AMULET, 0, 0, false) && !untouchable())) return 0;
	for (x = 0; x < DCOLS && room; x++)
		for (y = 0; y < DROWS; y++)
			if (pmap[x][y].machineNumber == room && pmap[x][y].layers[DUNGEON] == SACRED_GLYPH) return 0;    // (he is in it)
	return 1;
}

static void no_stairs(short **cost)     // (nobody walks over them to somewhere else)
{
	if (isPosInMap(rogue.upLoc)) cost[rogue.upLoc.x][rogue.upLoc.y] = PDS_FORBIDDEN;
	if (isPosInMap(rogue.downLoc)) cost[rogue.downLoc.x][rogue.downLoc.y] = PDS_FORBIDDEN;
}

static void scan(short **map, short **cost)     // (also if he stands where he would never go: on a trap that has gone off)
{
	if (cost[player.loc.x][player.loc.y] < 0) cost[player.loc.x][player.loc.y] = 1;
	dijkstraScan(map, cost, true);
}

static int as_if_gone;                  // (would there be a way without him?)

static int way_past(pos to)             // the next step there, and not through him, nor within his reach if it can be helped
{
	short **far = allocGrid(), **cost = allocGrid();
	const creature *m = untouchable();
	int dir, x, y;

	fillGrid(far, 30000);
	if (m && posEq(m->loc, to)) m = NULL, to = player.loc;  // (he is there)
	populateCreatureCostMap(cost, &player);
	for (x = 0; x < DCOLS && m; x++)
		for (y = 0; y < DROWS; y++)
			if (cost[x][y] > 0 && distanceBetween(m->loc, (pos){ x, y }) < 3) cost[x][y] += distanceBetween(m->loc, (pos){ x, y }) < 2 ? 200 : 50;
	no_stairs(cost);
	if (m && !as_if_gone) cost[m->loc.x][m->loc.y] = PDS_FORBIDDEN;
	far[to.x][to.y] = 0;
	if (cost[to.x][to.y] < 0) cost[to.x][to.y] = 1;
	dijkstraScan(far, cost, false);
	dir = nextStep(far, player.loc, &player, false);
	freeGrid(far);
	freeGrid(cost);
	return dir;
}

static int in_the_way(pos to)           // whether there would be a way if he were not in it
{
	creature *m = untouchable();
	int with, without;

	if (!m) return 0;
	with = way_past(to) != NO_DIRECTION;
	pmapAt(m->loc)->flags &= ~HAS_MONSTER, as_if_gone = 1;
	without = way_past(to) != NO_DIRECTION;
	pmapAt(m->loc)->flags |= HAS_MONSTER, as_if_gone = 0;
	return without && !with;
}

// Who gets away goes on to where he wanted when he does not see the other any more: he would
// only walk back into him
static struct { uint64_t seed; int depth, times, known; unsigned long until; pos to; } flight;

static int in_flight(void)
{
	return flight.seed == rogue.seed && flight.depth == rogue.depthLevel && rogue.absoluteTurnNumber < flight.until
		&& flight.until < rogue.absoluteTurnNumber + 20 && !posEq(flight.to, player.loc);
}

static int fruitless(void)              // he got away so often, and has found nothing new: past him, then
{
	return flight.seed == rogue.seed && flight.depth == rogue.depthLevel && flight.times > 15;
}

// Where he takes longest to come to, and one is there before him: so he leaves the door he stands in
static pos refuge(const creature *m)
{
	short **mine = allocGrid(), **his = allocGrid(), **cost = allocGrid();
	int x, y, best = 0;
	pos to = player.loc;

	fillGrid(mine, 30000), fillGrid(his, 30000);
	mine[player.loc.x][player.loc.y] = his[m->loc.x][m->loc.y] = 0;
	populateCreatureCostMap(cost, &player);
	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++) if (cost[x][y] > 0) cost[x][y] = 1;
	no_stairs(cost);
	scan(mine, cost);
	cost[m->loc.x][m->loc.y] = 1;
	scan(his, cost);
	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++) {
			int lead = his[x][y] * m->movementSpeed - mine[x][y] * player.movementSpeed, good, dir, room;

			if (mine[x][y] >= 30 || his[x][y] >= 30000 || lead <= 0) continue;
			for (dir = room = 0; dir < DIRECTION_COUNT; dir++) {
				pos p = posNeighborInDirection((pos){ x, y }, dir);

				room += isPosInMap(p) && cost[p.x][p.y] > 0;
			}
			// (in the open, one gets around him; at a dead end, that was it)
			good = min(his[x][y], 15) * 4 - mine[x][y] + (room > 5 ? 12 : room < 3 ? -24 : 0);
			if (good > best) best = good, to = (pos){ x, y };
		}
	if (in_flight() && mine[flight.to.x][flight.to.y] < 30 && his[flight.to.x][flight.to.y] * m->movementSpeed > mine[flight.to.x][flight.to.y] * player.movementSpeed) to = flight.to;
	freeGrid(mine), freeGrid(his), freeGrid(cost);
	return to;
}

static int held_fast(void)              // by somebody whom no weapon hurts
{
	if (!(player.bookkeepingFlags & MB_SEIZED)) return 0;
	for (creatureIterator it = iterateCreatures(monsters); hasNextCreature(it);) {
		creature *m = nextCreature(&it);

		if ((m->bookkeepingFlags & MB_SEIZING) && (m->info.flags & UNHURT) && hostile(m) && distanceBetween(m->loc, player.loc) == 1) return 1;
	}
	return 0;
}

static void get_away(const creature *m)         // m: NULL if he is out of sight
{
	int n, dir, was = player.currentHP, known = 0, x, y;
	pos to = m ? refuge(m) : flight.to;

	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++) known += (pmap[x][y].flags & DISCOVERED) != 0;
	if (flight.seed != rogue.seed || flight.depth != rogue.depthLevel || flight.known != known) flight.times = 0;
	if (flight.seed != rogue.seed || flight.depth != rogue.depthLevel || !in_flight() || !posEq(to, flight.to)) flight.to = to, flight.until = rogue.absoluteTurnNumber + 15;
	flight.seed = rogue.seed, flight.depth = rogue.depthLevel, flight.known = known, flight.times++;

	for (n = 0; n < 6 && !posEq(to, player.loc) && (dir = way_past(to)) != NO_DIRECTION; n++) {
		play_do(key_of(dir));
		if (rogue.gameHasEnded || player.currentHP < was || pauseAnimation(25, PAUSE_BEHAVIOR_DEFAULT)) break;
	}
	if (!n) play_do(SEARCH_KEY);    // (he has to come)
}

static int by_green;                    // it was not the player who chose where to go

// A step there would be a blow at somebody whom weapons do not hurt
static int in_vain_there(int dir)
{
	pos p = posNeighborInDirection(player.loc, dir);
	creature *m = isPosInMap(p) ? monsterAtLoc(p) : NULL;

	return m && canSeeMonster(m) && monstersAreEnemies(&player, m) && !(m->bookkeepingFlags & MB_CAPTIVE) && hands_off(m);
}

static void lure(creature *who)         // he is in the only way: GREEN draws him out of it
{
	char name[COLS], line[COLS * 2];

	if (by_green) {
		get_away(who);
		return;
	}
	monsterName(name, who, true);
	sprintf(line, "%s is in the way.", name);
	pager_message(line, 0);
}

// Brogue's > or <: once shows the way there, or says that none is known, and again goes it.
// (In upstream's wizard mode the key takes the stairs at once, from wherever he is.)
void play_stairs(int up)
{
	pos to = up ? rogue.upLoc : rogue.downLoc;
	int was = rogue.RNG;

	if (set.advice) {
		play_travel(to);
		return;
	}
	in_earnest();
	rogue.cursorLoc = INVALID_POS;
	executeKeystroke(up ? ASCEND_KEY : DESCEND_KEY, false, false);
	rogue.RNG = was;
	if (posEq(rogue.cursorLoc, to)) play_route(to);
	rogue.cursorLoc = INVALID_POS;
	pager_dirty();
}

void play_travel(pos to)
{
	int was = rogue.RNG, was_hp = player.currentHP, dir, n, magic = player.status[STATUS_LEVITATING] || player.status[STATUS_IMMUNE_TO_FIRE];
	creature *who = set.advice ? untouchable() : NULL;

	in_earnest();
	view_hint("Stop", NULL);
	if (posEq(to, player.loc)) { }
	else if (!set.advice) {
		play_route(to);
		return;
	}
	else if (who && !magic && (posEq(who->loc, to) || in_the_way(to))) lure(who);
	else if (distanceBetween(player.loc, to) == 1 && (dir = direction(to.x - player.loc.x, to.y - player.loc.y)) != NO_DIRECTION
	         && !diagonalBlocked(player.loc.x, player.loc.y, to.x, to.y, true)) playerMoves(dir);
	else if (magic || (untouchable() && way_past(to) != NO_DIRECTION)) {    // (travel() would walk into him, or stay out too long)
		if ((dir = way_past(to)) == NO_DIRECTION) if (!by_green) pager_message("There is no way there now, or too little time for it.", 0);
		for (n = 0; n < 60 && dir != NO_DIRECTION; n++) {
			pos from = player.loc;

			playerMoves(dir);
			if (rogue.gameHasEnded || posEq(from, player.loc) || player.currentHP < was_hp || posEq(to, player.loc) || pauseAnimation(25, PAUSE_BEHAVIOR_DEFAULT)) break;
			dir = way_past(to);
		}
	} else if (who) {
		short **map = allocGrid();

		calculateDistances(map, to.x, to.y, 0, &player, false, false);
		for (n = 0; n < 60 && map[player.loc.x][player.loc.y] < 30000 && (dir = nextStep(map, player.loc, NULL, false)) != NO_DIRECTION; n++) {
			pos from = player.loc;

			if (in_vain_there(dir)) {
				if (!n) lure(who);
				break;
			}
			playerMoves(dir);
			if (rogue.gameHasEnded || posEq(from, player.loc) || player.currentHP < was_hp || posEq(to, player.loc) || pauseAnimation(25, PAUSE_BEHAVIOR_DEFAULT)) break;
		}
		freeGrid(map);
	} else travel(to, true);
	stopped();
	rogue.RNG = was;
	rogue.cursorLoc = INVALID_POS;
}

static int in_vain(void)                // somebody is here whom weapons do not hurt
{
	int dir;

	for (dir = 0; dir < DIRECTION_COUNT; dir++) if (in_vain_there(dir)) return 1;
	return 0;
}

void play_explore(void)
{
	int was = rogue.RNG;

	if (!set.advice) {
		play_twice(EXPLORE_KEY);
		return;
	}
	in_earnest();
	view_hint("Stop", NULL);
	confirmMessages();
	if (in_vain()) {                // explore() would hit him, and hit him
		short **map = allocGrid();
		int dir;

		getExploreMap(map, false);
		dir = nextStep(map, player.loc, NULL, false);
		freeGrid(map);
		if (dir != NO_DIRECTION && !(pmapAt(posNeighborInDirection(player.loc, dir))->flags & HAS_MONSTER)) play_do(key_of(dir));
		else if (untouchable()) get_away(untouchable());
		else play_do(SEARCH_KEY);
	} else explore(20);
	stopped();
	rogue.RNG = was;
}

static int enemies(int *awake)
{
	int n = 0;

	*awake = 0;
	for (creatureIterator it = iterateCreatures(monsters); hasNextCreature(it);) {
		creature *m = nextCreature(&it);

		if (!hostile(m)) continue;
		n++;
		if (m->creatureState == MONSTER_TRACKING_SCENT) ++*awake;
	}
	return n;
}

// ---- the way that is hidden ------------------------------------------------------------------------------

// How likely it is, in percent, that a door in that wall would not have been found
// yet. Of the fifth turn of a search only (as in search() and manualSearch(), of
// which this knows the odds, and nothing else).
static unsigned char hidden[DCOLS][DROWS];
static unsigned char too_dark[DCOLS][DROWS];    // from so far, it was not lit: and then nothing is found
static int hopeless;                    // the last time, there was nearly nothing left to find

static int odds(pos from, pos wall)
{
	int percent = (160 - 10 * distanceBetween(from, wall)) * 2 / 3;

	return percent < 0 ? 0 : percent > 100 ? 100 : percent;
}

static int amulet_at(void)              // where it always lay, or where water or a thief has taken it from him
{
	int i;

	for (i = 1; i <= gameConst->deepestLevel; i++) {
		int here = i == rogue.depthLevel;

		for (item *it = here ? floorItems->nextItem : levels[i - 1].items; it; it = it->nextItem) if (it->category & AMULET) return i;
		for (creatureIterator m = iterateCreatures(here ? monsters : &levels[i - 1].monsters); hasNextCreature(m);) {
			const creature *who = nextCreature(&m);

			if (who->carriedItem && (who->carriedItem->category & AMULET)) return i;
		}
	}
	return gameConst->amuletLevel;
}

static int bound_up(void)               // the Amulet is his, or he is deeper than it lies
{
	return numberOfMatchingPackItems(AMULET, 0, 0, false) > 0 || rogue.depthLevel > amulet_at();
}

static int bound_down(void)             // not past the Amulet
{
	return !bound_up() && rogue.depthLevel < amulet_at();
}

static unsigned char been[DCOLS][DROWS];        // looked from there for something new, in vain
static unsigned char done[DCOLS][DROWS];        // there is nothing left to search for around here

static void this_level(void)
{
	static uint64_t seed;
	static unsigned long turn;
	static int depth;

	if (seed != rogue.seed || depth != rogue.depthLevel || turn > rogue.absoluteTurnNumber) memset(hidden, 100, sizeof(hidden)), memset(been, 0, sizeof(been)), memset(done, 0, sizeof(done)), memset(too_dark, 255, sizeof(too_dark)), hopeless = 0;
	seed = rogue.seed, depth = rogue.depthLevel, turn = rogue.absoluteTurnNumber;
}

void play_search(void)          // five turns, which find more
{
	static int broken_off;
	int was = rogue.RNG, x, y;

	this_level();
	in_earnest();
	view_hint("Stop", NULL);
	executeKeystroke(SEARCH_KEY, true, false);
	if (player.status[STATUS_SEARCHING] && ++broken_off < 4) { }    // (somebody may always disturb him)
	else if (!rogue.gameHasEnded) {
		static char sees[DCOLS][DROWS];

		memset(sees, 0, sizeof(sees));
		broken_off = 0;
		getFOVMask(sees, player.loc.x, player.loc.y, 17 * FP_FACTOR, T_OBSTRUCTS_VISION, 0, false);
		for (x = 0; x < DCOLS; x++)
			for (y = 0; y < DROWS; y++) {
				pos p = { x, y };

				if (playerCanDirectlySee(x, y)) hidden[x][y] = hidden[x][y] * (100 - odds(player.loc, p)) / 100;
				else if (sees[x][y]) too_dark[x][y] = min(too_dark[x][y], distanceBetween(player.loc, p));
			}
	}
	stopped();
	rogue.RNG = was;
}

static int is_known(pos p) { return isPosInMap(p) && (pmapAt(p)->flags & (DISCOVERED | MAGIC_MAPPED)) != 0; }

static int is_floor(pos p)              // as far as one knows
{
	unsigned long is;

	if (!is_known(p)) return 0;
	getLocationFlags(p.x, p.y, &is, NULL, NULL, true);
	return !(is & T_OBSTRUCTS_PASSABILITY);
}

// A phantom cannot be seen, and nobody can in the dark. Whoever is hit by "something" strikes
// where it may be: to walk into it is to attack it.
static struct { unsigned long felt, last; int blows, dir; } unseen = { 0, 0, 0, NO_DIRECTION };

void play_heard(const char *msg)
{
	const char *it = strstr(msg, "omething ");

	while (*msg == COLOR_ESCAPE && msg[1] && msg[2] && msg[3]) msg += 4;

	if (!strncmp(msg, "you defeated something", 22) || !strncmp(msg, "you destroyed something", 23) || !strncmp(msg, "you dispatched something", 24)) unseen.felt = 0;
	else if (it && strstr(it, " you")) unseen.felt = rogue.absoluteTurnNumber;
	else if (!strncmp(msg, "you ", 4) && strstr(msg, " something") && unseen.last + 1 >= rogue.absoluteTurnNumber) unseen.felt = rogue.absoluteTurnNumber, unseen.blows = 0;
	else return;
	pager_dirty();
}

static int strike_back(void)
{
	int dir, n = 0, could[DIRECTION_COUNT];
	unsigned long is, now = rogue.absoluteTurnNumber;

	if (now < unseen.last || now > unseen.last + 20) unseen.blows = 0, unseen.dir = NO_DIRECTION;
	if (!unseen.felt || now < unseen.felt || now > unseen.felt + 2 || unseen.blows > 7) return NO_DIRECTION;
	for (dir = 0; dir < DIRECTION_COUNT; dir++) {
		pos p = posNeighborInDirection(player.loc, dir);
		creature *m;

		if (!isPosInMap(p) || !is_known(p) || diagonalBlocked(player.loc.x, player.loc.y, p.x, p.y, true) || posEq(p, rogue.upLoc) || posEq(p, rogue.downLoc)) continue;
		getLocationFlags(p.x, p.y, &is, NULL, NULL, true);
		if ((is & (T_OBSTRUCTS_PASSABILITY | T_PATHING_BLOCKER | T_HARMFUL_TERRAIN)) || ((m = monsterAtLoc(p)) && canSeeMonster(m))) continue;
		if (dir == unseen.dir && !unseen.blows) return dir;     // (there it was)
		could[n++] = dir;
	}
	return n ? could[(now * 2654435761u >> 16) % n] : NO_DIRECTION;    // (not to and fro, in step with it)
}

static unsigned long hurtful(void)      // as things are with him (nobody flees from lichen: it stays where it is)
{
	unsigned long bad = T_HARMFUL_TERRAIN & ~T_CAUSES_POISON;

	if (player.status[STATUS_IMMUNE_TO_FIRE]) bad &= ~T_IS_FIRE;
	if (rogue.armor && (rogue.armor->flags & ITEM_RUNIC) && (rogue.armor->flags & ITEM_RUNIC_IDENTIFIED) && rogue.armor->enchant2 == A_RESPIRATION)
		bad &= ~T_RESPIRATION_IMMUNITIES;
	return bad;
}

// ---- trapped ---------------------------------------------------------------------------------------------

// Some rooms close behind him and fill with gas. To wait in a corner is no help then:
// GREEN goes through it, to a lever, to what lies there, or to search.
#define GAS T_CAUSES_DAMAGE             // (not through one that stuns or confuses)
static int trapped;

static int stands_there(pos p)          // who does not go away, and cannot be struck down
{
	creature *m = !posEq(p, player.loc) && (pmapAt(p)->flags & HAS_MONSTER) ? monsterAtLoc(p) : NULL;

	return m && canSeeMonster(m) && ((m->bookkeepingFlags & MB_CAPTIVE) || (m->info.flags & UNHURT));
}

static void costs(short **cost)         // of the ways that are left then
{
	unsigned long is;
	int x, y;

	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++) {
			cost[x][y] = PDS_OBSTRUCTION;
			if (!is_known((pos){ x, y })) continue;
			getLocationFlags(x, y, &is, NULL, NULL, true);
			if (is & T_OBSTRUCTS_PASSABILITY) {
				if (!(is & T_OBSTRUCTS_DIAGONAL_MOVEMENT)) cost[x][y] = PDS_FORBIDDEN;
			} else cost[x][y] = (is & (T_PATHING_BLOCKER | T_HARMFUL_TERRAIN) & ~GAS) || stands_there((pos){ x, y }) ? PDS_FORBIDDEN : is & GAS ? 2 : 1;
		}
}

static void far_from_here(short **far)
{
	short **cost;

	if (!trapped) {
		calculateDistances(far, player.loc.x, player.loc.y, no_haven() ? T_SACRED : 0, &player, false, false);
		return;
	}
	cost = allocGrid();
	costs(cost);
	fillGrid(far, 30000);
	far[player.loc.x][player.loc.y] = 0;
	scan(far, cost);
	freeGrid(cost);
}

static int is_trapped(void)
{
	unsigned long is;
	short **far = NULL;
	int i, ways = 0;

	if (!(hurtful() & GAS)) return 0;
	for (i = 0; i < DCOLS * DROWS; i++) {   // (mostly there is no gas anywhere)
		int x = i / DROWS, y = i % DROWS;

		if (!is_known((pos){ x, y })) continue;
		getLocationFlags(x, y, &is, NULL, NULL, true);
		if (!(is & GAS) || (is & (T_IS_FIRE | T_OBSTRUCTS_PASSABILITY))) continue;
		if (!far) trapped = 1, far = allocGrid(), far_from_here(far);
		if (far[x][y] < 30000) break;
	}
	if (!far) return 0;
	if (is_known(rogue.upLoc)) ways = far[rogue.upLoc.x][rogue.upLoc.y] < 30000 ? 1 : -1;
	if (ways != 1 && is_known(rogue.downLoc)) ways = far[rogue.downLoc.x][rogue.downLoc.y] < 30000 ? 1 : -1;
	freeGrid(far);
	return ways == -1 && i < DCOLS * DROWS;
}

enum { W_LEVER, W_HELP, W_NEW, W_HOLE, W_STAIRS };

static int nearest(int what, pos *to)
{
	short **far = NULL;
	int x, y, dir, best = 30000, away;

	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++) {
			pos p = { x, y };
			item *it;

			if (!is_known(p) || posEq(p, player.loc)) continue;
			if (what == W_LEVER && pmap[x][y].layers[DUNGEON] != WALL_LEVER) continue;
			if (what == W_HOLE && !cellHasTerrainFlag(p, T_AUTO_DESCENT)) continue;
			if (what == W_STAIRS && !posEq(p, rogue.downLoc) && (!posEq(p, rogue.upLoc) || rogue.depthLevel == 1)) continue;
			if (what == W_HELP && (!(it = itemAtLoc(p)) || !menu_helps(it) || numberOfItemsInPack() >= MAX_PACK_ITEMS
			    || !(playerCanSeeOrSense(x, y) || pmap[x][y].rememberedItemCategory))) continue;
			if (what == W_NEW) {
				for (dir = 0; dir < 4; dir++) {
					pos n = posNeighborInDirection(p, dir);

					if (isPosInMap(n) && !is_known(n)) break;
				}
				if (dir == 4 || been[x][y]) continue;
			}
			if (!far) far = allocGrid(), far_from_here(far);
			away = far[x][y];
			for (dir = 0; dir < 4 && (what == W_LEVER || what == W_HOLE); dir++) {   // (nobody walks on it)
				pos n = posNeighborInDirection(p, dir);

				if (isPosInMap(n)) away = min(away, far[n.x][n.y] + 1);
			}
			if (away < best) best = away, *to = p;
		}
	if (far) freeGrid(far);
	return best < 30000;
}

static int step_to(pos to)              // the last one may be into a wall, or a hole
{
	short **map, **cost;
	int dir;

	for (dir = 0; dir < 4; dir++) if (posEq(posNeighborInDirection(player.loc, dir), to)) return dir;
	map = allocGrid(), cost = allocGrid();
	if (!is_floor(to)) {            // (to the cell in front of it: no way begins in the outermost row)
		pos in, front = to;

		far_from_here(map);
		for (dir = 0; dir < 4; dir++)
			if (isPosInMap(in = posNeighborInDirection(to, dir)) && is_floor(in) && (posEq(front, to) || map[in.x][in.y] < map[front.x][front.y])) front = in;
		to = front;
	}
	if (trapped) {
		costs(cost);
		fillGrid(map, 30000);
		map[to.x][to.y] = 0, cost[to.x][to.y] = 1;
		scan(map, cost);
	} else calculateDistances(map, to.x, to.y, 0, &player, false, false);
	dir = map[player.loc.x][player.loc.y] < 30000 ? nextStep(map, player.loc, NULL, false) : NO_DIRECTION;
	freeGrid(map), freeGrid(cost);
	return dir;
}

static void go_to(pos to)
{
	int n, dir, awake, before;

	this_level();
	enemies(&before);
	for (n = 0; n < 200 && !posEq(player.loc, to) && (dir = step_to(to)) != NO_DIRECTION; n++) {
		pos was = player.loc;

		if (in_vain_there(dir)) {
			if (!n && untouchable()) get_away(untouchable());
			break;
		}
		rogue.disturbed = false;
		playerMoves(dir);
		if (rogue.gameHasEnded || pauseAnimation(20, PAUSE_BEHAVIOR_DEFAULT) || posEq(was, player.loc)) break;
		been[player.loc.x][player.loc.y] = 1;
		if (enemies(&awake), awake > before) break;
	}
	stopped();
}

// Everything that can be reached is known, and there is no way on: from where will a
// search find the most, for the time that it takes to go there?
static pos best_search(void)
{
	long most = 0;
	static pos walls[DCOLS * DROWS];
	static char sees[DCOLS][DROWS];
	int n = 0, i, x, y, dir;
	long best = -1;
	pos to = player.loc;
	short **far = allocGrid();

	this_level();
	far_from_here(far);
	for (x = 1; x < DCOLS - 1; x++)
		for (y = 1; y < DROWS - 1; y++) {
			pos p = { x, y };

			if (!is_known(p) || is_floor(p)) continue;
			for (dir = 0; dir < 4; dir++) {         // one side can be reached, and the other cannot
				pos in = posNeighborInDirection(p, dir), out = { 2 * x - in.x, 2 * y - in.y };

				if (is_floor(in) && far[in.x][in.y] < 30000 && (!is_known(out) || (is_floor(out) && far[out.x][out.y] >= 30000))) break;
			}
			if (dir < 4) walls[n++] = p;
		}
	for (x = 1; x < DCOLS - 1; x++)
		for (y = 1; y < DROWS - 1; y++) {
			pos p = { x, y };
			long found = 0;

			if (far[x][y] >= 30000 || !is_floor(p) || posEq(p, rogue.upLoc) || posEq(p, rogue.downLoc)) continue;
			if (!posEq(p, player.loc) && monsterAtLoc(p) && canSeeMonster(monsterAtLoc(p))) continue;
			if (!posEq(p, player.loc) && (x + 2 * y) % 5) {         // (a fifth of them will do, and dead ends)
				for (dir = i = 0; dir < 4; dir++) i += is_floor(posNeighborInDirection(p, dir));
				if (i > 1) continue;
			}
			memset(sees, 0, sizeof(sees));
			getFOVMask(sees, x, y, 17 * FP_FACTOR, T_OBSTRUCTS_VISION, 0, false);
			for (i = 0; i < n; i++)
				if (sees[walls[i].x][walls[i].y] && distanceBetween(p, walls[i]) < too_dark[walls[i].x][walls[i].y]) found += hidden[walls[i].x][walls[i].y] * odds(p, walls[i]);
			most = max(most, found);
			found /= far[x][y] + 10;
			if (found > best) best = found, to = p;
		}
	hopeless = most < 20000;                // (that is two pieces of wall)
	if (hopeless)
		for (x = 0; x < DCOLS; x++)
			for (y = 0; y < DROWS; y++) done[x][y] |= far[x][y] < 30000;
	freeGrid(far);
	return to;
}

// ---- out of here --------------------------------------------------------------------------------------------

static unsigned long fled;              // until when to wait for it to go
static int fled_from;                   // on that level

// Who is confused goes anywhere: not beside lava, deep water, a hole or a fire
static int may_stumble(void)
{
	unsigned long is;
	int dir;

	if (player.status[STATUS_CONFUSED] && !player.status[STATUS_LEVITATING])
		for (dir = 0; dir < DIRECTION_COUNT; dir++) {
			pos p = posNeighborInDirection(player.loc, dir);

			if (!isPosInMap(p) || diagonalBlocked(player.loc.x, player.loc.y, p.x, p.y, true)) continue;
			getLocationFlags(p.x, p.y, &is, NULL, NULL, true);
			if (is & T_OBSTRUCTS_PASSABILITY) continue;
			if (is & (T_IS_DEEP_WATER | T_AUTO_DESCENT | (player.status[STATUS_IMMUNE_TO_FIRE] > 1 ? 0 : T_LAVA_INSTA_DEATH | T_IS_FIRE))) return 1;
		}
	return 0;
}

// Who floats, or feels no fire, can cross lava, and has to be back before that ends. Not
// just on any shore: on an island, nobody comes for him. So he goes only as far as he can
// return to where he was without magic, and with some turns to spare.
#define SPARE 10
static struct { uint64_t seed; int depth; pos base; } home;     // there he was without any
static short far_out[DCOLS][DROWS];     // steps from there to where one can walk to from the base

static int magic_left(int *floats)
{
	*floats = player.status[STATUS_LEVITATING] >= player.status[STATUS_IMMUNE_TO_FIRE];
	return max(player.status[STATUS_LEVITATING], player.status[STATUS_IMMUNE_TO_FIRE]);
}

static int know_home(void)              // 0: no magic, or he has always had it on this level
{
	static unsigned long turn;
	static pos at;
	static int had;
	int x, y, floats, left = magic_left(&floats), round;
	const unsigned long deep = T_LAVA_INSTA_DEATH | T_IS_DEEP_WATER | T_AUTO_DESCENT;
	short **far, **cost;
	unsigned long is;

	if (home.seed != rogue.seed || home.depth != rogue.depthLevel || !left) {
		getLocationFlags(player.loc.x, player.loc.y, &is, NULL, NULL, true);
		had = 0;
		if (left && (is & deep)) return 0;
		home.seed = rogue.seed, home.depth = rogue.depthLevel, home.base = player.loc;
		if (!left) return 0;
	}
	getLocationFlags(home.base.x, home.base.y, &is, NULL, NULL, true);
	if (is & (deep | T_OBSTRUCTS_PASSABILITY)) return 0;    // (it was flooded, or fell in)
	if (had == left && turn == rogue.absoluteTurnNumber && posEq(at, player.loc)) return 1;
	had = left, turn = rogue.absoluteTurnNumber, at = player.loc;
	far = allocGrid(), cost = allocGrid();
	fillGrid(far, 30000);
	far[home.base.x][home.base.y] = 0;
	for (round = 0; round < 2; round++) {   // on foot, and then with magic
		for (x = 0; x < DCOLS; x++)
			for (y = 0; y < DROWS; y++) {
				if (round) far[x][y] = far[x][y] < 30000 ? 0 : 30000;
				cost[x][y] = PDS_OBSTRUCTION;
				if (!is_known((pos){ x, y })) continue;
				getLocationFlags(x, y, &is, NULL, NULL, true);
				if (is & T_OBSTRUCTS_PASSABILITY) {
					if (!(is & T_OBSTRUCTS_DIAGONAL_MOVEMENT)) cost[x][y] = PDS_FORBIDDEN;
				} else cost[x][y] = !(is & deep) || (round && (floats || !(is & (T_IS_DEEP_WATER | T_AUTO_DESCENT)))) ? 1 : PDS_FORBIDDEN;
			}
		scan(far, cost);
	}
	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++) far_out[x][y] = far[x][y];
	freeGrid(far), freeGrid(cost);
	return 1;
}

static int abroad(void)
{
	return know_home() && far_out[player.loc.x][player.loc.y] > 0;
}

boolean pager_too_far_out(short x, short y, unsigned long is)
{
	int floats, left, back;

	if (!set.advice) return false;
	left = magic_left(&floats);
	if ((is & T_SACRED) && pmap[x][y].layers[DUNGEON] == SACRED_GLYPH && no_haven()) return true;
	if (!left) return false;
	if (know_home()) {
		if (!(back = far_out[x][y])) return false;
	} else if (is & (T_LAVA_INSTA_DEATH | T_IS_DEEP_WATER | T_AUTO_DESCENT)) back = rogue.mapToShore[x][y];
	else return false;
	return back >= 30000 || left < (back + distanceBetween(player.loc, (pos){ x, y })) * player.movementSpeed / 100 + SPARE;
}

static int ashore(int now)              // the step there, if it is time to go (now: anyway)
{
	int x, y, dir, floats, left = magic_left(&floats), back, known = know_home();
	const unsigned long deep = T_LAVA_INSTA_DEATH | T_IS_DEEP_WATER | T_AUTO_DESCENT;
	short **map, **cost;
	unsigned long is;

	if (!left) return NO_DIRECTION;
	getLocationFlags(player.loc.x, player.loc.y, &is, NULL, NULL, true);
	known = known && far_out[player.loc.x][player.loc.y] < 30000;
	if (!known && !(is & deep)) return NO_DIRECTION;
	if (!(back = known ? far_out[player.loc.x][player.loc.y] : rogue.mapToShore[player.loc.x][player.loc.y])) return NO_DIRECTION;
	if (!now && left > back * player.movementSpeed / 100 + SPARE + 2) return NO_DIRECTION;
	map = allocGrid(), cost = allocGrid();
	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++) {
			pos p = { x, y };
			creature *m = !posEq(p, player.loc) && (pmapAt(p)->flags & HAS_MONSTER) ? monsterAtLoc(p) : NULL;

			map[x][y] = 30000, cost[x][y] = PDS_OBSTRUCTION;
			if (!is_known(p)) continue;
			getLocationFlags(x, y, &is, NULL, NULL, true);
			if (is & T_OBSTRUCTS_PASSABILITY) {
				if (!(is & T_OBSTRUCTS_DIAGONAL_MOVEMENT)) cost[x][y] = PDS_FORBIDDEN;
				continue;
			}
			if (is & deep) cost[x][y] = floats || !(is & (T_IS_DEEP_WATER | T_AUTO_DESCENT)) ? 1 : PDS_FORBIDDEN;
			else if (!(is & T_PATHING_BLOCKER)) {
				cost[x][y] = 1;
				if (!known || !far_out[x][y]) map[x][y] = is & T_HARMFUL_TERRAIN ? 3 : 0;
			}
			if (m && canSeeMonster(m) && cost[x][y] > 0) cost[x][y] = m->info.flags & UNHURT ? PDS_FORBIDDEN : 5, map[x][y] = 30000;
		}
	scan(map, cost);
	dir = map[player.loc.x][player.loc.y] < 30000 ? nextStep(map, player.loc, NULL, false) : NO_DIRECTION;
	freeGrid(map), freeGrid(cost);
	return dir;
}

// Deep water takes something out of the pack every other turn, so he who falls in gets out, and
// does not explore there. But who is crossing it, because there is no other way, goes on.
static struct { uint64_t seed; unsigned long turn; int depth; pos to; } crossing;

static int swims(void)
{
	return cellHasTerrainFlag(player.loc, T_IS_DEEP_WATER) && !player.status[STATUS_LEVITATING] && !cellHasTerrainFlag(player.loc, T_ENTANGLES | T_OBSTRUCTS_PASSABILITY);
}

static int crosses(void)
{
	return crossing.seed == rogue.seed && crossing.depth == rogue.depthLevel && rogue.absoluteTurnNumber >= crossing.turn && rogue.absoluteTurnNumber < crossing.turn + 3;
}

static int out_of_water(void)           // the step to where it is not deep
{
	short **map, **cost;
	int x, y, dir;
	unsigned long is;

	if (!swims() || (player.bookkeepingFlags & MB_SEIZED)) return NO_DIRECTION;
	map = allocGrid(), cost = allocGrid();
	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++) {
			pos p = { x, y };

			map[x][y] = 30000, cost[x][y] = PDS_OBSTRUCTION;
			if (!is_known(p)) continue;
			getLocationFlags(x, y, &is, NULL, NULL, true);
			if (is & T_OBSTRUCTS_PASSABILITY) {
				if (!(is & T_OBSTRUCTS_DIAGONAL_MOVEMENT)) cost[x][y] = PDS_FORBIDDEN;
			} else if ((is & ((T_PATHING_BLOCKER & ~T_IS_DEEP_WATER) | T_HARMFUL_TERRAIN)) || stands_there(p) || (!posEq(p, player.loc) && (pmapAt(p)->flags & HAS_MONSTER) && canSeeMonster(monsterAtLoc(p)))) cost[x][y] = PDS_FORBIDDEN;
			else cost[x][y] = 1, map[x][y] = is & T_IS_DEEP_WATER ? 30000 : 0;
		}
	no_stairs(cost);
	if (isPosInMap(rogue.upLoc)) map[rogue.upLoc.x][rogue.upLoc.y] = 30000;
	if (isPosInMap(rogue.downLoc)) map[rogue.downLoc.x][rogue.downLoc.y] = 30000;
	scan(map, cost);
	dir = map[player.loc.x][player.loc.y] < 30000 ? nextStep(map, player.loc, NULL, false) : NO_DIRECTION;
	freeGrid(map), freeGrid(cost);
	return dir;
}

// What lurks in the water comes up, bites and is gone again. Whoever cannot kill it soon has
// to go where it does not reach, and keeps away from the edge of the water on this level.
static struct { uint64_t seed; int depth, times; unsigned long seen; } eel;

static int beats(creature *m)           // he would kill it in half the time that it needs for him
{
	int his = (player.info.damage.lowerBound + player.info.damage.upperBound) * hitProbability(&player, m);
	int its = (m->info.damage.lowerBound + m->info.damage.upperBound) * hitProbability(m, &player);

	return (long)m->currentHP * its * 2 <= (long)player.currentHP * his;
}

static void look_for_eels(void)
{
	if (eel.seed != rogue.seed || eel.depth != rogue.depthLevel || eel.seen > rogue.absoluteTurnNumber) eel.seed = rogue.seed, eel.depth = rogue.depthLevel, eel.seen = eel.times = 0;
	for (creatureIterator it = iterateCreatures(monsters); hasNextCreature(it);) {
		creature *m = nextCreature(&it);

		if ((m->info.flags & MONST_RESTRICTED_TO_LIQUID) && (m->info.flags & MONST_SUBMERGES) && hostile(m) && canSeeMonster(m) && !beats(m)) eel.seen = rogue.absoluteTurnNumber;
	}
}

static int by_the_water(pos p)          // it can bite who stands there
{
	int dir;
	unsigned long does;

	for (dir = -1; dir < DIRECTION_COUNT; dir++) {
		pos at = dir < 0 ? p : posNeighborInDirection(p, dir);

		if (!isPosInMap(at) || !is_known(at)) continue;
		getLocationFlags(at.x, at.y, NULL, &does, NULL, true);
		if (does & TM_ALLOWS_SUBMERGING) return 1;
	}
	return 0;
}

static int near_him(int x, int y)       // whom no weapon hurts: at arm's length, or nearly
{
	static struct { uint64_t seed; unsigned long turn; int depth, there; pos hero, him; } last;
	int away;

	if (last.seed != rogue.seed || last.turn != rogue.absoluteTurnNumber || last.depth != rogue.depthLevel || !posEq(last.hero, player.loc)) {
		const creature *m = untouchable();

		last.seed = rogue.seed, last.turn = rogue.absoluteTurnNumber, last.depth = rogue.depthLevel, last.hero = player.loc;
		if ((last.there = m != NULL)) last.him = m->loc;
	}
	if (!last.there || (away = distanceBetween(last.him, (pos){ x, y })) > 2) return 0;
	return away < 2 ? 200 : 50;
}

int pager_reluctance(short x, short y)          // what a step there costs more
{
	if (!set.advice) return 0;
	return near_him(x, y) + (eel.seen && eel.seed == rogue.seed && eel.depth == rogue.depthLevel && !player.status[STATUS_LEVITATING] && by_the_water((pos){ x, y }) ? 30 : 0);
}

static int from_the_water(void)         // the step away from it, if something was there just now
{
	short **map, **cost;
	int x, y, dir;
	unsigned long is;

	look_for_eels();
	if (!eel.seen || rogue.absoluteTurnNumber > eel.seen + 5 || eel.times > 12 || player.status[STATUS_LEVITATING] || (player.bookkeepingFlags & MB_SEIZED)
	    || may_stumble() || !by_the_water(player.loc)) return NO_DIRECTION;
	map = allocGrid(), cost = allocGrid();
	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++) {
			pos p = { x, y };

			map[x][y] = 30000, cost[x][y] = PDS_OBSTRUCTION;
			if (!is_known(p)) continue;
			getLocationFlags(x, y, &is, NULL, NULL, true);
			if (is & T_OBSTRUCTS_PASSABILITY) {
				if (!(is & T_OBSTRUCTS_DIAGONAL_MOVEMENT)) cost[x][y] = PDS_FORBIDDEN;
			} else if ((is & (T_PATHING_BLOCKER | T_HARMFUL_TERRAIN)) || stands_there(p) || (!posEq(p, player.loc) && (pmapAt(p)->flags & HAS_MONSTER) && canSeeMonster(monsterAtLoc(p)))) cost[x][y] = PDS_FORBIDDEN;
			else if (by_the_water(p)) cost[x][y] = 1;
			else cost[x][y] = 1, map[x][y] = 0;
		}
	no_stairs(cost);
	if (isPosInMap(rogue.upLoc)) map[rogue.upLoc.x][rogue.upLoc.y] = 30000;
	if (isPosInMap(rogue.downLoc)) map[rogue.downLoc.x][rogue.downLoc.y] = 30000;
	scan(map, cost);
	dir = map[player.loc.x][player.loc.y] < 12 ? nextStep(map, player.loc, NULL, false) : NO_DIRECTION;
	freeGrid(map), freeGrid(cost);
	return dir;
}

// Fire runs through grass as fast as anybody. So it matters where it can get to from what
// burns now: nobody walks there, and who stands there goes to where nothing can burn, if he
// must, through the flames. On bare ground, it passes him by.
enum { FIRE_NONE, FIRE_NEAR, FIRE_HERE };
static int let_burn;                    // turns that he has waited for it on this level

static int blaze(int *step)             // *step: away from it, if it can come here
{
	static int depth;
	static uint64_t seed;
	const unsigned long never = T_PATHING_BLOCKER & ~T_IS_FIRE;
	short **when, **cost, **far;
	int x, y, any = 0, is_near = 0, here;
	unsigned long is, does;

	*step = NO_DIRECTION;
	if (seed != rogue.seed || depth != rogue.depthLevel) seed = rogue.seed, depth = rogue.depthLevel, let_burn = 0;
	if (player.status[STATUS_IMMUNE_TO_FIRE] || (player.bookkeepingFlags & MB_SEIZED) || may_stumble()) return FIRE_NONE;
	for (x = 0; x < DCOLS && !any; x++)
		for (y = 0; y < DROWS && !any; y++) any = playerCanSee(x, y) && cellHasTerrainFlag((pos){ x, y }, T_IS_FIRE);
	if (!any) return FIRE_NONE;
	when = allocGrid(), cost = allocGrid(), far = allocGrid();
	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++) {
			when[x][y] = far[x][y] = 30000, cost[x][y] = PDS_FORBIDDEN;
			if (!is_known((pos){ x, y })) continue;
			getLocationFlags(x, y, &is, NULL, NULL, true);
			if (playerCanSee(x, y) && (is & T_IS_FIRE)) when[x][y] = 0, cost[x][y] = 1;
			else if (is & T_IS_FLAMMABLE) cost[x][y] = 1;
		}
	dijkstraScan(when, cost, false);
	here = when[player.loc.x][player.loc.y] < 30000;
	for (x = max(0, player.loc.x - 2); x <= min(DCOLS - 1, player.loc.x + 2); x++)
		for (y = max(0, player.loc.y - 2); y <= min(DROWS - 1, player.loc.y + 2); y++) is_near |= when[x][y] < 30000;
	if (here) {
		for (x = 0; x < DCOLS; x++)
			for (y = 0; y < DROWS; y++) {
				pos p = { x, y };

				cost[x][y] = PDS_OBSTRUCTION;
				if (!is_known(p)) continue;
				getLocationFlags(x, y, &is, NULL, NULL, true);
				if (is & T_OBSTRUCTS_PASSABILITY) {
					if (!(is & T_OBSTRUCTS_DIAGONAL_MOVEMENT)) cost[x][y] = PDS_FORBIDDEN;
				} else if ((is & never) || stands_there(p) || (!posEq(p, player.loc) && (pmapAt(p)->flags & HAS_MONSTER) && canSeeMonster(monsterAtLoc(p)))) cost[x][y] = PDS_FORBIDDEN;
				else cost[x][y] = 1;
			}
		no_stairs(cost);
		far[player.loc.x][player.loc.y] = 0;
		scan(far, cost);
		for (x = 0; x < DCOLS; x++)     // (it would be there before him, or with him)
			for (y = 0; y < DROWS; y++) if (cost[x][y] > 0 && when[x][y] <= far[x][y] + 1) cost[x][y] = 7;
		for (x = 0; x < DCOLS; x++)
			for (y = 0; y < DROWS; y++) {
				getLocationFlags(x, y, NULL, &does, NULL, true);
				far[x][y] = cost[x][y] > 0 && (when[x][y] >= 30000 || (player.status[STATUS_BURNING] && (does & TM_EXTINGUISHES_FIRE))) ? 0 : 30000;
			}
		scan(far, cost);
		if (far[player.loc.x][player.loc.y] < 30000) *step = nextStep(far, player.loc, NULL, false);
	}
	freeGrid(when), freeGrid(cost), freeGrid(far);
	return here && *step != NO_DIRECTION ? FIRE_HERE : !here && is_near && let_burn < 60 ? FIRE_NEAR : FIRE_NONE;
}

static void wait_for_it(void)
{
	int n, dir, awake, before, health = player.currentHP;

	enemies(&before);
	for (n = 0; n < 12 && blaze(&dir) == FIRE_NEAR; n++) {
		let_burn++;
		play_do(SEARCH_KEY);
		if (rogue.gameHasEnded || player.currentHP < health || pauseAnimation(25, PAUSE_BEHAVIOR_DEFAULT) || (enemies(&awake), awake > before)) break;
	}
}

// Swamp gas does no harm, but if it burns, it takes half of anybody's health, and three
// cells further than it is. So one keeps away from it for as long as something burns.
static int kept_away;                   // so often on this level (some fires never go out)
static int explosive(int x, int y)
{
	unsigned long does;

	if (!is_known((pos){ x, y })) return 0;
	getLocationFlags(x, y, NULL, &does, NULL, true);
	return (does & TM_EXPLOSIVE_PROMOTE) != 0;
}

static int may_explode(int near)
{
	static int depth;
	static uint64_t seed;
	int x, y, i, any = 0;
	unsigned long is;

	if (seed != rogue.seed || depth != rogue.depthLevel) seed = rogue.seed, depth = rogue.depthLevel, kept_away = 0;
	for (x = max(0, player.loc.x - near); x <= min(DCOLS - 1, player.loc.x + near); x++)
		for (y = max(0, player.loc.y - near); y <= min(DROWS - 1, player.loc.y + near); y++) any |= explosive(x, y);
	if (!any) return 0;
	if (player.status[STATUS_BURNING]) return 1;
	if (kept_away > 3) return 0;
	for (x = max(0, player.loc.x - 10); x <= min(DCOLS - 1, player.loc.x + 10); x++)
		for (y = max(0, player.loc.y - 10); y <= min(DROWS - 1, player.loc.y + 10); y++) {
			if (!is_known((pos){ x, y }) || !playerCanSee(x, y)) continue;
			getLocationFlags(x, y, &is, NULL, NULL, true);
			if (is & T_IS_FIRE) return 1;
		}
	for (creatureIterator it = iterateCreatures(monsters); hasNextCreature(it);) {
		creature *m = nextCreature(&it);

		if (!canSeeMonster(m) || distanceBetween(m->loc, player.loc) > 10) continue;
		if (m->status[STATUS_BURNING] || (m->info.flags & MONST_FIERY)) return 1;
		if (!hostile(m) || m->creatureState != MONSTER_TRACKING_SCENT) continue;
		for (i = 0; i < 20 && m->info.bolts[i]; i++) if (boltCatalog[m->info.bolts[i]].flags & BF_FIERY) return 1;
	}
	return 0;
}

// The step that leads away from a gas that hurts, or from a fire where it can burn;
// NO_DIRECTION if there is no need. (monsterAvoids() does not help: who is in it
// already does not avoid it.) Who is on his way out goes on until he is far enough.
static int way_out(int on_the_way)
{
	unsigned long bad = hurtful(), is, does, here;
	int x, y, dir = NO_DIRECTION, burns, any = 0, near = on_the_way ? 7 : 4, gas = 0, reach, cells[16] = { 0 }, boom;
	short **map, **cost, **off;

	if ((player.bookkeepingFlags & MB_SEIZED) || may_stumble()) return NO_DIRECTION;
	getLocationFlags(player.loc.x, player.loc.y, &here, NULL, NULL, true);
	burns = (bad & T_IS_FIRE) && (here & T_IS_FLAMMABLE) && player.status[STATUS_BURNING];
	any = boom = may_explode(near);
	for (x = max(0, player.loc.x - near); x <= min(DCOLS - 1, player.loc.x + near); x++)
		for (y = max(0, player.loc.y - near); y <= min(DROWS - 1, player.loc.y + near); y++) {
			if (!is_known((pos){ x, y }) || !(on_the_way || playerCanSee(x, y))) continue;
			getLocationFlags(x, y, &is, NULL, NULL, true);
			if (!(is & bad) || (is & T_OBSTRUCTS_PASSABILITY)) continue;
			if (is & bad & T_IS_FIRE) burns |= (here & T_IS_FLAMMABLE) != 0;
			else any |= on_the_way || distanceBetween(player.loc, (pos){ x, y }) <= 2;
		}
	if (!any && !(here & bad) && !burns) return NO_DIRECTION;

	map = allocGrid(), cost = allocGrid(), off = allocGrid();
	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++) {
			pos p = { x, y };

			map[x][y] = off[x][y] = 30000;
			cost[x][y] = PDS_OBSTRUCTION;
			if (!is_known(p)) continue;
			getLocationFlags(x, y, &is, NULL, NULL, true);
			if (is & T_OBSTRUCTS_PASSABILITY) {
				if (!(is & T_OBSTRUCTS_DIAGONAL_MOVEMENT)) cost[x][y] = PDS_FORBIDDEN;
				continue;
			}
			cost[x][y] = 1;
			if ((is & bad) || (boom && explosive(x, y))) off[x][y] = 0;
			if ((is & bad) && playerCanSee(x, y)) gas += pmap[x][y].volume;
		}
	scan(off, cost);
	// How far will it come? As far as there is room for it: about three to a cell
	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++)
			if (off[x][y] < 16) cells[off[x][y]]++;
	for (reach = 0, x = 0; reach < 15 && x < gas / 3; reach++) x += cells[reach];
	reach = max(reach, boom ? 5 : 4);
	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++) {
			pos p = { x, y };
			const creature *m;

			if (cost[x][y] != 1) continue;
			getLocationFlags(x, y, &is, &does, NULL, true);
			if (!off[x][y]) cost[x][y] = 4;
			if (posEq(p, player.loc)) m = NULL;
			else if ((m = monsterAtLoc(p)) && !canSeeMonster(m)) m = NULL;
			if (((is & T_PATHING_BLOCKER & ~(T_IS_FIRE & ~bad)) || posEq(p, rogue.upLoc) || posEq(p, rogue.downLoc) || stands_there(p))
			    && !posEq(p, player.loc)) cost[x][y] = PDS_FORBIDDEN;
			else if (m && m->creatureState != MONSTER_ALLY) cost[x][y] += 8;        // (through him, then)
			else if ((does & TM_EXTINGUISHES_FIRE) && player.status[STATUS_BURNING]) map[x][y] = 0;
			else if (off[x][y] && !m) map[x][y] = 3 * max(0, reach - off[x][y]) + (burns && (is & T_IS_FLAMMABLE) ? 12 : 0);
		}
	if (map[player.loc.x][player.loc.y] > 0) {
		scan(map, cost);
		dir = nextStep(map, player.loc, NULL, false);
	}
	freeGrid(map), freeGrid(cost), freeGrid(off);
	return dir;
}

static int more_to_explore(void);

static void get_out(void)
{
	int dir, n = 30, awake, before, now;

	enemies(&before);
	kept_away += may_explode(4);
	now = abroad() && !more_to_explore();
	if (from_the_water() != NO_DIRECTION) eel.times++;
	while (n-- && ((dir = ashore(now)) != NO_DIRECTION || blaze(&dir) == FIRE_HERE || (dir = out_of_water()) != NO_DIRECTION || (dir = from_the_water()) != NO_DIRECTION || (dir = way_out(1)) != NO_DIRECTION)) {
		pos was = player.loc;

		rogue.disturbed = false;
		play_do(key_of(dir));
		if (rogue.gameHasEnded || pauseAnimation(20, PAUSE_BEHAVIOR_DEFAULT) || posEq(was, player.loc)) break;
		if (enemies(&awake), awake > before) break;
	}
	fled = way_out(1) == NO_DIRECTION ? rogue.absoluteTurnNumber + 20 : 0, fled_from = rogue.depthLevel;
	stopped();
}

// Somebody shoots from where he stands, and nobody else is awake: one may walk away from that
int play_besieged(void)
{
	int n = 0;

	for (creatureIterator it = iterateCreatures(monsters); hasNextCreature(it);) {
		creature *m = nextCreature(&it);

		if (!hostile(m) || m->creatureState != MONSTER_TRACKING_SCENT) continue;
		if (!(m->info.flags & MONST_IMMOBILE)) return 0;
		n++;
	}
	return n > 0;
}

// Who is hit when GREEN is pressed: the weakest, but whoever calls others or keeps away from him before that
static int worth(const creature *m)     // the least comes first
{
	if (m->status[STATUS_LIFESPAN_REMAINING] && (m->info.flags & MONST_DIES_IF_NEGATED)) return 2000 + m->currentHP;  // (it goes by itself)
	if (m->info.abilityFlags & MA_CAST_SUMMON) return m->currentHP - 2000;  // (who calls the others)
	if (m->info.flags & MONST_MAINTAINS_DISTANCE) return m->currentHP - 1000;
	return m->currentHP;
}

static int whom(void)
{
	static const creature *last;
	int dir, best = NO_DIRECTION, least = 0, before = -1;

	if (cellHasTerrainFlag(player.loc, T_OBSTRUCTS_PASSABILITY)) return NO_DIRECTION;
	for (dir = 0; dir < DIRECTION_COUNT; dir++) {
		pos at = posNeighborInDirection(player.loc, dir);
		creature *m = isPosInMap(at) ? monsterAtLoc(at) : NULL;

		if (!m || !hostile(m) || hands_off(m)) continue;
		if (diagonalBlocked(player.loc.x, player.loc.y, at.x, at.y, false) && !(m->info.flags & MONST_ATTACKABLE_THRU_WALLS)) continue;
		if (m == last) before = dir;
		if (best == NO_DIRECTION || worth(m) < least) best = dir, least = worth(m);
	}
	// (whom he has begun with, but for somebody worse)
	if (before != -1 && least > -500 && worth(last) < 2000) best = before;
	last = best == NO_DIRECTION ? NULL : monsterAtLoc(posNeighborInDirection(player.loc, best));
	return best;
}

// ---- GREEN ---------------------------------------------------------------------------------------------

enum { A_SEARCH, A_EXPLORE, A_CHECK, A_DOWN, A_UP, A_FIGHT, A_SHOOT, A_EAT, A_REST, A_OUT, A_JUMP, A_THROUGH, A_FETCH, A_ROOM, A_SEE, A_KEY, A_AWAY, A_MAGIC, A_LEVER, A_STRIKE, A_BURN };
enum { S_NONE, S_SIGHT, S_KEY, S_LOCK, S_LOCKS };       // what is there; the last: one key, and one of these
static int action, thought;             // thought: it is about this very moment
static void look_from(pos at);

static int can_reach(pos to)
{
	short **far;
	int can;

	if (!is_known(to)) return 0;
	far = allocGrid();
	calculateDistances(far, to.x, to.y, no_haven() ? T_SACRED : 0, &player, false, false);
	can = far[player.loc.x][player.loc.y] < 30000;
	freeGrid(far);
	return can;
}

static int gone(int x, int y)           // what was in the way when he last saw it: a hole, a flood, a portcullis
{
	return (pmap[x][y].rememberedTerrainFlags & T_PATHING_BLOCKER) && !cellHasTerrainFlag((pos){ x, y }, T_PATHING_BLOCKER);
}

// Nobody walks where fire or gas was seen, and out of sight it is remembered like
// that for ever, though it may be long gone. This finds a place to look at it
// from. Some fires do not go out: so it waits longer each time, and says no if it
// has been seen this often (0: never says no).
static struct { unsigned long at; int times; } looked[DCOLS][DROWS];

static int old_danger(pos *to, int often)
{
	static int depth;
	unsigned long now = rogue.absoluteTurnNumber;
	short **far;
	int x, y, dir, least = 30000;

	if (depth != rogue.depthLevel) memset(looked, 0, sizeof(looked));
	depth = rogue.depthLevel;
	for (x = 0; x < DCOLS * DROWS; x++) {   // (mostly there is nothing)
		const pcell *c = &pmap[x / DROWS][x % DROWS];

		if ((c->flags & DISCOVERED) && !(c->flags & ANY_KIND_OF_VISIBLE)
		    && ((c->rememberedTerrainFlags & T_HARMFUL_TERRAIN & ~T_CAUSES_POISON) || gone(x / DROWS, x % DROWS))) break;
	}
	if (x == DCOLS * DROWS) return 0;
	far = allocGrid();
	calculateDistances(far, player.loc.x, player.loc.y, 0, &player, false, false);
	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++) {
			const pcell *c = &pmap[x][y];

			if (!(c->flags & DISCOVERED) || (c->flags & ANY_KIND_OF_VISIBLE)) continue;
			if (!gone(x, y) && (!(c->rememberedTerrainFlags & T_HARMFUL_TERRAIN & ~T_CAUSES_POISON) || (c->rememberedTerrainFlags & T_OBSTRUCTS_PASSABILITY))) continue;
			for (dir = 0; dir < DIRECTION_COUNT; dir++) {
				pos p = posNeighborInDirection((pos){ x, y }, dir);

				if (!isPosInMap(p) || posEq(p, player.loc) || far[p.x][p.y] >= least || (often && looked[p.x][p.y].times >= often)) continue;
				if (looked[p.x][p.y].times && now < looked[p.x][p.y].at + min(160, 10 << min(4, looked[p.x][p.y].times))) continue;
				least = far[p.x][p.y], *to = p;
			}
		}
	freeGrid(far);
	return least < 30000;
}

static void look_again(void)
{
	int x, y;
	pos to;

	if (!old_danger(&to, 0)) return;
	play_travel(to);
	if (!posEq(player.loc, to)) return;
	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++)
			if (playerCanSee(x, y)) looked[x][y].at = rogue.absoluteTurnNumber, looked[x][y].times++;
}

// What nobody walks into by himself, but what can be the only way on: a hole is a
// way down, and through the others one can go if one has to. The step towards it,
// or NO_DIRECTION; of the first such thing on the way, its name. Once in it, he goes on to
// where he wanted, or anywhere but back.
static pos bound_for;

static const unsigned long avoided = T_CAUSES_POISON | T_SPONTANEOUSLY_IGNITES | T_IS_DEEP_WATER;

static int inside_it(void)
{
	return cellHasTerrainFlag(player.loc, avoided);
}

static int way_through(int holes_only, const char **what)
{
	static unsigned char near_side[DCOLS][DROWS];   // (in the middle of it, both sides are near)
	int x, y, dir, hurts = 0, inside, shuns = no_haven();
	short **map = allocGrid(), **cost = allocGrid(), **far = allocGrid();
	unsigned long is;
	pos p;
	const creature *who = untouchable();    // (not through him)

	calculateDistances(far, player.loc.x, player.loc.y, 0, &player, false, false);
	getLocationFlags(player.loc.x, player.loc.y, &is, NULL, NULL, true);
	inside = (is & avoided) && !holes_only && crosses();
	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++)
			if (!(is & avoided)) near_side[x][y] = far[x][y] < 30000;
			else if (inside) far[x][y] = near_side[x][y] ? 0 : 30000;
	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++) {
			p = (pos){ x, y };
			map[x][y] = 30000, cost[x][y] = PDS_OBSTRUCTION;
			if (!is_known(p)) continue;
			getLocationFlags(x, y, &is, NULL, NULL, true);
			if (is & T_OBSTRUCTS_PASSABILITY) {
				if (!(is & T_OBSTRUCTS_DIAGONAL_MOVEMENT)) cost[x][y] = PDS_FORBIDDEN;
				continue;
			}
			cost[x][y] = PDS_FORBIDDEN;
			if ((bound_up() && posEq(p, rogue.upLoc)) || (bound_down() && posEq(p, rogue.downLoc))) cost[x][y] = 1, map[x][y] = 0;
			if (is & T_AUTO_DESCENT) {
				if (bound_down()) cost[x][y] = 1, map[x][y] = 0;
				continue;
			}
			if ((is & (T_LAVA_INSTA_DEATH | T_IS_DF_TRAP | (T_HARMFUL_TERRAIN & ~T_CAUSES_POISON))) || stands_there(p) || (who && posEq(who->loc, p))) continue;
			if (((is & avoided) && holes_only) || (shuns && pmapAt(p)->layers[DUNGEON] == SACRED_GLYPH)) continue;
			if (inside && !(is & avoided) && near_side[x][y]) continue;
			cost[x][y] = is & T_IS_DEEP_WATER ? 40 : is & avoided ? 20 : 1;
			if (!holes_only && far[x][y] >= 30000 && !been[x][y])
				for (dir = 0; dir < 4; dir++) {
					pos beside = posNeighborInDirection(p, dir);

					if (isPosInMap(beside) && !is_known(beside)) map[x][y] = is & avoided ? 400 : 0;   // (rather to dry land)
				}
		}
	for (const item *it = holes_only || bound_up() ? NULL : floorItems->nextItem; it; it = it->nextItem)
		if ((it->category & AMULET) && cost[it->loc.x][it->loc.y] > 0) map[it->loc.x][it->loc.y] = 0;
	if (inside && !posEq(crossing.to, player.loc) && cost[crossing.to.x][crossing.to.y] > 0) {
		fillGrid(far, 30000);
		far[crossing.to.x][crossing.to.y] = 0;
		scan(far, cost);
		if (far[player.loc.x][player.loc.y] < 30000) copyGrid(map, far);
	}
	map[player.loc.x][player.loc.y] = 30000;
	scan(map, cost);
	if (!holes_only && map[player.loc.x][player.loc.y] >= 30000) {  // (then to where he has not searched yet)
		for (x = 1; x < DCOLS - 1; x++)
			for (y = 1; y < DROWS - 1; y++) {
				if (cost[x][y] != 1 || far[x][y] < 30000 || done[x][y]) continue;
				for (dir = 0; dir < 4; dir++) {
					pos wall = posNeighborInDirection((pos){ x, y }, dir), out = { 2 * wall.x - x, 2 * wall.y - y };

					if (is_known(wall) && !is_floor(wall) && isPosInMap(out) && !is_known(out)) map[x][y] = 0;
				}
			}
		scan(map, cost);
	}
	dir = map[player.loc.x][player.loc.y] < 30000 ? nextStep(map, player.loc, NULL, false) : NO_DIRECTION;
	*what = NULL;
	for (p = player.loc, x = 0; dir != NO_DIRECTION && x < DCOLS * DROWS && map[p.x][p.y] > 0; x++) {
		if ((y = x ? nextStep(map, p, NULL, false) : dir) == NO_DIRECTION) break;
		p = posNeighborInDirection(p, y);
		getLocationFlags(p.x, p.y, &is, NULL, NULL, true);
		if (is & T_CAUSES_POISON) hurts += 10;
		if (!*what && (is & (avoided | T_AUTO_DESCENT)))
			*what = is & T_AUTO_DESCENT ? "a hole" : is & T_IS_DEEP_WATER ? "deep water" : is & T_CAUSES_POISON ? "lichen" : "brimstone";
	}
	bound_for = p;
	freeGrid(map), freeGrid(cost), freeGrid(far);
	return hurts && hurts + player.status[STATUS_POISONED] >= player.currentHP ? NO_DIRECTION : dir;
}

static void go_through(void)
{
	static int told;
	const char *what;
	char line[120];
	int awake, before, step, dir, was, holes = action == A_JUMP;
	pos from;

	this_level();
	enemies(&before);
	for (step = 0; step < 60; step++) {
		if ((dir = way_through(holes, &what)) == NO_DIRECTION) break;
		if (what && told != rogue.depthLevel) {
			told = rogue.depthLevel;
			sprintf(line, holes ? "No stairs, but there is %s." : "The only way on is through %s.", what);
			pager_message(line, 0);
		}
		from = player.loc, was = inside_it();
		if (!playerMoves(dir) || rogue.gameHasEnded || posEq(from, player.loc)) break;
		been[player.loc.x][player.loc.y] = 1;
		if (was && !inside_it()) {      // that was it: now to see where he is
			hopeless = 0;
			break;
		}
		if (!holes) crossing.seed = rogue.seed, crossing.depth = rogue.depthLevel, crossing.turn = rogue.absoluteTurnNumber, crossing.to = bound_for;
		if (pauseAnimation(25, PAUSE_BEHAVIOR_DEFAULT)) break;
		if (enemies(&awake), awake > before) break;
	}
	stopped();
}

// What did not fit into the pack is left alone from then on, by upstream's
// exploring too. When there is room again, GREEN goes back for it.
static struct { int depth; pos at; } refused[40];
static int refusals;

void pager_refused(pos at)
{
	int i;

	for (i = 0; i < refusals; i++)
		if (refused[i].depth == rogue.depthLevel && posEq(refused[i].at, at)) return;
	if (refusals == 40) memmove(refused, refused + 1, --refusals * sizeof(*refused));
	refused[refusals].depth = rogue.depthLevel, refused[refusals++].at = at;
}

static int lies_there(pos *to)          // 1: to be fetched, 2: the Amulet, but the pack is full
{
	int i, full = numberOfItemsInPack() >= MAX_PACK_ITEMS;
	item *it;

	for (it = floorItems->nextItem; it; it = it->nextItem) {
		if (!(it->flags & ITEM_PLAYER_AVOIDS) || !(pmapAt(it->loc)->flags & DISCOVERED)) continue;
		if (!is_floor(it->loc)) continue;       // (in a cage by now)
		for (i = 0; i < refusals; i++)
			if (refused[i].depth == rogue.depthLevel && posEq(refused[i].at, it->loc)) break;
		if ((i == refusals || full) && !(it->category & AMULET)) continue;
		if ((it->category & AMULET) && numberOfMatchingPackItems(AMULET, 0, 0, false)) continue;
		*to = it->loc;
		if (can_reach(*to)) return full ? 2 : 1;
	}
	return 0;
}

// What upstream's exploring leaves alone, for one has to choose: a treasure room, a
// key on its altar, somebody in shackles. On a PC all of it is there to be seen. Here
// GREEN leads to it, once, and says what it is.
static struct { int depth, machine, key; pos at; } shown[80];
static int shows;

static int was_shown(pos at, int key)
{
	int i, machine = key == S_SIGHT || key == S_LOCKS ? pmapAt(at)->machineNumber : 0;

	for (i = 0; i < shows; i++)
		if (shown[i].depth == rogue.depthLevel && shown[i].key == key
		    && (posEq(shown[i].at, at) || (key == S_SIGHT && distanceBetween(shown[i].at, at) < 5) || (machine && shown[i].machine == machine))) return 1;
	return 0;
}

static void now_shown(pos at, int key)
{
	if (shows == 80) memmove(shown, shown + 1, --shows * sizeof(*shown));
	shown[shows].depth = rogue.depthLevel, shown[shows].machine = pmapAt(at)->machineNumber;
	shown[shows].key = key, shown[shows++].at = at;
}

static int takes_key(pos at, const item *key)
{
	int i;

	if (!cellHasTMFlag(at, TM_PROMOTES_WITH_KEY) || !(pmapAt(at)->flags & DISCOVERED)) return 0;
	for (i = 0; i < KEY_ID_MAXIMUM && (key->keyLoc[i].loc.x || key->keyLoc[i].machine); i++)
		if (posEq(key->keyLoc[i].loc, at) || (key->keyLoc[i].machine && key->keyLoc[i].machine == pmapAt(at)->machineNumber)) return 1;
	return 0;
}

static const char *hint(int tile)        // what upstream says to who walks up to it
{
	switch (tile) {
	case COMMUTATION_ALTAR: case RESURRECTION_ALTAR: case SACRIFICE_ALTAR: case WOODEN_BARRICADE: case PORTCULLIS_CLOSED: case MACHINE_PRESSURE_PLATE:
		return tileCatalog[tile].flavorText;
	}
	return NULL;
}

static int left_alone(pos *to, int near)        // the nearest; near: only if there is a way to it
{
	short **far;
	int best = 0, what = S_NONE, locks = 0, x, y, dir;
	item *it;

	for (it = packItems->nextItem; it; it = it->nextItem)
		for (x = 0; x < DCOLS * DROWS && (it->category & KEY); x++) locks += takes_key((pos){ x % DCOLS, x / DCOLS }, it);

	far = allocGrid();
	calculateDistances(far, player.loc.x, player.loc.y, 0, &player, false, false);
	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++) {
			pos p = { x, y };
			creature *m = pmapAt(p)->flags & HAS_MONSTER ? monsterAtLoc(p) : NULL;
			int tile = pmapAt(p)->layers[DUNGEON], is = S_NONE, away = far[x][y];

			if (!(pmapAt(p)->flags & DISCOVERED) || posEq(p, player.loc)) continue;
			if (m && (m->bookkeepingFlags & MB_CAPTIVE)) is = S_SIGHT;
			if (hint(tile) || tile == TURRET_LEVER) is = S_SIGHT;
			if ((it = itemAtLoc(p)) && (it->category & KEY)) is = S_KEY;
			else if (it && !(it->flags & ITEM_PLAYER_AVOIDS) && !cellHasTerrainFlag(p, T_MOVES_ITEMS)) is = S_SIGHT;  // (out of reach)
			else if (it && (cellHasTMFlag(p, TM_PROMOTES_ON_ITEM_PICKUP | TM_PROMOTES_WITHOUT_KEY) || tile == ALTAR_INERT || tile == PEDESTAL)) is = S_SIGHT;
			for (it = packItems->nextItem; it; it = it->nextItem)
				if ((it->category & KEY) && takes_key(p, it)) is = locks == 1 ? S_LOCK : S_LOCKS;
			if (is == S_NONE || was_shown(p, is)) continue;
			for (dir = 0; dir < DIRECTION_COUNT; dir++) {   // (one cannot walk into a cage)
				pos n = posNeighborInDirection(p, dir);

				if (isPosInMap(n)) away = min(away, far[n.x][n.y] + 1);
			}
			if (near && away >= 30000) continue;
			if (is >= S_LOCK) away -= 30000;
			if (tile == PORTCULLIS_CLOSED) away += 100;     // (rather to the plate that opens it)
			if (what == S_NONE || away < best) best = away, what = is, *to = p;
		}
	freeGrid(far);
	return what;
}

static void go_and_see(void)
{
	pos to, way[1000], at = player.loc;
	int what = left_alone(&to, 1), n = 0, i, dir, dark;
	unsigned long turn = rogue.absoluteTurnNumber;
	short **far;

	if (what == S_NONE && (what = left_alone(&to, 0)) == S_NONE) return;
	far = allocGrid();
	calculateDistances(far, to.x, to.y, 0, &player, false, false);
	if (far[at.x][at.y] < 30000) n = getPlayerPathOnMap(way, far, at);
	freeGrid(far);
	if (n && posEq(way[n - 1], to)) n--;    // (not on it. A door is not part of the way anyhow)
	// (up to where it is in sight, and if it is too dark, up to it)
	for (dark = 0; dark < 2 && n; dark++) {
		if (what != S_LOCK && playerCanSeeOrSense(to.x, to.y) && distanceBetween(player.loc, to) < 9) break;
		for (i = 0; i < n - 1; i++)
			if (what != S_LOCK && !dark && distanceBetween(way[i], to) < 9 && openPathBetween(way[i], to)) break;
		if (!posEq(player.loc, way[i])) play_travel(way[i]);
		if (rogue.gameHasEnded || (!posEq(player.loc, way[i]) && turn != rogue.absoluteTurnNumber)) return;     // (something came up)
	}
	now_shown(to, what);
	if (what != S_LOCK) look_from(to);
	else if (distanceBetween(player.loc, to) == 1 && (dir = direction(to.x - player.loc.x, to.y - player.loc.y)) != NO_DIRECTION) play_do(key_of(dir));
}

static unsigned long declined;          // the turn when the pack was opened for magic, and nothing came of it
static int magic(void)
{
	return declined != rogue.absoluteTurnNumber && menu_magic(0);
}

static int badly_hurt(void);

static int in_harm(void)
{
	return cellHasTerrainFlag(player.loc, T_HARMFUL_TERRAIN);
}

static int more_to_explore(void)
{
	short **map = allocGrid();
	int more;

	getExploreMap(map, false);
	more = nextStep(map, player.loc, NULL, false) != NO_DIRECTION;
	freeGrid(map);
	return more;
}

// What there is to do, and where: *to is INVALID_POS if that is here, or anywhere
static void decide(pos *at)
{
	const char *what;
	const creature *who;
	int awake, left, lies, fire;
	pos to = INVALID_POS;

	*at = INVALID_POS;
	if (may_stumble()) { action = A_REST; return; }
	if (ashore(0) != NO_DIRECTION) { action = A_OUT; return; }
	fire = blaze(&lies);
	if (fire == FIRE_HERE) { action = A_OUT; return; }
	if ((trapped = is_trapped())) {
		action = whom() != NO_DIRECTION ? A_FIGHT : nearest(W_LEVER, &to) ? A_LEVER : nearest(W_HELP, &to) ? A_FETCH : nearest(W_NEW, &to) ? A_EXPLORE
			: nearest(W_HOLE, &to) ? A_JUMP : magic() ? A_MAGIC : A_SEARCH;
		*at = to;
		return;
	}
	if (way_out(0) != NO_DIRECTION) { action = A_OUT; return; }
	if (swims() && crosses() && !(player.bookkeepingFlags & MB_SEIZED) && way_through(0, &what) != NO_DIRECTION) { action = A_THROUGH; return; }
	if (out_of_water() != NO_DIRECTION || from_the_water() != NO_DIRECTION) { action = A_OUT; return; }
	if (whom() != NO_DIRECTION) { action = A_FIGHT; return; }
	if (strike_back() != NO_DIRECTION) { action = A_STRIKE; return; }
	if (fire == FIRE_NEAR && !enemies(&awake)) { action = A_BURN; return; }
	// (gas from wall to wall: away from here, then)
	if ((trapped = cellHasTerrainFlag(player.loc, hurtful() & GAS)) && nearest(W_STAIRS, &to)) {
		action = posEq(to, rogue.upLoc) ? A_UP : A_DOWN, *at = to;
		return;
	}
	trapped = 0;
	enemies(&awake);
	if (awake && menu_ranged() && !((who = untouchable()) && explodes(who) && distanceBetween(who->loc, player.loc) < 5)) { action = A_SHOOT; return; }
	if (!awake && menu_eat(0)) { action = A_EAT; return; }
	// (neither exploring nor travelling goes then)
	if (player.status[STATUS_CONFUSED] || cellHasTerrainFlag(player.loc, T_OBSTRUCTS_PASSABILITY)) { action = A_REST; return; }
	if (!awake && badly_hurt() && !abroad()) { action = A_REST; return; }
	left = more_to_explore();
	if (!left && abroad() && ashore(1) != NO_DIRECTION) { action = A_OUT; return; }
	if (!left && fled_from == rogue.depthLevel && rogue.absoluteTurnNumber < fled && rogue.absoluteTurnNumber + 20 >= fled && !in_harm()) { action = A_REST; return; }
	if (bound_up() && can_reach(rogue.upLoc)) { action = A_UP, *at = rogue.upLoc; return; }    // (out with it)
	this_level();
	if (!left && nearest(W_LEVER, &to)) { action = A_LEVER, *at = to; return; }
	if (!left && (lies = lies_there(&to))) { action = lies == 2 ? A_ROOM : A_FETCH, *at = to; return; }
	if (!left && !player.status[STATUS_LEVITATING] && !bound_up() && (lies = left_alone(&to, 1)) != S_NONE) { action = lies == S_LOCK ? A_KEY : A_SEE, *at = to; return; }
	action = left ? A_EXPLORE : old_danger(&to, 3) ? A_CHECK : !bound_up() && left_alone(&to, 0) != S_NONE ? A_SEE : bound_down() && can_reach(rogue.downLoc) ? A_DOWN
		: way_through(1, &what) != NO_DIRECTION ? A_JUMP : old_danger(&to, 0) ? A_CHECK
		: hopeless && way_through(0, &what) != NO_DIRECTION ? A_THROUGH : A_SEARCH;
	if (action == A_DOWN) *at = rogue.downLoc;
	else if (action != A_EXPLORE) *at = player.loc;
}

// Without advice, GREEN is Brogue's own keys: X, which explores and fights who stands next to
// him, and when that finds nothing more, the one for the stairs. The rest is for the player to decide.
static void upstream(void)
{
	int dir, up = numberOfMatchingPackItems(AMULET, 0, 0, false) > 0;

	if (adjacentFightingDir() != NO_DIRECTION) { action = A_FIGHT; return; }
	action = A_EXPLORE;
	for (dir = 0; dir < DIRECTION_COUNT; dir++) {   // ("It's too dark to explore!")
		pos p = posNeighborInDirection(player.loc, dir);

		if (isPosInMap(p) && !(pmapAt(p)->flags & DISCOVERED)) return;
	}
	if (more_to_explore()) return;
	// (in upstream's wizard mode the key takes the stairs from anywhere, known or not)
	if ((D_WORMHOLING || is_known(up ? rogue.upLoc : rogue.downLoc)) && (up || rogue.depthLevel < gameConst->deepestLevel)) action = up ? A_UP : A_DOWN;
}

static void think(void)
{
	creature *who;
	pos to;
	int wanted;

	if (thought) return;
	thought = 1;
	if (!set.advice) {
		upstream();
		return;
	}
	decide(&to);
	wanted = action;
	// (or is it only that somebody stands in the way, whom one cannot strike down?)
	who = untouchable();
	if (!who && in_flight() && !trapped && (action == A_EXPLORE || action == A_UP || action == A_DOWN || action == A_SEE || action == A_KEY || action == A_FETCH
	    || action == A_CHECK || action == A_SEARCH) && way_past(flight.to) != NO_DIRECTION) action = A_AWAY;
	if (who && !fruitless()) {
		if (!isPosInMap(to)) { }
		else if (!posEq(to, player.loc) && in_the_way(to)) action = A_AWAY;
		else if (action != A_UP) {
			pmapAt(who->loc)->flags &= ~HAS_MONSTER;
			if (more_to_explore()) action = A_AWAY;
			pmapAt(who->loc)->flags |= HAS_MONSTER;
		}
		if (distanceBetween(who->loc, player.loc) < 3 && (action == A_SEARCH || action == A_CHECK || action == A_REST || action == A_SEE
		    || action == A_KEY || action == A_FETCH || action == A_ROOM)) action = A_AWAY;      // (not now)
		// (nowhere to go: something may help, or else he runs for it)
		if (action == A_AWAY && distanceBetween(who->loc, player.loc) < 3 && posEq(refuge(who), player.loc)) action = magic() ? A_MAGIC : wanted;
	}
	if (held_fast() && action != A_SHOOT) action = magic() ? A_MAGIC : A_REST;
}

const char *play_action(void)
{
	static const char *const names[] = { "Search well", "Explore", "Explore", "Descend", "Ascend", "Attack", "Shoot", "Eat", "Rest", "Get out", "Jump down", "Go through", "Fetch it", "Make room", "Go and see", "Use the key", "Get away", "Use magic", "Pull the lever", "Strike back", "Let it burn" };

	think();
	return names[action];
}

static int guardian(void)               // is there one, in sight?
{
	for (creatureIterator it = iterateCreatures(monsters); hasNextCreature(it);) {
		const creature *m = nextCreature(&it);

		if ((m->info.flags & MONST_GETS_TURN_ON_ACTIVATION) && canSeeMonster(m)) return 1;
	}
	return 0;
}

static int needs_rest(void)
{
	return player.currentHP < player.info.maxHP || player.status[STATUS_HALLUCINATING] || player.status[STATUS_CONFUSED]
		|| player.status[STATUS_NAUSEOUS] || player.status[STATUS_POISONED] || player.status[STATUS_DARKNESS];
}

// Badly hurt, and nobody comes: who goes on like that does not get far. But not for ever.
static struct { uint64_t seed; int depth; unsigned long turns; } rested;

static int badly_hurt(void)
{
	if (rested.seed != rogue.seed || rested.depth != rogue.depthLevel) rested.seed = rogue.seed, rested.depth = rogue.depthLevel, rested.turns = 0;
	return player.currentHP * 5 < player.info.maxHP * 2 && player.status[STATUS_NUTRITION] > HUNGER_THRESHOLD && rested.turns < 500;
}

static void rest(void)
{
	int awake, health = player.currentHP;
	unsigned long turn = rogue.absoluteTurnNumber;

	enemies(&awake);
	view_hint("Stop", NULL);
	if (awake && set.advice) play_do(SEARCH_KEY);   // (no sleep with somebody coming. Brogue's Z would: it ends when he is disturbed)
	else if (needs_rest()) play_do(AUTO_REST_KEY);
	else play_search();
	rested.turns += rogue.absoluteTurnNumber - turn;
	if (player.currentHP < health || awake) fled = 0;       // (no peace here)
}

static void act(void)
{
	static const char what[] = { [A_LEVER] = W_LEVER, [A_FETCH] = W_HELP, [A_EXPLORE] = W_NEW, [A_JUMP] = W_HOLE, [A_UP] = W_STAIRS, [A_DOWN] = W_STAIRS };
	static int told;
	static unsigned long again;
	unsigned long turn = rogue.absoluteTurnNumber;
	int dir;
	char name[COLS], line[COLS * 2];
	creature *who;
	pos to;

	think();
	if (!set.advice) {
		if (action == A_DOWN || action == A_UP) play_stairs(action == A_UP);
		else play_twice(EXPLORE_KEY);
		if (action == A_EXPLORE && turn == rogue.absoluteTurnNumber && !rogue.gameHasEnded && told != rogue.depthLevel && !more_to_explore()) {
			pager_message("A door may be hidden. RED, held, searches for it.", 0);
			told = rogue.depthLevel;
		}
		return;
	}
	in_earnest();
	view_hint("Stop", NULL);
	if (action != A_AWAY && fruitless() && ++flight.times > 21) flight.times = 0;
	if (action == A_LEVER || (trapped && (action == A_FETCH || action == A_EXPLORE || action == A_JUMP || action == A_UP || action == A_DOWN))) {
		if (nearest(what[action], &to)) go_to(to);
		return;
	}
	switch (action) {
	case A_FIGHT:
		if ((dir = whom()) != NO_DIRECTION) play_do(key_of(dir));
		break;
	case A_BURN:
		wait_for_it();
		break;
	case A_STRIKE:
		dir = strike_back();
		unseen.dir = dir, unseen.last = turn, unseen.blows++;
		play_do(key_of(dir));
		break;
	case A_SHOOT:
		menu_quick();
		break;
	case A_EAT:
		menu_eat(1);
		break;
	case A_EXPLORE:
		play_explore();
		break;
	case A_DOWN:
	case A_UP:
		play_travel(action == A_UP ? rogue.upLoc : rogue.downLoc);
		if (turn != rogue.absoluteTurnNumber || rogue.gameHasEnded) break;
		// (something burns in the way, or did)
		// fall through
	case A_CHECK:
		look_again();
		if (turn == rogue.absoluteTurnNumber && !rogue.gameHasEnded) play_do(SEARCH_KEY);
		break;
	case A_REST:
		rest();
		break;
	case A_OUT:
		get_out();
		if (turn == rogue.absoluteTurnNumber && !rogue.gameHasEnded) play_do(SEARCH_KEY);
		break;
	case A_FETCH:
		if (!lies_there(&to)) break;
		if (posEq(to, player.loc))      // (nothing is picked up without stepping on it)
			for (dir = 0; dir < DIRECTION_COUNT; dir++) {
				pos p = posNeighborInDirection(player.loc, dir);

				if (!isPosInMap(p) || !is_floor(p) || monsterAtLoc(p) || monsterAvoids(&player, p) || diagonalBlocked(to.x, to.y, p.x, p.y, true)
				    || posEq(p, rogue.upLoc) || posEq(p, rogue.downLoc)) continue;
				play_do(key_of(dir));
				break;
			}
		if (!rogue.gameHasEnded && !posEq(to, player.loc)) play_travel(to);
		break;
	case A_ROOM:
		pager_message("The pack is full: drop something, and the Amulet fits in.", 0);
		menu_make_room();
		break;
	case A_AWAY:
		get_away(untouchable());
		break;
	case A_SEE:
	case A_KEY:
		go_and_see();
		break;
	case A_MAGIC:
		if ((who = untouchable())) {
			monsterName(name, who, true);
			sprintf(line, explodes(who) ? "You would not survive it if %s dies beside you. This might help:" : "No weapon hurts %s. This might help:", name);
		} else strcpy(line, "There is no way out of here. This might help:");
		pager_message(line, 0);
		menu_magic(1);
		if (turn == rogue.absoluteTurnNumber) declined = turn;
		break;
	case A_JUMP:
	case A_THROUGH:
		go_through();
		break;
	default:
		// (once more, then. If somebody is after him, that may have been in vain because of him: sooner or later)
		if (hopeless && (!untouchable() || turn < again || turn > again + 300)) memset(hidden, 100, sizeof(hidden)), memset(done, 0, sizeof(done)), again = turn;
		if (told != rogue.depthLevel) pager_message(guardian() ? "A guardian is in the way. It moves when you walk on the glyphs."
			: "There must be a hidden door. GREEN looks for it, from one place after the other.", 0);
		told = rogue.depthLevel;
		to = best_search();
		if (untouchable() && !posEq(to, player.loc) && way_past(to) == NO_DIRECTION) to = player.loc;   // (here, then: he is in the way)
		if (trapped) go_to(to);
		else if (!posEq(to, player.loc)) play_travel(to);
		if (posEq(to, player.loc) || turn == rogue.absoluteTurnNumber) play_search();
	}
}

// ---- looking around ----------------------------------------------------------------------------------------

static int next_target(const item *with, pos *at, enum autoTargetMode mode)
{
	pos to;
	int found;

	pager_sidebar = true;           // (it goes by the list at the left, which nobody sees here)
	refreshSideBar(-1, -1, false);
	pager_sidebar = false;
	found = nextTargetAfter(with, &to, *at, mode, false);
	if (found) *at = to;
	return found;
}

static void describe(pos at, const char *title)
{
	char what[COLS * 20], more[COLS * 20] = "", head[COLS * 21];
	creature *m = monsterAtLoc(at);
	item *it = itemAtLoc(at);
	int sane = !player.status[STATUS_HALLUCINATING] || rogue.playbackOmniscience;

	describeLocation(what, at.x, at.y);
	upperCase(what);
	if (m && m != &player && canSeeMonster(m) && (sane || player.status[STATUS_TELEPATHIC])) monsterDetails(more, m);     // (as upstream's cursor, IO.c)
	else if (it && playerCanSeeOrSense(at.x, at.y) && sane) {
		int n = pmapAt(at)->layers[DUNGEON] == ALTAR_CAGE_OPEN ? sprintf(more, "You may take one of the things here. POWER shows the next.\n\n") : 0;

		itemDetails(more + n, it);
	} else if (is_known(at) && hint(pmapAt(at)->layers[DUNGEON])) strcpy(more, hint(pmapAt(at)->layers[DUNGEON])), upperCase(more);
	snprintf(head, sizeof(head), "%s%s", title ? title : "", what);
	if (gfx_width(&font_normal, head) > SCREEN_W - 20) {    // (too long for a title)
		char all[COLS * 40];

		snprintf(all, sizeof(all), "%s\n%s", what, more);
		view_note(title, all);
	} else view_note(head, more);
}

static void move_cursor(pos *at, int key)
{
	at->x += (key == PB_RIGHT) - (key == PB_LEFT);
	at->y += (key == PB_DOWN) - (key == PB_UP);
	at->x = clamp(at->x, 0, DCOLS - 1);
	at->y = clamp(at->y, 0, DROWS - 1);
}

// GREEN, held, reads all of the note
static int look_key(void)
{
	int key = ui_key(view_dance());

	if (key != PB_GREEN) return key;
	for (; input_held(PB_GREEN); pager_tick(10))
		if (input_held(PB_GREEN) > HOLD_MS) {
			view_read();
			return -1;
		}
	return PB_GREEN;
}

static int own_look;            // the player looks around, and it is not GREEN's advice that shows something

static void look_from(pos at)
{
	pos path[1000];
	short **map = allocGrid();
	int key, n = 0, go = 0, can = 0, new = 1, near = 0;

	view_forget_messages();
	for (;;) {
		if (new) {
			n = near = 0;
			if (!posEq(at, player.loc) && !set.advice) {    // (upstream's cursor: without a way to it, the way to the nearest place that has one)
				pos end;

				n = max(0, route(at, path, &end) - 1);  // (the last is the place itself, once more)
				near = n > 0 && !posEq(end, at);
			} else if (is_known(at) && !posEq(at, player.loc)) {
				calculateDistances(map, at.x, at.y, 0, &player, false, false);
				if (map[player.loc.x][player.loc.y] < 30000) n = getPlayerPathOnMap(path, map, player.loc);
			}
			// (upstream's wizard mode: where the player's own cursor is, he is at once, way or no way)
			can = n > 0 || distanceBetween(at, player.loc) == 1 || (own_look && D_WORMHOLING && !posEq(at, player.loc));
			view_hint(!can ? "OK" : near && distanceBetween(at, player.loc) > 1 ? "Go near" : "Go there", "Back");
			view_cursor(at, path, n, C_YELLOW);
			describe(at, NULL);
			new = 0;
		}
		key = look_key();
		if (key == PB_RED) break;
		if (key == PB_GREEN) { go = can; break; }
		if (key == PB_POWER) new = next_target(NULL, &at, AUTOTARGET_MODE_EXPLORE);
		else if (key >= PB_UP && key <= PB_RIGHT) move_cursor(&at, key), new = 1;
	}
	freeGrid(map);
	view_cursor(INVALID_POS, NULL, 0, 0);
	view_note(NULL, NULL);
	if (go) play_travel(at);
}

void play_look(void)
{
	pos at = player.loc;

	next_target(NULL, &at, AUTOTARGET_MODE_EXPLORE);
	own_look = 1;
	look_from(at);
	own_look = 0;
}

// ---- aiming ------------------------------------------------------------------------------------------------------

// Where to blink to: as far as can be from who is after him
static pos landing(short most)
{
	pos best = player.loc;
	int x, y, away, farthest = 0;

	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++) {
			pos p = { x, y }, at;
			unsigned long is;

			if (!playerCanSee(x, y) || distanceBetween(player.loc, p) < 2) continue;
			getLocationFlags(x, y, &is, NULL, NULL, true);
			if (is & (T_PATHING_BLOCKER | T_HARMFUL_TERRAIN)) continue;
			getImpactLoc(&at, player.loc, p, most, true, &boltCatalog[BOLT_BLINKING]);
			if (!posEq(at, p)) continue;    // (it always goes as far as it can)
			away = 100;
			for (creatureIterator it = iterateCreatures(monsters); hasNextCreature(it);) {
				creature *m = nextCreature(&it);

				if (hostile(m) && m->creatureState == MONSTER_TRACKING_SCENT) away = min(away, distanceBetween(m->loc, p));
			}
			away = 10 * away + distanceBetween(player.loc, p);
			if (away > farthest) farthest = away, best = p;
		}
	return best;
}

// How far it gets: hiliteTrajectory in Items.c, without the painting
static int flies(const pos *way, int n, const bolt *b)
{
	int i, tunnels = b->boltEffect == BE_TUNNELING;

	for (i = 0; i < n; i++) {
		pos p = way[i];

		if (!(pmapAt(p)->flags & DISCOVERED)) {
			if (tunnels) continue;
			break;
		}
		if (!(b->flags & BF_PASSES_THRU_CREATURES) && (pmapAt(p)->flags & HAS_MONSTER)
		    && (playerCanSee(p.x, p.y) || player.status[STATUS_TELEPATHIC])) {
			creature *m = monsterAtLoc(p);

			if (!(m->bookkeepingFlags & MB_SUBMERGED) && !monsterIsHidden(m, &player)) return i + 1;
		} else if (cellHasTerrainFlag(p, T_IS_FLAMMABLE) && (b->flags & BF_FIERY)) continue;
		else if (tunnels ? cellHasTerrainFlag(p, T_OBSTRUCTS_PASSABILITY) && (pmapAt(p)->flags & IMPREGNABLE)
		                 : cellHasTerrainFlag(p, T_OBSTRUCTS_VISION | T_OBSTRUCTS_PASSABILITY)) return i + 1;
	}
	return i;
}

int play_can_blink(const item *it)
{
	return !posEq(landing(staffBlinkDistance(netEnchant(it))), player.loc);
}

boolean pager_choose_target(pos *to, short most, enum autoTargetMode mode, const item *it)
{
	pos at = player.loc, way[DCOLS];
	bolt b = boltCatalog[BOLT_NONE];
	int key, n = 0, new = 1, done = 0;
	char verb[COLS * 3 + 8] = "Here";
	creature *m;

	assureCosmeticRNG;
	if (it && mode == AUTOTARGET_MODE_USE_STAFF_OR_WAND && (it->category & (STAFF | WAND))
	    && tableForItemCategory(it->category)[it->kind].identified) b = boltCatalog[boltForItem(it)];
	if (it && mode != AUTOTARGET_MODE_NONE) {
		if (pagerCanTarget(rogue.lastTarget, it, mode)) at = rogue.lastTarget->loc;
		else if (set.advice && b.boltEffect == BE_BLINKING && most > 0) at = landing(most);
		else next_target(it, &at, mode);
	}
	if (it && mode != AUTOTARGET_MODE_NONE) {       // "Throw dart"
		item one = *it;
		int n;

		one.quantity = 1;
		n = sprintf(verb, mode == AUTOTARGET_MODE_THROW ? "Throw " : "Zap ");
		itemName(&one, verb + n, false, false, NULL);
		n = strlen(verb);
		while (n > 8 && gfx_width(&font_normal, verb) > 250) verb[--n] = 0;
	}
	view_forget_messages();
	view_hint(verb, "Cancel");
	feel_buttons(1, 1);
	while (!done) {
		if (new) {
			n = getLineCoordinates(way, player.loc, at, &b);
			if (most > 0) n = min(n, most);
			if (mode == AUTOTARGET_MODE_THROW) n = min(n, distanceBetween(player.loc, at));
			view_cursor(at, way, flies(way, n, &b), C_RED);
			describe(at, NULL);
			new = 0;
		}
		key = look_key();
		if (key == PB_RED) done = -1;
		else if (key == PB_GREEN) done = 1;
		else if (key == PB_POWER) new = next_target(it, &at, mode);
		else if (key >= PB_UP && key <= PB_RIGHT) move_cursor(&at, key), new = 1;
	}
	view_cursor(INVALID_POS, NULL, 0, 0);
	view_note(NULL, NULL);
	view_hint(NULL, NULL);
	confirmMessages();
	restoreRNG;
	rogue.cursorLoc = INVALID_POS;
	if (done < 0 || posEq(at, player.loc)) return false;
	m = monsterAtLoc(at);
	if (m && m != &player && canSeeMonster(m)) rogue.lastTarget = m;
	*to = at;
	return true;
}

// ---- watching a recording ---------------------------------------------------------------------------------------------

int play_watching(int b)
{
	switch (b) {
	case PB_UP: return UP_ARROW;            // faster
	case PB_DOWN: return DOWN_ARROW;
	case PB_LEFT: return ASCEND_KEY;        // a level back
	case PB_RIGHT: return DESCEND_KEY;
	case PB_POWER: return TAB_KEY;          // see everything
	case PB_GREEN: return ACKNOWLEDGE_KEY;  // stop, and go on
	case UI_LETTER: return input_letter;
	case PB_RED:
		if (ui_ask("Stop watching?", "Stop", "Go on")) return QUIT_KEY;
	}
	return UNKNOWN_KEY;
}

// It stands still, until GREEN (Recordings.c, pausePlayback)
static void paused(void)
{
	rogueEvent e = { .eventType = KEYSTROKE };

	view_open();
	view_hint(rogue.playbackOOS ? NULL : "Play", "Stop");
	while (!rogue.gameHasEnded) {
		just_looking();
		e.param1 = play_watching(ui_key(view_dance()));
		in_earnest();
		if (e.param1 == ACKNOWLEDGE_KEY && !rogue.playbackOOS) break;
		if (e.param1 != UNKNOWN_KEY && e.param1 != ACKNOWLEDGE_KEY) executePlaybackInput(&e);
		view_hint(rogue.playbackOOS ? NULL : "Play", "Stop");
	}
	view_hint("Pause", "Stop");
	in_earnest();
}

// ---- the loop ------------------------------------------------------------------------------------------------------------

static int deep(pos p)
{
	return isPosInMap(p) && cellHasTerrainFlag(p, T_IS_DEEP_WATER) && !player.status[STATUS_LEVITATING];
}

// Walks a step, and says whether one may go on like that
static int walk(int dir)
{
	int hp = player.currentHP, awake, seen = enemies(&awake), depth = rogue.depthLevel;
	pos was = player.loc;

	rogue.disturbed = false;
	play_do(key_of(dir));
	return !rogue.disturbed && !rogue.gameHasEnded && player.currentHP >= hp && rogue.depthLevel == depth
		&& !posEq(was, player.loc) && enemies(&awake) <= seen && !awake;
}

// Upstream has a list beside the map that says who is not like the others of his kind. Here,
// it is said once, when he comes into sight.
static void introduce(void)
{
	static struct { uint64_t seed; const creature *who; } told[32];
	static int next;
	char name[COLS], line[COLS * 3], text[COLS * 2];
	int i;

	if (player.status[STATUS_HALLUCINATING]) return;
	for (creatureIterator it = iterateCreatures(monsters); hasNextCreature(it);) {
		creature *m = nextCreature(&it);

		if (m->mutationIndex < 0 || !hostile(m) || !canSeeMonster(m)) continue;
		for (i = 0; i < 32; i++) if (told[i].seed == rogue.seed && told[i].who == m) break;
		if (i < 32) continue;
		told[next].seed = rogue.seed, told[next].who = m, next = (next + 1) % 32;
		monsterName(name, m, false);
		strcpy(text, mutationCatalog[m->mutationIndex].description);
		resolvePronounEscapes(text, m);
		snprintf(line, sizeof(line), "%s %s: %s", mutationCatalog[m->mutationIndex].title, name, text);
		pager_message(line, 0);
	}
}

static void hints(void)
{
	int awake;

	enemies(&awake);
	view_hint(play_action(), awake ? "Wait" : "Rest");
}

static void turn(void)          // waits for the next command, and does it
{
	static int again, going;        // may a direction that is held go on? Which was it?
	int began = pager_now(), dir, now, other = 0, since = 0, danced = began, green = 0, red = 0;
	int chord = 0;                  // directions that were pressed just now, a bit each
	struct press p;

	pagerWhole();
	thought = 0;
	introduce();
	just_looking();
	if (rogue.creaturesWillFlashThisTurn) displayMonsterFlashes(!input_waiting() && !(again && held_direction() != NO_DIRECTION));
	commitDraws();
	feel_buttons(1, 1);
	if (held_direction() == NO_DIRECTION) again = 0;
	running = again;
	for (;;) {
		now = pager_now();
		while (input_get(&p)) {
			int b = p.button;

			if (b < 0) {
				play_do(input_letter);
				goto done;
			}
			if (!p.on) {
				if (b == PB_GREEN && green) { by_green = 1, act(), by_green = 0; goto done; }
				if (b == PB_RED && red) { play_do(REST_KEY); goto done; }       // (Brogue's z: a turn of rest, and he is harder to notice)
				if (b > PB_RIGHT || !(chord >> b & 1)) continue;
				dir = direction_of(chord);      // a short tap
				if (dir != NO_DIRECTION) goto step;
				chord = 0;
				continue;
			}
			if (b == PB_POWER) { menu_open(); goto done; }
			if (b == PB_GREEN) green = 1;
			else if (b == PB_RED) red = 1;
			else {                          // (it may have been let go already: that comes next then)
				again = 0;
				if (!chord) since = now;
				chord |= 1 << b | held();
			}
		}
		if (chord) {
			dir = direction_of(chord);
			if (dir == NO_DIRECTION) chord = 0;
			else if (dir >= 4 || now - since >= CHORD_MS) goto step;
		}
		if (green && input_held(PB_GREEN) > HOLD_MS) { play_look(); goto done; }
		if (red && input_held(PB_RED) > HOLD_MS) { rest(); goto done; }
		dir = held_direction();
		if (again && dir != NO_DIRECTION) {
			int a = 1 << 30, i;

			for (i = PB_UP; i <= PB_RIGHT; i++)
				if (input_held(i) && input_held(i) < a) a = input_held(i);
			if (dir == going) other = 0;
			else if (!other) other = now;
			if (a > AGAIN_MS && now - began >= STEP_MS && (!other || now - other >= TURN_MS)) {
				// (Deep water takes things out of the pack. Brogue asks before fire and
				// lava, but not before that: so it takes another press to go in.)
				if (deep(player.loc) || !deep(posNeighborInDirection(player.loc, dir))) goto step;
				again = 0;
			}
		} else running = 0;
		if (now - began > 90 && !again) hints();
		if (now - danced > 120) { view_dance(); danced = now; }
		save_run(now - began);
		resting = 1;            // (only here: in a menu, or in a question, something may have begun)
		pager_tick(10);
		resting = 0;
		just_looking();
		if (rogue.gameHasEnded) break;
	}
done:
	again = running = 0;
	in_earnest();
	return;
step:
	running = 1;
	going = dir;
	again = walk(dir);
	in_earnest();
}

// Nobody plays: for the tests, which want to get around
static void by_itself(void)
{
	static int stuck;

	autoPlayLevel(true);
	if (rogue.gameHasEnded) return;
	if (++stuck > 30) {
		rogue.quit = true;
		recordKeystroke(QUIT_KEY, false, false);
		gameOver("Quit", true);
	}
}

void pager_main_loop(void)
{
	if (rogue.playbackMode) { paused(); return; }
	view_open();
	pager_dirty();
	rogue.cursorLoc = INVALID_POS;
	input_forget();
	if (set.hints && !play_auto) {
		set.hints = 0;
		settings_save();
		pager_help();
	}
	refusals = shows = 0;
	while (!rogue.gameHasEnded) {
		if (play_auto) by_itself();
		else turn();
	}
	view_hint(NULL, NULL);
}

void play_stop(void)
{
	if (rogue.gameInProgress && !rogue.playbackMode) save_now(resting);
	save_wait();
}

const char *pager_state(void)
{
	static char s[200];
	int n = 0;

	if (!rogue.gameInProgress || !packItems) return "outside";
	for (item *i = packItems->nextItem; i; i = i->nextItem) n++;
	snprintf(s, sizeof(s), "depth %d turn %lu hp %d/%d at %d,%d gold %lu items %d", rogue.depthLevel, rogue.absoluteTurnNumber,
	         player.currentHP, player.info.maxHP, player.loc.x, player.loc.y, rogue.gold, n);
	return s;
}

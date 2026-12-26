// pager_feel.c - lights, motor and sounds, out of what happens in the game
//
//   The four lights around the D-pad are a compass: they show where enemies
//   are. Red: it hunts you. Blue: it sleeps. Yellow: it has not noticed you.
//   With little health left they beat red, poison makes them green, fire
//   flickers. The lights of the two round buttons are on when those do something.
//
// Copyright (C) 2026 Luke Macken
// GNU Affero General Public License version 3 or later; see COPYING.

#include <stdlib.h>
#include <string.h>

#include "pager.h"
#include "pager_hooks.h"
#include "pager_view.h"

static int hp, strength, most, wet, green_on, red_on;

static int silent(void) { return rogue.playbackFastForward || nonInteractivePlayback; }

void pager_fx(enum pagerSounds fx)
{
	if (silent()) return;
	if (fx != FX_STEP) sound_fx(fx);
	if (set.vibrate && fx == FX_KILL) backend_vibrate(35);
	if (set.vibrate && fx == FX_KEY) backend_vibrate(60);
}

void pager_feature(short x, short y, const dungeonFeature *feat)
{
	unsigned long flags = tileCatalog[feat->tile].flags;
	int far = abs(x - player.loc.x) + abs(y - player.loc.y);

	if (silent() || !rogue.gameInProgress) return;
	if (feat->tile == OPEN_DOOR && far <= 1) sound_fx(FX_DOOR);
	else if (feat->tile == WALL_LEVER_PULLED) sound_fx(FX_LEVER);
	else if (!playerCanSee(x, y)) return;
	else if (flags & T_CAUSES_EXPLOSIVE_DAMAGE) {
		sound_fx(FX_BOOM);
		if (set.vibrate) backend_vibrate(far < 4 ? 250 : 120);
	} else if ((flags & T_IS_FIRE) && feat->startProbability >= 50) sound_fx(FX_FIRE);
}

void pager_level(void)
{
	static int last;

	view_snap();
	save_soon();
	feel_reset();
	if (last && last != rogue.depthLevel && !silent()) sound_fx(rogue.depthLevel > last ? FX_DOWN : FX_UP);
	last = rogue.depthLevel;
}

void feel_reset(void) { hp = strength = most = -1; }
void feel_buttons(int green, int red) { green_on = green, red_on = red; }

// What changed since the last time it was looked at
static void changes(void)
{
	int was = hp, wet_now = cellHasTerrainFlag(player.loc, T_IS_DEEP_WATER) && !player.status[STATUS_LEVITATING];

	if (hp >= 0 && !silent()) {
		int lost = hp - player.currentHP;

		if (lost > 0) {
			sound_fx(FX_HURT);
			if (set.vibrate) backend_vibrate(40 + 400 * lost / (player.info.maxHP > 0 ? player.info.maxHP : 1));
			if (player.currentHP <= 0) sound_tune(TUNE_DEATH);
		}
		if (player.info.maxHP > most || rogue.strength > strength) sound_fx(FX_STRONGER);
		if (wet_now && !wet) sound_fx(FX_SPLASH);
	}
	(void)was;
	hp = player.currentHP, most = player.info.maxHP, strength = rogue.strength, wet = wet_now;
}

// The lights that a direction has: one, or two for a diagonal
static void toward(uint8_t pad[4], int dx, int dy, int light)
{
	int ax = abs(dx), ay = abs(dy);

	if (ay * 2 >= ax && dy) pad[dy > 0] |= light;
	if (ax * 2 >= ay && dx) pad[2 + (dx > 0)] |= light;
}

static void compass(uint8_t pad[4])
{
	static const int lights[3] = { L_RED, L_RED | L_GREEN, L_BLUE };
	uint8_t kinds[3][4] = { { 0 } };
	int i, k;

	for (creatureIterator it = iterateCreatures(monsters); hasNextCreature(it);) {
		creature *m = nextCreature(&it);

		if (!hostile(m)) continue;
		k = m->creatureState == MONSTER_TRACKING_SCENT ? 0 : m->creatureState == MONSTER_SLEEPING ? 2 : 1;
		toward(kinds[k], m->loc.x - player.loc.x, m->loc.y - player.loc.y, lights[k]);
	}
	for (i = 0; i < 4; i++)         // (the worst that is in a direction)
		pad[i] = kinds[0][i] ? kinds[0][i] : kinds[1][i] ? kinds[1][i] : kinds[2][i];
}

void feel_run(void)
{
	static uint8_t shown[6] = { 9 };
	static int beat, last;
	uint8_t now[6] = { 0 };
	int t = pager_now();
	// (the monsters of a game that has ended are still pointed to, but gone)
	int playing = rogue.gameInProgress && !rogue.gameHasEnded && player.info.maxHP > 0 && isPosInMap(player.loc) && monsters;

	if (t - last < 40 && last) return;
	last = t;
	if (playing) changes();
	if (set.lights && !pager_asleep()) {
		if (playing && !silent()) {
			compass(now);
			if (player.status[STATUS_POISONED] > 0 && t / 400 % 3 == 0) memset(now, L_GREEN, 4);
			if (player.status[STATUS_BURNING] > 0) now[t / 90 % 4] = t / 90 % 3 ? L_RED : L_RED | L_GREEN;
			if (player.currentHP * 4 <= player.info.maxHP) {
				int p = t % 1100;

				if (p < 110 || (p > 220 && p < 330)) memset(now, L_RED, 4);
			}
		} else if (!rogue.gameInProgress && !silent())  // the title: a fire
			now[(t / 170 * 7 + t / 510) % 4] = t / 170 % 3 ? L_RED : L_RED | L_GREEN;
		now[4] = green_on != 0, now[5] = red_on != 0;
	}
	if (playing && !silent() && player.currentHP * 4 <= player.info.maxHP && player.currentHP > 0 && t - beat > 2200 && !pager_asleep()) {
		beat = t;
		sound_fx(FX_HEART);
	}
	if (!memcmp(now, shown, 6)) return;
	memcpy(shown, now, 6);
	backend_lights(now, now[4], now[5]);
}

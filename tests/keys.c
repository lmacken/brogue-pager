/* keys.c - a keyboard for upstream's Brogue, which has not a line of the port in it
 *
 * It presses x (explore) twice: once shows where that leads, and again goes there. When x
 * finds nothing more to explore, it presses the key for the stairs twice: > or, with the
 * Amulet, <. That is all GREEN does on the Pager as it comes, so the two games have to be
 * the same, and tests/run compares what they recorded.
 *
 * It takes the place of upstream's null-platform.c. PRESSES: how many times (100), and
 * it ends before that when the hero is dead or seven presses in a row did nothing. With
 * --wizard he cannot die, and the key for the stairs takes them at once: so it is there.
 * TALK=1 says where the hero is at each key.
 *
 * Copyright (C) 2026 Luke Macken. GNU Affero General Public License, version 3 or later. */
#include <stdio.h>
#include <stdlib.h>
#include "platform.h"
#include "Rogue.h"
#include "GlobalsBase.h"

static void loop(void) { exit(rogueMain()); }
static boolean wait_a_bit(short ms, PauseBehavior b) { (void)ms, (void)b; return false; }
static void plot(enum displayGlyph c, short x, short y, short a, short b, short d, short e, short f, short g)
{
	(void)c, (void)x, (void)y, (void)a, (void)b, (void)d, (void)e, (void)f, (void)g;
}
static boolean modifier(int m) { (void)m; return false; }

static void done(void)
{
	printf("%s: depth %d turn %lu\n", rogue.gameInProgress ? "left" : "ended", rogue.depthLevel, rogue.absoluteTurnNumber);
	if (rogue.gameInProgress) saveGameNoPrompt();
	exit(0);
}

/* A key pressed once shows the way there (the cursor is at its end), and again goes there.
 * X is no use in the dark: then nothing is pressed, as the player has to walk. */
static void key(rogueEvent *e, boolean text, boolean dance)
{
	static int at, left = -1, idle;
	static unsigned long turn;
	int dir, dark = 0, stairs = numberOfMatchingPackItems(AMULET, 0, 0, false) ? ASCEND_KEY : DESCEND_KEY;

	(void)dance;
	if (left < 0) left = getenv("PRESSES") ? atoi(getenv("PRESSES")) : 100;
	e->eventType = KEYSTROKE;
	e->controlKey = e->shiftKey = false;
	if (text && rogue.gameInProgress && !rogue.gameHasEnded) {
		e->param1 = 'y';        /* a question, as "Free the captive?" when one is in the way: yes, as GREEN says */
		return;
	}
	if (rogue.gameHasEnded) at = 0;                 /* (it waits to be read) */
	else if (!rogue.gameInProgress && rogue.mode == GAME_MODE_WIZARD && !rogue.quit) {
		e->param1 = ACKNOWLEDGE_KEY;            /* ("You die...", and then he gets better: --wizard) */
		at = 0;
		return;
	} else if (!rogue.gameInProgress) done();
	if (getenv("TALK")) fprintf(stderr, "turn %lu at %d,%d depth %d state %d cursor %d,%d\n", rogue.absoluteTurnNumber, player.loc.x, player.loc.y, rogue.depthLevel, at, rogue.cursorLoc.x, rogue.cursorLoc.y);
	switch (at) {
	case 0:
		idle = rogue.absoluteTurnNumber == turn ? idle + 1 : 0;
		turn = rogue.absoluteTurnNumber;
		if (!rogue.gameHasEnded && (!left-- || idle > 6)) done();
		rogue.cursorLoc = INVALID_POS;
		e->param1 = rogue.gameHasEnded ? ACKNOWLEDGE_KEY : ESCAPE_KEY;
		at = 1;
		return;
	case 1:
		e->param1 = EXPLORE_KEY;
		at = 2;
		return;
	case 2:
		for (dir = 0; dir < DIRECTION_COUNT; dir++) {
			pos p = posNeighborInDirection(player.loc, dir);

			dark |= isPosInMap(p) && !(pmapAt(p)->flags & DISCOVERED);
		}
		if (isPosInMap(rogue.cursorLoc)) e->param1 = EXPLORE_KEY, at = 0;
		else if (dark || adjacentFightingDir() != NO_DIRECTION) e->param1 = ESCAPE_KEY, at = 0;
		else e->param1 = stairs, at = 3;
		return;
	default:
		e->param1 = isPosInMap(rogue.cursorLoc) ? stairs : ESCAPE_KEY;
		at = 0;
	}
}

struct brogueConsole nullConsole = { loop, wait_a_bit, key, plot, NULL, modifier, NULL, NULL, NULL };

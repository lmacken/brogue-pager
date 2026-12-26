// pager_scene.c - puts things into the dungeon, for the tests
//
// What a test wants to look at may take long to come by. These are steps of
// --type (pager_headless.c), for while the game waits for a button. DX, DY is
// seen from the hero. (GREEN has made up its mind for this turn: another button,
// like POWER and RED, makes it think again.)
//
//   =item:KIND,N[,CHARGES[,known]]     in the pack: staff,0,2,known
//   =monster:NAME,DX,DY[,asleep]       goblin_totem,3,0; also explosive and the other mutations; ally; captive (in shackles)
//   =hurt:DX,DY,HP      who stands there has that much health left
//   =gear:KIND,N,ENCHANT               weapon,11,4: he has it, knows it, and wields or wears it
//   =grown:HP,STRENGTH  he is as somebody who has found that much on the way
//   =depth:N            he goes down to that depth by the stairs, through every level on the way
//                       (where the stairs of a level are depends on the level above it)
//   =quiet              what was said is off the screen
//   =arena:W,H          nothing is left of the level but a room that one knows, W to each side
//                       of the hero and H up and down, with nothing in it
//   =tile:NAME,DX,DY    water, fire, crystal, floor, lava, web, lichen, hole, gas, secret_door, lever,
//                       swamp (its gas), trap (one that has gone off), glyph (the door of a safe room), pilot_light, barricade, down and up (the stairs), amulet, vault (an altar with a staff); a floor where one knows nothing stays unknown
//   =machine:N          one of upstream's special rooms (blueprintCatalog) is built into the level,
//                       or what is before the door of one
//   =full               so much is in the pack that nothing fits in
//   =status:NAME,TURNS                 Confused,20
//   =hp:N   =food:N
//   =unseen:KIND        somebody lays that down where one has been, but does not see it
//   =burning:X[,hole]   where one has been, but does not see it, X and further right, one
//                       believes that it burns, or that there is a hole
//   =alone              all monsters are gone
//   =hero               nothing can beat the hero any more (but fire, gas and hunger; =hero:breath: no gas either)
//   =light              he has nothing any more but food, keys, the amulet, and what he wears;
//                       and who hunts him but cannot be hurt with that is gone, or far away
//   =truth              prints the level: what is known, and what is there (? where that is another thing)
//   =room:N             no file can be longer than that, as if the disk were full; -1: any
//   =room:+N            ... than the recording is now, and N more
//
// It is not in the program for the Pager, and what is recorded does not know
// about it: such a game cannot be played again (but for =room).
//
// Copyright (C) 2026 Luke Macken
// GNU Affero General Public License version 3 or later; see COPYING.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/stat.h>

#include "pager.h"
#include "pager_view.h"
#include "Globals.h"

static int category(const char *s)
{
	static const char *const names[] = { "food", "weapon", "armor", "potion", "scroll", "staff", "wand", "gold", "amulet", "gem", "ring", "charm" };
	static const int are[] = { FOOD, WEAPON, ARMOR, POTION, SCROLL, STAFF, WAND, GOLD, AMULET, GEM, RING, CHARM };
	unsigned i;

	for (i = 0; i < sizeof(are) / sizeof(*are); i++)
		if (!strcmp(s, names[i])) return are[i];
	return 0;
}

static int same(const char *a, const char *b)   // "goblin_totem" is "goblin totem"
{
	for (; *a && *b; a++, b++)
		if (*a != *b && !(*a == '_' && *b == ' ')) return 0;
	return *a == *b;
}

static void unseen(const char *kind, int from, unsigned long believed)
{
	int x, y;

	for (x = 1; x < DCOLS - 1; x++)
		for (y = 1; y < DROWS - 1; y++) {
			pcell *c = &pmap[x][y];

			if (!(c->flags & DISCOVERED) || (c->flags & (ANY_KIND_OF_VISIBLE | HAS_ITEM | HAS_MONSTER | HAS_STAIRS))) continue;
			if (cellHasTerrainFlag((pos){ x, y }, T_PATHING_BLOCKER)) continue;
			if (kind) {
				placeItemAt(generateItem(category(kind), 0), (pos){ x, y });
				return;
			}
			if (x >= from) c->rememberedTerrainFlags |= believed;
		}
}

static void truth(void)
{
	int x, y, known;
	char is;

	for (y = 0; y < DROWS; y++) {
		printf("truth ");
		for (x = 0; x < DCOLS; x++) {
			pos p = { x, y };

			known = (pmap[x][y].flags & (DISCOVERED | MAGIC_MAPPED)) != 0;
			is = posEq(p, player.loc) ? '@' : posEq(p, rogue.downLoc) ? '>' : posEq(p, rogue.upLoc) ? '<'
				: cellHasTMFlag(p, TM_IS_SECRET) ? '?' : pmap[x][y].layers[DUNGEON] == DOOR ? '+'
				: cellHasTerrainFlag(p, T_OBSTRUCTS_PASSABILITY) ? known ? '#' : ' '
				: cellHasTerrainFlag(p, T_LAVA_INSTA_DEATH) ? '&' : cellHasTerrainFlag(p, T_IS_DEEP_WATER) ? '~'
				: cellHasTerrainFlag(p, T_AUTO_DESCENT) ? ':' : cellHasTerrainFlag(p, T_PATHING_BLOCKER) ? '^' : known ? '.' : ',';
			if (monsterAtLoc(p) && is != '@') is = 'M';
			putchar(is);
		}
		putchar('\n');
	}
	for (y = 0; y < DROWS; y++) {           // and what is believed: x hurts, X is in the way, ! was looked at and avoided
		printf("belief ");
		for (x = 0; x < DCOLS; x++) {
			pos p = { x, y };
			unsigned long has;

			if (!(pmap[x][y].flags & (DISCOVERED | MAGIC_MAPPED))) { putchar(' '); continue; }
			getLocationFlags(x, y, &has, NULL, NULL, true);
			putchar(posEq(p, player.loc) ? '@' : has & T_OBSTRUCTS_PASSABILITY ? '#' : has & T_HARMFUL_TERRAIN ? 'x'
				: has & T_PATHING_BLOCKER ? 'X' : pmap[x][y].flags & HAS_ITEM ? '*' : pmap[x][y].flags & DISCOVERED ? '.' : ':');
		}
		putchar('\n');
	}
	int real = 0, believed = 0, volume = 0;
	int of[NUMBER_TILETYPES] = { 0 }, layer;

	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++) {
			pos p = { x, y };

			if (cellHasTMFlag(p, TM_IS_WIRED | TM_IS_SECRET | TM_PROMOTES_WITH_KEY)) printf("truth %s at %d,%d\n", tileCatalog[pmap[x][y].layers[DUNGEON]].description, x, y);
			if (cellHasTerrainFlag(p, T_OBSTRUCTS_PASSABILITY)) continue;
			if (cellHasTerrainFlag(p, T_HARMFUL_TERRAIN)) real++, volume += pmap[x][y].volume;
			for (layer = 0; layer < NUMBER_TERRAIN_LAYERS; layer++)
				if (tileCatalog[pmap[x][y].layers[layer]].flags & T_HARMFUL_TERRAIN) of[pmap[x][y].layers[layer]]++;
			if ((pmap[x][y].flags & DISCOVERED) && !playerCanSee(x, y) && (pmap[x][y].rememberedTerrainFlags & T_HARMFUL_TERRAIN)) believed++;
		}
	printf("truth harm in %d cells, volume %d; believed in %d\n", real, volume, believed);
	for (item *it = floorItems->nextItem; it; it = it->nextItem) {
		char name[COLS * 3];

		itemName(it, name, true, true, NULL);
		printf("truth item %s at %d,%d flags %lx%s\n", name, it->loc.x, it->loc.y, (unsigned long)it->flags, playerCanSeeOrSense(it->loc.x, it->loc.y) ? ", seen" : "");
	}
	for (x = 0; x < NUMBER_TILETYPES; x++)
		if (of[x]) printf("truth %d of %s\n", of[x], tileCatalog[x].description);
	for (creatureIterator it = iterateCreatures(monsters); hasNextCreature(it);) {
		creature *m = nextCreature(&it);

		printf("truth %s at %d,%d state %d mode %d flags %lx abilities %lx keeping %lx hp %d/%d%s\n", m->info.monsterName, m->loc.x, m->loc.y, (int)m->creatureState,
		       (int)m->creatureMode, (unsigned long)m->info.flags, (unsigned long)m->info.abilityFlags, (unsigned long)m->bookkeepingFlags, (int)m->currentHP, (int)m->info.maxHP, canSeeMonster(m) ? ", seen" : "");
	}
}

static void arena(int w, int h)
{
	int x, y;

	for (creatureIterator it = iterateCreatures(monsters); hasNextCreature(it);) killCreature(nextCreature(&it), true);
	while (floorItems->nextItem) {
		item *it = floorItems->nextItem;

		removeItemAt(it->loc);
		removeItemFromChain(it, floorItems);
		deleteItem(it);
	}
	for (x = 0; x < DCOLS; x++)
		for (y = 0; y < DROWS; y++) {
			pcell *c = &pmap[x][y];
			int dx = abs(x - player.loc.x), dy = abs(y - player.loc.y), edge = x == 0 || y == 0 || x == DCOLS - 1 || y == DROWS - 1;

			c->layers[DUNGEON] = dx <= w && dy <= h && !edge ? FLOOR : GRANITE;
			if (c->layers[DUNGEON] == GRANITE && dx <= w + 1 && dy <= h + 1) c->layers[DUNGEON] = WALL;
			c->layers[LIQUID] = c->layers[SURFACE] = c->layers[GAS] = NOTHING;
			c->volume = c->machineNumber = 0;
			c->flags = (c->flags & HAS_PLAYER) | (c->layers[DUNGEON] == GRANITE ? 0 : DISCOVERED);
			c->rememberedTerrainFlags = c->rememberedTMFlags = c->rememberedCellFlags = 0;
		}
	// (far away a closed room, for who comes to the level later has to appear somewhere)
	for (x = 2; x < 8; x++)
		for (y = 2; y < 8; y++)
			if (player.loc.x - w > 10) pmap[x][y].layers[DUNGEON] = FLOOR;
	rogue.downLoc = (pos){ 0, 0 }, rogue.upLoc = (pos){ 0, 1 };
	updateMapToShore();
}

// The door of a room that is on the way to nowhere else
static pos side_door(void)
{
	short **far = allocGrid();
	pos door = INVALID_POS;
	int x, y, cut;

	for (x = 1; x < DCOLS - 1 && !isPosInMap(door); x++)
		for (y = 1; y < DROWS - 1; y++) {
			int i, was = pmap[x][y].layers[DUNGEON];

			if (was != DOOR) continue;
			pmap[x][y].layers[DUNGEON] = WALL;
			calculateDistances(far, player.loc.x, player.loc.y, T_OBSTRUCTS_PASSABILITY, NULL, true, true);
			for (i = cut = 0; i < DCOLS * DROWS; i++)
				cut += far[i % DCOLS][i / DCOLS] >= 30000 && !cellHasTerrainFlag((pos){ i % DCOLS, i / DCOLS }, T_OBSTRUCTS_PASSABILITY);
			pmap[x][y].layers[DUNGEON] = was;
			if (cut > 15 && far[rogue.downLoc.x][rogue.downLoc.y] < 30000) { door = (pos){ x, y }; break; }
		}
	freeGrid(far);
	return door;
}

void scene(const char *step)
{
	char what[16] = "", s[4][40] = { "", "", "", "" };
	int i, n = sscanf(step, "%15[^:]:%39[^,],%39[^,],%39[^,],%39[^,]", what, s[0], s[1], s[2], s[3]), a = atoi(s[1]), b = atoi(s[2]);
	pos at = { player.loc.x + a, player.loc.y + b };

	if (!strcmp(what, "room") && n >= 2) {
		struct rlimit l = { atoi(s[0]) < 0 ? RLIM_INFINITY : (rlim_t)atoi(s[0]), RLIM_INFINITY };
		struct stat st;

		if (*s[0] == '+' && !stat(currentFilePath, &st)) l.rlim_cur += st.st_size;
		signal(SIGXFSZ, SIG_IGN);
		setrlimit(RLIMIT_FSIZE, &l);
		return;
	}
	if (!rogue.gameInProgress) return;      // (it has just ended)

	if (!strcmp(what, "item") && n >= 3 && category(s[0])) {
		item *it = generateItem(category(s[0]), a);

		it->flags &= ~(ITEM_CURSED | ITEM_IDENTIFIED);
		if (n > 3) it->charges = b;
		if (n > 4) identify(it);
		addItemToPack(it);
	} else if (!strcmp(what, "monster") && n >= 4 && isPosInMap(at)) {
		for (i = 1; i < NUMBER_MONSTER_KINDS && !same(s[0], monsterCatalog[i].monsterName); i++) { }
		if (i < NUMBER_MONSTER_KINDS) {
			creature *m = generateMonster(i, false, false);

			m->loc = at;
			m->creatureState = same(s[3], "asleep") ? MONSTER_SLEEPING : MONSTER_TRACKING_SCENT;
			if (same(s[3], "ally")) becomeAllyWith(m);
			if (same(s[3], "captive")) {            // (as a horde's captive leader is, Monsters.c)
				static const enum tileType irons[8] = { MANACLE_T, MANACLE_B, MANACLE_L, MANACLE_R, MANACLE_TL, MANACLE_BL, MANACLE_TR, MANACLE_BR };

				m->bookkeepingFlags |= MB_CAPTIVE, m->creatureState = MONSTER_WANDERING, m->currentHP = m->info.maxHP / 4 + 1;
				for (i = 0; i < 8; i++) {
					pos by = { at.x + nbDirs[i][0], at.y + nbDirs[i][1] };

					if (isPosInMap(by) && pmapAt(by)->layers[DUNGEON] == FLOOR && !pmapAt(by)->layers[SURFACE]) pmapAt(by)->layers[SURFACE] = irons[i];
				}
			}
			for (i = 0; i < NUMBER_MUTATORS; i++)
				if (same(s[3], mutationCatalog[i].title)) mutateMonster(m, i), m->currentHP = m->info.maxHP;
			pmapAt(at)->flags |= HAS_MONSTER;
		} else n = 0;
	} else if (!strcmp(what, "tile") && n >= 4 && isPosInMap(at)) {
		pmapAt(at)->layers[GAS] = NOTHING;
		if (pmapAt(at)->layers[DUNGEON] == GRANITE || pmapAt(at)->layers[DUNGEON] == WALL) pmapAt(at)->layers[DUNGEON] = FLOOR;
		if (!strcmp(s[0], "water")) pmapAt(at)->layers[LIQUID] = DEEP_WATER;
		else if (!strcmp(s[0], "lava")) pmapAt(at)->layers[LIQUID] = LAVA;
		else if (!strcmp(s[0], "web")) pmapAt(at)->layers[SURFACE] = SPIDERWEB;
		else if (!strcmp(s[0], "lichen")) pmapAt(at)->layers[SURFACE] = LICHEN;
		else if (!strcmp(s[0], "hole")) pmapAt(at)->layers[LIQUID] = CHASM;
		else if (!strcmp(s[0], "gas")) pmapAt(at)->layers[GAS] = POISON_GAS, pmapAt(at)->volume = 300;
		else if (!strcmp(s[0], "swamp")) pmapAt(at)->layers[GAS] = METHANE_GAS, pmapAt(at)->volume = 200;
		else if (!strcmp(s[0], "glyph")) pmapAt(at)->layers[DUNGEON] = SACRED_GLYPH, pmapAt(at)->machineNumber = 99;
		else if (!strcmp(s[0], "trap")) pmapAt(at)->layers[DUNGEON] = GAS_TRAP_POISON, pmapAt(at)->flags |= PRESSURE_PLATE_DEPRESSED;
		else if (!strcmp(s[0], "pilot_light")) pmapAt(at)->layers[DUNGEON] = PILOT_LIGHT;
		else if (!strcmp(s[0], "lever")) pmapAt(at)->layers[DUNGEON] = WALL_LEVER;
		else if (!strcmp(s[0], "barricade")) pmapAt(at)->layers[DUNGEON] = WOODEN_BARRICADE;
		else if (!strcmp(s[0], "secret_door")) pmapAt(at)->layers[DUNGEON] = SECRET_DOOR;
		else if (!strcmp(s[0], "down")) pmapAt(at)->layers[DUNGEON] = DOWN_STAIRS, rogue.downLoc = at;
		else if (!strcmp(s[0], "up")) pmapAt(at)->layers[DUNGEON] = UP_STAIRS, rogue.upLoc = at;
		else if (!strcmp(s[0], "amulet")) placeItemAt(generateItem(AMULET, 0), at);
		else if (!strcmp(s[0], "vault")) {
			item *it = generateItem(STAFF, 0);

			pmapAt(at)->layers[DUNGEON] = ALTAR_CAGE_OPEN;
			it->flags |= ITEM_PLAYER_AVOIDS | ITEM_KIND_AUTO_ID | ITEM_IS_KEY;
			it->originDepth = rogue.depthLevel, it->keyLoc[0].loc = at;
			placeItemAt(it, at);
		} else if (!strcmp(s[0], "fire")) pmapAt(at)->layers[SURFACE] = PLAIN_FIRE;
		else if (!strcmp(s[0], "crystal")) pmapAt(at)->layers[DUNGEON] = CRYSTAL_WALL;
		else if (!strcmp(s[0], "floor")) pmapAt(at)->layers[DUNGEON] = FLOOR, pmapAt(at)->layers[LIQUID] = NOTHING, pmapAt(at)->layers[SURFACE] = NOTHING;
		else n = 0;
		updateMapToShore();
	} else if (!strcmp(what, "machine") && n >= 2) {
		item *it = NULL;
		pos door = INVALID_POS;

		i = atoi(s[0]);
		if (i < 1 || i >= gameConst->numberBlueprints) exit(3);
		if (blueprintCatalog[i].flags & BP_ADOPT_ITEM) it = generateItem(ARMOR, BANDED_MAIL);
		if (blueprintCatalog[i].flags & BP_VESTIBULE) door = side_door();
		printf("machine %d %s: %s\n", i, !buildAMachine(i, door.x, door.y, 0, it, NULL, NULL) ? "finds no room"
		       : cellHasTerrainFlag(player.loc, T_OBSTRUCTS_PASSABILITY) ? "is where the hero was" : "is there", blueprintCatalog[i].name);
		updateMapToShore();
	} else if (!strcmp(what, "hurt") && n >= 4 && isPosInMap((pos){ player.loc.x + atoi(s[0]), player.loc.y + a })) {
		creature *m = monsterAtLoc((pos){ player.loc.x + atoi(s[0]), player.loc.y + a });

		if (m && m != &player) m->currentHP = b;
		else n = 0;
	} else if (!strcmp(what, "gear") && n >= 4 && (category(s[0]) & (WEAPON | ARMOR | RING))) {
		item *it = generateItem(category(s[0]), a);

		it->flags &= ~(ITEM_CURSED | ITEM_RUNIC), it->enchant1 = b, it->enchant2 = 0;
		identify(it);
		equipItem(addItemToPack(it), true, NULL);
	} else if (!strcmp(what, "grown") && n >= 3) {
		player.info.maxHP = player.currentHP = atoi(s[0]), rogue.strength = a;
		recalculateEquipmentBonuses();
	} else if (!strcmp(what, "depth") && n >= 2 && atoi(s[0]) > rogue.depthLevel && atoi(s[0]) <= gameConst->deepestLevel) {
		while (rogue.depthLevel < atoi(s[0])) {
			if (++rogue.depthLevel == atoi(s[0])) {
				view_forget_messages();
				message("You descend.", 0);
			}
			startLevel(rogue.depthLevel - 1, 1);
			rogue.deepestLevel = max(rogue.deepestLevel, rogue.depthLevel);
		}
	} else if (!strcmp(what, "arena") && n >= 3) arena(atoi(s[0]), a);
	else if (!strcmp(what, "full")) {
		while (numberOfItemsInPack() < MAX_PACK_ITEMS) addItemToPack(generateItem(SCROLL, numberOfItemsInPack() % 5));
	} else if (!strcmp(what, "status") && n >= 3) {
		for (i = 0; i < NUMBER_OF_STATUS_EFFECTS && strncasecmp(statusEffectCatalog[i].name, s[0], strlen(s[0])); i++) { }
		if (i < NUMBER_OF_STATUS_EFFECTS) player.status[i] = player.maxStatus[i] = a;
		else n = 0;
	} else if (!strcmp(what, "hp") && n >= 2) player.currentHP = atoi(s[0]);
	else if (!strcmp(what, "hero")) {
		player.info.maxHP = player.currentHP = 30000;
		rogue.strength = 99;
		if (rogue.weapon) rogue.weapon->enchant1 = 60, identify(rogue.weapon);
		if (rogue.armor && n >= 2) rogue.armor->flags |= ITEM_RUNIC | ITEM_RUNIC_IDENTIFIED, rogue.armor->enchant2 = A_RESPIRATION;
		if (rogue.armor) rogue.armor->enchant1 = 60, identify(rogue.armor);
		recalculateEquipmentBonuses();
	} else if (!strcmp(what, "light")) {
		if (!play_waits()) return;              // (he may be aiming with it)
		item *it, *next;

		for (it = packItems->nextItem; it; it = next) {
			next = it->nextItem;
			if ((it->category & (FOOD | KEY | AMULET | GEM)) || (it->flags & ITEM_EQUIPPED)) continue;
			removeItemFromChain(it, packItems);
			deleteItem(it);
		}
		for (creatureIterator m = iterateCreatures(monsters); hasNextCreature(m);) {
			creature *who = nextCreature(&m);

			if ((who->info.flags & MONST_IMMUNE_TO_WEAPONS) && who->creatureState == MONSTER_TRACKING_SCENT) killCreature(who, true);
			else if ((who->info.flags & MONST_INVULNERABLE) && distanceBetween(who->loc, player.loc) < 3) teleport(who, INVALID_POS, false);
		}
	} else if (!strcmp(what, "food") && n >= 2) player.status[STATUS_NUTRITION] = atoi(s[0]);
	else if (!strcmp(what, "unseen") && n >= 2 && category(s[0])) unseen(s[0], 0, 0);
	else if (!strcmp(what, "burning") && n >= 2) unseen(NULL, atoi(s[0]), n > 2 ? T_AUTO_DESCENT : T_IS_FIRE);
	else if (!strcmp(what, "truth")) truth();
	else if (!strcmp(what, "quiet")) view_forget_messages();
	else if (!strcmp(what, "alone")) {
		for (creatureIterator it = iterateCreatures(monsters); hasNextCreature(it);) killCreature(nextCreature(&it), true);
	} else n = 0;
	if (n < 1) {
		fprintf(stderr, "no such scene: %s\n", step);
		exit(2);
	}
	updateVision(true);
	displayLevel();
	commitDraws();
	pager_dirty();
}

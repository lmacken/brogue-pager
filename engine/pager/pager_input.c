// pager_input.c - six buttons, and a USB keyboard if there is one
//
// What is pressed and let go is kept in a line until somebody asks for it: the
// dungeon (pager_play.c) wants to know how long a button is held, a menu only
// that it was pressed. No hardware in here: the tests press the same buttons.
//
// Copyright (C) 2026 Luke Macken
// GNU Affero General Public License version 3 or later; see COPYING.

#include <linux/input-event-codes.h>
#include <string.h>

#include "pager.h"

#define REPEAT_MS 320           // a direction held this long repeats,
#define EVERY_MS  75            // this often

static int down[PB_COUNT], dead[PB_COUNT];      // dead: pressed in another life
static uint64_t since[PB_COUNT], again[PB_COUNT];
static struct { struct press p; char letter; } line[32];
static unsigned first, last;
static int shift, ctrl;
int input_letter;

static void add(int button, int on, char letter)
{
	if (last - first >= 32) first++;
	line[last % 32].p = (struct press){ button, on };
	line[last++ % 32].letter = letter;
}

void pager_event(int code, int on)
{
	static const struct { short code, button; } keys[] = {
		{ KEY_UP, PB_UP }, { KEY_DOWN, PB_DOWN }, { KEY_LEFT, PB_LEFT }, { KEY_RIGHT, PB_RIGHT },
		{ BTN_SOUTH, PB_RED }, { BTN_EAST, PB_GREEN }, { KEY_POWER, PB_POWER },
		// a USB keyboard's
		{ KEY_ESC, PB_RED }, { KEY_ENTER, PB_GREEN }, { KEY_KPENTER, PB_GREEN }, { KEY_TAB, PB_POWER },
	};
	static const char plain[] = "\0\0" "1234567890-=\b\0" "qwertyuiop[]\0\0" "asdfghjkl;'`\0\\" "zxcvbnm,./";
	static const char shifted[] = "\0\0" "!@#$%^&*()_+\b\0" "QWERTYUIOP{}\0\0" "ASDFGHJKL:\"~\0|" "ZXCVBNM<>?";
	unsigned i;

	for (i = 0; i < sizeof(keys) / sizeof(*keys); i++) {
		int b = keys[i].button;

		if (keys[i].code != code) continue;
		if (down[b] == on) return;
		down[b] = on;
		if (on) {
			dead[b] = 0;
			since[b] = backend_usec();
			again[b] = since[b] + REPEAT_MS * 1000;
		}
		if (!dead[b]) add(b, on, 0);
		return;
	}
	if (code == KEY_LEFTSHIFT || code == KEY_RIGHTSHIFT) shift = on;
	else if (code == KEY_LEFTCTRL || code == KEY_RIGHTCTRL) ctrl = on;
	else if (on && !ctrl) {
		char c = code == KEY_SPACE ? ' ' : code > 0 && code < (int)sizeof(plain) - 1 ? (shift ? shifted : plain)[code] : 0;

		if (c) add(-1, 1, c);
	}
}

int input_get(struct press *p)
{
	if (first == last) return 0;
	*p = line[first % 32].p;
	input_letter = line[first++ % 32].letter;
	return 1;
}

int input_waiting(void)
{
	unsigned i;

	for (i = first; i != last; i++)
		if (line[i % 32].p.on) return 1;
	return 0;
}

int input_held(int b)
{
	return down[b] && !dead[b] ? (int)((backend_usec() - since[b]) / 1000) + 1 : 0;
}

void input_forget(void)
{
	int b;

	backend_poll(1);
	for (b = 0; b < PB_COUNT; b++) dead[b] = down[b];
	first = last;
}

// Some events were lost. Rather a button too few than one that stays down.
void input_lost(void)
{
	memset(down, 0, sizeof(down));
	shift = ctrl = 0;
}

int input_repeat(void)
{
	uint64_t now = backend_usec();
	int b;

	for (b = PB_UP; b <= PB_RIGHT; b++)
		if (down[b] && !dead[b] && now >= again[b]) {
			again[b] = now + EVERY_MS * 1000;
			return b;
		}
	return -1;
}

int input_wanted;               // a menu or a question waits for a button right now (the tests ask)

int ui_key(int ms)
{
	int until = pager_now() + ms, b;
	struct press p;

	for (;;) {
		while (input_get(&p))
			if (p.on) return p.button < 0 ? UI_LETTER : p.button;
		if ((b = input_repeat()) >= 0) return b;
		if (pager_now() >= until) return -1;
		input_wanted = 1;
		pager_tick(until - pager_now() < 15 ? until - pager_now() : 15);
		input_wanted = 0;
	}
}

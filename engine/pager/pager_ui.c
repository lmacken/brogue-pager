// pager_ui.c - lists, texts, questions, and a keyboard of six buttons
//
//   In every screen: the D-pad chooses, GREEN takes, RED goes back.
//
// Copyright (C) 2026 Luke Macken
// GNU Affero General Public License version 3 or later; see COPYING.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pager.h"
#include "pager_hooks.h"
#include "pager_view.h"

#define ROW_H 17

// ---- text in lines ---------------------------------------------------------------------------

int ui_wrap(const struct font *f, int x, int y, int w, rgb c, const char *text, int from, int lines, int draw)
{
	int n = 0, i;

	while (*text && n < from + lines) {
		int len = gfx_fit(f, text, w);

		if (draw && n >= from) gfx_textn(f, x, y + (n - from) * (f->h + (f == &font_normal)), c, text, len, 0);
		for (i = 0; i < len; i++)       // the next line goes on in the same colour
			if (text[i] == COLOR_ESCAPE && text[i + 1] && text[i + 2] && text[i + 3]) {
				c = gfx_percent(text[i + 1] - COLOR_VALUE_INTERCEPT, text[i + 2] - COLOR_VALUE_INTERCEPT, text[i + 3] - COLOR_VALUE_INTERCEPT);
				i += 3;
			}
		text += len;
		if (*text == '\n') text++;
		else while (*text == ' ') text++;
		n++;
	}
	return n > from ? n - from : 0;
}

// ---- pages and lists ------------------------------------------------------------------------------

void ui_page(const char *title, const char *where)
{
	gfx_fill(0, 0, SCREEN_W, SCREEN_H, C_PANEL);
	gfx_fill(0, 0, SCREEN_W, 20, RGB(40, 34, 64));
	gfx_text(&font_normal, 8, 3, C_YELLOW, title);
	if (where) gfx_right(&font_normal, SCREEN_W - 8, 3, C_GREY, where);
}

int ui_move(int *at, int n, int key)
{
	if (key != PB_UP && key != PB_DOWN) return 0;
	if (n > 0) *at = (*at + (key == PB_DOWN ? 1 : n - 1)) % n;
	return 1;
}

void ui_rows(const struct row *r, int n, int at, int *top, int x, int y, int w, int lines, int step)
{
	int i;

	if (at < *top) *top = at;
	if (at >= *top + lines) *top = at - lines + 1;
	if (*top > n - lines) *top = n - lines;
	if (*top < 0) *top = 0;
	for (i = *top; i < n && i < *top + lines; i++, y += step) {
		int tx = x + 6, room = x + w - 6;
		rgb c = r[i].off ? C_DARK : r[i].color ? r[i].color : C_WHITE;

		if (i == at) {
			gfx_fill(x, y, w, step, RGB(62, 52, 104));
			gfx_fill(x, y, 2, step, C_YELLOW);
		}
		if (r[i].tile) {
			gfx_tile_over(16, r[i].tile, tx, y + (step - 16) / 2, r[i].off ? C_DARK : r[i].tint ? r[i].tint : C_YELLOW);
			tx += 21;
		}
		if (r[i].right) {
			room -= gfx_width(&font_small, r[i].right);
			gfx_text(&font_small, room, y + (step - font_small.h) / 2, i == at ? C_YELLOW : C_GREY, r[i].right);
			room -= 6;
		}
		if (gfx_width(&font_normal, r[i].text) <= room - tx) gfx_textn(&font_normal, tx, y + (step - font_normal.h) / 2, c, r[i].text, 1000, r[i].off ? 9 : 0);
		else if (gfx_width(&font_small, r[i].text) <= room - tx) gfx_textn(&font_small, tx, y + (step - font_small.h) / 2, c, r[i].text, 1000, r[i].off ? 9 : 0);
		else {
			char s[sizeof(r[i].text) + 2];
			int k = strlen(r[i].text);

			snprintf(s, sizeof(s), "%s", r[i].text);
			while (k > 1 && gfx_width(&font_small, s) > room - tx - 4) s[--k] = 0;
			while (k > 1 && s[k - 1] == ' ') k--;
			snprintf(s + k, sizeof(s) - k, DOTS);
			gfx_textn(&font_small, tx, y + (step - font_small.h) / 2, c, s, 1000, r[i].off ? 9 : 0);
		}
	}
	if (n > lines) {
		int all = lines * step, part = all * lines / n;

		gfx_fill(x + w - 2, y - (i - *top) * step + (all - part) * *top / (n - lines), 2, part, C_LINE);
	}
}

struct listing { const char *title, *where, *verb; const struct row *r; int n, at, top, covers; };

static const char *verb;
void ui_verb(const char *s) { verb = s; }

static void draw_list(void *with)
{
	struct listing *l = with;
	int lines, w = 0, h, i, x, y;

	if (l->covers) {
		ui_page(l->title, l->where);
		ui_rows(l->r, l->n, l->at, &l->top, 4, 24, SCREEN_W - 8, (SCREEN_H - 24 - 18) / ROW_H, ROW_H);
		view_buttons(SCREEN_W - 6, SCREEN_H - 16, l->verb, "Back");
		return;
	}
	// in the middle, as large as it has to be
	lines = l->n < 9 ? l->n : 9;
	for (i = 0; i < l->n; i++) {
		int t = gfx_width(&font_normal, l->r[i].text) + 18 + (l->r[i].tile ? 21 : 0) + (l->r[i].right ? gfx_width(&font_small, l->r[i].right) + 12 : 0);

		if (t > w) w = t;
	}
	if (gfx_width(&font_normal, l->title) + 16 > w) w = gfx_width(&font_normal, l->title) + 16;
	if (w < 150) w = 150;
	if (w > SCREEN_W - 20) w = SCREEN_W - 20;
	h = lines * ROW_H + 26 + 18;
	x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;
	gfx_box(x, y, w, h);
	gfx_text(&font_normal, x + 8, y + 5, C_YELLOW, l->title);
	ui_rows(l->r, l->n, l->at, &l->top, x + 3, y + 24, w - 6, lines, ROW_H);
	view_buttons(x + w - 6, y + h - 17, l->verb, "Back");
}

int ui_list(const char *title, const char *where, const struct row *r, int n, int at, int covers)
{
	struct listing l = { title, where, verb ? verb : "Take", r, n, at, 0, covers };
	struct layer layer = { .draw = draw_list, .with = &l, .covers = covers };
	int key, got = -2;

	verb = NULL;
	layer_push(&layer);
	while (got == -2) {
		feel_buttons(1, 1);
		key = ui_key(500);
		if (ui_move(&l.at, n, key)) { sound_fx(FX_TICK); pager_dirty(); }
		else if (key == PB_LEFT || key == PB_RIGHT) {
			l.at += key == PB_LEFT ? -8 : 8;
			l.at = l.at < 0 ? 0 : l.at >= n ? n - 1 : l.at;
			pager_dirty();
		} else if (key == PB_GREEN && n && !r[l.at].off) got = l.at;
		else if (key == PB_GREEN) sound_fx(FX_NO);
		else if (key == PB_RED || key == PB_POWER) got = -1;
	}
	sound_fx(got < 0 ? FX_TICK : FX_CLICK);
	layer_pop();
	return got;
}

// ---- a text to read --------------------------------------------------------------------------------------

struct reading { const char *title, *text; int top, lines, all; };

static void draw_reading(void *with)
{
	struct reading *t = with;

	ui_page(t->title, NULL);
	ui_wrap(&font_normal, 10, 25, SCREEN_W - 24, C_WHITE, t->text, t->top, t->lines, 1);
	if (t->all > t->lines) {
		int h = t->lines * (font_normal.h + 1), part = h * t->lines / t->all;

		gfx_fill(SCREEN_W - 5, 25 + (h - part) * t->top / (t->all - t->lines), 2, part, C_LINE);
	}
	view_buttons(SCREEN_W - 6, SCREEN_H - 16, NULL, "Back");
}

void ui_text(const char *title, const char *text)
{
	struct reading t = { title, text, 0, (SCREEN_H - 25 - 18) / (font_normal.h + 1), 0 };
	struct layer layer = { .draw = draw_reading, .with = &t, .covers = 1 };
	int key;

	t.all = ui_wrap(&font_normal, 0, 0, SCREEN_W - 24, C_WHITE, text, 0, 10000, 0);
	layer_push(&layer);
	for (;;) {
		feel_buttons(1, 1);
		key = ui_key(500);
		if (key == PB_RED || key == PB_GREEN || key == PB_POWER || key == UI_LETTER) break;
		if (key == PB_UP) t.top--;
		if (key == PB_DOWN) t.top++;
		if (key == PB_LEFT) t.top -= t.lines - 1;
		if (key == PB_RIGHT) t.top += t.lines - 1;
		if (t.top > t.all - t.lines) t.top = t.all - t.lines;
		if (t.top < 0) t.top = 0;
		if (key >= 0) pager_dirty();
	}
	layer_pop();
}

// ---- a question ----------------------------------------------------------------------------------------------

struct question { const char *text, *yes, *no; };

static void draw_question(void *with)
{
	struct question *q = with;
	int w = 330, lines = ui_wrap(&font_normal, 0, 0, w - 24, C_WHITE, q->text, 0, 11, 0);
	int h = lines * (font_normal.h + 1) + 38, x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;

	gfx_box(x, y, w, h);
	ui_wrap(&font_normal, x + 12, y + 9, w - 24, C_WHITE, q->text, 0, 11, 1);
	view_buttons(x + w - 10, y + h - 20, q->yes, q->no);
}

int ui_ask(const char *text, const char *yes, const char *no)
{
	struct question q = { text, yes, no };
	struct layer layer = { .draw = draw_question, .with = &q };
	int key;

	input_forget();
	layer_push(&layer);
	do {
		feel_buttons(1, no != NULL);
		key = ui_key(500);
		if (key == UI_LETTER) key = input_letter == 'y' || input_letter == ' ' ? PB_GREEN : input_letter == 'n' ? PB_RED : -1;
	} while (key != PB_GREEN && key != PB_RED);
	sound_fx(key == PB_GREEN ? FX_CLICK : FX_TICK);
	layer_pop();
	return key == PB_GREEN;
}

void ui_say(const char *text) { ui_ask(text, "OK", NULL); }

// Brogue's own boxes (IO.c, printTextBox): yes and no, OK, or a choice
short pager_text_box(const char *text, const brogueButton *buttons, short count)
{
	struct row r[10];
	int i, got;

	if (nonInteractivePlayback) return 0;
	if (rogue.playbackMode && count == 2) { // the answer is in the recording
		do got = nextKeyPress(true); while (got != 'y' && got != 'n' && !rogue.gameHasEnded && !rogue.playbackOOS);
		return got != 'y';
	}
	assureCosmeticRNG;
	if (count <= 1) {
		ui_say(text);
		if (!count) view_no_more();     // (it is followed by displayMoreSign)
		got = 0;
	} else if (count == 2) got = ui_ask(text, "Yes", "No") ? 0 : 1;
	else {
		memset(r, 0, sizeof(r));
		for (i = 0; i < count && i < 10; i++) {
			const char *s = buttons[i].text;

			while (*s == ' ') s++;
			snprintf(r[i].text, sizeof(r[i].text), "%s", s);
		}
		got = ui_list(text, NULL, r, i, 0, 0);
	}
	restoreRNG;
	return got;
}

// ---- letters ------------------------------------------------------------------------------------------------------

struct typing { const char *prompt, *const *keys; int rows, x, y, n, most; char *text; };

static void draw_typing(void *with)
{
	struct typing *t = with;
	int i, j, w = 420, h = 50 + t->rows * 25 + 20, x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;

	gfx_box(x, y, w, h);
	gfx_text(&font_normal, x + 10, y + 6, C_YELLOW, t->prompt);
	gfx_fill(x + 10, y + 24, w - 20, 20, C_BLACK);
	i = gfx_text(&font_normal, x + 14, y + 27, C_WHITE, t->text);
	if (pager_now() / 400 % 2) gfx_fill(i + 1, y + 27, 6, font_normal.h, C_GREY);
	for (j = 0; j < t->rows; j++)
		for (i = 0; t->keys[j][i]; i++) {
			char s[2] = { t->keys[j][i], 0 };
			int kx = x + 14 + i * 30, ky = y + 50 + j * 25;

			gfx_fill(kx, ky, 28, 23, i == t->x && j == t->y ? RGB(92, 78, 150) : RGB(34, 32, 54));
			gfx_center(&font_normal, kx + 14, ky + 5, C_WHITE, s[0] == ' ' ? "_" : s);
		}
	gfx_text(&font_small, x + 12, y + h - 16, C_GREY, "POWER: done");
	view_buttons(x + w - 10, y + h - 18, "Type", t->n ? "Delete" : "Cancel");
	pager_animate();
}

boolean pager_text(char *text, const char *prompt, short most, const char *before, boolean numbers)
{
	static const char *const letters[] = { "abcdefghijklm", "nopqrstuvwxyz", "0123456789 -'" }, *const digits[] = { "0123456789" };
	struct typing t = { prompt, numbers ? digits : letters, numbers ? 1 : 3, 0, 0, 0, most, text };
	struct layer layer = { .draw = draw_typing, .with = &t };
	int key, wide, done = 0;
	char c;

	if (nonInteractivePlayback) return false;
	if (rogue.playbackMode) {               // the answer is in the recording
		do {
			c = nextKeyPress(true);
			if (c >= ' ' && c <= '~' && t.n < most) text[t.n++] = c;
		} while (c != RETURN_KEY && c != ESCAPE_KEY && !rogue.gameHasEnded && !rogue.playbackOOS);
		text[t.n] = 0;
		return c == RETURN_KEY;
	}
	assureCosmeticRNG;
	if (text != before) strcpy(text, before);
	t.n = strlen(text);
	wide = strlen(t.keys[0]);
	input_forget();
	layer_push(&layer);
	while (!done) {
		feel_buttons(1, 1);
		key = ui_key(400);
		c = 0;
		if (key == PB_LEFT) t.x = (t.x + wide - 1) % wide;
		else if (key == PB_RIGHT) t.x = (t.x + 1) % wide;
		else if (key == PB_UP) t.y = (t.y + t.rows - 1) % t.rows;
		else if (key == PB_DOWN) t.y = (t.y + 1) % t.rows;
		else if (key == PB_GREEN) c = t.keys[t.y][t.x];
		else if (key == PB_POWER) done = 1;
		else if (key == PB_RED && !t.n) done = -1;
		else if (key == PB_RED) c = '\b';
		else if (key == UI_LETTER) c = input_letter;
		if (c == '\b' && t.n) text[--t.n] = 0;
		else if (c >= (numbers ? '0' : ' ') && c <= (numbers ? '9' : '~') && t.n < most) text[t.n++] = c, text[t.n] = 0;
		else if (c) sound_fx(FX_NO);
		if (key >= 0) sound_fx(FX_TICK);
		pager_dirty();
	}
	layer_pop();
	restoreRNG;
	return done > 0;
}

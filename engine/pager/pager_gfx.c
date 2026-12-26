// pager_gfx.c - boxes, text and tiles
//
// Copyright (C) 2026 Luke Macken
// GNU Affero General Public License version 3 or later; see COPYING.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pager.h"
#include "pager_gfx.h"

// a row of the panel is a column of the screen, from the bottom up
#define COLUMN(x) ((*backend_frame())[x])
#define AT(y)     (PANEL_W - 1 - (y))

static int clip(int *x, int *y, int *w, int *h)
{
	if (*x < 0) *w += *x, *x = 0;
	if (*y < 0) *h += *y, *y = 0;
	if (*x + *w > SCREEN_W) *w = SCREEN_W - *x;
	if (*y + *h > SCREEN_H) *h = SCREEN_H - *y;
	return *w > 0 && *h > 0;
}

// All three of its parts at once, spread out so that they do not touch
#define SPREAD(c) (((uint32_t)(c) << 16 | (c)) & 0x07e0f81fu)

rgb gfx_mix(rgb a, rgb b, int of16)
{
	uint32_t m = (SPREAD(a) * (16 - of16) + SPREAD(b) * of16) >> 4 & 0x07e0f81fu;

	return m >> 16 | m;
}

rgb gfx_percent(int r, int g, int b)
{
#define PART(v, most) ((v) <= 0 ? 0 : (v) >= 100 ? (most) : (v) * (most) / 100)
	return PART(r, 31) << 11 | PART(g, 63) << 5 | PART(b, 31);
}

void gfx_fill(int x, int y, int w, int h, rgb c)
{
	int i, j;

	if (!clip(&x, &y, &w, &h)) return;
	for (i = x; i < x + w; i++) {
		rgb *p = &COLUMN(i)[AT(y + h - 1)];

		for (j = 0; j < h; j++) p[j] = c;
	}
}

void gfx_shade(int x, int y, int w, int h, int of16)
{
	int i, j;

	if (!clip(&x, &y, &w, &h)) return;
	for (i = x; i < x + w; i++) {
		rgb *p = &COLUMN(i)[AT(y + h - 1)];

		for (j = 0; j < h; j++) p[j] = gfx_mix(p[j], C_PANEL, of16);
	}
}

void gfx_frame(int x, int y, int w, int h, rgb c)
{
	gfx_fill(x + 1, y, w - 2, 1, c);
	gfx_fill(x + 1, y + h - 1, w - 2, 1, c);
	gfx_fill(x, y + 1, 1, h - 2, c);
	gfx_fill(x + w - 1, y + 1, 1, h - 2, c);
}

void gfx_box(int x, int y, int w, int h)
{
	gfx_fill(x + 1, y + 1, w - 2, h - 2, C_PANEL);
	gfx_frame(x, y, w, h, C_LINE);
}

void gfx_bar(int x, int y, int w, int h, long of, long all, rgb c)
{
	int n = all > 0 && of > 0 ? (int)((long long)w * of / all) : 0;

	if (n > w) n = w;
	if (of > 0 && !n) n = 1;
	gfx_fill(x, y, n, h, c);
	gfx_fill(x + n, y, w - n, h, gfx_mix(C_BLACK, c, 4));
}

void gfx_dot(int x, int y, rgb c)
{
	if (x >= 0 && x < SCREEN_W && y >= 0 && y < SCREEN_H) COLUMN(x)[AT(y)] = c;
}

void gfx_disc(int x, int y, int d, rgb c)
{
	int i, j;

	for (i = 0; i < d; i++)
		for (j = 0; j < d; j++) {
			int a = 2 * i - d + 1, b = 2 * j - d + 1, r = a * a + b * b;

			if (r <= d * d - d) gfx_dot(x + i, y + j, c);
			else if (r <= d * d + d / 2) gfx_dot(x + i, y + j, gfx_mix(C_BLACK, c, 7));
		}
}

// ---- text ----------------------------------------------------------------------------------

#define ESCAPE '\x19'
#define LETTERS 99

static int glyph(char c)
{
	unsigned g = (unsigned char)c - 32;

	return g < 95 ? (int)g : g - 95 < 4 ? (int)g : '?' - 32;
}

static rgb escape(const char *s)
{
	int i, v[3];

	for (i = 0; i < 3; i++) v[i] = (unsigned char)s[1 + i] - 25;
	return gfx_percent(v[0], v[1], v[2]);
}

// (a colour that is cut off at the end of a text is none)
static int is_escape(const char *s) { return s[0] == ESCAPE && s[1] && s[2] && s[3]; }

int gfx_textn(const struct font *f, int x, int y, rgb c, const char *s, int n, int dim)
{
	const char *end = s + n;

	for (; *s && s < end; s++) {
		const uint8_t *dots;
		int g, i, j, at;

		if (is_escape(s)) {
			c = escape(s);
			if (dim) c = gfx_mix(c, C_BLACK, dim);
			s += 3;
			continue;
		}
		g = glyph(*s);
		at = f->at[g];
		dots = f->dots;
		for (i = 0; i < f->wide[g]; i++, at += f->h) {
			rgb *p;

			if (x + i < 0 || x + i >= SCREEN_W) continue;
			p = COLUMN(x + i);
			for (j = 0; j < f->h; j++) {
				int a = dots[(at + j) >> 1] >> (((at + j) & 1) * 4) & 15;

				if (a && y + j >= 0 && y + j < SCREEN_H) p[AT(y + j)] = a == 15 ? c : gfx_mix(p[AT(y + j)], c, a + 1);
			}
		}
		x += f->wide[g];
	}
	return x;
}

int gfx_text(const struct font *f, int x, int y, rgb c, const char *s)
{
	return gfx_textn(f, x, y, c, s, 10000, 0);
}

int gfx_width(const struct font *f, const char *s)
{
	int w = 0;

	for (; *s; s++)
		if (is_escape(s)) s += 3;
		else w += f->wide[glyph(*s)];
	return w;
}

int gfx_fit(const struct font *f, const char *s, int w)
{
	int i, x = 0, word = 0;

	for (i = 0; s[i]; i++) {
		if (is_escape(s + i)) { i += 3; continue; }
		if (s[i] == '\n') return i;
		if (s[i] == ' ') word = i;
		x += f->wide[glyph(s[i])];
		if (x > w && s[i] != ' ') return word ? word : i ? i : 1;
	}
	return i;
}

void gfx_shadow(const struct font *f, int x, int y, rgb c, const char *s)
{
	char plain[512];
	int n = 0;

	for (const char *p = s; *p && n < 511; p++)
		if (is_escape(p)) p += 3;
		else plain[n++] = *p;
	plain[n] = 0;
	gfx_text(f, x - 1, y, C_BLACK, plain);
	gfx_text(f, x + 1, y, C_BLACK, plain);
	gfx_text(f, x, y - 1, C_BLACK, plain);
	gfx_text(f, x, y + 1, C_BLACK, plain);
	gfx_text(f, x, y, c, s);
}

void gfx_center(const struct font *f, int x, int y, rgb c, const char *s)
{
	gfx_text(f, x - gfx_width(f, s) / 2, y, c, s);
}

void gfx_right(const struct font *f, int x, int y, rgb c, const char *s)
{
	gfx_text(f, x - gfx_width(f, s), y, c, s);
}

// ---- tiles --------------------------------------------------------------------------------------

#define SIZES 3
#define TILES 384
static uint8_t *sheet;
static int sizes[SIZES];
static const uint8_t *tile_of[SIZES], *cover;
static int cx, cy, cw = SCREEN_W, ch = SCREEN_H;

int tiles_load(const char *path)
{
	FILE *f = fopen(path, "rb");
	long n = 0;
	int i, at = 8;

	if (!f) return 0;
	if (fseek(f, 0, SEEK_END) == 0) n = ftell(f);
	rewind(f);
	sheet = n > 8 && n < 4000000 ? malloc(n) : NULL;
	if (!sheet || fread(sheet, 1, n, f) != (size_t)n || memcmp(sheet, "BTL1\3\0\200\1", 8)) goto bad;
	for (i = 0; i < SIZES; i++) {
		if (at + 2 > n) goto bad;
		sizes[i] = sheet[at] | sheet[at + 1] << 8;
		tile_of[i] = sheet + at + 2;
		if (sizes[i] < 4 || sizes[i] > 64) goto bad;
		at += 2 + sizes[i] * sizes[i] / 2 * TILES;
	}
	if (at + TILES != n) goto bad;
	cover = sheet + at;
	fclose(f);
	return 1;
bad:
	free(sheet);
	sheet = NULL;
	fclose(f);
	return 0;
}

int tile_cover(int t) { return cover[t]; }

void gfx_clip(int x, int y, int w, int h)
{
	cx = x, cy = y, cw = w ? w : SCREEN_W, ch = w ? h : SCREEN_H;
}

static const uint8_t *find(int size, int tile, int *s)
{
	int i;

	for (i = 0; i < SIZES - 1 && sizes[i] != size; i++) { }
	*s = sizes[i];
	return tile_of[i] + tile * (*s * *s / 2);
}

void gfx_tile(int size, int tile, int x, int y, rgb fore, rgb back)
{
	rgb shade[16];
	const uint8_t *d;
	int i, j, s, x0, x1, y0, y1;

	if (!tile || fore == back) {
		int w = size, h = size;

		if (x < cx) w -= cx - x, x = cx;
		if (y < cy) h -= cy - y, y = cy;
		if (x + w > cx + cw) w = cx + cw - x;
		if (y + h > cy + ch) h = cy + ch - y;
		if (w > 0 && h > 0) gfx_fill(x, y, w, h, back);
		return;
	}
	d = find(size, tile, &s);
	for (i = 0; i < 16; i++) shade[i] = gfx_mix(back, fore, i + (i > 7));
	x0 = x < cx ? cx - x : 0, x1 = x + s > cx + cw ? cx + cw - x : s;
	// (from the bottom up, as the panel and the tiles have them)
	y0 = y + s > cy + ch ? y + s - cy - ch : 0, y1 = y < cy ? s - (cy - y) : s;
	if (y0 >= y1) return;
	for (i = x0; i < x1; i++) {
		const uint8_t *p = d + i * s / 2;
		rgb *to = &COLUMN(x + i)[AT(y + s - 1 - y0)];

		if (!y0 && y1 == s)
			for (j = 0; j < s; j += 2, p++) to[j] = shade[*p & 15], to[j + 1] = shade[*p >> 4];
		else
			for (j = y0; j < y1; j++) *to++ = shade[p[j >> 1] >> ((j & 1) * 4) & 15];
	}
}

void gfx_tile_over(int size, int tile, int x, int y, rgb fore)
{
	const uint8_t *d;
	int i, j, s;

	d = find(size, tile, &s);
	for (i = 0; i < s; i++) {
		if (x + i < cx || x + i >= cx + cw) continue;
		for (j = 0; j < s; j++) {
			int a = d[(i * s + j) >> 1] >> ((j & 1) * 4) & 15, yy = y + s - 1 - j;

			if (a && yy >= cy && yy < cy + ch) {
				rgb *p = &COLUMN(x + i)[AT(yy)];

				*p = gfx_mix(*p, fore, a + (a > 7));
			}
		}
	}
}

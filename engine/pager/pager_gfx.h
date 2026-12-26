// pager_gfx.h - drawing into the picture that is shown next
//
// Copyright (C) 2026 Luke Macken
// GNU Affero General Public License version 3 or later; see COPYING.
#ifndef PAGER_GFX_H
#define PAGER_GFX_H

#include <stdint.h>

typedef uint16_t rgb;
#define RGB(r, g, b) ((rgb)(((r) >> 3) << 11 | ((g) >> 2) << 5 | (b) >> 3))

#define C_BLACK  RGB(0, 0, 0)
#define C_WHITE  RGB(255, 255, 255)
#define C_GREY   RGB(150, 150, 160)
#define C_DARK   RGB(76, 76, 90)
#define C_PANEL  RGB(18, 18, 32)
#define C_LINE   RGB(84, 78, 110)
#define C_YELLOW RGB(255, 222, 90)
#define C_ORANGE RGB(255, 140, 40)
#define C_RED    RGB(240, 64, 48)
#define C_GREEN  RGB(80, 220, 90)
#define C_BLUE   RGB(110, 150, 255)
#define C_CYAN   RGB(110, 220, 255)
#define C_VIOLET RGB(200, 130, 255)

struct font { int h; const uint8_t *dots; const uint16_t *at; const uint8_t *wide; };
extern const struct font font_small, font_normal, font_big;
#define LOGO_W 292
#define LOGO_H 130
extern const uint8_t logo_dots[LOGO_W * LOGO_H / 2];    // how black each dot is, of 15: columns, from the bottom up
#define DEGREE "\x7f"
#define MIDDOT "\x80"
#define DOTS   "\x81"
#define TIMES  "\x82"

// Where 0, 0 is the top left corner of the screen. All of it is clipped.
// Text may have Brogue's own colours in it: \x19 and three of 0..100 + 25.
void gfx_fill(int x, int y, int w, int h, rgb c);
void gfx_shade(int x, int y, int w, int h, int of16);           // what is there, darker
void gfx_frame(int x, int y, int w, int h, rgb c);              // one pixel wide
void gfx_box(int x, int y, int w, int h);                       // to write on
void gfx_bar(int x, int y, int w, int h, long of, long all, rgb c);
void gfx_disc(int x, int y, int d, rgb c);                      // a button
void gfx_dot(int x, int y, rgb c);
int gfx_text(const struct font *f, int x, int y, rgb c, const char *s);        // where it ends
int gfx_textn(const struct font *f, int x, int y, rgb c, const char *s, int n, int dim);
void gfx_shadow(const struct font *f, int x, int y, rgb c, const char *s);      // readable on anything
void gfx_center(const struct font *f, int x, int y, rgb c, const char *s);
void gfx_right(const struct font *f, int x, int y, rgb c, const char *s);
int gfx_width(const struct font *f, const char *s);
int gfx_fit(const struct font *f, const char *s, int w);        // how many bytes of it fit into that, at a word's end
rgb gfx_mix(rgb a, rgb b, int of16);                            // 0: a, 16: b
rgb gfx_percent(int r, int g, int b);                           // Brogue's colours
void gfx_clip(int x, int y, int w, int h);                      // for tiles; w 0: the whole screen

int tiles_load(const char *path);                               // 0: they are not there
void gfx_tile(int size, int tile, int x, int y, rgb fore, rgb back);
void gfx_tile_over(int size, int tile, int x, int y, rgb fore); // on what is there
int tile_cover(int tile);                                       // of 16: how much of its cell it fills

#endif

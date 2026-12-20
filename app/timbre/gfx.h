/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * TIMBRE drawing: the UI writes a display list each frame; the rasterizer
 * renders it 16 rows at a time into one small DMA buffer and only sends
 * bands whose pixels changed. */
#ifndef TIMBRE_GFX_H
#define TIMBRE_GFX_H
#include <stdint.h>

#define RGB(r, g, b) (uint16_t)((((r) & 0xf8) << 8) | (((g) & 0xfc) << 3) | ((b) >> 3))
enum {
    C_BACK = RGB(10, 11, 12),
    C_BAR = RGB(23, 25, 28),
    C_LINE = RGB(46, 48, 53),
    C_TEXT = RGB(232, 230, 225),
    C_DIM = RGB(150, 148, 142),
    C_FAINT = RGB(96, 94, 90),
    C_AMBER = RGB(242, 163, 58),
    C_CYAN = RGB(92, 200, 224),
    C_GREEN = RGB(127, 211, 154),
    C_RED = RGB(240, 110, 90),
    C_SEL = RGB(51, 48, 42)
};
/* Glyphs beyond ASCII, usable inside strings */
#define G_CHECK "\x01"
#define G_CROSS "\x02"
#define G_STAR "\x03"
#define G_STAR_OPEN "\x04"
#define G_PLAY "\x05"
#define G_LOCK "\x06"
#define G_UP "\x0e"
#define G_DOWN "\x0f"
#define G_RIGHT "\x10"

void gfx_begin(uint16_t background);
void gfx_fill(int x, int y, int w, int h, uint16_t color);
void gfx_frame(int x, int y, int w, int h, uint16_t color);
void gfx_text(int x, int y, const char *s, unsigned scale, uint16_t color);
/* Centered text and text width in pixels */
unsigned gfx_text_width(const char *s, unsigned scale);
void gfx_text_center(int cx, int y, const char *s, unsigned scale, uint16_t color);
void gfx_text_right(int right, int y, const char *s, unsigned scale, uint16_t color);
void gfx_line(int x0, int y0, int x1, int y1, uint16_t color);
/* polyline in screen space, thick 2 px */
void gfx_poly(const int16_t *xy, unsigned points, uint16_t color);

/* Rasterize band (rows y..y+15) of the current list. */
enum { GFX_BAND_ROWS = 16, GFX_BANDS = 15, GFX_W = 240, GFX_H = 240 };
void gfx_render_band(unsigned band, uint16_t *pixels);
/* Device: push changed bands to the LCD within a time budget. Returns 1 while
 * work remains. */
int gfx_flush(unsigned budget_ms);
void gfx_invalidate(void);
#endif

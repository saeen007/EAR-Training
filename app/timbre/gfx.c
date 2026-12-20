/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * Display list + band rasterizer. 5x7 glyphs adapted from the FM1 Open
 * screen font (same license). */
#include "gfx.h"
#include "fm1.h"
#include "synth.h"

enum { OP_FILL, OP_FRAME, OP_TEXT, OP_LINE, OP_POINT2 };
enum { MAX_OPS = 520, POOL = 3072 };
typedef struct { uint8_t type, scale; int16_t x, y, w, h; uint16_t color, text; } op_t;
static op_t ops[MAX_OPS];
static unsigned op_count;
static char pool[POOL];
static unsigned pool_used;
static uint16_t background;
static uint8_t fresh;

static const uint8_t digits_letters[36][5] = {
    {0x3e, 0x51, 0x49, 0x45, 0x3e}, {0, 0x42, 0x7f, 0x40, 0},       {0x42, 0x61, 0x51, 0x49, 0x46},
    {0x21, 0x41, 0x45, 0x4b, 0x31}, {0x18, 0x14, 0x12, 0x7f, 0x10}, {0x27, 0x45, 0x45, 0x45, 0x39},
    {0x3c, 0x4a, 0x49, 0x49, 0x30}, {0x01, 0x71, 0x09, 0x05, 0x03}, {0x36, 0x49, 0x49, 0x49, 0x36},
    {0x06, 0x49, 0x49, 0x29, 0x1e}, {0x7e, 0x11, 0x11, 0x11, 0x7e}, {0x7f, 0x49, 0x49, 0x49, 0x36},
    {0x3e, 0x41, 0x41, 0x41, 0x22}, {0x7f, 0x41, 0x41, 0x22, 0x1c}, {0x7f, 0x49, 0x49, 0x49, 0x41},
    {0x7f, 0x09, 0x09, 0x09, 0x01}, {0x3e, 0x41, 0x49, 0x49, 0x7a}, {0x7f, 0x08, 0x08, 0x08, 0x7f},
    {0, 0x41, 0x7f, 0x41, 0},       {0x20, 0x40, 0x41, 0x3f, 0x01}, {0x7f, 0x08, 0x14, 0x22, 0x41},
    {0x7f, 0x40, 0x40, 0x40, 0x40}, {0x7f, 0x02, 0x0c, 0x02, 0x7f}, {0x7f, 0x04, 0x08, 0x10, 0x7f},
    {0x3e, 0x41, 0x41, 0x41, 0x3e}, {0x7f, 0x09, 0x09, 0x09, 0x06}, {0x3e, 0x41, 0x51, 0x21, 0x5e},
    {0x7f, 0x09, 0x19, 0x29, 0x46}, {0x46, 0x49, 0x49, 0x49, 0x31}, {0x01, 0x01, 0x7f, 0x01, 0x01},
    {0x3f, 0x40, 0x40, 0x40, 0x3f}, {0x1f, 0x20, 0x40, 0x20, 0x1f}, {0x3f, 0x40, 0x38, 0x40, 0x3f},
    {0x63, 0x14, 0x08, 0x14, 0x63}, {0x07, 0x08, 0x70, 0x08, 0x07}, {0x61, 0x51, 0x49, 0x45, 0x43}};
static const uint8_t extra[][6] = {
    {45, 8, 8, 8, 8, 8}, {47, 0x60, 0x18, 6, 1, 0}, {43, 8, 8, 0x3e, 8, 8},
    {35, 0x14, 0x7f, 0x14, 0x7f, 0x14}, {37, 0x63, 0x13, 8, 0x64, 0x63},
    {62, 0x41, 0x22, 0x14, 8, 0}, {63, 2, 1, 0x51, 9, 6},
    {33, 0, 0, 0x5f, 0, 0}, {34, 0, 7, 0, 7, 0}, {36, 0x24, 0x2a, 0x7f, 0x2a, 0x12},
    {38, 0x36, 0x49, 0x55, 0x22, 0x50}, {39, 0, 5, 3, 0, 0}, {40, 0, 0x1c, 0x22, 0x41, 0},
    {41, 0, 0x41, 0x22, 0x1c, 0}, {42, 0x14, 8, 0x3e, 8, 0x14}, {44, 0, 0x50, 0x30, 0, 0},
    {46, 0, 0x60, 0x60, 0, 0}, {58, 0, 0x36, 0x36, 0, 0}, {59, 0, 0x56, 0x36, 0, 0},
    {60, 8, 0x14, 0x22, 0x41, 0}, {61, 0x14, 0x14, 0x14, 0x14, 0x14},
    {64, 0x32, 0x49, 0x79, 0x41, 0x3e}, {91, 0, 0x7f, 0x41, 0x41, 0},
    {93, 0, 0x41, 0x41, 0x7f, 0}, {95, 0x40, 0x40, 0x40, 0x40, 0x40},
    /* TIMBRE glyphs */
    {1, 0x10, 0x20, 0x10, 0x08, 0x04},   /* check */
    {2, 0x22, 0x14, 0x08, 0x14, 0x22},   /* cross */
    {3, 0x24, 0x1c, 0x0f, 0x1c, 0x24},   /* star */
    {4, 0x24, 0x14, 0x03, 0x14, 0x24},   /* open star */
    {5, 0x7f, 0x3e, 0x1c, 0x08, 0},      /* play */
    {6, 0x7c, 0x7a, 0x7a, 0x7a, 0x7c},   /* lock */
    {14, 0x04, 0x02, 0x7f, 0x02, 0x04},  /* up */
    {15, 0x10, 0x20, 0x7f, 0x20, 0x10},  /* down */
    {16, 0x08, 0x08, 0x3e, 0x1c, 0x08},  /* right arrow */
};
static const uint8_t *glyph(char c)
{
    static const uint8_t blank[5] = {0};
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    if (c >= '0' && c <= '9') return digits_letters[c - '0'];
    if (c >= 'A' && c <= 'Z') return digits_letters[10 + c - 'A'];
    for (unsigned i = 0; i < sizeof extra / sizeof extra[0]; ++i)
        if ((uint8_t)c == extra[i][0]) return extra[i] + 1;
    return blank;
}

static op_t *push(unsigned type)
{
    if (op_count >= MAX_OPS) return 0;
    op_t *o = &ops[op_count++];
    o->type = (uint8_t)type; o->scale = 1; o->text = 0;
    return o;
}
void gfx_begin(uint16_t bg) { op_count = 0; pool_used = 0; background = bg; fresh = 1; }
void gfx_fill(int x, int y, int w, int h, uint16_t c)
{
    op_t *o = push(OP_FILL);
    if (o) { o->x = (int16_t)x; o->y = (int16_t)y; o->w = (int16_t)w; o->h = (int16_t)h; o->color = c; }
}
void gfx_frame(int x, int y, int w, int h, uint16_t c)
{
    gfx_fill(x, y, w, 1, c); gfx_fill(x, y + h - 1, w, 1, c);
    gfx_fill(x, y, 1, h, c); gfx_fill(x + w - 1, y, 1, h, c);
}
void gfx_text(int x, int y, const char *s, unsigned scale, uint16_t c)
{
    unsigned n = 0;
    while (s[n]) ++n;
    if (!n || pool_used + n + 1 > POOL) return;
    op_t *o = push(OP_TEXT);
    if (!o) return;
    o->x = (int16_t)x; o->y = (int16_t)y; o->scale = (uint8_t)(scale ? scale : 1); o->color = c;
    o->text = (uint16_t)pool_used;
    for (unsigned i = 0; i <= n; ++i) pool[pool_used + i] = s[i];
    pool_used += n + 1;
    o->w = (int16_t)(6 * n * o->scale); o->h = (int16_t)(7 * o->scale);
}
unsigned gfx_text_width(const char *s, unsigned scale)
{
    unsigned n = 0;
    while (s[n]) ++n;
    return n ? (6U * n - 1U) * scale : 0;
}
void gfx_text_center(int cx, int y, const char *s, unsigned scale, uint16_t c)
{
    gfx_text(cx - (int)gfx_text_width(s, scale) / 2, y, s, scale, c);
}
void gfx_text_right(int r, int y, const char *s, unsigned scale, uint16_t c)
{
    gfx_text(r - (int)gfx_text_width(s, scale), y, s, scale, c);
}
void gfx_line(int x0, int y0, int x1, int y1, uint16_t c)
{
    op_t *o = push(OP_LINE);
    if (o) { o->x = (int16_t)x0; o->y = (int16_t)y0; o->w = (int16_t)x1; o->h = (int16_t)y1; o->color = c; }
}
void gfx_poly(const int16_t *xy, unsigned n, uint16_t c)
{
    for (unsigned i = 1; i < n; ++i) {
        op_t *o = push(OP_POINT2);
        if (!o) return;
        o->x = xy[2 * i - 2]; o->y = xy[2 * i - 1]; o->w = xy[2 * i]; o->h = xy[2 * i + 1]; o->color = c;
    }
}

/* ---- Rasterizer ---- */
static void band_fill(uint16_t *px, int top, int x, int y, int w, int h, uint16_t c)
{
    int x0 = x < 0 ? 0 : x, x1 = x + w > GFX_W ? GFX_W : x + w;
    int y0 = y < top ? top : y, y1 = y + h > top + GFX_BAND_ROWS ? top + GFX_BAND_ROWS : y + h;
    for (int r = y0; r < y1; ++r)
        for (int k = x0; k < x1; ++k) px[(r - top) * GFX_W + k] = c;
}
static void band_line(uint16_t *px, int top, int x0, int y0, int x1, int y1, uint16_t c, int thick)
{
    int lo = y0 < y1 ? y0 : y1, hi = y0 < y1 ? y1 : y0;
    if (hi + thick < top || lo > top + GFX_BAND_ROWS) return;
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        band_fill(px, top, x0, y0, thick, thick, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
void gfx_render_band(unsigned band, uint16_t *px)
{
    int top = (int)band * GFX_BAND_ROWS;
    for (unsigned i = 0; i < GFX_W * GFX_BAND_ROWS; ++i) px[i] = background;
    for (unsigned i = 0; i < op_count; ++i) {
        const op_t *o = &ops[i];
        switch (o->type) {
        case OP_FILL:
            if (o->y < top + GFX_BAND_ROWS && o->y + o->h > top) band_fill(px, top, o->x, o->y, o->w, o->h, o->color);
            break;
        case OP_LINE: band_line(px, top, o->x, o->y, o->w, o->h, o->color, 1); break;
        case OP_POINT2: band_line(px, top, o->x, o->y, o->w, o->h, o->color, 2); break;
        case OP_TEXT: {
            if (o->y >= top + GFX_BAND_ROWS || o->y + o->h <= top) break;
            const char *s = pool + o->text;
            int x = o->x, sc = o->scale;
            for (; *s; ++s, x += 6 * sc) {
                if (x >= GFX_W) break;
                if (x + 5 * sc <= 0 || *s == ' ') continue;
                const uint8_t *g = glyph(*s);
                for (int col = 0; col < 5; ++col) {
                    unsigned bits = g[col];
                    if (!bits) continue;
                    for (int row = 0; row < 7; ++row)
                        if (bits & (1u << row)) band_fill(px, top, x + col * sc, o->y + row * sc, sc, sc, o->color);
                }
            }
            break;
        }
        default: break;
        }
    }
}

/* ---- Device flush ---- */
#ifndef TIMBRE_NO_LCD
static uint16_t band_pixels[GFX_W * GFX_BAND_ROWS];
static uint32_t shown[GFX_BANDS];
static uint16_t dirty;
static unsigned next_band;
void gfx_invalidate(void) { for (unsigned i = 0; i < GFX_BANDS; ++i) shown[i] = 0; dirty = 0x7fff; }
int gfx_flush(unsigned budget_ms)
{
    uint32_t start = fm1_millis();
    if (fresh) { dirty = 0x7fff; fresh = 0; }
    while (dirty) {
        int pending = fm1_screen_pending();
        if (pending > 0) return 1;
        if (pending < 0) gfx_invalidate();
        unsigned b = next_band;
        while (!(dirty & (1u << b))) b = (b + 1) % GFX_BANDS;
        dirty &= (uint16_t)~(1u << b);
        next_band = (b + 1) % GFX_BANDS;
        tb_audio_pump();   /* keep audio ahead while drawing */
        gfx_render_band(b, band_pixels);
        uint32_t h = 2166136261u;
        for (unsigned i = 0; i < GFX_W * GFX_BAND_ROWS; ++i) h = (h ^ band_pixels[i]) * 16777619u;
        if (h != shown[b]) {
            if (fm1_screen_submit(0, b * GFX_BAND_ROWS, GFX_W, GFX_BAND_ROWS, band_pixels, GFX_W * GFX_BAND_ROWS) == 0)
                shown[b] = h;
            else { dirty |= (uint16_t)(1u << b); return 1; }
        }
        if (fm1_millis() - start >= budget_ms) break;
    }
    return dirty != 0;
}
#endif

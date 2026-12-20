/* TIMBRE browser simulator: the real firmware UI and engine, with the FM-1
 * board services replaced by memory the web page reads and writes. */
#include "fm1.h"
#include "../app/timbre/synth.h"
#include <stdint.h>
#include <stddef.h>
#define EXPORT(name) __attribute__((export_name(name)))

void groove_screen_init(void);
void groove_screen_control(void);

/* libc pieces the compiler may call */
void *memset(void *d, int c, size_t n) { unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
void *memmove(void *d, const void *s, size_t n)
{
    unsigned char *p = d; const unsigned char *q = s;
    if (p < q) while (n--) *p++ = *q++; else { p += n; q += n; while (n--) *--p = *--q; }
    return d;
}

static uint32_t now_ms;
static struct fm1_controls in;
static uint16_t fb[240 * 240];
static uint8_t leds[41];
static uint32_t fb_serial, flash_serial;
static uint8_t flash[536576];
static float audio_out[256];
static int32_t pcm[256];

uint32_t fm1_millis(void) { return now_ms; }
void fm1_controls_init(void) {}
void fm1_controls_read(struct fm1_controls *s) { *s = in; for (unsigned i = 0; i < 7; ++i) in.encoders[i] = 0; }
void fm1_led_set(unsigned key, int on) { if (key < 41) leds[key] = (uint8_t)(on != 0); }
void fm1_screen_init(void) {}
int fm1_screen_pending(void) { return 0; }
int fm1_screen_submit(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t *px, size_t count)
{
    if (x + w > 240 || y + h > 240 || count < w * h) return -1;
    for (unsigned r = 0; r < h; ++r)
        for (unsigned c = 0; c < w; ++c) fb[(y + r) * 240 + x + c] = px[r * w + c];
    ++fb_serial;
    return 0;
}
uint32_t fm1_device_clock(void) { return 160000000u; }
void fm1_audio_stats_read(struct fm1_audio_stats *s) { s->blocks = s->short_intervals = s->overruns = s->peak_ticks = 0; }
uint32_t fm1_flash_size(void) { return sizeof flash; }
int fm1_flash_read(uint32_t o, void *d, size_t n) { if (o + n > sizeof flash) return -1; memcpy(d, flash + o, n); return 0; }
int fm1_flash_erase(uint32_t o) { if (o % 4096u || o + 4096u > sizeof flash) return -1; memset(flash + o, 0xff, 4096); ++flash_serial; return 0; }
int fm1_flash_write(uint32_t o, const void *d, size_t n)
{
    if (o + n > sizeof flash) return -1;
    memcpy(flash + o, d, n); ++flash_serial; return 0;
}

EXPORT("sim_flash") uint8_t *sim_flash(void) { return flash; }
EXPORT("sim_flash_serial") uint32_t sim_flash_serial(void) { return flash_serial; }
EXPORT("sim_flash_erased") void sim_flash_erased(void) { memset(flash, 0xff, sizeof flash); }
EXPORT("sim_init") void sim_init(uint32_t ms) { now_ms = ms; in.knob = 800; groove_screen_init(); }
EXPORT("sim_tick") void sim_tick(uint32_t ms, uint32_t buttons, uint32_t keys, uint32_t knob)
{
    now_ms = ms; in.buttons = buttons; in.keys = keys; in.knob = (uint16_t)knob;
    groove_screen_control();
}
void timbre_free_play(void);
EXPORT("sim_free_play") void sim_free_play(void) { timbre_free_play(); }
EXPORT("sim_encoder") void sim_encoder(unsigned i, int delta) { if (i < 7) in.encoders[i] = (int16_t)(in.encoders[i] + delta); }
EXPORT("sim_render") float *sim_render(void)
{
    tb_audio_pump();
    tb_audio_pop(pcm);
    float g = (float)tb_master_level() / 127.0f;
    for (unsigned i = 0; i < 256; ++i) audio_out[i] = (float)pcm[i] * (g / 8388608.0f);
    return audio_out;
}
EXPORT("sim_fb") uint16_t *sim_fb(void) { return fb; }
EXPORT("sim_fb_serial") uint32_t sim_fb_serial(void) { return fb_serial; }
EXPORT("sim_leds") uint8_t *sim_leds(void) { return leds; }

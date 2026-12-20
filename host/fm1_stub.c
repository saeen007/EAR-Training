/* Desktop stand-ins for the FM-1 SDK services used by TIMBRE. */
#include "fm1.h"
#include <string.h>
#include <stdio.h>
uint32_t stub_ms;
struct fm1_controls stub_in;
uint16_t stub_fb[240 * 240];
uint8_t stub_led[41];
unsigned stub_submits, stub_flash_writes;
static uint8_t flash[536576];
uint32_t fm1_millis(void) { return stub_ms; }
void fm1_controls_init(void) {}
void fm1_controls_read(struct fm1_controls *s) { *s = stub_in; memset(stub_in.encoders, 0, sizeof stub_in.encoders); }
void fm1_led_set(unsigned key, int on) { if (key < 41) stub_led[key] = (uint8_t)on; }
void fm1_screen_init(void) { memset(stub_fb, 0, sizeof stub_fb); }
int fm1_screen_pending(void) { return 0; }
int fm1_screen_submit(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t *px, size_t count)
{
    if (x + w > 240 || y + h > 240 || count < w * h) return -1;
    for (unsigned r = 0; r < h; ++r) memcpy(&stub_fb[(y + r) * 240 + x], &px[r * w], w * 2);
    ++stub_submits; return 0;
}
uint32_t fm1_flash_size(void) { return sizeof flash; }
int fm1_flash_read(uint32_t o, void *d, size_t n) { if (o + n > sizeof flash) return -1; memcpy(d, flash + o, n); return 0; }
int fm1_flash_erase(uint32_t o) { if (o % 4096 || o + 4096 > sizeof flash) return -1; memset(flash + o, 0xff, 4096); return 0; }
int fm1_flash_write(uint32_t o, const void *d, size_t n)
{
    if (o + n > sizeof flash) return -1;
    const uint8_t *b = d;
    for (size_t i = 0; i < n; ++i) { if ((flash[o + i] & b[i]) != b[i]) return FM1_FLASH_NEEDS_ERASE; flash[o + i] = b[i]; }
    ++stub_flash_writes; return 0;
}
void stub_flash_clear(void) { memset(flash, 0xff, sizeof flash); }
void stub_save_ppm(const char *path)
{
    FILE *f = fopen(path, "wb"); fprintf(f, "P6\n240 240\n255\n");
    for (int i = 0; i < 240 * 240; ++i) {
        uint16_t c = stub_fb[i];
        unsigned char rgb[3] = {(unsigned char)((c >> 11) << 3), (unsigned char)(((c >> 5) & 63) << 2), (unsigned char)((c & 31) << 3)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}
unsigned stub_overruns;
void fm1_audio_stats_read(struct fm1_audio_stats *s) { s->blocks = 0; s->short_intervals = 0; s->overruns = stub_overruns; s->peak_ticks = 0; }
uint32_t fm1_device_clock(void) { return 160000000u; }

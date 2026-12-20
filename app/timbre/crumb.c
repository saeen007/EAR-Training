#include "crumb.h"

#if defined(FM1_HOST_TEST) && !defined(TB_CRUMB_REAL)
/* desktop tests: breadcrumbs off */
volatile uint8_t tb_crumb_armed;
void tb_crumb(unsigned id) { (void)id; }
void tb_crumb_block(void) {}
void tb_crumb_arm(void) {}
void tb_crumb_rearm(void) {}
void tb_crumb_boot(void) {}
unsigned tb_crumb_last(void) { return 0; }
unsigned tb_crumb_blocks(void) { return 0; }
#else
#include "fm1.h"

/* The sector just below TIMBRE's progress sectors, inside the stock sample
 * area that TIMBRE doesn't use. Bytes 0..1023: step numbers. 1024..2047: one
 * byte per completed audio block. */
#define CRUMB_SECTOR (536576u - 4096u - 4u * 4096u - 2u * 4096u - 4096u)
#define CK_BYTES 1024u
#define BLK_BYTES 1024u

volatile uint8_t tb_crumb_armed;
static unsigned hi, pos_ck, pos_blk, armed_once, usable_flash;
static unsigned last_ck, last_blocks;

void tb_crumb_boot(void)
{
    if (fm1_flash_size() < CRUMB_SECTOR + 4096u) return;
    uint8_t buf[64];
    int dirty = 0;
    for (unsigned off = 0; off < CK_BYTES + BLK_BYTES; off += sizeof buf) {
        if (fm1_flash_read(CRUMB_SECTOR + off, buf, sizeof buf) != FM1_FLASH_OK) return;
        for (unsigned i = 0; i < sizeof buf; ++i) {
            if (buf[i] == 0xFF) continue;
            dirty = 1;
            if (off < CK_BYTES) last_ck = buf[i];
            else ++last_blocks;
        }
    }
    if (dirty && fm1_flash_erase(CRUMB_SECTOR) != FM1_FLASH_OK) return;
    usable_flash = 1;
}

void tb_crumb_arm(void)
{
    if (armed_once || !usable_flash) return;
    armed_once = 1;
    tb_crumb_armed = 1;
}

void tb_crumb_rearm(void)
{
    if (!usable_flash) return;
    armed_once = 1;
    pos_blk = 0;   /* block ticks restart; step numbers keep rising */
    tb_crumb_armed = 1;
}

void tb_crumb(unsigned id)
{
    if (!tb_crumb_armed || id <= hi || pos_ck >= CK_BYTES) return;
    hi = id;
    uint8_t b = (uint8_t)id;
    fm1_flash_write(CRUMB_SECTOR + pos_ck++, &b, 1);
}

void tb_crumb_block(void)
{
    if (!tb_crumb_armed) return;
    if (pos_blk >= BLK_BYTES) { tb_crumb_armed = 0; return; }
    uint8_t b = 0;
    fm1_flash_write(CRUMB_SECTOR + CK_BYTES + pos_blk++, &b, 1);
}

unsigned tb_crumb_last(void) { return last_ck; }
unsigned tb_crumb_blocks(void) { return last_blocks; }
#endif

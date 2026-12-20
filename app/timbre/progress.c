/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#include "progress.h"
#include "fm1.h"

#define MAGIC 0x52424d54u /* 'TMBR' */
#define VERSION 1u
/* Two sectors just below the DX7 voice library, at the top of the area the
 * stock firmware uses for its sample bank. TIMBRE does not use samples. */
#define SECTOR_A (536576u - 4096u - 4u * 4096u - 2u * 4096u)
#define SECTOR_B (SECTOR_A + 4096u)

uint32_t tb_crc32(const void *data, unsigned n)
{
    const uint8_t *b = (const uint8_t *)data;
    uint32_t c = 0xffffffffu;
    while (n--) {
        c ^= *b++;
        for (unsigned k = 0; k < 8; ++k) c = c & 1u ? (c >> 1) ^ 0xedb88320u : c >> 1;
    }
    return ~c;
}
void tb_progress_defaults(tb_progress_t *p)
{
    uint8_t *b = (uint8_t *)p;
    for (unsigned i = 0; i < sizeof *p; ++i) b[i] = 0;
    p->magic = MAGIC; p->version = VERSION; p->difficulty = 1;
}
static int read_valid(uint32_t at, tb_progress_t *p)
{
    if (fm1_flash_read(at, p, sizeof *p) != FM1_FLASH_OK) return 0;
    return p->magic == MAGIC && p->version == VERSION && p->crc == tb_crc32(p, sizeof *p - 4);
}
static int usable(void) { return fm1_flash_size() >= SECTOR_B + 4096u; }
int tb_progress_load(tb_progress_t *p)
{
    tb_progress_defaults(p);
    if (!usable()) return -1;
    tb_progress_t a, b;
    int va = read_valid(SECTOR_A, &a), vb = read_valid(SECTOR_B, &b);
    if (!va && !vb) return -1;
    if (va && vb) *p = (int16_t)(a.sequence - b.sequence) > 0 ? a : b;
    else *p = va ? a : b;
    if (p->difficulty > 2) p->difficulty = 1;
    return 0;
}
int tb_progress_save(tb_progress_t *p)
{
    if (!usable()) return -1;
    tb_progress_t a, b;
    int va = read_valid(SECTOR_A, &a), vb = read_valid(SECTOR_B, &b);
    /* Write over the older (or invalid) copy. */
    uint32_t at = !va ? SECTOR_A : !vb ? SECTOR_B : (int16_t)(a.sequence - b.sequence) > 0 ? SECTOR_B : SECTOR_A;
    uint16_t newest = va && vb ? ((int16_t)(a.sequence - b.sequence) > 0 ? a.sequence : b.sequence) : va ? a.sequence : vb ? b.sequence : 0;
    p->magic = MAGIC; p->version = VERSION;
    p->sequence = (uint16_t)(newest + 1u);
    p->crc = tb_crc32(p, sizeof *p - 4);
    if (fm1_flash_erase(at) != FM1_FLASH_OK) return -2;
    if (fm1_flash_write(at, p, sizeof *p) != FM1_FLASH_OK) return -3;
    return 0;
}

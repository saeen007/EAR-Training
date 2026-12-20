/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * TIMBRE progress: stars per challenge and settings, kept in two flash
 * sectors with a sequence number and CRC so a power cut never loses both. */
#ifndef TIMBRE_PROGRESS_H
#define TIMBRE_PROGRESS_H
#include <stdint.h>

enum { TB_SAVE_LESSONS = 16, TB_SAVE_CHALLENGES = 8 };
typedef struct {
    uint32_t magic;
    uint16_t version, sequence;
    uint8_t difficulty, unlock_all, last_lesson, last_challenge;
    uint8_t stars[TB_SAVE_LESSONS][TB_SAVE_CHALLENGES]; /* 0 = not matched yet, 1..3 */
    uint8_t reserved[16];
    uint32_t crc;
} tb_progress_t;

void tb_progress_defaults(tb_progress_t *p);
int tb_progress_load(tb_progress_t *p);   /* 0 loaded, <0 defaults used */
int tb_progress_save(tb_progress_t *p);   /* control task only */
uint32_t tb_crc32(const void *data, unsigned bytes);
#endif

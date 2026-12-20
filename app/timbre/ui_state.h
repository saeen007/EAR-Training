/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * TIMBRE screen state (exposed for the desktop test harness). */
#ifndef TIMBRE_UI_STATE_H
#define TIMBRE_UI_STATE_H
#include <stdint.h>

enum { S_BOOT, S_MAP, S_INTRO, S_EDIT, S_RESULT, S_HINT, S_MATCHED, S_SETTINGS };
enum { TB_UI_MAX_PAGES = 32 };
typedef struct {
    uint8_t screen, return_screen, lesson, challenge, map_cursor, map_challenge;
    uint8_t attempts, hints, hint_level, stars, phrase, playing, dirty;
    uint8_t page, page_count, save_used, master_seen;
    int8_t octave;
    struct { uint8_t group, page; } pages[TB_UI_MAX_PAGES];
    char notice[40];
    uint32_t notice_until, touched_at, rec_down_at, save_down_at, boot_at, frame_at;
    uint32_t matched_at;   /* when the current sound was matched; 0 = no auto advance */
    int16_t touched;
    uint16_t master_adc;
    uint32_t prev_keys, prev_buttons;
    uint8_t key_note[27];
    uint8_t enc_speed[7];
    int8_t enc_dir[7];
    uint32_t enc_time[7];
    uint64_t led_cache;
    uint32_t guard_at, overruns, underruns;
} tb_ui_t;
#endif

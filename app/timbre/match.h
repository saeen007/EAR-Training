/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * TIMBRE match checking. Targets are made with this same engine, so a match
 * is judged on settings, in units that follow hearing (pot curves are
 * exponential for Hz and seconds), and only for settings you can hear. */
#ifndef TIMBRE_MATCH_H
#define TIMBRE_MATCH_H
#include <stdint.h>
#include "params.h"

enum { DIFF_EASY, DIFF_NORMAL, DIFF_HARD, DIFF_COUNT };
enum { TB_MAX_WRONG = 8 };
typedef struct {
    int16_t param;   /* parameter id; for a modulation slot, its DEST param */
    int8_t dir;      /* +1 yours is higher, -1 lower, 0 a different choice */
} tb_wrong_t;
typedef struct {
    uint8_t pass, checked, correct, wrong_count;
    tb_wrong_t wrong[TB_MAX_WRONG];
    uint8_t right[24];  /* params judged correct, for the result screen */
    uint8_t right_count;
} tb_match_t;

/* edit: -1 terminated list of params the player could change. */
void tb_match(const uint8_t target[P_COUNT], const uint8_t user[P_COUNT],
              const int16_t *edit, unsigned difficulty, tb_match_t *result);
int tb_param_relevant(const uint8_t patch[P_COUNT], unsigned param);
unsigned tb_tolerance(unsigned param, unsigned difficulty);

/* Hints, three levels: 1 what to listen for, 2 which control, 3 which way. */
void tb_hint(const tb_match_t *m, unsigned level, char line1[40], char line2[40], char line3[40]);
/* A short verdict for one wrong setting, e.g. "CUTOFF: TOO BRIGHT". */
void tb_wrong_text(const tb_wrong_t *w, char out[40]);
const char *tb_param_title(unsigned param); /* e.g. "OSC 1 WAVE" */
#endif

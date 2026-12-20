/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * TIMBRE curriculum: lessons of target sounds, each unlocking new controls. */
#ifndef TIMBRE_LESSONS_H
#define TIMBRE_LESSONS_H
#include <stdint.h>
#include "params.h"

typedef struct { uint8_t param, value; } tb_set_t;
typedef struct {
    const char *name;
    uint8_t phrase;
    uint8_t count;
    const tb_set_t *sets;     /* target values on top of the lesson base */
} tb_challenge_t;
typedef struct {
    const char *title;
    const char *intro;        /* what this lesson teaches, about 3 short lines */
    const int16_t *edit;      /* editable params, -1 terminated */
    uint8_t base_count;
    const tb_set_t *base;     /* shared by target and user */
    uint8_t count;
    const tb_challenge_t *challenges;
} tb_lesson_t;

enum { TB_MAX_CHALLENGES = 8 };
unsigned tb_lesson_count(void);
const tb_lesson_t *tb_lesson(unsigned index);
/* Build the target and the user's starting patch for a challenge. The user
 * patch equals the target except the lesson's editable controls, which start
 * from neutral values that are guaranteed not to match already. */
void tb_challenge_build(unsigned lesson, unsigned challenge, unsigned difficulty,
                        uint8_t target[P_COUNT], uint8_t user[P_COUNT]);
int tb_lesson_edits(const tb_lesson_t *lesson, unsigned param);
#endif

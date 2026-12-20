/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * TIMBRE: sound-matching trainer for the M-VAVE FM-1.
 * Patch parameters. Every value is a small integer "pot position" 0..max,
 * so a patch is a flat byte array that is cheap to compare, store and share
 * between the control task and the audio interrupt. */
#ifndef TIMBRE_PARAMS_H
#define TIMBRE_PARAMS_H
#include <stdint.h>

enum {
    /* Oscillator 1 */
    P_O1_WAVE, P_O1_OCT, P_O1_SEMI, P_O1_FINE, P_O1_PW, P_O1_LVL, P_O1_ROUTE,
    /* Oscillator 2 */
    P_O2_WAVE, P_O2_OCT, P_O2_SEMI, P_O2_FINE, P_O2_PW, P_O2_LVL, P_O2_ROUTE, P_O2_SYNC,
    /* Sub oscillator (follows oscillator 1) and noise */
    P_SUB_LVL, P_SUB_OCT, P_SUB_WAVE, P_SUB_ROUTE,
    P_NZ_LVL, P_NZ_COLOR, P_NZ_ROUTE,
    /* Unison */
    P_UNI_VOICES, P_UNI_DETUNE, P_UNI_BLEND, P_UNI_SPREAD,
    /* Voice */
    P_MODE, P_GLIDE, P_VEL, P_VOLUME,
    /* Filters */
    P_F1_TYPE, P_F1_CUT, P_F1_RES, P_F1_DRIVE, P_F1_ENV, P_F1_KEY,
    P_F2_TYPE, P_F2_CUT, P_F2_RES, P_F2_DRIVE, P_F2_ENV, P_F2_KEY,
    P_F_ROUTE, P_F_BAL,
    /* Envelopes */
    P_AE_A, P_AE_D, P_AE_S, P_AE_R,
    P_E2_A, P_E2_D, P_E2_S, P_E2_R,
    /* LFOs */
    P_L1_WAVE, P_L1_RATE, P_L1_RETRIG, P_L1_FADE,
    P_L2_WAVE, P_L2_RATE, P_L2_RETRIG, P_L2_FADE,
    /* Modulation matrix: 8 slots of source, destination, amount */
    P_M1_SRC, P_M1_DST, P_M1_AMT,
    P_M2_SRC, P_M2_DST, P_M2_AMT,
    P_M3_SRC, P_M3_DST, P_M3_AMT,
    P_M4_SRC, P_M4_DST, P_M4_AMT,
    P_M5_SRC, P_M5_DST, P_M5_AMT,
    P_M6_SRC, P_M6_DST, P_M6_AMT,
    P_M7_SRC, P_M7_DST, P_M7_AMT,
    P_M8_SRC, P_M8_DST, P_M8_AMT,
    /* Effects */
    P_CH_MIX, P_CH_RATE, P_CH_DEPTH,
    P_DL_MIX, P_DL_TIME, P_DL_FDBK,
    P_COUNT
};
enum { TB_MOD_SLOTS = 8 };
#define P_MOD_SRC(slot) (P_M1_SRC + 3 * (slot))
#define P_MOD_DST(slot) (P_M1_DST + 3 * (slot))
#define P_MOD_AMT(slot) (P_M1_AMT + 3 * (slot))

/* Value meanings */
enum { WAVE_SIN, WAVE_TRI, WAVE_SAW, WAVE_SQR };
enum { ROUTE_F1, ROUTE_F2, ROUTE_BOTH };
enum { FT_LP12, FT_LP24, FT_BP, FT_HP };
enum { FROUTE_PAR, FROUTE_SER };
enum { MODE_POLY, MODE_MONO, MODE_LEGATO };
enum { LW_SIN, LW_TRI, LW_SAW, LW_SQR, LW_SH };
enum { SUBW_SQR, SUBW_SIN };
enum { MS_OFF, MS_LFO1, MS_LFO2, MS_ENV2, MS_AMPENV, MS_VEL, MS_KEY, MS_WHEEL, MS_RANDOM, MS_COUNT };
enum {
    MD_OFF, MD_PITCH, MD_O1_PITCH, MD_O2_PITCH, MD_PW1, MD_PW2,
    MD_O1_LVL, MD_O2_LVL, MD_SUB_LVL, MD_NZ_LVL,
    MD_CUT1, MD_CUT2, MD_CUT_BOTH, MD_RES1, MD_RES2,
    MD_L1_RATE, MD_L2_RATE, MD_AMP, MD_PAN, MD_DETUNE, MD_COUNT
};

/* Display formats */
enum {
    FMT_NUM,    /* 0..max */
    FMT_LIST,   /* names[] */
    FMT_OCT,    /* -3..+3 */
    FMT_SEMI,   /* -12..+12 */
    FMT_CENTS,  /* -50..+50 */
    FMT_PCT,    /* 0..100 % */
    FMT_BIP,    /* -63..+63, centre 64 */
    FMT_PW,     /* 5..95 % */
    FMT_CUT,    /* Hz */
    FMT_TIME,   /* envelope time */
    FMT_LFOHZ,  /* LFO rate */
    FMT_GLIDE,  /* glide time */
    FMT_DLY,    /* delay time */
    FMT_VOICES  /* 1..7 */
};
/* How closely a value must match. Pot curves are chosen so one step sounds
 * about the same anywhere on the knob (exponential Hz and seconds). */
enum { TOL_EXACT, TOL_LEVEL, TOL_FREQ, TOL_TIME, TOL_FINE, TOL_BIP, TOL_WIDE };

typedef struct {
    const char *name;   /* short knob label, at most 6 characters */
    const char *longname;
    uint8_t max, def, fmt, tol;
    const char *const *names;
} tb_param_t;

const tb_param_t *tb_param(unsigned id);
/* Write a short display value, at most 7 characters plus terminator. */
void tb_param_format(unsigned id, unsigned value, char out[12]);
void tb_patch_init(uint8_t patch[P_COUNT]);
int tb_patch_valid(const uint8_t patch[P_COUNT]);

/* Pages of four knobs, grouped under the top-row buttons. */
enum { GROUP_OSC, GROUP_FILTER, GROUP_ENV, GROUP_LFO, GROUP_FX, GROUP_COUNT };
typedef struct { const char *title; int16_t knob[4]; } tb_page_t;
unsigned tb_group_pages(unsigned group);
const tb_page_t *tb_group_page(unsigned group, unsigned page);
const char *tb_group_name(unsigned group);
#endif

/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * TIMBRE curriculum. Each lesson unlocks a few controls; each challenge is a
 * target sound built from the lesson base plus a handful of settings. */
#include "lessons.h"
#include "match.h"
#include "synth.h"

#define SETS(...) (const tb_set_t[]){__VA_ARGS__}
#define NSETS(...) (uint8_t)(sizeof((const tb_set_t[]){__VA_ARGS__}) / sizeof(tb_set_t))
#define CH(name, phrase, ...) {name, phrase, NSETS(__VA_ARGS__), SETS(__VA_ARGS__)}
#define EDIT(...) (const int16_t[]){__VA_ARGS__, -1}
#define BASE(...) NSETS(__VA_ARGS__), SETS(__VA_ARGS__)
#define CHALLENGES(...) (uint8_t)(sizeof((const tb_challenge_t[]){__VA_ARGS__}) / sizeof(tb_challenge_t)), (const tb_challenge_t[]){__VA_ARGS__}

static const tb_lesson_t lessons[] = {
    {"WAVEFORMS",
     "EVERY SOUND STARTS AS A WAVE.\nSINE IS PURE, TRIANGLE IS SOFT,\nSQUARE IS HOLLOW, SAW IS BUZZY.",
     EDIT(P_O1_WAVE),
     BASE({P_AE_R, 30}, {P_F1_CUT, 112}),
     CHALLENGES(CH("PURE TONE", PHRASE_HELD, {P_O1_WAVE, WAVE_SIN}),
                CH("HOLLOW", PHRASE_HELD, {P_O1_WAVE, WAVE_SQR}),
                CH("BUZZY", PHRASE_MELODY, {P_O1_WAVE, WAVE_SAW}),
                CH("SOFT FLUTE", PHRASE_MELODY, {P_O1_WAVE, WAVE_TRI}))},
    {"PITCH",
     "OCTAVE JUMPS 12 SEMITONES.\nSEMI MOVES ONE KEY AT A TIME.\nCOMPARE AGAINST THE SAME KEY.",
     EDIT(P_O1_OCT, P_O1_SEMI),
     BASE({P_F1_CUT, 95}, {P_AE_R, 30}),
     CHALLENGES(CH("UP AN OCTAVE", PHRASE_HELD, {P_O1_OCT, 4}),
                CH("DOWN AN OCTAVE", PHRASE_HELD, {P_O1_OCT, 2}),
                CH("A FIFTH UP", PHRASE_HELD, {P_O1_SEMI, 19}),
                CH("LOW FOURTH", PHRASE_MELODY, {P_O1_OCT, 2}, {P_O1_SEMI, 17}))},
    {"FILTER CUTOFF",
     "A LOW-PASS FILTER REMOVES THE\nHIGHS. LOWER CUTOFF = DARKER.\nLISTEN TO THE TOP END.",
     EDIT(P_O1_WAVE, P_F1_CUT),
     BASE({P_AE_R, 30}),
     CHALLENGES(CH("MUFFLED", PHRASE_HELD, {P_F1_CUT, 50}),
                CH("WARM", PHRASE_MELODY, {P_F1_CUT, 78}),
                CH("WOODY", PHRASE_HELD, {P_O1_WAVE, WAVE_SQR}, {P_F1_CUT, 64}),
                CH("BRIGHT", PHRASE_MELODY, {P_F1_CUT, 100}),
                CH("DARK TRIANGLE", PHRASE_HELD, {P_O1_WAVE, WAVE_TRI}, {P_F1_CUT, 54}))},
    {"RESONANCE",
     "RESONANCE BOOSTS THE CUTOFF\nFREQUENCY: A NASAL PEAK THAT\nCAN WHISTLE WHEN TURNED UP.",
     EDIT(P_F1_CUT, P_F1_RES),
     BASE({P_AE_R, 30}),
     CHALLENGES(CH("NASAL", PHRASE_HELD, {P_F1_CUT, 60}, {P_F1_RES, 90}),
                CH("VOWEL", PHRASE_MELODY, {P_F1_CUT, 80}, {P_F1_RES, 60}),
                CH("WHISTLE", PHRASE_HELD, {P_F1_CUT, 48}, {P_F1_RES, 112}),
                CH("EDGE", PHRASE_MELODY, {P_F1_CUT, 96}, {P_F1_RES, 34}))},
    {"FILTER TYPES",
     "LOW-PASS KEEPS LOWS, HIGH-PASS\nKEEPS HIGHS, BAND-PASS KEEPS A\nSLICE. LP24 CUTS STEEPER.",
     EDIT(P_F1_TYPE, P_F1_CUT),
     BASE({P_AE_R, 30}, {P_F1_RES, 20}),
     CHALLENGES(CH("GENTLE LOW-PASS", PHRASE_HELD, {P_F1_TYPE, FT_LP12}, {P_F1_CUT, 66}),
                CH("THIN", PHRASE_MELODY, {P_F1_TYPE, FT_HP}, {P_F1_CUT, 76}),
                CH("TELEPHONE", PHRASE_HELD, {P_F1_TYPE, FT_BP}, {P_F1_CUT, 72}),
                CH("STEEP", PHRASE_MELODY, {P_F1_TYPE, FT_LP24}, {P_F1_CUT, 55}),
                CH("FIZZ", PHRASE_HELD, {P_F1_TYPE, FT_HP}, {P_F1_CUT, 98}))},
    {"AMP ENVELOPE",
     "ATTACK FADES IN, DECAY FALLS TO\nSUSTAIN WHILE HELD, RELEASE\nFADES OUT AFTER YOU LET GO.",
     EDIT(P_AE_A, P_AE_D, P_AE_S, P_AE_R),
     BASE({P_F1_CUT, 92}),
     CHALLENGES(CH("ORGAN", PHRASE_STACCATO, {P_AE_A, 0}, {P_AE_S, 127}, {P_AE_R, 10}),
                CH("PLUCK", PHRASE_STACCATO, {P_AE_A, 0}, {P_AE_D, 45}, {P_AE_S, 0}, {P_AE_R, 45}),
                CH("PAD", PHRASE_HELD, {P_AE_A, 88}, {P_AE_D, 80}, {P_AE_S, 100}, {P_AE_R, 92}),
                CH("PIANO-ISH", PHRASE_MELODY, {P_AE_A, 5}, {P_AE_D, 86}, {P_AE_S, 0}, {P_AE_R, 55}),
                CH("SWELL", PHRASE_HELD, {P_AE_A, 102}, {P_AE_S, 127}, {P_AE_R, 70}))},
    {"FILTER ENVELOPE",
     "ENV 2 MOVES THE CUTOFF EACH\nNOTE. ENV AMOUNT SETS HOW FAR.\nLISTEN FOR THE 'WOW' SHAPE.",
     EDIT(P_F1_CUT, P_F1_ENV, P_E2_D, P_E2_S),
     BASE({P_F1_RES, 40}, {P_AE_R, 35}),
     CHALLENGES(CH("BLIP", PHRASE_STACCATO, {P_F1_CUT, 30}, {P_F1_ENV, 110}, {P_E2_D, 40}, {P_E2_S, 0}),
                CH("BRASSY", PHRASE_MELODY, {P_F1_CUT, 50}, {P_F1_ENV, 96}, {P_E2_D, 72}, {P_E2_S, 40}),
                CH("SNAP", PHRASE_STACCATO, {P_F1_CUT, 24}, {P_F1_ENV, 120}, {P_E2_D, 28}, {P_E2_S, 0}),
                CH("SLOW SWEEP", PHRASE_HELD, {P_F1_CUT, 44}, {P_F1_ENV, 92}, {P_E2_D, 92}, {P_E2_S, 20}),
                CH("CLOSING", PHRASE_HELD, {P_F1_CUT, 100}, {P_F1_ENV, 20}, {P_E2_D, 80}, {P_E2_S, 0}))},
    {"TWO OSCILLATORS",
     "A SECOND OSCILLATOR ADDS BODY.\nTUNE IT AN OCTAVE OR FIFTH\nAWAY, OR DETUNE IT SLIGHTLY.",
     EDIT(P_O2_WAVE, P_O2_OCT, P_O2_SEMI, P_O2_FINE, P_O2_LVL),
     BASE({P_F1_CUT, 100}, {P_AE_R, 35}),
     CHALLENGES(CH("OCTAVE LAYER", PHRASE_MELODY, {P_O2_WAVE, WAVE_SAW}, {P_O2_OCT, 4}, {P_O2_LVL, 90}),
                CH("POWER FIFTH", PHRASE_HELD, {P_O2_WAVE, WAVE_SQR}, {P_O2_SEMI, 19}, {P_O2_LVL, 84}),
                CH("THICK", PHRASE_HELD, {P_O2_WAVE, WAVE_SAW}, {P_O2_FINE, 62}, {P_O2_LVL, 104}),
                CH("SINE UNDERNEATH", PHRASE_MELODY, {P_O2_WAVE, WAVE_SIN}, {P_O2_OCT, 2}, {P_O2_LVL, 112}),
                CH("DETUNED SQUARES", PHRASE_HELD, {P_O1_WAVE, WAVE_SQR}, {P_O2_WAVE, WAVE_SQR}, {P_O2_FINE, 41}, {P_O2_LVL, 100}))},
    {"PULSE WIDTH",
     "A SQUARE CAN BE NARROWED TO A\nTHIN PULSE. AN LFO SWEEPING\nTHE WIDTH GIVES LUSH PWM.",
     EDIT(P_O1_PW, P_L1_RATE, P_M1_AMT),
     BASE({P_O1_WAVE, WAVE_SQR}, {P_F1_CUT, 100}, {P_M1_SRC, MS_LFO1}, {P_M1_DST, MD_PW1}, {P_L1_WAVE, LW_TRI}, {P_AE_R, 40}),
     CHALLENGES(CH("THIN PULSE", PHRASE_HELD, {P_O1_PW, 14}),
                CH("NASAL REED", PHRASE_MELODY, {P_O1_PW, 34}),
                CH("CLASSIC PWM", PHRASE_HELD, {P_M1_AMT, 104}, {P_L1_RATE, 46}),
                CH("FAST SHIMMER", PHRASE_HELD, {P_O1_PW, 44}, {P_M1_AMT, 92}, {P_L1_RATE, 78}))},
    {"LFO",
     "AN LFO IS A SLOW WAVE THAT\nMOVES ANOTHER CONTROL: PITCH\n(VIBRATO), VOLUME OR CUTOFF.",
     EDIT(P_L1_WAVE, P_L1_RATE, P_M1_DST, P_M1_AMT),
     BASE({P_M1_SRC, MS_LFO1}, {P_F1_CUT, 74}, {P_F1_RES, 36}, {P_AE_R, 40}),
     CHALLENGES(CH("VIBRATO", PHRASE_HELD, {P_L1_WAVE, LW_SIN}, {P_L1_RATE, 76}, {P_M1_DST, MD_PITCH}, {P_M1_AMT, 75}),
                CH("TREMOLO", PHRASE_HELD, {P_L1_WAVE, LW_TRI}, {P_L1_RATE, 72}, {P_M1_DST, MD_AMP}, {P_M1_AMT, 112}),
                CH("WOBBLE", PHRASE_HELD, {P_L1_WAVE, LW_SIN}, {P_L1_RATE, 52}, {P_M1_DST, MD_CUT1}, {P_M1_AMT, 112}),
                CH("SIREN", PHRASE_HELD, {P_L1_WAVE, LW_SAW}, {P_L1_RATE, 40}, {P_M1_DST, MD_PITCH}, {P_M1_AMT, 100}),
                CH("RANDOM STEPS", PHRASE_HELD, {P_L1_WAVE, LW_SH}, {P_L1_RATE, 86}, {P_M1_DST, MD_CUT1}, {P_M1_AMT, 116}))},
    {"SUB AND NOISE",
     "A SUB OSCILLATOR ADDS WEIGHT\nAN OCTAVE OR TWO BELOW. NOISE\nADDS BREATH AND AIR.",
     EDIT(P_SUB_LVL, P_SUB_OCT, P_NZ_LVL, P_NZ_COLOR),
     BASE({P_F1_CUT, 96}, {P_AE_R, 35}),
     CHALLENGES(CH("DEEP", PHRASE_MELODY, {P_SUB_LVL, 110}),
                CH("DEEPER", PHRASE_HELD, {P_SUB_LVL, 100}, {P_SUB_OCT, 1}),
                CH("BREATHY", PHRASE_HELD, {P_NZ_LVL, 92}, {P_NZ_COLOR, 64}),
                CH("AIRY BASS", PHRASE_MELODY, {P_SUB_LVL, 92}, {P_NZ_LVL, 56}, {P_NZ_COLOR, 110}))},
    {"UNISON",
     "UNISON STACKS COPIES OF THE\nOSCILLATORS, DETUNED AGAINST\nEACH OTHER, FOR A HUGE SOUND.",
     EDIT(P_UNI_VOICES, P_UNI_DETUNE, P_UNI_BLEND),
     BASE({P_F1_CUT, 100}, {P_UNI_SPREAD, 110}, {P_AE_R, 45}),
     CHALLENGES(CH("CHORUSED", PHRASE_HELD, {P_UNI_VOICES, 2}, {P_UNI_DETUNE, 40}),
                CH("SUPERSAW", PHRASE_MELODY, {P_UNI_VOICES, 6}, {P_UNI_DETUNE, 76}, {P_UNI_BLEND, 112}),
                CH("SUBTLE", PHRASE_HELD, {P_UNI_VOICES, 4}, {P_UNI_DETUNE, 24}, {P_UNI_BLEND, 60}),
                CH("HUGE", PHRASE_HELD, {P_UNI_VOICES, 6}, {P_UNI_DETUNE, 104}, {P_UNI_BLEND, 127}))},
    {"TWO FILTERS",
     "SEND EACH OSCILLATOR TO FILTER\n1, 2 OR BOTH. SERIES RUNS ONE\nFILTER INTO THE OTHER.",
     EDIT(P_O1_ROUTE, P_O2_ROUTE, P_F_ROUTE, P_F2_TYPE, P_F2_CUT),
     BASE({P_O2_WAVE, WAVE_SQR}, {P_O2_OCT, 4}, {P_O2_LVL, 96}, {P_F1_CUT, 58}, {P_F1_RES, 30}, {P_F2_RES, 30}, {P_AE_R, 40}),
     CHALLENGES(CH("SPLIT", PHRASE_HELD, {P_O2_ROUTE, ROUTE_F2}, {P_F2_TYPE, FT_HP}, {P_F2_CUT, 90}),
                CH("BAND IN SERIES", PHRASE_MELODY, {P_F_ROUTE, FROUTE_SER}, {P_F2_TYPE, FT_HP}, {P_F2_CUT, 60}),
                CH("TWIN PEAKS", PHRASE_HELD, {P_O1_ROUTE, ROUTE_BOTH}, {P_O2_ROUTE, ROUTE_BOTH}, {P_F2_TYPE, FT_BP}, {P_F2_CUT, 86}),
                CH("DARK AND BRIGHT", PHRASE_MELODY, {P_O1_ROUTE, ROUTE_F2}, {P_F2_TYPE, FT_LP12}, {P_F2_CUT, 108}))},
    {"GLIDE AND MONO",
     "MONO PLAYS ONE NOTE AT A TIME.\nGLIDE SLIDES BETWEEN NOTES.\nLEGATO ONLY SLIDES WHEN HELD.",
     EDIT(P_MODE, P_GLIDE),
     BASE({P_F1_CUT, 90}, {P_AE_R, 35}),
     CHALLENGES(CH("SLIDE LEAD", PHRASE_MELODY, {P_MODE, MODE_MONO}, {P_GLIDE, 60}),
                CH("LEGATO SLIDE", PHRASE_MELODY, {P_MODE, MODE_LEGATO}, {P_GLIDE, 52}),
                CH("SLOW SLIDE", PHRASE_BASS, {P_MODE, MODE_MONO}, {P_GLIDE, 92}),
                CH("POLY GLIDE", PHRASE_MELODY, {P_MODE, MODE_POLY}, {P_GLIDE, 44}))},
    {"EFFECTS",
     "CHORUS WIDENS AND THICKENS.\nDELAY REPEATS THE SOUND: TIME\nIS THE GAP, FEEDBACK THE TAIL.",
     EDIT(P_CH_MIX, P_DL_MIX, P_DL_TIME, P_DL_FDBK),
     BASE({P_F1_CUT, 92}, {P_AE_R, 35}),
     CHALLENGES(CH("WIDE CHORUS", PHRASE_HELD, {P_CH_MIX, 92}),
                CH("SLAPBACK", PHRASE_STACCATO, {P_DL_MIX, 72}, {P_DL_TIME, 38}, {P_DL_FDBK, 10}),
                CH("ECHOES", PHRASE_STACCATO, {P_DL_MIX, 64}, {P_DL_TIME, 92}, {P_DL_FDBK, 84}),
                CH("DREAMY", PHRASE_MELODY, {P_CH_MIX, 70}, {P_DL_MIX, 60}, {P_DL_TIME, 104}, {P_DL_FDBK, 70}))},
    {"CLASSIC PATCHES",
     "PUT IT ALL TOGETHER. WORK FROM\nTHE SOURCE OUT: OSCILLATORS,\nTHEN FILTER, THEN ENVELOPES.",
     EDIT(P_O1_WAVE, P_O2_WAVE, P_O2_OCT, P_O2_FINE, P_O2_LVL, P_SUB_LVL,
          P_UNI_VOICES, P_UNI_DETUNE, P_MODE, P_GLIDE,
          P_F1_CUT, P_F1_RES, P_F1_ENV, P_AE_A, P_AE_D, P_AE_S, P_AE_R, P_E2_D, P_E2_S),
     BASE({P_UNI_SPREAD, 100}),
     CHALLENGES(CH("ACID BASS", PHRASE_BASS, {P_F1_CUT, 36}, {P_F1_RES, 100}, {P_F1_ENV, 108}, {P_E2_D, 52}, {P_E2_S, 0},
                   {P_AE_D, 64}, {P_AE_S, 40}, {P_AE_R, 20}, {P_MODE, MODE_LEGATO}, {P_GLIDE, 40}),
                CH("SUPERSAW LEAD", PHRASE_MELODY, {P_UNI_VOICES, 6}, {P_UNI_DETUNE, 72}, {P_O2_LVL, 80}, {P_O2_OCT, 4},
                   {P_F1_CUT, 98}, {P_AE_R, 60}, {P_MODE, MODE_MONO}, {P_GLIDE, 30}),
                CH("BRASS", PHRASE_MELODY, {P_O2_LVL, 100}, {P_O2_FINE, 56}, {P_F1_CUT, 46}, {P_F1_ENV, 98},
                   {P_E2_D, 76}, {P_E2_S, 50}, {P_AE_A, 30}, {P_AE_R, 50}),
                CH("WARM PAD", PHRASE_HELD, {P_O1_WAVE, WAVE_TRI}, {P_O2_WAVE, WAVE_SAW}, {P_O2_LVL, 80}, {P_O2_FINE, 58},
                   {P_UNI_VOICES, 2}, {P_UNI_DETUNE, 44}, {P_F1_CUT, 70}, {P_AE_A, 84}, {P_AE_S, 110}, {P_AE_R, 94}),
                CH("PLUCKY SQUARE", PHRASE_STACCATO, {P_O1_WAVE, WAVE_SQR}, {P_SUB_LVL, 90}, {P_F1_CUT, 40}, {P_F1_ENV, 104},
                   {P_E2_D, 44}, {P_E2_S, 0}, {P_AE_D, 50}, {P_AE_S, 0}, {P_AE_R, 48}))},
};
enum { LESSONS = sizeof lessons / sizeof lessons[0] };
_Static_assert(LESSONS <= 16, "progress storage holds 16 lessons");

unsigned tb_lesson_count(void) { return LESSONS; }
const tb_lesson_t *tb_lesson(unsigned i) { return i < LESSONS ? &lessons[i] : 0; }
int tb_lesson_edits(const tb_lesson_t *l, unsigned p)
{
    for (const int16_t *e = l->edit; *e >= 0; ++e) if ((unsigned)*e == p) return 1;
    return 0;
}
void tb_challenge_build(unsigned li, unsigned ci, unsigned difficulty, uint8_t target[P_COUNT], uint8_t user[P_COUNT])
{
    const tb_lesson_t *l = tb_lesson(li);
    tb_patch_init(target);
    if (!l) { for (unsigned i = 0; i < P_COUNT; ++i) user[i] = target[i]; return; }
    for (unsigned i = 0; i < l->base_count; ++i) target[l->base[i].param] = l->base[i].value;
    /* Start values: the lesson base, before this challenge's settings. */
    for (unsigned i = 0; i < P_COUNT; ++i) user[i] = target[i];
    if (ci < l->count) {
        const tb_challenge_t *c = &l->challenges[ci];
        for (unsigned i = 0; i < c->count; ++i) target[c->sets[i].param] = c->sets[i].value;
    }
    for (unsigned i = 0; i < P_COUNT; ++i)
        if (!tb_lesson_edits(l, i)) user[i] = target[i];
    /* Never start already solved: a control this challenge sets that would
     * already match is moved to a clearly different value. */
    if (ci >= l->count) return;
    const tb_challenge_t *c = &l->challenges[ci];
    for (unsigned k = 0; k < c->count; ++k) {
        unsigned p = c->sets[k].param;
        if (!tb_lesson_edits(l, p)) continue;
        const tb_param_t *d = tb_param(p);
        unsigned tol = tb_tolerance(p, difficulty);
        int diff = (int)user[p] - (int)target[p];
        if (diff < 0) diff = -diff;
        if ((unsigned)diff > tol) continue;
        if (d->tol == TOL_EXACT) user[p] = (uint8_t)((target[p] + 1U) % (d->max + 1U));
        else {
            unsigned away = tol * 3U + 8U;
            user[p] = (uint8_t)(target[p] >= d->max / 2U ? (target[p] > away ? target[p] - away : 0)
                                                         : (target[p] + away > d->max ? d->max : target[p] + away));
        }
    }
}

/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#include "match.h"

static const uint8_t tolerances[][DIFF_COUNT] = {
    [TOL_EXACT] = {0, 0, 0},
    [TOL_LEVEL] = {14, 10, 6},
    [TOL_FREQ] = {10, 7, 4},   /* cutoff: one step is about one semitone */
    [TOL_TIME] = {12, 8, 5},   /* one step is about 7.5 % longer */
    [TOL_FINE] = {10, 6, 3},   /* cents */
    [TOL_BIP] = {12, 8, 5},
    [TOL_WIDE] = {24, 16, 10},
};
unsigned tb_tolerance(unsigned p, unsigned d)
{
    const tb_param_t *t = tb_param(p);
    if (!t) return 0;
    if (d >= DIFF_COUNT) d = DIFF_NORMAL;
    return tolerances[t->tol][d];
}

static int mod_uses(const uint8_t *P, unsigned src)
{
    for (unsigned s = 0; s < TB_MOD_SLOTS; ++s)
        if (P[P_MOD_SRC(s)] == src && P[P_MOD_DST(s)] != MD_OFF && P[P_MOD_AMT(s)] != 64) return 1;
    return 0;
}
static int mod_targets(const uint8_t *P, unsigned dst)
{
    for (unsigned s = 0; s < TB_MOD_SLOTS; ++s)
        if (P[P_MOD_DST(s)] == dst && P[P_MOD_SRC(s)] != MS_OFF && P[P_MOD_AMT(s)] != 64) return 1;
    return 0;
}
static int feeds(const uint8_t *P, unsigned filter)
{
    unsigned other = filter ? ROUTE_F1 : ROUTE_F2;
    if (P[P_O1_LVL] && P[P_O1_ROUTE] != other) return 1;
    if (P[P_O2_LVL] && P[P_O2_ROUTE] != other) return 1;
    if (P[P_SUB_LVL] && P[P_SUB_ROUTE] != other) return 1;
    if (P[P_NZ_LVL] && P[P_NZ_ROUTE] != other) return 1;
    return 0;
}
static int filter_heard(const uint8_t *P, unsigned f)
{
    if (P[P_F_ROUTE] == FROUTE_SER) return f ? 1 : feeds(P, 0);
    if (!feeds(P, f)) return 0;
    return f ? P[P_F_BAL] > 0 : P[P_F_BAL] < 127;
}
/* Is this setting audible in this patch? Judged on the target. */
int tb_param_relevant(const uint8_t P[P_COUNT], unsigned p)
{
    switch (p) {
    case P_O1_WAVE: case P_O1_OCT: case P_O1_SEMI: case P_O1_FINE: case P_O1_ROUTE:
        return P[P_O1_LVL] > 0 || (P[P_SUB_LVL] > 0 && (p == P_O1_OCT || p == P_O1_SEMI || p == P_O1_FINE));
    case P_O1_PW: return P[P_O1_LVL] && P[P_O1_WAVE] == WAVE_SQR;
    case P_O2_WAVE: case P_O2_OCT: case P_O2_SEMI: case P_O2_FINE: case P_O2_ROUTE: case P_O2_SYNC:
        return P[P_O2_LVL] > 0;
    case P_O2_PW: return P[P_O2_LVL] && P[P_O2_WAVE] == WAVE_SQR;
    case P_SUB_OCT: case P_SUB_WAVE: case P_SUB_ROUTE: return P[P_SUB_LVL] > 0;
    case P_NZ_COLOR: case P_NZ_ROUTE: return P[P_NZ_LVL] > 0;
    case P_UNI_DETUNE: case P_UNI_SPREAD: return P[P_UNI_VOICES] > 0;
    case P_UNI_BLEND: return P[P_UNI_VOICES] > 1;
    case P_F1_TYPE: case P_F1_CUT: case P_F1_RES: case P_F1_DRIVE: case P_F1_ENV: case P_F1_KEY:
        return filter_heard(P, 0);
    case P_F2_TYPE: case P_F2_CUT: case P_F2_RES: case P_F2_DRIVE: case P_F2_ENV: case P_F2_KEY:
        return filter_heard(P, 1);
    case P_F_BAL: return P[P_F_ROUTE] == FROUTE_PAR && feeds(P, 0) && feeds(P, 1);
    case P_AE_D: return P[P_AE_S] < 127;
    case P_E2_A: case P_E2_D: case P_E2_S: case P_E2_R:
        if (p == P_E2_D && P[P_E2_S] == 127) return 0;
        return (P[P_F1_ENV] != 64 && filter_heard(P, 0)) || (P[P_F2_ENV] != 64 && filter_heard(P, 1)) || mod_uses(P, MS_ENV2);
    case P_L1_WAVE: case P_L1_RATE: case P_L1_RETRIG: case P_L1_FADE: return mod_uses(P, MS_LFO1);
    case P_L2_WAVE: case P_L2_RATE: case P_L2_RETRIG: case P_L2_FADE: return mod_uses(P, MS_LFO2);
    case P_CH_RATE: case P_CH_DEPTH: return P[P_CH_MIX] > 0;
    case P_DL_TIME: case P_DL_FDBK: return P[P_DL_MIX] > 0;
    case P_O1_LVL: return 1;
    default: break;
    }
    (void)mod_targets;
    return 1;
}

static void add_wrong(tb_match_t *m, int param, int dir)
{
    if (m->wrong_count < TB_MAX_WRONG) {
        m->wrong[m->wrong_count].param = (int16_t)param;
        m->wrong[m->wrong_count].dir = (int8_t)dir;
    }
    ++m->wrong_count;
}
static void add_right(tb_match_t *m, unsigned param)
{
    if (m->right_count < sizeof m->right) m->right[m->right_count++] = (uint8_t)param;
}
static int is_mod_param(unsigned p) { return p >= P_M1_SRC && p <= P_M8_AMT; }

static int edits(const int16_t *edit, unsigned p);
/* Octave, semitone and fine tune of one oscillator in cents above the patch's
 * default: OCT +1 and SEMI +12 are the same pitch, so pitch is judged as one
 * number, not three settings. */
static int osc_cents(const uint8_t *P, unsigned oct)
{
    return ((int)P[oct] - 3) * 1200 + ((int)P[oct + 1] - 12) * 100 + ((int)P[oct + 2] - 50);
}
static int is_pitch_param(unsigned p)
{
    return (p >= P_O1_OCT && p <= P_O1_FINE) || (p >= P_O2_OCT && p <= P_O2_FINE);
}
static void compare_pitch(const uint8_t *T, const uint8_t *U, const int16_t *edit, unsigned diff, tb_match_t *m, unsigned oct)
{
    if (!edits(edit, oct) && !edits(edit, oct + 1) && !edits(edit, oct + 2)) return;
    if (!tb_param_relevant(T, oct)) return;
    ++m->checked;
    int delta = osc_cents(U, oct) - osc_cents(T, oct);
    int tol = (int)tb_tolerance(oct + 2, diff);   /* the fine tune tolerance, in cents */
    if (delta <= tol && delta >= -tol) {
        ++m->correct;
        for (unsigned p = oct; p <= oct + 2; ++p) if (edits(edit, p)) add_right(m, p);
        return;
    }
    /* Name the control for the size of the gap: an octave or more names
     * OCTAVE, a semitone or more SEMI, less than that FINE (falling back to
     * whichever of them this lesson lets you change). */
    int ad = delta < 0 ? -delta : delta;
    unsigned want = ad >= 1150 ? oct : ad >= 50 ? oct + 1 : oct + 2, p = want;
    if (!edits(edit, p)) {
        static const uint8_t order[3][3] = {{0, 1, 2}, {1, 0, 2}, {2, 1, 0}};   /* nearest alternative first */
        for (unsigned i = 0; i < 3; ++i) if (edits(edit, oct + order[want - oct][i])) { p = oct + order[want - oct][i]; break; }
    }
    add_wrong(m, (int)p, delta > 0 ? 1 : -1);
}

static void compare(const uint8_t *T, const uint8_t *U, const int16_t *edit, unsigned diff, tb_match_t *m)
{
    m->pass = 0; m->checked = m->correct = m->wrong_count = m->right_count = 0;
    compare_pitch(T, U, edit, diff, m, P_O1_OCT);
    compare_pitch(T, U, edit, diff, m, P_O2_OCT);
    int mods = 0;
    for (const int16_t *e = edit; *e >= 0; ++e) {
        unsigned p = (unsigned)*e;
        if (is_pitch_param(p)) continue;
        if (is_mod_param(p)) { mods = 1; continue; }
        if (!tb_param_relevant(T, p)) continue;
        ++m->checked;
        const tb_param_t *d = tb_param(p);
        int delta = (int)U[p] - (int)T[p];
        int tol = (int)tb_tolerance(p, diff);
        if (delta <= tol && delta >= -tol) { ++m->correct; add_right(m, p); continue; }
        add_wrong(m, (int)p, d->tol == TOL_EXACT && d->fmt == FMT_LIST ? 0 : delta > 0 ? 1 : -1);
    }
    if (!mods) return;
    /* Modulation slots match as a set: order does not matter. A slot that
     * is editable is compared; locked slots are identical by construction. */
    uint8_t used[TB_MOD_SLOTS] = {0};
    int btol = (int)tb_tolerance(P_M1_AMT, diff);
    for (unsigned s = 0; s < TB_MOD_SLOTS; ++s) {
        unsigned so = T[P_MOD_SRC(s)], de = T[P_MOD_DST(s)];
        if (so == MS_OFF || de == MD_OFF || T[P_MOD_AMT(s)] == 64) continue;
        ++m->checked;
        int best = -1, best_delta = 0;
        for (unsigned k = 0; k < TB_MOD_SLOTS; ++k) {
            if (used[k] || U[P_MOD_SRC(k)] != so || U[P_MOD_DST(k)] != de) continue;
            int delta = (int)U[P_MOD_AMT(k)] - (int)T[P_MOD_AMT(s)];
            if (best < 0 || (delta < 0 ? -delta : delta) < (best_delta < 0 ? -best_delta : best_delta)) { best = (int)k; best_delta = delta; }
        }
        if (best >= 0 && best_delta <= btol && best_delta >= -btol) { used[best] = 1; ++m->correct; add_right(m, P_MOD_DST(s)); continue; }
        if (best >= 0) { used[best] = 1; add_wrong(m, P_MOD_AMT(s), best_delta > 0 ? 1 : -1); }
        else {
            /* Same source to another place, or another source to the same place? */
            int dst_wrong = 0;
            for (unsigned k = 0; k < TB_MOD_SLOTS; ++k)
                if (!used[k] && U[P_MOD_SRC(k)] == so && U[P_MOD_DST(k)] != MD_OFF && U[P_MOD_AMT(k)] != 64) { dst_wrong = 1; used[k] = 1; break; }
            add_wrong(m, dst_wrong ? P_MOD_DST(s) : P_MOD_SRC(s), 0);
        }
    }
    /* Extra modulation the target does not have */
    for (unsigned k = 0; k < TB_MOD_SLOTS; ++k) {
        if (used[k]) continue;
        int a = (int)U[P_MOD_AMT(k)] - 64;
        if (U[P_MOD_SRC(k)] == MS_OFF || U[P_MOD_DST(k)] == MD_OFF || (a <= btol && a >= -btol)) continue;
        int editable = 0;
        for (const int16_t *e = edit; *e >= 0; ++e) if ((unsigned)*e == P_MOD_AMT(k) || (unsigned)*e == P_MOD_DST(k) || (unsigned)*e == P_MOD_SRC(k)) editable = 1;
        if (!editable) continue;
        ++m->checked;
        add_wrong(m, P_MOD_AMT(k), a > 0 ? 1 : -1);
    }
}
static int edits(const int16_t *edit, unsigned p)
{
    for (; *edit >= 0; ++edit) if ((unsigned)*edit == p) return 1;
    return 0;
}
void tb_match(const uint8_t T[P_COUNT], const uint8_t U[P_COUNT], const int16_t *edit, unsigned diff, tb_match_t *m)
{
    compare(T, U, edit, diff, m);
    /* Swapping the two oscillators makes the same sound. Accept that too. */
    int swappable = m->wrong_count && !T[P_O2_SYNC] && !U[P_O2_SYNC];
    for (unsigned i = 0; swappable && i < 7; ++i)
        if (!(edits(edit, P_O1_WAVE + i) && edits(edit, P_O2_WAVE + i)) && U[P_O1_WAVE + i] != U[P_O2_WAVE + i])
            swappable = 0;
    if (swappable) {
        uint8_t S[P_COUNT];
        for (unsigned i = 0; i < P_COUNT; ++i) S[i] = U[i];
        for (unsigned i = 0; i < 7; ++i) { S[P_O1_WAVE + i] = U[P_O2_WAVE + i]; S[P_O2_WAVE + i] = U[P_O1_WAVE + i]; }
        tb_match_t alt;
        compare(T, S, edit, diff, &alt);
        if (alt.wrong_count < m->wrong_count) *m = alt;
    }
    m->pass = m->wrong_count == 0;
}

/* ---- Words ---- */
typedef struct { uint8_t first, last; const char *listen, *higher, *lower, *control; } hint_t;
static const hint_t hints[] = {
    {P_O1_WAVE, P_O1_WAVE, "THE BASIC TONE: PURE, SOFT,\nHOLLOW OR BUZZY?", 0, 0, "OSC 1 WAVE"},
    {P_O2_WAVE, P_O2_WAVE, "THE SECOND LAYER'S TONE:\nPURE, SOFT, HOLLOW OR BUZZY?", 0, 0, "OSC 2 WAVE"},
    {P_O1_OCT, P_O1_SEMI, "THE PITCH AGAINST THE KEY\nYOU PLAY.", "TOO HIGH", "TOO LOW", "OSC 1 PITCH"},
    {P_O2_OCT, P_O2_SEMI, "THE PITCH OF THE SECOND\nLAYER.", "TOO HIGH", "TOO LOW", "OSC 2 PITCH"},
    {P_O1_FINE, P_O1_FINE, "A SLOW BEATING OR WOBBLE\nBETWEEN THE LAYERS.", "TOO SHARP", "TOO FLAT", "OSC 1 FINE"},
    {P_O2_FINE, P_O2_FINE, "A SLOW BEATING OR WOBBLE\nBETWEEN THE LAYERS.", "TOO SHARP", "TOO FLAT", "OSC 2 FINE"},
    {P_O1_PW, P_O1_PW, "HOW THIN OR NASAL THE\nSQUARE SOUNDS.", "TOO WIDE", "TOO THIN", "OSC 1 PW"},
    {P_O2_PW, P_O2_PW, "HOW THIN OR NASAL THE\nSQUARE SOUNDS.", "TOO WIDE", "TOO THIN", "OSC 2 PW"},
    {P_O1_LVL, P_O1_LVL, "THE BALANCE OF THE LAYERS.", "TOO LOUD", "TOO QUIET", "OSC 1 LEVEL"},
    {P_O2_LVL, P_O2_LVL, "THE BALANCE OF THE LAYERS.", "TOO LOUD", "TOO QUIET", "OSC 2 LEVEL"},
    {P_O1_ROUTE, P_O1_ROUTE, "WHICH FILTER SHAPES EACH\nLAYER.", 0, 0, "OSC 1 ROUTE"},
    {P_O2_ROUTE, P_O2_ROUTE, "WHICH FILTER SHAPES EACH\nLAYER.", 0, 0, "OSC 2 ROUTE"},
    {P_O2_SYNC, P_O2_SYNC, "A HARD, TEARING EDGE.", 0, 0, "OSC 2 SYNC"},
    {P_SUB_LVL, P_SUB_LVL, "THE WEIGHT BELOW THE NOTE.", "TOO HEAVY", "TOO LIGHT", "SUB LEVEL"},
    {P_SUB_OCT, P_SUB_ROUTE, "HOW FAR DOWN THE WEIGHT SITS.", 0, 0, "SUB OCTAVE"},
    {P_NZ_LVL, P_NZ_LVL, "BREATH OR HISS IN THE SOUND.", "TOO NOISY", "TOO CLEAN", "NOISE LEVEL"},
    {P_NZ_COLOR, P_NZ_ROUTE, "IS THE HISS DARK OR BRIGHT?", "TOO BRIGHT", "TOO DARK", "NOISE COLOUR"},
    {P_UNI_VOICES, P_UNI_VOICES, "HOW MANY COPIES ARE STACKED:\nTHICKNESS AND SWIRL.", "TOO MANY", "TOO FEW", "UNISON VOICES"},
    {P_UNI_DETUNE, P_UNI_DETUNE, "HOW FAST THE COPIES SWIRL\nAGAINST EACH OTHER.", "TOO DETUNED", "TOO TIGHT", "UNISON DETUNE"},
    {P_UNI_BLEND, P_UNI_SPREAD, "HOW LOUD THE OUTER COPIES ARE.", "TOO MUCH", "TOO LITTLE", "UNISON BLEND"},
    {P_MODE, P_MODE, "CAN NOTES OVERLAP, OR DOES\nEACH CUT THE LAST ONE OFF?", 0, 0, "VOICE MODE"},
    {P_GLIDE, P_GLIDE, "HOW NOTES SLIDE INTO EACH\nOTHER.", "TOO SLOW", "TOO QUICK", "GLIDE"},
    {P_VEL, P_VOLUME, "THE LOUDNESS.", "TOO LOUD", "TOO QUIET", "VOLUME"},
    {P_F1_TYPE, P_F1_TYPE, "WHICH PART OF THE SOUND IS\nKEPT: LOWS, HIGHS OR MIDDLE?", 0, 0, "FILTER 1 TYPE"},
    {P_F1_CUT, P_F1_CUT, "THE TOP END: HOW BRIGHT IS\nIT?", "TOO BRIGHT", "TOO DULL", "FILTER 1 CUTOFF"},
    {P_F1_RES, P_F1_RES, "A RINGING, NASAL PEAK.", "TOO PEAKY", "NOT PEAKY ENOUGH", "FILTER 1 RESO"},
    {P_F1_DRIVE, P_F1_DRIVE, "GRIT AND DISTORTION.", "TOO GRITTY", "TOO CLEAN", "FILTER 1 DRIVE"},
    {P_F1_ENV, P_F1_ENV, "THE 'WOW' AT THE START OF\nEACH NOTE.", "TOO MUCH SWEEP", "TOO LITTLE SWEEP", "FILTER 1 ENV"},
    {P_F1_KEY, P_F1_KEY, "DO HIGH NOTES GET BRIGHTER?", "TOO MUCH", "TOO LITTLE", "FILTER 1 KEYTRK"},
    {P_F2_TYPE, P_F2_TYPE, "WHICH PART OF THE SOUND IS\nKEPT: LOWS, HIGHS OR MIDDLE?", 0, 0, "FILTER 2 TYPE"},
    {P_F2_CUT, P_F2_CUT, "THE BRIGHTNESS OF THE SECOND\nFILTER.", "TOO HIGH", "TOO LOW", "FILTER 2 CUTOFF"},
    {P_F2_RES, P_F2_RES, "A RINGING, NASAL PEAK.", "TOO PEAKY", "NOT PEAKY ENOUGH", "FILTER 2 RESO"},
    {P_F2_DRIVE, P_F2_DRIVE, "GRIT AND DISTORTION.", "TOO GRITTY", "TOO CLEAN", "FILTER 2 DRIVE"},
    {P_F2_ENV, P_F2_ENV, "THE SWEEP AT THE START OF\nEACH NOTE.", "TOO MUCH SWEEP", "TOO LITTLE SWEEP", "FILTER 2 ENV"},
    {P_F2_KEY, P_F2_KEY, "DO HIGH NOTES GET BRIGHTER?", "TOO MUCH", "TOO LITTLE", "FILTER 2 KEYTRK"},
    {P_F_ROUTE, P_F_ROUTE, "ARE THE FILTERS SIDE BY SIDE\nOR ONE AFTER THE OTHER?", 0, 0, "FILTER ROUTING"},
    {P_F_BAL, P_F_BAL, "THE MIX OF THE TWO FILTERS.", "TOO MUCH FILTER 2", "TOO MUCH FILTER 1", "FILTER BALANCE"},
    {P_AE_A, P_AE_A, "HOW THE NOTE STARTS: A CLICK\nOR A FADE IN?", "TOO SLOW TO START", "STARTS TOO FAST", "AMP ATTACK"},
    {P_AE_D, P_AE_D, "HOW QUICKLY THE NOTE FALLS\nAFTER IT STARTS.", "FALLS TOO SLOWLY", "FALLS TOO FAST", "AMP DECAY"},
    {P_AE_S, P_AE_S, "HOW LOUD A HELD NOTE STAYS.", "STAYS TOO LOUD", "FADES TOO MUCH", "AMP SUSTAIN"},
    {P_AE_R, P_AE_R, "THE TAIL AFTER THE KEY IS\nLET GO.", "TAIL TOO LONG", "TAIL TOO SHORT", "AMP RELEASE"},
    {P_E2_A, P_E2_A, "HOW SLOWLY THE SWEEP OPENS.", "TOO SLOW", "TOO FAST", "ENV 2 ATTACK"},
    {P_E2_D, P_E2_D, "HOW LONG THE 'WOW' SWEEP\nTAKES TO CLOSE.", "SWEEP TOO LONG", "SWEEP TOO SHORT", "ENV 2 DECAY"},
    {P_E2_S, P_E2_S, "WHERE THE SWEEP SETTLES ON A\nHELD NOTE.", "SETTLES TOO HIGH", "SETTLES TOO LOW", "ENV 2 SUSTAIN"},
    {P_E2_R, P_E2_R, "THE SWEEP AFTER LETTING GO.", "TOO LONG", "TOO SHORT", "ENV 2 RELEASE"},
    {P_L1_WAVE, P_L1_WAVE, "THE SHAPE OF THE MOVEMENT:\nSMOOTH, RAMPING OR STEPPED?", 0, 0, "LFO 1 WAVE"},
    {P_L1_RATE, P_L1_RATE, "HOW FAST THE SOUND MOVES.", "TOO FAST", "TOO SLOW", "LFO 1 RATE"},
    {P_L1_RETRIG, P_L1_FADE, "WHEN THE MOVEMENT STARTS.", "TOO LATE", "TOO EARLY", "LFO 1 FADE"},
    {P_L2_WAVE, P_L2_WAVE, "THE SHAPE OF THE MOVEMENT:\nSMOOTH, RAMPING OR STEPPED?", 0, 0, "LFO 2 WAVE"},
    {P_L2_RATE, P_L2_RATE, "HOW FAST THE SOUND MOVES.", "TOO FAST", "TOO SLOW", "LFO 2 RATE"},
    {P_L2_RETRIG, P_L2_FADE, "WHEN THE MOVEMENT STARTS.", "TOO LATE", "TOO EARLY", "LFO 2 FADE"},
    {P_M1_SRC, P_M8_AMT, "WHAT IS MOVING: PITCH,\nVOLUME, BRIGHTNESS OR WIDTH?", "TOO MUCH", "TOO LITTLE", "MODULATION"},
    {P_CH_MIX, P_CH_DEPTH, "HOW WIDE AND SWIRLY IT IS.", "TOO MUCH", "TOO LITTLE", "CHORUS"},
    {P_DL_MIX, P_DL_MIX, "HOW LOUD THE ECHOES ARE.", "TOO LOUD", "TOO QUIET", "DELAY MIX"},
    {P_DL_TIME, P_DL_TIME, "THE GAP BEFORE EACH ECHO.", "GAP TOO LONG", "GAP TOO SHORT", "DELAY TIME"},
    {P_DL_FDBK, P_DL_FDBK, "HOW MANY ECHOES YOU HEAR.", "TOO MANY", "TOO FEW", "DELAY FEEDBACK"},
};
static const hint_t *hint_for(unsigned p)
{
    for (unsigned i = 0; i < sizeof hints / sizeof hints[0]; ++i)
        if (p >= hints[i].first && p <= hints[i].last) return &hints[i];
    return 0;
}
const char *tb_param_title(unsigned p)
{
    const tb_param_t *d = tb_param(p);
    return d ? d->longname : "";
}
static void copy_line(char *dst, const char *src, unsigned skip_lines)
{
    unsigned n = 0;
    while (*src && skip_lines) { if (*src++ == '\n') --skip_lines; }
    while (*src && *src != '\n' && n < 39) dst[n++] = *src++;
    dst[n] = 0;
}
static char *cat(char *o, const char *s, char *end) { while (*s && o < end) *o++ = *s++; *o = 0; return o; }
void tb_wrong_text(const tb_wrong_t *w, char out[40])
{
    const hint_t *h = hint_for((unsigned)w->param);
    char *o = out, *end = out + 39;
    if ((unsigned)w->param >= P_M1_SRC && (unsigned)w->param <= P_M8_AMT) {
        const tb_param_t *d = tb_param((unsigned)w->param);
        o = cat(o, d ? d->longname : "MOD", end);
        o = cat(o, w->dir > 0 ? ": TOO MUCH" : w->dir < 0 ? ": TOO LITTLE" : ": NOT RIGHT", end);
        return;
    }
    o = cat(o, h ? h->control : tb_param_title((unsigned)w->param), end);
    if (w->dir && h && h->higher) { o = cat(o, ": ", end); cat(o, w->dir > 0 ? h->higher : h->lower, end); }
    else cat(o, ": NOT RIGHT", end);
}
void tb_hint(const tb_match_t *m, unsigned level, char l1[40], char l2[40], char l3[40])
{
    l1[0] = l2[0] = l3[0] = 0;
    if (!m->wrong_count) { copy_line(l1, "IT ALREADY MATCHES.", 0); return; }
    const tb_wrong_t *w = &m->wrong[0];
    const hint_t *h = hint_for((unsigned)w->param);
    if (level <= 1) {
        copy_line(l1, "LISTEN TO", 0);
        copy_line(l2, h ? h->listen : "THE WHOLE SOUND.", 0);
        copy_line(l3, h ? h->listen : "", 1);
        return;
    }
    if (level == 2) {
        char *o = l1, *end = l1 + 39;
        o = cat(o, "CHECK ", end); cat(o, h ? h->control : tb_param_title((unsigned)w->param), end);
        copy_line(l2, h ? h->listen : "", 0);
        copy_line(l3, h ? h->listen : "", 1);
        return;
    }
    tb_wrong_text(w, l1);
    if (w->dir > 0) copy_line(l2, "TURN IT DOWN.", 0);
    else if (w->dir < 0) copy_line(l2, "TURN IT UP.", 0);
    else copy_line(l2, "TRY ANOTHER CHOICE.", 0);
    if (m->wrong_count > 1) copy_line(l3, "AND THERE IS MORE TO FIX.", 0);
}

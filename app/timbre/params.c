/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#include "params.h"
#include "tbmath.h"

static const char *const waves[] = {"SIN", "TRI", "SAW", "SQR"};
static const char *const routes[] = {"F1", "F2", "BOTH"};
static const char *const offon[] = {"OFF", "ON"};
static const char *const sub_oct[] = {"-1 OCT", "-2 OCT"};
static const char *const sub_wave[] = {"SQR", "SIN"};
static const char *const modes[] = {"POLY", "MONO", "LEGATO"};
static const char *const ftypes[] = {"LP12", "LP24", "BP", "HP"};
static const char *const froutes[] = {"PARA", "SERIES"};
static const char *const lwaves[] = {"SIN", "TRI", "SAW", "SQR", "S&H"};
static const char *const msrc[] = {"OFF", "LFO1", "LFO2", "ENV2", "AMPENV", "VELO", "KEY", "WHEEL", "RANDOM"};
static const char *const mdst[] = {"OFF", "PITCH", "PITCH1", "PITCH2", "PW1", "PW2",
                                   "LEVEL1", "LEVEL2", "SUB", "NOISE",
                                   "CUT1", "CUT2", "CUT1+2", "RES1", "RES2",
                                   "L1RATE", "L2RATE", "AMP", "PAN", "DETUNE"};
_Static_assert(sizeof msrc / sizeof msrc[0] == MS_COUNT, "mod sources");
_Static_assert(sizeof mdst / sizeof mdst[0] == MD_COUNT, "mod destinations");

#define MOD(n) \
    {"SRC", "MOD " #n " SOURCE", MS_COUNT - 1, MS_OFF, FMT_LIST, TOL_EXACT, msrc}, \
    {"DEST", "MOD " #n " DEST", MD_COUNT - 1, MD_OFF, FMT_LIST, TOL_EXACT, mdst}, \
    {"AMOUNT", "MOD " #n " AMOUNT", 127, 64, FMT_BIP, TOL_BIP, 0}

static const tb_param_t table[P_COUNT] = {
    {"WAVE", "OSC 1 WAVE", 3, WAVE_SAW, FMT_LIST, TOL_EXACT, waves},
    {"OCT", "OSC 1 OCTAVE", 6, 3, FMT_OCT, TOL_EXACT, 0},
    {"SEMI", "OSC 1 SEMITONE", 24, 12, FMT_SEMI, TOL_EXACT, 0},
    {"FINE", "OSC 1 FINE", 100, 50, FMT_CENTS, TOL_FINE, 0},
    {"PW", "OSC 1 PULSE WIDTH", 127, 64, FMT_PW, TOL_LEVEL, 0},
    {"LEVEL", "OSC 1 LEVEL", 127, 100, FMT_PCT, TOL_LEVEL, 0},
    {"ROUTE", "OSC 1 TO FILTER", 2, ROUTE_F1, FMT_LIST, TOL_EXACT, routes},

    {"WAVE", "OSC 2 WAVE", 3, WAVE_SAW, FMT_LIST, TOL_EXACT, waves},
    {"OCT", "OSC 2 OCTAVE", 6, 3, FMT_OCT, TOL_EXACT, 0},
    {"SEMI", "OSC 2 SEMITONE", 24, 12, FMT_SEMI, TOL_EXACT, 0},
    {"FINE", "OSC 2 FINE", 100, 50, FMT_CENTS, TOL_FINE, 0},
    {"PW", "OSC 2 PULSE WIDTH", 127, 64, FMT_PW, TOL_LEVEL, 0},
    {"LEVEL", "OSC 2 LEVEL", 127, 0, FMT_PCT, TOL_LEVEL, 0},
    {"ROUTE", "OSC 2 TO FILTER", 2, ROUTE_F1, FMT_LIST, TOL_EXACT, routes},
    {"SYNC", "OSC 2 HARD SYNC", 1, 0, FMT_LIST, TOL_EXACT, offon},

    {"LEVEL", "SUB LEVEL", 127, 0, FMT_PCT, TOL_LEVEL, 0},
    {"OCT", "SUB OCTAVE", 1, 0, FMT_LIST, TOL_EXACT, sub_oct},
    {"WAVE", "SUB WAVE", 1, SUBW_SQR, FMT_LIST, TOL_EXACT, sub_wave},
    {"ROUTE", "SUB TO FILTER", 2, ROUTE_F1, FMT_LIST, TOL_EXACT, routes},
    {"LEVEL", "NOISE LEVEL", 127, 0, FMT_PCT, TOL_LEVEL, 0},
    {"COLOR", "NOISE COLOUR", 127, 127, FMT_PCT, TOL_WIDE, 0},
    {"ROUTE", "NOISE TO FILTER", 2, ROUTE_F1, FMT_LIST, TOL_EXACT, routes},

    {"VOICES", "UNISON VOICES", 6, 0, FMT_VOICES, TOL_EXACT, 0},
    {"DETUNE", "UNISON DETUNE", 127, 32, FMT_PCT, TOL_LEVEL, 0},
    {"BLEND", "UNISON BLEND", 127, 100, FMT_PCT, TOL_WIDE, 0},
    {"SPREAD", "STEREO SPREAD", 127, 64, FMT_PCT, TOL_WIDE, 0},

    {"MODE", "VOICE MODE", 2, MODE_POLY, FMT_LIST, TOL_EXACT, modes},
    {"GLIDE", "GLIDE TIME", 127, 0, FMT_GLIDE, TOL_TIME, 0},
    {"VELO", "VELOCITY", 127, 64, FMT_PCT, TOL_WIDE, 0},
    {"VOLUME", "VOLUME", 127, 100, FMT_PCT, TOL_LEVEL, 0},

    {"TYPE", "FILTER 1 TYPE", 3, FT_LP24, FMT_LIST, TOL_EXACT, ftypes},
    {"CUTOFF", "FILTER 1 CUTOFF", 127, 127, FMT_CUT, TOL_FREQ, 0},
    {"RESO", "FILTER 1 RESONANCE", 127, 0, FMT_PCT, TOL_LEVEL, 0},
    {"DRIVE", "FILTER 1 DRIVE", 127, 0, FMT_PCT, TOL_WIDE, 0},
    {"ENV2", "FILTER 1 ENV AMOUNT", 127, 64, FMT_BIP, TOL_BIP, 0},
    {"KEYTRK", "FILTER 1 KEY TRACK", 127, 0, FMT_PCT, TOL_WIDE, 0},
    {"TYPE", "FILTER 2 TYPE", 3, FT_LP12, FMT_LIST, TOL_EXACT, ftypes},
    {"CUTOFF", "FILTER 2 CUTOFF", 127, 127, FMT_CUT, TOL_FREQ, 0},
    {"RESO", "FILTER 2 RESONANCE", 127, 0, FMT_PCT, TOL_LEVEL, 0},
    {"DRIVE", "FILTER 2 DRIVE", 127, 0, FMT_PCT, TOL_WIDE, 0},
    {"ENV2", "FILTER 2 ENV AMOUNT", 127, 64, FMT_BIP, TOL_BIP, 0},
    {"KEYTRK", "FILTER 2 KEY TRACK", 127, 0, FMT_PCT, TOL_WIDE, 0},
    {"ROUTE", "FILTER ROUTING", 1, FROUTE_PAR, FMT_LIST, TOL_EXACT, froutes},
    {"BAL", "FILTER BALANCE", 127, 64, FMT_BIP, TOL_WIDE, 0},

    {"ATTACK", "AMP ATTACK", 127, 0, FMT_TIME, TOL_TIME, 0},
    {"DECAY", "AMP DECAY", 127, 70, FMT_TIME, TOL_TIME, 0},
    {"SUST", "AMP SUSTAIN", 127, 127, FMT_PCT, TOL_LEVEL, 0},
    {"REL", "AMP RELEASE", 127, 40, FMT_TIME, TOL_TIME, 0},
    {"ATTACK", "ENV 2 ATTACK", 127, 0, FMT_TIME, TOL_TIME, 0},
    {"DECAY", "ENV 2 DECAY", 127, 70, FMT_TIME, TOL_TIME, 0},
    {"SUST", "ENV 2 SUSTAIN", 127, 0, FMT_PCT, TOL_LEVEL, 0},
    {"REL", "ENV 2 RELEASE", 127, 40, FMT_TIME, TOL_TIME, 0},

    {"WAVE", "LFO 1 WAVE", LW_SH, LW_SIN, FMT_LIST, TOL_EXACT, lwaves},
    {"RATE", "LFO 1 RATE", 127, 70, FMT_LFOHZ, TOL_FREQ, 0},
    {"RETRIG", "LFO 1 RETRIGGER", 1, 0, FMT_LIST, TOL_EXACT, offon},
    {"FADE", "LFO 1 FADE IN", 127, 0, FMT_TIME, TOL_TIME, 0},
    {"WAVE", "LFO 2 WAVE", LW_SH, LW_TRI, FMT_LIST, TOL_EXACT, lwaves},
    {"RATE", "LFO 2 RATE", 127, 50, FMT_LFOHZ, TOL_FREQ, 0},
    {"RETRIG", "LFO 2 RETRIGGER", 1, 0, FMT_LIST, TOL_EXACT, offon},
    {"FADE", "LFO 2 FADE IN", 127, 0, FMT_TIME, TOL_TIME, 0},

    MOD(1), MOD(2), MOD(3), MOD(4), MOD(5), MOD(6), MOD(7), MOD(8),

    {"MIX", "CHORUS MIX", 127, 0, FMT_PCT, TOL_WIDE, 0},
    {"RATE", "CHORUS RATE", 127, 40, FMT_LFOHZ, TOL_WIDE, 0},
    {"DEPTH", "CHORUS DEPTH", 127, 64, FMT_PCT, TOL_WIDE, 0},
    {"MIX", "DELAY MIX", 127, 0, FMT_PCT, TOL_WIDE, 0},
    {"TIME", "DELAY TIME", 127, 80, FMT_DLY, TOL_TIME, 0},
    {"FDBK", "DELAY FEEDBACK", 127, 50, FMT_PCT, TOL_WIDE, 0},
};

const tb_param_t *tb_param(unsigned id) { return id < P_COUNT ? &table[id] : 0; }

void tb_patch_init(uint8_t patch[P_COUNT])
{
    for (unsigned i = 0; i < P_COUNT; ++i) patch[i] = table[i].def;
}
int tb_patch_valid(const uint8_t patch[P_COUNT])
{
    for (unsigned i = 0; i < P_COUNT; ++i)
        if (patch[i] > table[i].max) return 0;
    return 1;
}

/* Small formatter: no printf on the device. */
static char *put_str(char *o, const char *s) { while (*s) *o++ = *s++; return o; }
static char *put_uint(char *o, unsigned v)
{
    char tmp[10]; unsigned n = 0;
    do { tmp[n++] = (char)('0' + v % 10U); v /= 10U; } while (v);
    while (n) *o++ = tmp[--n];
    return o;
}
static char *put_int(char *o, int v, int plus)
{
    if (v < 0) { *o++ = '-'; v = -v; }
    else if (plus && v > 0) *o++ = '+';
    return put_uint(o, (unsigned)v);
}
/* value with one decimal place from tenths */
static char *put_tenths(char *o, unsigned tenths)
{
    o = put_uint(o, tenths / 10U);
    *o++ = '.';
    *o++ = (char)('0' + tenths % 10U);
    return o;
}
static char *put_seconds(char *o, float s)
{
    if (s < 0.0095f) { o = put_tenths(o, (unsigned)tb_f2i_round(s * 10000.0f)); return put_str(o, "MS"); }
    if (s < 0.995f) { o = put_uint(o, (unsigned)tb_f2i_round(s * 1000.0f)); return put_str(o, "MS"); }
    o = put_tenths(o, (unsigned)tb_f2i_round(s * 10.0f));
    return put_str(o, "S");
}
void tb_param_format(unsigned id, unsigned v, char out[12])
{
    char *o = out;
    const tb_param_t *p = tb_param(id);
    if (!p) { out[0] = 0; return; }
    if (v > p->max) v = p->max;
    switch (p->fmt) {
    case FMT_LIST: o = put_str(o, p->names[v]); break;
    case FMT_OCT: o = put_int(o, (int)v - 3, 1); break;
    case FMT_SEMI: o = put_int(o, (int)v - 12, 1); break;
    case FMT_CENTS: o = put_int(o, (int)v - 50, 1); o = put_str(o, "C"); break;
    case FMT_PCT: o = put_uint(o, (v * 100U + 63U) / 127U); o = put_str(o, "%"); break;
    case FMT_BIP: o = put_int(o, (int)v - 64, 1); break;
    case FMT_PW: o = put_uint(o, (unsigned)tb_f2i_round(tb_pw(v) * 100.0f)); o = put_str(o, "%"); break;
    case FMT_VOICES: o = put_uint(o, v + 1U); break;
    case FMT_CUT: case FMT_LFOHZ: {
        float hz = p->fmt == FMT_CUT ? tb_cutoff_hz(v) : tb_lfo_hz(v);
        if (hz >= 1000.0f) { o = put_tenths(o, (unsigned)tb_f2i_round(hz / 100.0f)); o = put_str(o, "K"); }
        else if (hz >= 10.0f) { o = put_uint(o, (unsigned)tb_f2i_round(hz)); o = put_str(o, "HZ"); }
        else { o = put_tenths(o, (unsigned)tb_f2i_round(hz * 10.0f)); o = put_str(o, "HZ"); }
        break;
    }
    case FMT_TIME: o = put_seconds(o, tb_env_seconds(v)); break;
    case FMT_GLIDE: if (!v) o = put_str(o, "OFF"); else o = put_seconds(o, tb_glide_seconds(v)); break;
    case FMT_DLY: o = put_seconds(o, tb_delay_seconds(v)); break;
    default: o = put_uint(o, v); break;
    }
    *o = 0;
}

/* ---- Pages ---- */
#define NONE -1
static const tb_page_t osc_pages[] = {
    {"OSC 1", {P_O1_WAVE, P_O1_OCT, P_O1_SEMI, P_O1_FINE}},
    {"OSC 1 SHAPE", {P_O1_PW, P_O1_LVL, P_O1_ROUTE, NONE}},
    {"OSC 2", {P_O2_WAVE, P_O2_OCT, P_O2_SEMI, P_O2_FINE}},
    {"OSC 2 SHAPE", {P_O2_PW, P_O2_LVL, P_O2_ROUTE, P_O2_SYNC}},
    {"SUB", {P_SUB_LVL, P_SUB_OCT, P_SUB_WAVE, P_SUB_ROUTE}},
    {"NOISE", {P_NZ_LVL, P_NZ_COLOR, P_NZ_ROUTE, NONE}},
    {"UNISON", {P_UNI_VOICES, P_UNI_DETUNE, P_UNI_BLEND, P_UNI_SPREAD}},
    {"VOICE", {P_MODE, P_GLIDE, P_VEL, P_VOLUME}},
};
static const tb_page_t filter_pages[] = {
    {"FILTER 1", {P_F1_TYPE, P_F1_CUT, P_F1_RES, P_F1_DRIVE}},
    {"FILTER 1 MOD", {P_F1_ENV, P_F1_KEY, P_F_ROUTE, P_F_BAL}},
    {"FILTER 2", {P_F2_TYPE, P_F2_CUT, P_F2_RES, P_F2_DRIVE}},
    {"FILTER 2 MOD", {P_F2_ENV, P_F2_KEY, P_F_ROUTE, P_F_BAL}},
};
static const tb_page_t env_pages[] = {
    {"AMP ENV", {P_AE_A, P_AE_D, P_AE_S, P_AE_R}},
    {"ENV 2", {P_E2_A, P_E2_D, P_E2_S, P_E2_R}},
};
#define MODPAGE(n) {"MOD " #n, {P_M1_SRC + 3 * (n - 1), P_M1_DST + 3 * (n - 1), P_M1_AMT + 3 * (n - 1), NONE}}
static const tb_page_t lfo_pages[] = {
    {"LFO 1", {P_L1_WAVE, P_L1_RATE, P_L1_RETRIG, P_L1_FADE}},
    {"LFO 2", {P_L2_WAVE, P_L2_RATE, P_L2_RETRIG, P_L2_FADE}},
    MODPAGE(1), MODPAGE(2), MODPAGE(3), MODPAGE(4),
    MODPAGE(5), MODPAGE(6), MODPAGE(7), MODPAGE(8),
};
static const tb_page_t fx_pages[] = {
    {"CHORUS", {P_CH_MIX, P_CH_RATE, P_CH_DEPTH, NONE}},
    {"DELAY", {P_DL_MIX, P_DL_TIME, P_DL_FDBK, NONE}},
};
static const struct { const char *name; const tb_page_t *pages; unsigned count; } groups[GROUP_COUNT] = {
    {"OSC", osc_pages, sizeof osc_pages / sizeof osc_pages[0]},
    {"FILTER", filter_pages, sizeof filter_pages / sizeof filter_pages[0]},
    {"ENV", env_pages, sizeof env_pages / sizeof env_pages[0]},
    {"LFO/MOD", lfo_pages, sizeof lfo_pages / sizeof lfo_pages[0]},
    {"FX", fx_pages, sizeof fx_pages / sizeof fx_pages[0]},
};
unsigned tb_group_pages(unsigned g) { return g < GROUP_COUNT ? groups[g].count : 0; }
const tb_page_t *tb_group_page(unsigned g, unsigned p)
{
    return g < GROUP_COUNT && p < groups[g].count ? &groups[g].pages[p] : 0;
}
const char *tb_group_name(unsigned g) { return g < GROUP_COUNT ? groups[g].name : ""; }

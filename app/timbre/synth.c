/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * TIMBRE synth engine. See synth.h. */
#include "synth.h"
#include "tbmath.h"
#include "fm1.h"

#ifndef FM1_HOST_TEST
#pragma code_seg(".volatile_ram_code")
#pragma const_seg(".volatile_ram.fm1")
#endif
#define RT FM1_AUDIO_CODE
/* The PI32 vector unit needs aligned data, and the SDK aligns its audio
 * buffers to 32 bytes (FM1_SYNTH_ALIGNMENT). Do the same for every array. */
#define AL __attribute__((aligned(32)))
#if defined(__wasm__)
#define TB_BARRIER() __asm__ volatile("" ::: "memory") /* single-threaded simulator */
#elif defined(FM1_HOST_TEST)
#define TB_BARRIER() __sync_synchronize()
#else
#define TB_BARRIER() __asm__ volatile("csync" ::: "memory") /* PI32 sync, as the SDK uses */
#endif

enum { CTRL = 16, STAGE_OFF = 0, STAGE_ATTACK, STAGE_DECAY, STAGE_SUSTAIN, STAGE_RELEASE };

typedef struct { float ic1, ic2; } svf_t;
typedef struct {
    uint8_t active, gate, note, vel, uni;
    uint32_t age;
    float pitch, target;          /* MIDI note numbers (float) */
    float aenv, e2;
    uint8_t astage, e2stage;
    float amp_prev;
    float lfo_phase[2], lfo_sh[2], lfo_age;
    float rnd;
    float p1[TB_MAX_UNISON] AL, p2[TB_MAX_UNISON] AL, ps, nz_lp;
    svf_t f[2][2][2] AL;          /* filter, stage, channel */
} voice_t;

static voice_t voices[TB_MAX_NOTES] AL;
static const uint8_t *volatile patch_target, *volatile patch_user;
static volatile unsigned selected;
static uint32_t age_counter, rng = 0x12345678u;
static float bend_semis, wheel;
static float last_pitch = 60.0f;
static float global_lfo[2];
static volatile unsigned master_level = 100;
static uint8_t held[16], held_count;  /* mono note stack */

/* ---- Lock-free event rings (control task, MIDI task) -> audio ---- */
enum { RING = 64, EV_ON = 1, EV_OFF = 2, EV_ALL_OFF = 3, EV_WHEEL = 4, EV_BEND = 5 };
typedef struct { volatile uint32_t head, tail; volatile uint32_t ev[RING]; } ring_t;
static ring_t ring_ctrl, ring_midi;
static void ring_push(ring_t *r, uint32_t ev)
{
    uint32_t h = r->head;
    if (h - r->tail >= RING) return;   /* full: drop */
    r->ev[h % RING] = ev;
    TB_BARRIER();
    r->head = h + 1;
}
static uint32_t pack(unsigned type, unsigned a, unsigned b) { return type | (a & 255u) << 8 | (b & 0xffffu) << 16; }
void tb_note_on(unsigned note, unsigned vel) { ring_push(&ring_ctrl, pack(EV_ON, note, vel ? vel : 1)); }
void tb_note_off(unsigned note) { ring_push(&ring_ctrl, pack(EV_OFF, note, 0)); }
void tb_all_notes_off(void) { ring_push(&ring_ctrl, pack(EV_ALL_OFF, 0, 0)); }
void tb_mod_wheel(unsigned v) { ring_push(&ring_midi, pack(EV_WHEEL, v, 0)); }
void tb_pitch_bend(int v) { ring_push(&ring_midi, pack(EV_BEND, 0, (unsigned)(v + 8192))); }
void tb_midi_note_on(unsigned note, unsigned vel) { ring_push(&ring_midi, vel ? pack(EV_ON, note, vel) : pack(EV_OFF, note, 0)); }
void tb_midi_note_off(unsigned note) { ring_push(&ring_midi, pack(EV_OFF, note, 0)); }
void tb_midi_all_off(void) { ring_push(&ring_midi, pack(EV_ALL_OFF, 0, 0)); }

void tb_midi_message(const uint8_t *m, unsigned n)
{
    if (!m || !n) return;
    unsigned st = m[0] & 0xf0u, a = n > 1 ? m[1] & 127u : 0, b = n > 2 ? m[2] & 127u : 0;
    if (st == 0x90 && n > 2) tb_midi_note_on(a, b);
    else if (st == 0x80 && n > 1) tb_midi_note_off(a);
    else if (st == 0xb0 && n > 2) {
        if (a == 1) tb_mod_wheel(b);
        else if (a == 120 || a == 123) tb_midi_all_off();
    } else if (st == 0xe0 && n > 2) tb_pitch_bend((int)((b << 7) | a) - 8192);
}
void tb_synth_set_patches(const uint8_t *target, const uint8_t *user) { patch_target = target; patch_user = user; }
void tb_synth_select(unsigned which) { selected = which ? TB_PATCH_USER : TB_PATCH_TARGET; }
unsigned tb_synth_selected(void) { return selected; }
void tb_master_set(unsigned level) { master_level = level > 127 ? 127 : level; }
RT unsigned tb_master_level(void) { return master_level; } /* called from the audio interrupt */

TB_INLINE float rand_bipolar(void)
{
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    union { uint32_t i; float f; } u;
    u.i = 0x3F800000u | (rng >> 9);    /* 1.0 .. 2.0 from the top 23 bits */
    return u.f * 2.0f - 3.0f;
}
TB_INLINE const uint8_t *active_patch(void) { return selected ? patch_user : patch_target; }

/* ---- Phrases ---- */
typedef struct { uint16_t start_ms, len_ms; uint8_t note, vel; } phrase_note_t;
static const phrase_note_t ph_held[] = {{0, 1600, 60, 100}};
static const phrase_note_t ph_stacc[] = {{0, 110, 60, 100}, {300, 110, 60, 80}, {600, 110, 67, 100}, {900, 110, 60, 80}};
static const phrase_note_t ph_melody[] = {{0, 270, 60, 100}, {250, 270, 62, 90}, {500, 270, 64, 95}, {750, 520, 67, 100},
                                          {1250, 270, 64, 90}, {1500, 270, 62, 90}, {1750, 600, 60, 100}};
static const phrase_note_t ph_bass[] = {{0, 150, 36, 110}, {200, 150, 36, 80}, {400, 150, 48, 100}, {600, 150, 36, 80},
                                        {800, 150, 43, 100}, {1000, 150, 36, 80}, {1200, 150, 46, 100}, {1400, 150, 48, 90}};
static const struct { const phrase_note_t *notes; uint8_t count; uint16_t loop_ms; const char *name; } phrases[PHRASE_COUNT] = {
    {ph_held, 1, 2300, "HELD NOTE"},
    {ph_stacc, 4, 1500, "SHORT NOTES"},
    {ph_melody, 7, 2700, "MELODY"},
    {ph_bass, 8, 1600, "BASS LINE"},
};
static volatile unsigned phrase_request, phrase_current; /* phrase+1, 0 = none; request | 0x40 = play once */
static unsigned phrase_once;
static uint32_t phrase_pos, phrase_sounding; /* bit per phrase note */
static volatile uint32_t phrase_key_bits;
const char *tb_phrase_name(unsigned p) { return p < PHRASE_COUNT ? phrases[p].name : ""; }
void tb_phrase_play(unsigned p) { if (p < PHRASE_COUNT) phrase_request = p + 1; }
void tb_phrase_play_once(unsigned p) { if (p < PHRASE_COUNT) phrase_request = (p + 1) | 0x40u; }
void tb_phrase_stop(void) { phrase_request = 0x80; }
unsigned tb_phrase_playing(void) { return phrase_current; }
uint32_t tb_phrase_keys(void) { return phrase_key_bits; }

/* ---- Voice management ---- */
static RT void voice_start(voice_t *v, unsigned note, unsigned vel, const uint8_t *P, int retrigger, float from)
{
    unsigned uni = P[P_UNI_VOICES] + 1U;
    if (!v->active || retrigger) {
        if (!v->active) {
            for (unsigned s = 0; s < 2; ++s)
                for (unsigned c = 0; c < 2; ++c) { v->f[0][s][c].ic1 = v->f[0][s][c].ic2 = 0; v->f[1][s][c].ic1 = v->f[1][s][c].ic2 = 0; }
            v->aenv = v->e2 = v->amp_prev = 0;
            v->nz_lp = 0;
            for (unsigned j = 0; j < TB_MAX_UNISON; ++j) {
                float r1 = rand_bipolar(), r2 = rand_bipolar();
                v->p1[j] = j ? 0.5f + 0.5f * r1 : 0.0f;
                v->p2[j] = j ? 0.5f + 0.5f * r2 : 0.0f;
            }
            v->ps = 0;
        }
        v->astage = STAGE_ATTACK; v->e2stage = STAGE_ATTACK;
        v->lfo_age = 0;
        for (unsigned l = 0; l < 2; ++l) {
            unsigned retrig = P[l ? P_L2_RETRIG : P_L1_RETRIG];
            v->lfo_phase[l] = retrig ? 0.0f : global_lfo[l];
        }
        v->rnd = rand_bipolar();
    }
    v->active = 1; v->gate = 1; v->note = (uint8_t)note; v->vel = (uint8_t)vel;
    v->uni = (uint8_t)(uni > TB_MAX_UNISON ? TB_MAX_UNISON : uni);
    v->age = ++age_counter;
    v->target = tb_i2f((int32_t)note);
    v->pitch = P[P_GLIDE] ? from : tb_i2f((int32_t)note);
}
/* CPU guard. A patch's cost per note, in units of about one oscillator
 * sample. Polyphony and unison shrink so the total stays under budget. */
static volatile unsigned cost_budget = TB_COST_BUDGET_DEFAULT;
void tb_synth_set_budget(unsigned b) { cost_budget = b < 12 ? 12 : b; }
unsigned tb_synth_budget(void) { return cost_budget; }
static RT unsigned voice_cost(const uint8_t *P, unsigned u)
{
    unsigned oscs = (P[P_O1_LVL] != 0) + (P[P_O2_LVL] != 0);
    unsigned ch = u > 1 && P[P_UNI_SPREAD] ? 2u : 1u;
    unsigned st1 = P[P_F1_TYPE] == FT_LP24 ? 2u : 1u, st2 = P[P_F2_TYPE] == FT_LP24 ? 2u : 1u;
    unsigned uses2 = P[P_F_ROUTE] == FROUTE_SER ||
                     (P[P_O1_LVL] && P[P_O1_ROUTE] != ROUTE_F1) || (P[P_O2_LVL] && P[P_O2_ROUTE] != ROUTE_F1) ||
                     (P[P_SUB_LVL] && P[P_SUB_ROUTE] != ROUTE_F1) || (P[P_NZ_LVL] && P[P_NZ_ROUTE] != ROUTE_F1);
    return u * (oscs + 1u) + (P[P_SUB_LVL] != 0) + (P[P_NZ_LVL] != 0) + ch * (st1 + (uses2 ? st2 : 0u)) + 1u;
}
static RT unsigned note_limit(const uint8_t *P)
{
    unsigned u = P[P_UNI_VOICES] + 1U, c = voice_cost(P, u > TB_MAX_UNISON ? TB_MAX_UNISON : u);
    unsigned n = cost_budget / (c ? c : 1);
    return n < 1 ? 1 : n > TB_MAX_NOTES ? TB_MAX_NOTES : n;
}
static RT unsigned unison_cap(const uint8_t *P, unsigned notes)
{
    unsigned u = P[P_UNI_VOICES] + 1U;
    if (u > TB_MAX_UNISON) u = TB_MAX_UNISON;
    if (!notes) return u;
    while (u > 1 && notes * voice_cost(P, u) > cost_budget) --u;
    return u;
}
static RT unsigned active_count(void)
{
    unsigned n = 0;
    for (unsigned i = 0; i < TB_MAX_NOTES; ++i) n += voices[i].active;
    return n;
}
static RT voice_t *voice_alloc(unsigned note, const uint8_t *P)
{
    unsigned limit = note_limit(P);
    voice_t *same = 0, *free_v = 0, *oldest_rel = 0, *oldest = 0;
    for (unsigned i = 0; i < limit; ++i) {
        voice_t *v = &voices[i];
        if (!v->active) { if (!free_v) free_v = v; continue; }
        if (v->note == note) same = v;
        if (!v->gate && (!oldest_rel || v->age < oldest_rel->age)) oldest_rel = v;
        if (!oldest || v->age < oldest->age) oldest = v;
    }
    /* Voices above a lowered limit release naturally. */
    for (unsigned i = limit; i < TB_MAX_NOTES; ++i)
        if (voices[i].active) voices[i].gate = 0, voices[i].astage = STAGE_RELEASE;
    if (same) return same;
    if (free_v) return free_v;
    return oldest_rel ? oldest_rel : oldest;
}
static RT void held_push(unsigned note)
{
    for (unsigned i = 0; i < held_count; ++i)
        if (held[i] == note) { for (unsigned j = i; j + 1 < held_count; ++j) held[j] = held[j + 1]; --held_count; break; }
    if (held_count == sizeof held) { for (unsigned j = 0; j + 1 < held_count; ++j) held[j] = held[j + 1]; --held_count; }
    held[held_count++] = (uint8_t)note;
}
static RT void held_remove(unsigned note)
{
    for (unsigned i = 0; i < held_count; ++i)
        if (held[i] == note) { for (unsigned j = i; j + 1 < held_count; ++j) held[j] = held[j + 1]; --held_count; return; }
}
/* Audio test modes (GLO settings, KNOB 3), for finding a hardware fault.
 * Each stage runs the voice code only up to that point (see voice_run). */
static volatile unsigned diag_mode;
static volatile float diag_sink; /* diagnostic paths store results here so nothing is skipped */
void tb_synth_set_diag(unsigned m) { diag_mode = m < DIAG_COUNT ? m : 0; }
unsigned tb_synth_diag(void) { return diag_mode; }
static RT void note_on(unsigned note, unsigned vel)
{
    if (diag_mode == DIAG_NO_NOTES || diag_mode == DIAG_TONE) return;
    const uint8_t *P = active_patch();
    if (!P) return;
    unsigned mode = P[P_MODE];
    if (mode == MODE_POLY) {
        voice_t *v = voice_alloc(note, P);
        voice_start(v, note, vel, P, 1, last_pitch);
    } else {
        voice_t *v = &voices[0];
        int legato = mode == MODE_LEGATO && v->active && v->gate;
        for (unsigned i = 1; i < TB_MAX_NOTES; ++i) voices[i].gate = 0, voices[i].astage = STAGE_RELEASE;
        float from = v->active ? v->pitch : last_pitch;
        held_push(note);
        voice_start(v, note, vel, P, !legato, from);
    }
    last_pitch = tb_i2f((int32_t)note);
}
static RT void note_off(unsigned note)
{
    const uint8_t *P = active_patch();
    unsigned mode = P ? P[P_MODE] : MODE_POLY;
    if (mode != MODE_POLY) {
        held_remove(note);
        voice_t *v = &voices[0];
        if (v->active && v->note == note) {
            if (held_count) {   /* fall back to the previous held note, legato */
                v->note = held[held_count - 1];
                v->target = tb_i2f(v->note);
                if (!P[P_GLIDE]) v->pitch = v->target;
                last_pitch = v->target;
            } else { v->gate = 0; v->astage = STAGE_RELEASE; v->e2stage = STAGE_RELEASE; }
        }
        return;
    }
    for (unsigned i = 0; i < TB_MAX_NOTES; ++i) {
        voice_t *v = &voices[i];
        if (v->active && v->gate && v->note == note) { v->gate = 0; v->astage = STAGE_RELEASE; v->e2stage = STAGE_RELEASE; }
    }
}
static RT void all_off(void)
{
    for (unsigned i = 0; i < TB_MAX_NOTES; ++i)
        if (voices[i].active) voices[i].gate = 0, voices[i].astage = voices[i].e2stage = STAGE_RELEASE;
    held_count = 0;
}
static RT void drain(ring_t *r)
{
    while (r->tail != r->head) {
        uint32_t e = r->ev[r->tail % RING];
        TB_BARRIER();
        r->tail = r->tail + 1;
        unsigned type = e & 255u, a = (e >> 8) & 255u, b = e >> 16;
        if (type == EV_ON) note_on(a, b);
        else if (type == EV_OFF) note_off(a);
        else if (type == EV_ALL_OFF) all_off();
        else if (type == EV_WHEEL) wheel = tb_i2f((int32_t)a) * (1.0f / 127.0f);
        else if (type == EV_BEND) bend_semis = tb_i2f((int32_t)b - 8192) * (2.0f / 8192.0f);
    }
}

/* ---- Phrase player (block resolution) ---- */
static RT void phrase_block(void)
{
    unsigned req = phrase_request;
    if (req) {
        phrase_request = 0;
        if (phrase_current) {
            const phrase_note_t *n = phrases[phrase_current - 1].notes;
            for (unsigned i = 0; i < phrases[phrase_current - 1].count; ++i)
                if (phrase_sounding & (1u << i)) note_off(n[i].note);
        }
        phrase_sounding = 0; phrase_pos = 0;
        phrase_current = req == 0x80 ? 0 : req & 0x3fu;
        phrase_once = req != 0x80 && (req & 0x40u);
    }
    if (!phrase_current) { phrase_key_bits = 0; return; }
    unsigned p = phrase_current - 1;
    uint32_t loop = (uint32_t)phrases[p].loop_ms * 441u / 10u;
    uint32_t a = phrase_pos, b = phrase_pos + TB_BLOCK;
    for (unsigned i = 0; i < phrases[p].count; ++i) {
        const phrase_note_t *n = &phrases[p].notes[i];
        uint32_t s = (uint32_t)n->start_ms * 441u / 10u;
        uint32_t e = s + (uint32_t)n->len_ms * 441u / 10u;
        if (e >= loop) e = loop - 1;
        if ((phrase_sounding & (1u << i)) && e >= a && e < b) { note_off(n->note); phrase_sounding &= ~(1u << i); }
        if (s >= a && s < b) { note_on(n->note, n->vel); phrase_sounding |= 1u << i; }
    }
    if (b >= loop && phrase_once) {   /* one pass only: release and stop */
        for (unsigned i = 0; i < phrases[p].count; ++i)
            if (phrase_sounding & (1u << i)) note_off(phrases[p].notes[i].note);
        phrase_sounding = 0; phrase_pos = 0; phrase_current = 0; phrase_once = 0; phrase_key_bits = 0;
        return;
    }
    phrase_pos = b >= loop ? 0 : b;
    uint32_t keys = 0;
    for (unsigned i = 0; i < phrases[p].count; ++i)
        if (phrase_sounding & (1u << i)) {
            int k = (int)phrases[p].notes[i].note - 53;
            while (k < 0) k += 12;
            while (k > 26) k -= 12;
            keys |= 1u << k;
        }
    phrase_key_bits = keys;
}

/* ---- DSP helpers ---- */
TB_INLINE float blep(float t, float dt)
{
    float inv = tb_recip(dt + 1e-9f);   /* no divide instruction: see tb_recip */
    if (t < dt) { float x = t * inv; return x + x - x * x - 1.0f; }
    if (t > 1.0f - dt) { float x = (t - 1.0f) * inv; return x * x + x + x + 1.0f; }
    return 0.0f;
}
TB_INLINE float osc(unsigned wave, float p, float dt, float pw)
{
    switch (wave) {
    case WAVE_SIN: return tb_sin1(p);
    case WAVE_TRI: return 1.0f - 4.0f * tb_abs(p - 0.5f);
    case WAVE_SAW: return 2.0f * p - 1.0f - blep(p, dt);
    default: {
        float q = p - pw; if (q < 0) q += 1.0f;
        return (p < pw ? 1.0f : -1.0f) + blep(p, dt) - blep(q, dt) - (2.0f * pw - 1.0f);
    }
    }
}
typedef struct { float a1, a2, a3, k, b1, b2, b3, drive, dgain; uint8_t type; } filt_t;
TB_INLINE void filt_set(filt_t *f, unsigned type, float hz, float res, float drive)
{
    hz = tb_clamp(hz, 10.0f, 18000.0f);
    float g = tb_tan(TB_PI * hz / TB_SR);
    float k = 2.0f - 1.97f * tb_clamp(res, 0.0f, 1.0f);
    f->type = (uint8_t)type;
    f->k = k;
    f->a1 = tb_recip(1.0f + g * (g + k)); f->a2 = g * f->a1; f->a3 = g * f->a2;
    /* second LP24 stage: Butterworth damping at the same frequency */
    f->b1 = tb_recip(1.0f + g * (g + 1.4142f)); f->b2 = g * f->b1; f->b3 = g * f->b2;
    f->drive = 1.0f + drive;
    f->dgain = (1.0f + 0.15f * drive) * tb_recip(1.0f + 0.85f * drive);
}
TB_INLINE float svf_lp(svf_t *s, const filt_t *f, float k, float a1, float a2, float a3, float x, float *bp, float *hp)
{
    float v3 = x - s->ic2;
    float v1 = a1 * s->ic1 + a2 * v3;
    float v2 = s->ic2 + a2 * s->ic1 + a3 * v3;
    s->ic1 = 2.0f * v1 - s->ic1;
    s->ic2 = 2.0f * v2 - s->ic2;
    *bp = v1; *hp = x - k * v1 - v2;
    (void)f;
    return v2;
}
TB_INLINE float filt_run(svf_t st[2], const filt_t *f, float x)
{
    if (f->drive > 1.0f) x = tb_tanh(x * f->drive) * f->dgain;
    float bp, hp;
    float lp = svf_lp(&st[0], f, f->k, f->a1, f->a2, f->a3, x, &bp, &hp);
    switch (f->type) {
    case FT_LP12: return lp;
    case FT_LP24: {
        float bp2, hp2;
        return svf_lp(&st[1], f, 1.4142f, f->b1, f->b2, f->b3, lp, &bp2, &hp2);
    }
    case FT_BP: return bp * f->k;
    default: return hp;
    }
}
TB_INLINE float lfo_value(unsigned wave, float phase, float sh)
{
    switch (wave) {
    case LW_SIN: return tb_sin1(phase);
    case LW_TRI: return 1.0f - 4.0f * tb_abs(phase - 0.5f);
    case LW_SAW: return 2.0f * phase - 1.0f;
    case LW_SQR: return phase < 0.5f ? 1.0f : -1.0f;
    default: return sh;
    }
}
/* One control step of an ADSR, n samples long. Returns 1 when finished. */
TB_INLINE int env_step(float *lvl, uint8_t *stage, unsigned a, unsigned d, unsigned s, unsigned r, int gate)
{
    const float n = (float)CTRL;
    float sus = tb_unit(s);
    if (!gate && *stage != STAGE_OFF) *stage = STAGE_RELEASE;
    switch (*stage) {
    case STAGE_ATTACK: {
        float c = 1.0f - tb_exp(-n * 1.466f * tb_recip(tb_env_seconds(a) * TB_SR));
        *lvl += (1.3f - *lvl) * c;
        if (*lvl >= 1.0f) { *lvl = 1.0f; *stage = STAGE_DECAY; }
        break;
    }
    case STAGE_DECAY: {
        float c = 1.0f - tb_exp(-n * 6.9f * tb_recip(tb_env_seconds(d) * TB_SR));
        *lvl += (sus - *lvl) * c;
        if (tb_abs(*lvl - sus) < 0.0005f) { *lvl = sus; *stage = STAGE_SUSTAIN; }
        break;
    }
    case STAGE_SUSTAIN: *lvl += (sus - *lvl) * 0.05f; break;
    case STAGE_RELEASE: {
        float c = 1.0f - tb_exp(-n * 6.9f * tb_recip(tb_env_seconds(r) * TB_SR));
        *lvl -= *lvl * c;
        if (*lvl < 0.0001f) { *lvl = 0; *stage = STAGE_OFF; return 1; }
        break;
    }
    default: *lvl = 0; return 1;
    }
    return 0;
}

/* ---- Voice render: CTRL samples into L/R accumulators ---- */
static RT void voice_run(voice_t *v, const uint8_t *P, float *outL, float *outR, unsigned uni_cap)
{
    unsigned stage = diag_mode;
    if (stage == DIAG_S1_START) { if (!v->gate) v->active = 0; return; }
    /* Envelopes */
    int done = env_step(&v->aenv, &v->astage, P[P_AE_A], P[P_AE_D], P[P_AE_S], P[P_AE_R], v->gate);
    env_step(&v->e2, &v->e2stage, P[P_E2_A], P[P_E2_D], P[P_E2_S], P[P_E2_R], v->gate);
    v->lfo_age += (float)CTRL / TB_SR;

    if (stage == DIAG_S2_ENV) { if (done) v->active = 0; return; }
    /* Glide */
    if (P[P_GLIDE]) {
        float c = 1.0f - tb_exp(-(float)CTRL * 4.6f * tb_recip(tb_glide_seconds(P[P_GLIDE]) * TB_SR));
        v->pitch += (v->target - v->pitch) * c;
    } else v->pitch = v->target;

    /* Modulation sources */
    /* Static, not on the stack: the audio interrupt has a small stack and
     * this function never runs re-entrantly. */
    static float src[MS_COUNT] AL;
    for (unsigned l = 0; l < 2; ++l) {
        unsigned base = l ? P_L2_WAVE : P_L1_WAVE;
        float fade = 1.0f;
        if (P[base + 3]) {
            fade = v->lfo_age * tb_recip(tb_env_seconds(P[base + 3]));
            if (fade > 1.0f) fade = 1.0f;
        }
        src[MS_LFO1 + l] = lfo_value(P[base], v->lfo_phase[l], v->lfo_sh[l]) * fade;
    }
    src[MS_OFF] = 0;
    src[MS_ENV2] = v->e2;
    src[MS_AMPENV] = v->aenv;
    src[MS_VEL] = tb_i2f(v->vel) * (1.0f / 127.0f);
    src[MS_KEY] = tb_clamp(tb_i2f((int32_t)v->note - 60) * (1.0f / 24.0f), -1.0f, 1.0f);
    src[MS_WHEEL] = wheel;
    src[MS_RANDOM] = v->rnd;
    static float md[MD_COUNT] AL;
    for (unsigned i = 0; i < MD_COUNT; ++i) md[i] = 0;
    for (unsigned s = 0; s < TB_MOD_SLOTS; ++s) {
        unsigned so = P[P_MOD_SRC(s)], de = P[P_MOD_DST(s)];
        if (!so || !de || so >= MS_COUNT || de >= MD_COUNT) continue;
        float a = tb_bipolar(P[P_MOD_AMT(s)]);
        md[de] += src[so] * a * tb_abs(a);
    }
    md[MD_CUT1] += md[MD_CUT_BOTH]; md[MD_CUT2] += md[MD_CUT_BOTH];

    /* Advance LFOs */
    for (unsigned l = 0; l < 2; ++l) {
        unsigned base = l ? P_L2_WAVE : P_L1_WAVE;
        float hz = tb_lfo_hz(P[base + 1]) * tb_exp2(md[l ? MD_L2_RATE : MD_L1_RATE] * 4.0f);
        float ph = v->lfo_phase[l] + hz * (float)CTRL / TB_SR;
        if (ph >= 1.0f) { ph -= tb_i2f(tb_floor(ph)); v->lfo_sh[l] = rand_bipolar(); }
        v->lfo_phase[l] = ph;
    }

    /* Pitches */
    float base = v->pitch + bend_semis + md[MD_PITCH] * 24.0f;
    float n1 = base + tb_i2f((int32_t)P[P_O1_OCT] - 3) * 12.0f + tb_i2f((int32_t)P[P_O1_SEMI] - 12) + tb_i2f((int32_t)P[P_O1_FINE] - 50) * 0.01f + md[MD_O1_PITCH] * 24.0f;
    float n2 = base + tb_i2f((int32_t)P[P_O2_OCT] - 3) * 12.0f + tb_i2f((int32_t)P[P_O2_SEMI] - 12) + tb_i2f((int32_t)P[P_O2_FINE] - 50) * 0.01f + md[MD_O2_PITCH] * 24.0f;
    if (stage == DIAG_S3_MOD) { if (done) v->active = 0; return; }
    float f1 = 440.0f * tb_exp2((n1 - 69.0f) * (1.0f / 12.0f));
    float f2 = 440.0f * tb_exp2((n2 - 69.0f) * (1.0f / 12.0f));

    if (stage == DIAG_S4A_PITCH) { diag_sink = f1 + f2; if (done) v->active = 0; return; }
    /* Unison layout */
    unsigned u = P[P_UNI_VOICES] + 1U;
    if (u > uni_cap) u = uni_cap;
    if (u < 1) u = 1;
    float dn = tb_clamp(tb_unit(P[P_UNI_DETUNE]) + md[MD_DETUNE], 0.0f, 1.0f);
    float det_semis = dn * dn * 0.5f;
    float blend = tb_unit(P[P_UNI_BLEND]);
    float spread = tb_unit(P[P_UNI_SPREAD]);
    static float inc1[TB_MAX_UNISON] AL, inc2[TB_MAX_UNISON] AL, gl[TB_MAX_UNISON] AL, gr[TB_MAX_UNISON] AL;
    float sum2 = 0;
    int stereo = (u > 1 && spread > 0.0f) || tb_nonzero(md[MD_PAN]);
    /* The FM-1 resets on a float division by zero, and the compiler turned
     * 1 / (u > 1 ? u - 1 : 1) into (u > 1 ? 1 / (u - 1) : 1), dividing by
     * zero when u = 1 (V13 test 162). tb_recip never divides. */
    float inv_span = tb_recip(tb_i2f((int32_t)(u > 1 ? u - 1 : 1)));
    for (unsigned j = 0; j < u; ++j) {
        float x = u > 1 ? 2.0f * tb_i2f((int32_t)j) * inv_span - 1.0f : 0.0f;
        int centre = u == 1 || (u & 1 ? !tb_nonzero(x) : tb_abs(x) <= inv_span + 0.001f);
        float g = centre ? 1.0f : blend;
        float r = tb_exp2(x * det_semis * (1.0f / 12.0f));
        inc1[j] = tb_clamp(f1 * r / TB_SR, 0.0f, 0.45f);
        inc2[j] = tb_clamp(f2 * r / TB_SR, 0.0f, 0.45f);
        float pan = tb_clamp(x * spread + md[MD_PAN], -1.0f, 1.0f);
        float ang = (pan + 1.0f) * 0.125f;          /* 0..0.25 of a turn */
        gl[j] = g * tb_sin1(0.25f - ang); /* cos */
        gr[j] = g * tb_sin1(ang);
        if (!stereo) { gl[j] = g; gr[j] = 0; }
        sum2 += g * g;
    }
    /* keep loudness steady as voices are added: 1/sqrt(sum of squares) */
    float norm = u > 1 && sum2 > 0 ? tb_exp2(-0.5f * tb_log2(sum2)) : 1.0f;
    if (stereo) norm *= 1.41421356f;

    if (stage == DIAG_S4B_UNISON) { diag_sink = norm + inc1[0] + inc2[0] + gl[0] + gr[0] + sum2; if (done) v->active = 0; return; }
    /* Levels: squared for an even loudness feel */
    float l1 = tb_clamp(tb_unit(P[P_O1_LVL]) + md[MD_O1_LVL], 0, 1); l1 *= l1 * norm;
    float l2 = tb_clamp(tb_unit(P[P_O2_LVL]) + md[MD_O2_LVL], 0, 1); l2 *= l2 * norm;
    float ls = tb_clamp(tb_unit(P[P_SUB_LVL]) + md[MD_SUB_LVL], 0, 1); ls *= ls;
    float ln = tb_clamp(tb_unit(P[P_NZ_LVL]) + md[MD_NZ_LVL], 0, 1); ln *= ln;
    float pw1 = tb_clamp(tb_pw(P[P_O1_PW]) + md[MD_PW1] * 0.45f, 0.05f, 0.95f);
    float pw2 = tb_clamp(tb_pw(P[P_O2_PW]) + md[MD_PW2] * 0.45f, 0.05f, 0.95f);
    unsigned w1 = P[P_O1_WAVE], w2 = P[P_O2_WAVE], sync = P[P_O2_SYNC];
    unsigned r1 = P[P_O1_ROUTE], r2 = P[P_O2_ROUTE], rs = P[P_SUB_ROUTE], rn = P[P_NZ_ROUTE];
    float sub_inc = tb_clamp(f1 / TB_SR * (P[P_SUB_OCT] ? 0.25f : 0.5f), 0, 0.45f);
    unsigned subw = P[P_SUB_WAVE];
    float ncol = tb_unit(P[P_NZ_COLOR]);
    float nz_c = 0.04f + 0.96f * ncol * ncol;
    float nz_gain = 1.0f + (1.0f - ncol) * 2.0f;
    /* Route weights into filter buses */
    /* 0 or 1 as a float, built from bits: the compiler's own bool-to-float
     * conversion crashes the FM-1 (V05 tests), so never write "float w = cond". */
    float w1a = tb_i2f(r1 != ROUTE_F2), w1b = tb_i2f(r1 != ROUTE_F1);
    float w2a = tb_i2f(r2 != ROUTE_F2), w2b = tb_i2f(r2 != ROUTE_F1);
    float wsa = tb_i2f(rs != ROUTE_F2), wsb = tb_i2f(rs != ROUTE_F1);
    float wna = tb_i2f(rn != ROUTE_F2), wnb = tb_i2f(rn != ROUTE_F1);
    int need2 = (r1 != ROUTE_F1 && l1 > 0) || (r2 != ROUTE_F1 && l2 > 0) || (rs != ROUTE_F1 && ls > 0) || (rn != ROUTE_F1 && ln > 0) || P[P_F_ROUTE] == FROUTE_SER;

    if (stage == DIAG_S4C_LEVELS) {
        diag_sink = l1 + l2 + ls + ln + pw1 + pw2 + sub_inc + nz_c + nz_gain + w1a + w1b + w2a + w2b + wsa + wsb + wna + wnb
                    + tb_i2f(need2) + tb_i2f((int32_t)(w1 + w2 + sync + subw));
        if (done) v->active = 0;
        return;
    }
    /* Filters */
    static filt_t F1 AL, F2 AL;
    float key = tb_i2f((int32_t)v->note - 60);
    {
        float e = tb_bipolar(P[P_F1_ENV]);
        float semis = e * tb_abs(e) * 72.0f * v->e2 + tb_unit(P[P_F1_KEY]) * key + md[MD_CUT1] * 60.0f;
        float d = tb_unit(P[P_F1_DRIVE]);
        filt_set(&F1, P[P_F1_TYPE], tb_cutoff_hz(P[P_F1_CUT]) * tb_exp2(semis * (1.0f / 12.0f)),
                 tb_unit(P[P_F1_RES]) + md[MD_RES1], d * d * 15.0f);
    }
    {
        float e = tb_bipolar(P[P_F2_ENV]);
        float semis = e * tb_abs(e) * 72.0f * v->e2 + tb_unit(P[P_F2_KEY]) * key + md[MD_CUT2] * 60.0f;
        float d = tb_unit(P[P_F2_DRIVE]);
        filt_set(&F2, P[P_F2_TYPE], tb_cutoff_hz(P[P_F2_CUT]) * tb_exp2(semis * (1.0f / 12.0f)),
                 tb_unit(P[P_F2_RES]) + md[MD_RES2], d * d * 15.0f);
    }
    if (stage == DIAG_S4D_FILTERS) {
        diag_sink = F1.a1 + F1.a2 + F1.a3 + F1.k + F1.b1 + F1.drive + F2.a1 + F2.a2 + F2.a3 + F2.k + F2.b1 + F2.drive
                    + tb_i2f(F1.type + F2.type) + key;
        if (done) v->active = 0;
        return;
    }
    unsigned serial = P[P_F_ROUTE] == FROUTE_SER;
    float bal = tb_unit(P[P_F_BAL]);
    float g1 = serial ? 0.0f : tb_clamp(2.0f * (1.0f - bal), 0, 1);
    float g2 = serial ? 1.0f : tb_clamp(2.0f * bal, 0, 1);

    /* Amplitude */
    float vsens = tb_unit(P[P_VEL]);
    float velg = 1.0f - vsens * (1.0f - tb_i2f(v->vel) * (1.0f / 127.0f));
    float amp = v->aenv * velg * tb_clamp(1.0f + md[MD_AMP], 0.0f, 2.0f);
    if (stage == DIAG_S4E_AMP) { v->amp_prev = amp; diag_sink = amp + g1 + g2; if (done) v->active = 0; return; }
    float amp0 = v->amp_prev, damp = (amp - amp0) * (1.0f / CTRL);
    v->amp_prev = amp;

    for (unsigned i = 0; i < CTRL; ++i) {
        float aL = 0, aR = 0, bL = 0, bR = 0;
        for (unsigned j = 0; j < u; ++j) {
            float p1 = v->p1[j], p2 = v->p2[j];
            float o1 = l1 > 0 ? osc(w1, p1, inc1[j], pw1) * l1 : 0.0f;
            float o2 = l2 > 0 ? osc(w2, p2, inc2[j], pw2) * l2 : 0.0f;
            p1 += inc1[j];
            if (p1 >= 1.0f) { p1 -= 1.0f; if (sync) p2 = p1 * inc2[j] * tb_recip(inc1[j] + 1e-9f); }
            p2 += inc2[j]; if (p2 >= 1.0f) p2 -= 1.0f; if (p2 >= 1.0f) p2 -= 1.0f;
            v->p1[j] = p1; v->p2[j] = p2;
            float sa = o1 * w1a + o2 * w2a, sb = o1 * w1b + o2 * w2b;
            aL += sa * gl[j]; bL += sb * gl[j];
            aR += sa * gr[j]; bR += sb * gr[j];
        }
        float centre = 0;
        if (ls > 0) {
            float s = subw ? tb_sin1(v->ps) : (v->ps < 0.5f ? 1.0f : -1.0f) + blep(v->ps, sub_inc) - blep(v->ps < 0.5f ? v->ps + 0.5f : v->ps - 0.5f, sub_inc);
            v->ps += sub_inc; if (v->ps >= 1.0f) v->ps -= 1.0f;
            centre = s * ls;
            aL += centre * wsa; bL += centre * wsb;
            if (stereo) { aR += centre * wsa; bR += centre * wsb; }
        }
        if (ln > 0) {
            v->nz_lp += nz_c * (rand_bipolar() - v->nz_lp);
            float nz = v->nz_lp * ln * nz_gain;
            aL += nz * wna; bL += nz * wnb;
            if (stereo) { aR += nz * wna; bR += nz * wnb; }
        }
        if (stereo) { aL *= 0.7071f; bL *= 0.7071f; aR *= 0.7071f; bR *= 0.7071f; }
        float a = amp0 + damp * tb_i2f((int32_t)i);
        float yL, yR = 0;
        if (stage == DIAG_S5_OSC) { yL = aL + bL; yR = aR + bR; }
        else if (serial) {
            yL = filt_run(v->f[1][0], &F2, filt_run(v->f[0][0], &F1, aL) + bL);
            if (stereo) yR = filt_run(v->f[1][1], &F2, filt_run(v->f[0][1], &F1, aR) + bR);
        } else {
            yL = filt_run(v->f[0][0], &F1, aL) * g1;
            if (need2) yL += filt_run(v->f[1][0], &F2, bL) * g2;
            if (stereo) {
                yR = filt_run(v->f[0][1], &F1, aR) * g1;
                if (need2) yR += filt_run(v->f[1][1], &F2, bR) * g2;
            }
        }
        if (!stereo) yR = yL;
        outL[i] += yL * a;
        outR[i] += yR * a;
    }
    /* Safety net: a NaN or runaway value anywhere in this voice silences it
     * instead of reaching the output (x != x is true only for NaN). */
    float probe = v->amp_prev + v->f[0][0][0].ic1 + v->f[0][0][0].ic2 + v->f[1][0][0].ic1 + v->f[1][1][0].ic2 + v->p1[0] + v->p2[0];
    if (tb_isnan(probe) || probe > 1e6f || probe < -1e6f) {
        for (unsigned f = 0; f < 2; ++f) for (unsigned st = 0; st < 2; ++st) for (unsigned c = 0; c < 2; ++c) v->f[f][st][c].ic1 = v->f[f][st][c].ic2 = 0;
        done = 1;
    }
    if (done) v->active = 0;
}

/* ---- Effects ---- */
enum { CH_LEN = 1024, DL_LEN = 16384 }; /* powers of two: wrap with a mask. 16384 x int16 = 32 KB, 370 ms */
static float ch_buf[CH_LEN] AL;
static unsigned ch_w;
static float ch_phase;
static int16_t dl_buf[DL_LEN] AL;
static unsigned dl_w;
static float dl_time = 8000.0f, dl_lp;

TB_INLINE float ch_read(float d)
{
    float pos = tb_i2f((int32_t)ch_w) - d;
    if (pos < 0) pos += CH_LEN;
    int i = tb_floor(pos); float f = pos - tb_i2f(i);
    float a = ch_buf[i & (CH_LEN - 1)], b = ch_buf[(i + 1) & (CH_LEN - 1)];
    return a + (b - a) * f;
}
static RT void effects(const uint8_t *P, float *L, float *R, unsigned n)
{
    float cmix = tb_unit(P[P_CH_MIX]) * 0.7f;
    float dmix = tb_unit(P[P_DL_MIX]) * 0.6f;
    float cinc = tb_lfo_hz(P[P_CH_RATE]) / TB_SR;
    float cdepth = (0.0005f + 0.0075f * tb_unit(P[P_CH_DEPTH])) * TB_SR;
    float base = 0.012f * TB_SR;
    float target = tb_delay_seconds(P[P_DL_TIME]) * TB_SR;
    if (target > DL_LEN - 4) target = DL_LEN - 4;
    float fb = tb_unit(P[P_DL_FDBK]) * 0.85f;
    for (unsigned i = 0; i < n; ++i) {
        float l = L[i], r = R[i];
        if (cmix > 0) {
            float m = 0.5f * (l + r);
            ch_buf[ch_w] = m;
            float s1 = tb_sin1(ch_phase), s2 = tb_sin1(ch_phase < 0.75f ? ch_phase + 0.25f : ch_phase - 0.75f);
            float wl = ch_read(base + cdepth * (0.5f + 0.5f * s1));
            float wr = ch_read(base + cdepth * (0.5f + 0.5f * s2));
            ch_w = (ch_w + 1) & (CH_LEN - 1);
            ch_phase += cinc; if (ch_phase >= 1.0f) ch_phase -= 1.0f;
            l = l * (1.0f - 0.3f * cmix) + wl * cmix;
            r = r * (1.0f - 0.3f * cmix) + wr * cmix;
        }
        if (dmix > 0 || fb > 0) {
            dl_time += (target - dl_time) * 0.0005f;
            float pos = tb_i2f((int32_t)dl_w) - dl_time;
            if (pos < 0) pos += DL_LEN;
            int k = tb_floor(pos); float f = pos - tb_i2f(k);
            float a = tb_i2f(dl_buf[k & (DL_LEN - 1)]), b = tb_i2f(dl_buf[(k + 1) & (DL_LEN - 1)]);
            float wet = (a + (b - a) * f) * (1.0f / 16384.0f);
            dl_lp += 0.35f * (wet - dl_lp);
            float in = 0.5f * (l + r) * (dmix > 0 ? 1.0f : 0.0f) + dl_lp * fb;
            float s = tb_clamp(in, -1.99f, 1.99f) * 16384.0f;
            dl_buf[dl_w] = (int16_t)tb_f2i_round(s);
            dl_w = (dl_w + 1) & (DL_LEN - 1);
            l += wet * dmix; r += wet * dmix;
        }
        L[i] = l; R[i] = r;
    }
}

void tb_synth_init(void)
{
    for (unsigned i = 0; i < TB_MAX_NOTES; ++i) {
        unsigned char *b = (unsigned char *)&voices[i];
        for (unsigned k = 0; k < sizeof voices[i]; ++k) b[k] = 0;
    }
    for (unsigned i = 0; i < CH_LEN; ++i) ch_buf[i] = 0;
    for (unsigned i = 0; i < DL_LEN; ++i) dl_buf[i] = 0;
    ring_ctrl.head = ring_ctrl.tail = ring_midi.head = ring_midi.tail = 0;
    phrase_request = phrase_current = 0; phrase_sounding = 0; held_count = 0;
    bend_semis = 0; wheel = 0; selected = TB_PATCH_TARGET;
}
unsigned tb_active_voices(void) { return active_count(); }

RT int tb_synth_render(int32_t *out, unsigned frames)
{
    if (!out || frames != TB_BLOCK) return -1;
    phrase_block();          /* first: a phrase stop must not release a key you just pressed */
    drain(&ring_ctrl);
    drain(&ring_midi);
    const uint8_t *P = active_patch();
    static float L[TB_BLOCK] AL, R[TB_BLOCK] AL;
    for (unsigned i = 0; i < TB_BLOCK; ++i) L[i] = R[i] = 0;
    if (P) {
        unsigned cap = unison_cap(P, active_count());
        for (unsigned b = 0; b < TB_BLOCK; b += CTRL)
            for (unsigned i = 0; i < TB_MAX_NOTES; ++i)
                if (voices[i].active) voice_run(&voices[i], P, L + b, R + b, cap);
        for (unsigned l = 0; l < 2; ++l) {
            unsigned base = l ? P_L2_WAVE : P_L1_WAVE;
            global_lfo[l] += tb_lfo_hz(P[base + 1]) * (float)TB_BLOCK / TB_SR;
            global_lfo[l] -= tb_i2f(tb_floor(global_lfo[l]));
        }
        if (diag_mode == DIAG_NORMAL) effects(P, L, R, TB_BLOCK);
    }
    if (diag_mode == DIAG_TONE) {   /* plain 440 Hz sine, no voice code at all */
        static float tone;
        for (unsigned i = 0; i < TB_BLOCK; ++i) {
            L[i] = R[i] = 0.5f * tb_sin1(tone);
            tone += 440.0f / TB_SR; if (tone >= 1.0f) tone -= 1.0f;
        }
    }
    float vol = tb_unit(P ? P[P_VOLUME] : 100);
    vol = vol * vol * 0.5f;
    for (unsigned i = 0; i < TB_BLOCK; ++i) {
        float l = tb_tanh(L[i] * vol), r = tb_tanh(R[i] * vol);
        if (tb_isnan(l)) l = 0;  /* never convert a NaN to an integer */
        if (tb_isnan(r)) r = 0;
        out[2 * i] = tb_f2i_round(l * 4194000.0f) * 2;   /* Q23, |l| < 1 */
        out[2 * i + 1] = tb_f2i_round(r * 4194000.0f) * 2;
    }
    return 0;
}

/* ---- Render-ahead ring ----
 * TIMBRE renders in the control task (tb_audio_pump) a few blocks ahead.
 * The audio interrupt only copies a finished block (tb_audio_pop), so none
 * of TIMBRE's DSP runs on the small interrupt stack or in interrupt context.
 * Single producer (control task), single consumer (audio interrupt). */
enum { RING_BLOCKS = 16, RING_TARGET = 6 };  /* 6 blocks = 17 ms ahead */
static int32_t ring_pcm[RING_BLOCKS][2 * TB_BLOCK] AL;
static volatile uint32_t ring_write, ring_read, ring_underruns;
void tb_audio_pump(void)
{
    while (ring_write - ring_read < RING_TARGET) {
        tb_synth_render(ring_pcm[ring_write % RING_BLOCKS], TB_BLOCK);
        TB_BARRIER();
        ring_write = ring_write + 1;
    }
}
RT int tb_audio_pop(int32_t *out)
{
    uint32_t r = ring_read;
    if (ring_write == r) {           /* the control task fell behind: silence */
        for (unsigned i = 0; i < 2 * TB_BLOCK; ++i) out[i] = 0;
        ring_underruns = ring_underruns + 1;
        return -1;
    }
    TB_BARRIER();
    const int32_t *src = ring_pcm[r % RING_BLOCKS];
    for (unsigned i = 0; i < 2 * TB_BLOCK; ++i) out[i] = src[i];
    TB_BARRIER();
    ring_read = r + 1;
    return 0;
}
unsigned tb_audio_underruns(void) { return ring_underruns; }

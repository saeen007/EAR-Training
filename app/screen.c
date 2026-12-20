/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * TIMBRE: sound-matching synthesis trainer for the M-VAVE FM-1.
 * Replaces the FM1 Open groovebox screen. The SDK calls groove_screen_init
 * once and groove_screen_control from its control loop. */
#include "fm1.h"
#include "fm1_device.h"
#include "version.h"
#include "timbre/synth.h"
#include "timbre/crumb.h"
#include "timbre/selftest.h"
#include "timbre/params.h"
#include "timbre/lessons.h"
#include "timbre/match.h"
#include "timbre/progress.h"
#include "timbre/gfx.h"
#include "timbre/tbmath.h"
#include "timbre/ui_state.h"

/* Physical controls (fm1_controls_read order) */
enum { B_OCT_DOWN, B_OCT_UP, B_FX, B_SEL, B_ENV, B_LFO, B_EDIT, B_GLO, B_HOME, B_SAVE, B_ARP, B_SEQ, B_PLAY, B_REC };
#define BTN(b) (1u << (b))
enum { E_SELECT = 0, E_ALGO = 1, E_K1 = 2, E_PRESETS = 6 };
enum { FIRST_NOTE = 53 }; /* key 0 is F3 */

static tb_ui_t ui;
static uint8_t target[P_COUNT], user[P_COUNT], sandbox[P_COUNT];
static tb_progress_t progress;
static tb_match_t result;

/* ---------- small helpers ---------- */
static char *s_cat(char *o, const char *s) { while (*s) *o++ = *s++; *o = 0; return o; }
static char *s_num(char *o, unsigned v)
{
    char t[10]; unsigned n = 0;
    do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n) *o++ = t[--n];
    *o = 0; return o;
}
static int free_play(void) { return ui.lesson >= tb_lesson_count(); }
static const tb_lesson_t *lesson(void) { return tb_lesson(ui.lesson); }
static void notice(const char *text, unsigned ms)
{
    unsigned i = 0;
    for (; text[i] && i < sizeof ui.notice - 1; ++i) ui.notice[i] = text[i];
    ui.notice[i] = 0;
    ui.notice_until = fm1_millis() + ms;
    ui.dirty = 1;
}
static unsigned passed(unsigned l)
{
    const tb_lesson_t *L = tb_lesson(l);
    unsigned n = 0;
    if (!L || l >= TB_SAVE_LESSONS) return 0;
    for (unsigned c = 0; c < L->count && c < TB_SAVE_CHALLENGES; ++c) n += progress.stars[l][c] != 0;
    return n;
}
static int unlocked(unsigned l)
{
    if (l == 0 || l >= tb_lesson_count() || progress.unlock_all) return 1;
    return passed(l - 1) == tb_lesson(l - 1)->count;
}
static int editable(unsigned p) { return free_play() || tb_lesson_edits(lesson(), p); }
static uint8_t *edited(void) { return free_play() ? sandbox : user; }

/* Pages the player can use in this lesson, across all groups. */
static void build_pages(void)
{
    ui.page_count = 0;
    for (unsigned g = 0; g < GROUP_COUNT; ++g)
        for (unsigned p = 0; p < tb_group_pages(g); ++p) {
            const tb_page_t *pg = tb_group_page(g, p);
            int any = 0;
            for (unsigned k = 0; k < 4; ++k) if (pg->knob[k] >= 0 && editable((unsigned)pg->knob[k])) any = 1;
            if (any && ui.page_count < TB_UI_MAX_PAGES) {
                ui.pages[ui.page_count].group = (uint8_t)g;
                ui.pages[ui.page_count].page = (uint8_t)p;
                ++ui.page_count;
            }
        }
    if (ui.page >= ui.page_count) ui.page = 0;
}
static const tb_page_t *current_page(void)
{
    if (!ui.page_count) return 0;
    return tb_group_page(ui.pages[ui.page].group, ui.pages[ui.page].page);
}
static int open_group(unsigned group)
{
    /* EDIT toggles between oscillator and filter pages */
    if (group == GROUP_OSC && ui.screen == S_EDIT && ui.page_count && ui.pages[ui.page].group == GROUP_OSC) group = GROUP_FILTER;
    else if (group == GROUP_OSC && ui.screen == S_EDIT && ui.page_count && ui.pages[ui.page].group == GROUP_FILTER) group = GROUP_OSC;
    for (unsigned i = 0; i < ui.page_count; ++i)
        if (ui.pages[i].group == group) {
            /* pressing the same group again steps through its pages */
            if (ui.screen == S_EDIT && ui.pages[ui.page].group == group) {
                unsigned n = (ui.page + 1) % ui.page_count;
                if (ui.pages[n].group == group) { ui.page = (uint8_t)n; return 1; }
            }
            ui.page = (uint8_t)i;
            return 1;
        }
    return 0;
}

/* ---------- challenge flow ---------- */
static void phrase_start(void)
{
    tb_phrase_play(ui.phrase);
    ui.playing = 1;
}
static void load_challenge(unsigned l, unsigned c)
{
    tb_all_notes_off();
    ui.notice[0] = 0;
    ui.lesson = (uint8_t)l; ui.challenge = (uint8_t)c;
    ui.attempts = 0; ui.hints = 0; ui.hint_level = 0;
    if (free_play()) {
        tb_synth_set_patches(sandbox, sandbox);
        tb_synth_select(TB_PATCH_USER);
        ui.phrase = PHRASE_MELODY;
        build_pages();
        ui.screen = S_EDIT;
        tb_phrase_stop(); ui.playing = 0;
    } else {
        tb_challenge_build(l, c, progress.difficulty, target, user);
        tb_synth_set_patches(target, user);
        tb_synth_select(TB_PATCH_TARGET);
        ui.phrase = lesson()->challenges[c].phrase;
        build_pages();
        ui.page = 0;
        ui.screen = S_INTRO;
        tb_phrase_play_once(ui.phrase);   /* a preview of the target, once; PLAY loops it */
        ui.playing = 1;
    }
    progress.last_lesson = (uint8_t)l; progress.last_challenge = (uint8_t)c;
    ui.dirty = 1;
}
static void check_now(void)
{
    if (free_play()) { notice("FREE PLAY: NOTHING TO CHECK", 1500); return; }
    ++ui.attempts;
    tb_match(target, user, lesson()->edit, progress.difficulty, &result);
    if (result.pass) {
        unsigned stars = ui.attempts <= 2 && !ui.hints ? 3 : ui.attempts <= 4 && ui.hints <= 1 ? 2 : 1;
        uint8_t *slot = &progress.stars[ui.lesson][ui.challenge];
        if (stars > *slot) *slot = (uint8_t)stars;
        ui.stars = (uint8_t)stars;
        ui.screen = S_MATCHED;
        ui.matched_at = fm1_millis() | 1u;
        tb_progress_save(&progress);
    } else ui.screen = S_RESULT;
    ui.dirty = 1;
}
static void next_challenge(int delta)
{
    if (free_play()) return;
    int c = (int)ui.challenge + delta, l = ui.lesson;
    if (c >= (int)lesson()->count) {
        if (l + 1 < (int)tb_lesson_count() && unlocked((unsigned)l + 1)) { ++l; c = 0; }
        else { c = (int)lesson()->count - 1; notice("FINISH THIS LESSON TO UNLOCK THE NEXT", 1800); }
    }
    if (c < 0) c = 0;
    load_challenge((unsigned)l, (unsigned)c);
}
/* After a match: the next sound not yet matched in this lesson, else the next
 * lesson. Returns 0 when everything is done (stay on the matched screen). */
static int advance_after_match(void)
{
    ui.matched_at = 0;
    unsigned l = ui.lesson, n = lesson()->count;
    for (unsigned k = 1; k < n; ++k) {
        unsigned c = (ui.challenge + k) % n;
        if (c >= TB_SAVE_CHALLENGES || l >= TB_SAVE_LESSONS || !progress.stars[l][c]) { load_challenge(l, c); return 1; }
    }
    if (l + 1u < tb_lesson_count() && unlocked(l + 1u)) {
        unsigned nl = l + 1u, nc = 0;
        while (nc + 1u < tb_lesson(nl)->count && nl < TB_SAVE_LESSONS && nc < TB_SAVE_CHALLENGES && progress.stars[nl][nc]) ++nc;
        load_challenge(nl, nc);
        return 1;
    }
    return 0;
}

/* ---------- drawing ---------- */
static void top_bar(void)
{
    char t[48], *o = t;
    gfx_fill(0, 0, 240, 26, C_BAR);
    if (free_play()) { gfx_text(8, 10, "FREE PLAY", 1, C_TEXT); gfx_text_right(232, 10, "ALL CONTROLS", 1, C_DIM); return; }
    o = s_cat(o, "L"); o = s_num(o, ui.lesson + 1u); o = s_cat(o, " ");
    o = s_cat(o, lesson()->title);
    t[17] = 0;
    gfx_text(8, 10, t, 1, C_TEXT);
    o = t; o = s_num(o, ui.challenge + 1u); o = s_cat(o, "/"); s_num(o, lesson()->count);
    gfx_text(118, 10, t, 1, C_DIM);
    int tgt = tb_synth_selected() == TB_PATCH_TARGET;
    gfx_fill(168, 5, 66, 17, tgt ? C_AMBER : C_CYAN);
    gfx_text_center(201, 10, tgt ? "TARGET" : "YOURS", 1, C_BACK);
}
static void bottom_hint(const char *text)
{
    gfx_fill(0, 200, 240, 40, C_BAR);
    gfx_fill(0, 200, 240, 1, C_LINE);
    gfx_text_center(120, 216, text, 1, C_DIM);
}
static void notice_strip(void)
{
    if (!ui.notice[0]) return;
    gfx_fill(0, 178, 240, 20, C_SEL);
    gfx_text_center(120, 185, ui.notice, 1, C_AMBER);
}
static void lines(int x, int y, const char *s, uint16_t c, unsigned max_lines)
{
    char line[41];
    unsigned n = 0, count = 0;
    for (;; ++s) {
        if (*s == '\n' || !*s || n == 40) {
            line[n] = 0;
            if (n) gfx_text(x, y, line, 1, c);
            y += 12; n = 0;
            if (!*s || ++count >= max_lines) break;
            if (*s != '\n') line[n++] = *s;
            continue;
        }
        line[n++] = *s;
    }
}
static void draw_map(void)
{
    gfx_fill(0, 0, 240, 26, C_BAR);
    gfx_text(8, 10, "LESSONS", 1, C_TEXT);
    static const char *const diff[] = {"EASY", "NORMAL", "HARD"};
    gfx_text_right(232, 10, diff[progress.difficulty], 1, C_DIM);
    unsigned total = tb_lesson_count() + 1, rows = 8;
    unsigned first = ui.map_cursor < 3 ? 0 : ui.map_cursor - 3;
    if (first + rows > total) first = total > rows ? total - rows : 0;
    for (unsigned r = 0; r < rows && first + r < total; ++r) {
        unsigned l = first + r;
        int y = 32 + (int)r * 16;
        int sel = l == ui.map_cursor;
        char t[40], *o = t;
        if (sel) gfx_fill(4, y - 4, 232, 16, C_SEL);
        if (l == tb_lesson_count()) {
            gfx_text(10, y, "FREE PLAY", 1, sel ? C_AMBER : C_TEXT);
            gfx_text_right(230, y, "SANDBOX", 1, C_DIM);
            continue;
        }
        o = s_cat(o, "L"); o = s_num(o, l + 1); o = s_cat(o, l + 1 < 10 ? "  " : " "); s_cat(o, tb_lesson(l)->title);
        int open = unlocked(l);
        gfx_text(10, y, t, 1, sel ? C_AMBER : open ? C_TEXT : C_FAINT);
        unsigned p = passed(l), n = tb_lesson(l)->count;
        if (!open) gfx_text_right(230, y, G_LOCK " LOCK", 1, C_FAINT);
        else if (p == n) gfx_text_right(230, y, G_CHECK, 1, C_GREEN);
        else { o = t; o = s_num(o, p); o = s_cat(o, "/"); s_num(o, n); gfx_text_right(230, y, t, 1, sel ? C_AMBER : C_DIM); }
    }
    /* selected challenge */
    gfx_fill(0, 162, 240, 1, C_LINE);
    if (ui.map_cursor < tb_lesson_count()) {
        const tb_lesson_t *L = tb_lesson(ui.map_cursor);
        unsigned c = ui.map_challenge < L->count ? ui.map_challenge : 0;
        char t[48], *o = t;
        o = s_num(o, c + 1); o = s_cat(o, ". "); s_cat(o, L->challenges[c].name);
        gfx_text(10, 170, t, 1, C_TEXT);
        unsigned st = ui.map_cursor < TB_SAVE_LESSONS ? progress.stars[ui.map_cursor][c] : 0;
        o = t; *o = 0;
        for (unsigned i = 0; i < 3; ++i) o = s_cat(o, i < st ? G_STAR : G_STAR_OPEN);
        gfx_text_right(230, 170, t, 1, st ? C_AMBER : C_FAINT);
        gfx_text(10, 184, unlocked(ui.map_cursor) ? G_PLAY " PLAY/STOP TO START" : G_LOCK " FINISH THE LESSON BEFORE", 1,
                 unlocked(ui.map_cursor) ? C_CYAN : C_FAINT);
    } else gfx_text(10, 177, G_PLAY " PLAY/STOP: ALL CONTROLS, NO TARGET", 1, C_CYAN);
    bottom_hint("ALGO LESSON  -  PRESETS CHALLENGE");
}
static void draw_intro(void)
{
    top_bar();
    const tb_lesson_t *L = lesson();
    gfx_text(10, 38, "NEW SOUND", 2, C_AMBER);
    gfx_text(10, 60, L->challenges[ui.challenge].name, 1, C_CYAN);
    lines(10, 80, L->intro, C_TEXT, 3);
    gfx_text(10, 122, "YOU CAN CHANGE:", 1, C_DIM);
    char t[160], *o = t;
    unsigned col = 0;
    *o = 0;
    for (const int16_t *e = L->edit; *e >= 0; ++e) {
        const char *name = tb_param((unsigned)*e)->longname;
        unsigned len = 0; while (name[len]) ++len;
        if (o != t) { o = s_cat(o, ","); ++col; }
        if (col + len + 1 > 38) { o = s_cat(o, "\n"); col = 0; }
        else if (o != t) { o = s_cat(o, " "); ++col; }
        if ((unsigned)(o - t) + len + 4 >= sizeof t) { s_cat(o, "..."); break; }
        o = s_cat(o, name); col += len;
    }
    lines(10, 136, t, C_TEXT, 3);
    gfx_text(10, 186, ui.playing ? G_PLAY " PLAYING - KEYS OR SEL STOP IT" : "PLAY/STOP LOOPS THE PHRASE", 1, C_DIM);
    bottom_hint("SEL TARGET/YOURS - TURN A KNOB");
}
/* --- small visualisations of YOUR settings (never the target's) --- */
static void viz_wave(unsigned wave, unsigned pw)
{
    int16_t xy[2 * 65];
    for (unsigned i = 0; i <= 64; ++i) {
        float p = tb_i2f((int32_t)(i % 32)) / 32.0f, v; /* two cycles */
        float w = tb_pw(pw);
        switch (wave) {
        case WAVE_SIN: v = tb_sin1(p < 1.0f ? p : 0.0f); break;
        case WAVE_TRI: v = 1.0f - 4.0f * tb_abs(p - 0.5f); v = -v; break;
        case WAVE_SAW: v = 2.0f * p - 1.0f; break;
        default: v = p < w ? 1.0f : -1.0f; break;
        }
        xy[2 * i] = (int16_t)(24 + i * 3);
        xy[2 * i + 1] = (int16_t)tb_f2i_round(112.0f - v * 38.0f);
    }
    gfx_line(20, 112, 220, 112, C_LINE);
    gfx_poly(xy, 65, C_CYAN);
}
static float filter_db(unsigned type, float hz, float res, float f)
{
    float x = f * tb_recip_f(hz), k = 2.0f - 1.97f * res;
    float x2 = x * x, re = 1.0f - x2, im = k * x;
    float m2 = re * re + im * im;
    float g;
    switch (type) {
    case FT_HP: g = x2 * x2 * tb_recip_f(m2); break;
    case FT_BP: g = (k * x) * (k * x) * tb_recip_f(m2); break;
    case FT_LP24: { float im2 = 1.4142f * x; g = tb_recip_f(m2 * (re * re + im2 * im2)); break; }
    default: g = tb_recip_f(m2); break;
    }
    return 10.0f * tb_log2(g + 1e-9f) * 0.30103f;
}
static void viz_filter(unsigned which)
{
    const uint8_t *P = edited();
    unsigned base = which ? P_F2_TYPE : P_F1_TYPE;
    float hz = tb_cutoff_hz(P[base + 1]), res = tb_unit(P[base + 2]);
    int16_t xy[2 * 50];
    for (unsigned i = 0; i < 50; ++i) {
        float f = 20.0f * tb_exp2(tb_i2f((int32_t)i) * (9.97f / 49.0f));
        float db = tb_clamp(filter_db(P[base], hz, res, f), -30.0f, 18.0f);
        xy[2 * i] = (int16_t)(20 + i * 4);
        xy[2 * i + 1] = (int16_t)tb_f2i_round(96.0f - db * 1.6f);
    }
    gfx_line(20, 96, 220, 96, C_LINE);
    float pos = tb_log2(hz / 20.0f) / 9.97f;
    int cx = 20 + tb_floor(tb_clamp(pos, 0, 1) * 196.0f);
    for (int y = 50; y < 150; y += 6) gfx_fill(cx, y, 1, 3, C_LINE);
    gfx_poly(xy, 50, C_CYAN);
    gfx_text(20, 158, "LOW", 1, C_FAINT);
    gfx_text_right(220, 158, "HIGH", 1, C_FAINT);
}
static void viz_env(unsigned base)
{
    const uint8_t *P = edited();
    /* time axis is the square root of seconds so short and long both show */
    float a = tb_env_seconds(P[base]), d = tb_env_seconds(P[base + 1]), s = tb_unit(P[base + 2]), r = tb_env_seconds(P[base + 3]);
    float wa = 6.0f + 50.0f * tb_exp2(0.5f * tb_log2(a)), wd = 6.0f + 50.0f * tb_exp2(0.5f * tb_log2(d)), wr = 6.0f + 50.0f * tb_exp2(0.5f * tb_log2(r));
    int x0 = 20, y0 = 150, top = 60, x1 = x0 + tb_floor(wa), x2 = x1 + tb_floor(wd), x3 = x2 + 40, x4 = x3 + tb_floor(wr);
    int ys = y0 - tb_floor(s * tb_i2f(y0 - top));
    if (x4 > 220) { float sc = 200.0f * tb_recip_f(tb_i2f(x4 - x0)); x1 = x0 + tb_floor(tb_i2f(x1 - x0) * sc); x2 = x0 + tb_floor(tb_i2f(x2 - x0) * sc); x3 = x0 + tb_floor(tb_i2f(x3 - x0) * sc); x4 = 220; }
    int16_t xy[] = {(int16_t)x0, (int16_t)y0, (int16_t)x1, (int16_t)top, (int16_t)x2, (int16_t)ys, (int16_t)x3, (int16_t)ys, (int16_t)x4, (int16_t)y0};
    gfx_line(20, y0, 220, y0, C_LINE);
    gfx_poly(xy, 5, C_CYAN);
}
static void viz_lfo(unsigned base)
{
    const uint8_t *P = edited();
    int16_t xy[2 * 65];
    unsigned wave = P[base];
    for (unsigned i = 0; i <= 64; ++i) {
        float p = tb_i2f((int32_t)(i % 32)) / 32.0f, v;
        switch (wave) {
        case LW_SIN: v = tb_sin1(p); break;
        case LW_TRI: v = 1.0f - 4.0f * tb_abs(p - 0.5f); break;
        case LW_SAW: v = 2.0f * p - 1.0f; break;
        case LW_SQR: v = p < 0.5f ? 1.0f : -1.0f; break;
        default: { static const float st[] = {0.6f, -0.3f, 0.9f, -0.8f, 0.1f, 0.5f, -0.6f, 0.3f}; v = st[i / 8]; break; }
        }
        xy[2 * i] = (int16_t)(24 + i * 3);
        xy[2 * i + 1] = (int16_t)tb_f2i_round(108.0f - v * 34.0f);
    }
    gfx_line(20, 108, 220, 108, C_LINE);
    gfx_poly(xy, 65, C_CYAN);
}
static void viz_mod(unsigned slot)
{
    const uint8_t *P = edited();
    char a[12], b[12], c[12];
    tb_param_format(P_MOD_SRC(slot), P[P_MOD_SRC(slot)], a);
    tb_param_format(P_MOD_DST(slot), P[P_MOD_DST(slot)], b);
    tb_param_format(P_MOD_AMT(slot), P[P_MOD_AMT(slot)], c);
    gfx_text_center(120, 80, a, 2, C_CYAN);
    gfx_text_center(120, 100, G_DOWN, 2, C_DIM);
    gfx_text_center(120, 120, b, 2, C_CYAN);
    gfx_text_center(120, 146, c, 1, C_DIM);
}
static void draw_edit(void)
{
    top_bar();
    const tb_page_t *pg = current_page();
    if (!pg) { bottom_hint("NOTHING TO EDIT"); return; }
    char t[24], *o = t;
    gfx_text(10, 34, pg->title, 1, C_DIM);
    o = s_num(o, ui.page + 1u); o = s_cat(o, "/"); s_num(o, ui.page_count);
    gfx_text_right(230, 34, t, 1, C_FAINT);
    const uint8_t *P = edited();
    /* big readout of the control last turned */
    uint32_t now = fm1_millis();
    if (ui.touched >= 0 && now - ui.touched_at < 1500u) {
        char v[12];
        tb_param_format((unsigned)ui.touched, P[ui.touched], v);
        gfx_text(10, 50, tb_param((unsigned)ui.touched)->longname, 1, C_TEXT);
        gfx_text_right(230, 46, v, 2, C_CYAN);
    }
    unsigned g = ui.pages[ui.page].group, pi = ui.pages[ui.page].page;
    if (g == GROUP_OSC && pi <= 3) viz_wave(P[pi < 2 ? P_O1_WAVE : P_O2_WAVE], P[pi < 2 ? P_O1_PW : P_O2_PW]);
    else if (g == GROUP_OSC && pi == 4) viz_wave(P[P_SUB_WAVE] ? WAVE_SIN : WAVE_SQR, 64);
    else if (g == GROUP_FILTER) viz_filter(pi >= 2);
    else if (g == GROUP_ENV) viz_env(pi ? P_E2_A : P_AE_A);
    else if (g == GROUP_LFO && pi < 2) viz_lfo(pi ? P_L2_WAVE : P_L1_WAVE);
    else if (g == GROUP_LFO) viz_mod(pi - 2);
    else {
        static const char *const help[] = {"", "", "", "", "", "NOISE: BREATH AND HISS", "UNISON: STACKED, DETUNED COPIES", "VOICE: HOW NOTES BEHAVE"};
        if (g == GROUP_OSC && pi < 8) gfx_text_center(120, 104, help[pi], 1, C_DIM);
        if (g == GROUP_FX) gfx_text_center(120, 104, pi ? "DELAY: ECHOES" : "CHORUS: WIDTH AND SWIRL", 1, C_DIM);
    }
    notice_strip();
    /* knob row */
    gfx_fill(0, 198, 240, 42, C_BAR);
    gfx_fill(0, 198, 240, 1, C_LINE);
    for (unsigned k = 0; k < 4; ++k) {
        int cx = 30 + (int)k * 60;
        int p = pg->knob[k];
        if (k) gfx_fill(cx - 30, 204, 1, 30, C_LINE);
        if (p < 0) continue;
        const tb_param_t *d = tb_param((unsigned)p);
        if (!editable((unsigned)p)) {
            gfx_text_center(cx, 207, d->name, 1, C_FAINT);
            gfx_text_center(cx, 222, G_LOCK, 1, C_FAINT);
            continue;
        }
        char v[12];
        tb_param_format((unsigned)p, P[p], v);
        gfx_text_center(cx, 207, d->name, 1, C_DIM);
        gfx_text_center(cx, 222, v, 1, ui.touched == p ? C_CYAN : C_TEXT);
    }
}
static void draw_result(void)
{
    top_bar();
    gfx_text(10, 38, "NOT QUITE", 2, C_AMBER);
    char t[48], *o = t;
    o = s_num(o, result.correct); o = s_cat(o, " OF "); o = s_num(o, result.checked); s_cat(o, " RIGHT");
    gfx_text_right(230, 44, t, 1, C_DIM);
    int y = 70;
    for (unsigned i = 0; i < result.right_count && i < 2; ++i, y += 16) {
        gfx_text(10, y, G_CHECK, 1, C_GREEN);
        const char *n = tb_param_title(result.right[i]);
        gfx_text(24, y, n, 1, C_TEXT);
    }
    for (unsigned i = 0; i < result.wrong_count && i < TB_MAX_WRONG && i < 4; ++i, y += 16) {
        gfx_text(10, y, G_CROSS, 1, C_AMBER);
        if (progress.difficulty == DIFF_HARD) gfx_text(24, y, tb_param_title((unsigned)result.wrong[i].param), 1, C_TEXT);
        else { tb_wrong_text(&result.wrong[i], t); gfx_text(24, y, t, 1, C_TEXT); }
    }
    if (result.wrong_count > 4) gfx_text(24, y, "...AND MORE", 1, C_DIM);
    o = t; o = s_cat(o, "ATTEMPT "); s_num(o, ui.attempts);
    gfx_text(10, 160, t, 1, C_DIM);
    notice_strip();
    bottom_hint("SEL COMPARE - HOLD SAVE TO CHECK");
}
static void draw_hint(void)
{
    top_bar();
    char t[48], *o = t, a[40], b[40], c[40];
    o = s_cat(o, "HINT "); o = s_num(o, ui.hint_level); s_cat(o, "/3");
    gfx_text_right(230, 44, t, 1, C_AMBER);
    gfx_text(10, 38, ui.hint_level == 1 ? "LISTEN FOR" : ui.hint_level == 2 ? "LOOK AT" : "TRY THIS", 2, C_AMBER);
    tb_hint(&result, ui.hint_level, a, b, c);
    gfx_text(10, 76, a, 1, C_TEXT);
    gfx_text(10, 92, b, 1, C_TEXT);
    gfx_text(10, 108, c, 1, C_TEXT);
    gfx_text(10, 160, ui.hint_level < 3 ? "REC AGAIN FOR A STRONGER HINT" : "THAT IS THE LAST HINT", 1, C_DIM);
    notice_strip();
    bottom_hint("ANY KNOB RETURNS TO EDITING");
}
static void draw_matched(void)
{
    top_bar();
    gfx_text(10, 40, "MATCHED", 3, C_GREEN);
    char t[48], *o = t;
    for (unsigned i = 0; i < 3; ++i) o = s_cat(o, i < ui.stars ? G_STAR : G_STAR_OPEN);
    gfx_text(10, 76, t, 3, C_AMBER);
    o = t; o = s_num(o, ui.attempts); o = s_cat(o, ui.attempts == 1 ? " ATTEMPT - " : " ATTEMPTS - ");
    o = s_num(o, ui.hints); s_cat(o, ui.hints == 1 ? " HINT" : " HINTS");
    gfx_text(10, 110, t, 1, C_DIM);
    unsigned p = passed(ui.lesson), n = lesson()->count;
    if (p < n) {
        o = t; o = s_num(o, n - p); o = s_cat(o, n - p == 1 ? " MORE TO " : " MORE TO ");
        if (ui.lesson + 1u < tb_lesson_count()) { o = s_cat(o, "UNLOCK "); s_cat(o, tb_lesson(ui.lesson + 1u)->title); }
        else s_cat(o, "FINISH");
        t[38] = 0;
        gfx_text(10, 140, t, 1, C_TEXT);
    } else gfx_text(10, 140, ui.lesson + 1u < tb_lesson_count() ? "LESSON COMPLETE - NEXT IS OPEN" : "COURSE COMPLETE!", 1, C_GREEN);
    gfx_text(10, 158, ui.matched_at ? "PLAY/STOP: GO NOW" : "SEL COMPARES BOTH SOUNDS", 1, C_FAINT);
    notice_strip();
    bottom_hint(ui.matched_at ? "NEXT SOUND IN A MOMENT - SEL TO STAY" : "PLAY/STOP: NEXT SOUND");
}
static void draw_settings(void)
{
    gfx_fill(0, 0, 240, 26, C_BAR);
    gfx_text(8, 10, "SETTINGS", 1, C_TEXT);
    gfx_text_right(232, 10, "EAR TRAINING V" EAR_TRAINING_VERSION, 1, C_DIM);   /* from version.h */
    static const char *const diff[] = {"EASY", "NORMAL", "HARD"};
    gfx_text(10, 44, "KNOB 1  DIFFICULTY", 1, C_DIM);
    gfx_text(10, 58, diff[progress.difficulty], 2, C_CYAN);
    gfx_text(10, 84, progress.difficulty == 0 ? "WIDE TOLERANCE, DIRECTION SHOWN" : progress.difficulty == 1 ? "NORMAL TOLERANCE, DIRECTION SHOWN" : "TIGHT, NAMES THE CONTROL ONLY", 1, C_FAINT);
    gfx_text(10, 106, "KNOB 2  UNLOCK ALL LESSONS", 1, C_DIM);
    gfx_text(10, 120, progress.unlock_all ? "ON" : "OFF", 2, C_CYAN);
    gfx_text(10, 138, "HOLD REC 3 SECONDS: RESET PROGRESS", 1, C_DIM);
    gfx_text(10, 148, "KNOB 4: FLOAT FAULT TEST", 1, C_DIM);
    char t[40], *o = t;
    /* audio test mode and load, for tracking down hardware problems */
    static const char *const modes[] = {"NORMAL", "NO NOTES", "TEST TONE"};
    o = s_cat(o, "KNOB 3 AUDIO: "); s_cat(o, modes[tb_synth_diag()]);
    gfx_text(10, 168, t, 1, tb_synth_diag() ? C_AMBER : C_DIM);
    {
        struct fm1_audio_stats st; fm1_audio_stats_read(&st);
        uint32_t clock = fm1_device_clock();
        uint32_t block = clock ? (uint32_t)((uint64_t)clock * 128u / 44118u) : 0;
        unsigned pct = block ? (unsigned)((uint64_t)st.peak_ticks * 100u / block) : 0;
        o = t; o = s_cat(o, "IRQ "); o = s_num(o, pct); o = s_cat(o, "% OVR "); o = s_num(o, st.overruns);
        o = s_cat(o, " UNDER "); s_num(o, tb_audio_underruns());
        gfx_text(10, 178, t, 1, C_DIM);
    }
    if (tb_crumb_last()) {   /* only after the KNOB 4 fault test reset the FM-1 */
        o = t; o = s_cat(o, "LAST RUN: CHECKPOINT "); o = s_num(o, tb_crumb_last());
        o = s_cat(o, " BLOCKS "); s_num(o, tb_crumb_blocks());
        gfx_text(10, 188, t, 1, C_AMBER);
    }
    o = t;
    unsigned done = 0, all = 0;
    for (unsigned l = 0; l < tb_lesson_count(); ++l) { done += passed(l); all += tb_lesson(l)->count; }
    o = s_num(o, done); o = s_cat(o, " OF "); o = s_num(o, all); s_cat(o, " SOUNDS MATCHED");
    gfx_text(10, 158, t, 1, C_TEXT);
    notice_strip();
    bottom_hint("GLO TO CLOSE");
}
/* ---- Startup animation (about 3 s; any button, key or knob skips it) ----
 * 0-1.1 s   an oscilloscope trace sweeps in, passing through the synth's four
 *           waves: sine, triangle, saw, square
 * 1.1-1.6 s the trace settles into a slow sine and sinks below the title,
 *           while E, A, R drop in one by one
 * 1.6-2.3 s TRAINING, then the subtitle, fade in
 * Integer/float handling follows tbmath.h: no conversions, no division. */
enum { BOOT_MS = 3000 };
static uint16_t mix565(uint16_t a, uint16_t b, unsigned t256)   /* a -> b, t in 0..256 */
{
    unsigned ar = a >> 11, ag = (a >> 5) & 63, ab = a & 31, br = b >> 11, bg = (b >> 5) & 63, bb = b & 31;
    unsigned r = (ar * (256 - t256) + br * t256) >> 8, g = (ag * (256 - t256) + bg * t256) >> 8, bl = (ab * (256 - t256) + bb * t256) >> 8;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}
static unsigned ramp256(uint32_t t, uint32_t start, uint32_t len)   /* 0 before start, 256 after start+len */
{
    if (t <= start) return 0;
    if (t >= start + len) return 256;
    return (t - start) * 256u / len;
}
static float wave_shape(unsigned w, float ph)   /* ph in [0,1) */
{
    switch (w & 3u) {
    case 0: return tb_sin1(ph);
    case 1: return ph < 0.25f ? 4.0f * ph : ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f;
    case 2: return 2.0f * ph - 1.0f;
    default: return ph < 0.5f ? 0.85f : -0.85f;
    }
}
static void draw_boot(void)
{
    uint32_t t = fm1_millis() - ui.boot_at;
    float ft = tb_i2f((int32_t)(t > 4000u ? 4000u : t));
    /* the trace */
    float settle = tb_clamp((ft - 1100.0f) * (1.0f / 500.0f), 0.0f, 1.0f);   /* 0 = four waves, 1 = slow sine */
    float amp = 40.0f + (7.0f - 40.0f) * settle, cy = 120.0f + (200.0f - 120.0f) * settle;
    float scroll = ft * 0.0009f;
    int head = t >= 1100u ? 240 : (int)(t * 240u / 1100u);
    int16_t xy[2 * 49];
    unsigned n = 0;
    for (int x = 0; x <= 240 && x <= head + 4; x += 5) {
        float fx = tb_i2f(x);
        float ph = fx * (3.0f / 240.0f) + scroll;
        ph -= tb_i2f(tb_floor(ph));
        unsigned zone = (unsigned)x / 60u;                                 /* sine | triangle | saw | square */
        float b = tb_clamp((tb_i2f(x % 60) - 45.0f) * (1.0f / 15.0f), 0.0f, 1.0f);   /* blend into the next wave */
        float v = wave_shape(zone, ph) * (1.0f - b) + wave_shape(zone + 1u, ph) * b;
        float slow = fx * (1.0f / 240.0f) + scroll * 0.5f;
        slow -= tb_i2f(tb_floor(slow));
        v = v + (tb_sin1(slow) - v) * settle;
        xy[2 * n] = (int16_t)x;
        xy[2 * n + 1] = (int16_t)tb_f2i_round(cy - v * amp);
        ++n;
    }
    uint16_t trace = mix565(C_CYAN, C_FAINT, ramp256(t, 1600, 700));
    if (t < 1100u) gfx_line(0, 120, 240, 120, C_BAR);                       /* scope centre line */
    if (n > 1) gfx_poly(xy, n, trace);
    if (t < 1100u && n) gfx_fill(xy[2 * (n - 1)] - 2, xy[2 * n - 1] - 2, 5, 5, C_TEXT);   /* the bright head */
    /* E, A, R drop in */
    static const char *const letters[3] = {"E", "A", "R"};
    int adv = (int)gfx_text_width("E", 6) + 6, x0 = 120 - (int)gfx_text_width("EAR", 6) / 2;
    for (unsigned i = 0; i < 3; ++i) {
        unsigned f = ramp256(t, 1150u + 150u * i, 180);
        if (!f) continue;
        int drop = (int)((256u - f) * 14u / 256u);
        gfx_text(x0 + (int)i * adv, 52 - drop, letters[i], 6, mix565(C_BACK, C_AMBER, f));
    }
    unsigned ft2 = ramp256(t, 1650, 350), ft3 = ramp256(t, 2000, 300);
    if (ft2) gfx_text_center(120, 112, "TRAINING", 3, mix565(C_BACK, C_AMBER, ft2));
    if (ft3) gfx_text_center(120, 150, "LEARN SYNTHESIS BY LISTENING", 1, mix565(C_BACK, C_DIM, ft3));
    if (ft3) gfx_text_center(120, 166, "V" EAR_TRAINING_VERSION, 1, mix565(C_BACK, C_FAINT, ft3));
}
static void draw(void)
{
    gfx_begin(C_BACK);
    switch (ui.screen) {
    case S_BOOT: draw_boot(); break;
    case S_MAP: draw_map(); break;
    case S_INTRO: draw_intro(); break;
    case S_EDIT: draw_edit(); break;
    case S_RESULT: draw_result(); break;
    case S_HINT: draw_hint(); break;
    case S_MATCHED: draw_matched(); break;
    default: draw_settings(); break;
    }
    if (ui.screen != S_EDIT && ui.screen != S_BOOT && ui.notice[0] && ui.screen != S_RESULT && ui.screen != S_HINT &&
        ui.screen != S_MATCHED && ui.screen != S_SETTINGS) notice_strip();
}

/* ---------- input ---------- */
static int accel(unsigned enc, int steps, unsigned max)
{
    uint32_t now = fm1_millis();
    int dir = steps > 0 ? 1 : -1;
    if (max <= 12) { ui.enc_speed[enc] = 1; return steps; }
    if (dir == ui.enc_dir[enc] && now - ui.enc_time[enc] < 60u) { if (ui.enc_speed[enc] < 5) ++ui.enc_speed[enc]; }
    else ui.enc_speed[enc] = 1;
    ui.enc_dir[enc] = (int8_t)dir; ui.enc_time[enc] = now;
    return steps * (int)ui.enc_speed[enc];
}
static void edit_param(unsigned k, int steps)
{
    const tb_page_t *pg = current_page();
    if (!pg || pg->knob[k] < 0) return;
    unsigned p = (unsigned)pg->knob[k];
    if (!editable(p)) { notice(G_LOCK " LOCKED IN THIS LESSON", 1200); return; }
    const tb_param_t *d = tb_param(p);
    uint8_t *P = edited();
    int v = (int)P[p] + accel(E_K1 + k, steps, d->max);
    if (v < 0) v = 0;
    if (v > d->max) v = d->max;
    P[p] = (uint8_t)v;
    ui.touched = (int16_t)p; ui.touched_at = fm1_millis();
    /* editing means you are listening to your own sound */
    if (!free_play() && tb_synth_selected() == TB_PATCH_TARGET) {
        tb_synth_select(TB_PATCH_USER);
        notice("NOW PLAYING YOURS", 900);
    }
    ui.dirty = 1;
}
static void keys(uint32_t keys_now)
{
    uint32_t change = keys_now ^ ui.prev_keys;
    for (unsigned k = 0; k < 27; ++k) {
        if (!(change & (1u << k))) continue;
        int note = FIRST_NOTE + (int)k + 12 * ui.octave;
        if (note < 0 || note > 127) continue;
        if (keys_now & (1u << k)) {
            if (tb_phrase_playing()) { tb_phrase_stop(); ui.playing = 0; ui.dirty = 1; }   /* your hands take over */
            tb_note_on((unsigned)note, 100); ui.key_note[k] = (uint8_t)note;
        }
        else tb_note_off(ui.key_note[k]);
    }
    ui.prev_keys = keys_now;
}
static void leds(uint32_t keys_now)
{
    uint32_t lit = ui.playing ? tb_phrase_keys() | keys_now : keys_now;
    unsigned g = ui.page_count ? ui.pages[ui.page].group : 255;
    int edit = ui.screen == S_EDIT;
    uint32_t b = 0;
    if (ui.octave < 0) b |= BTN(B_OCT_DOWN);
    if (ui.octave > 0) b |= BTN(B_OCT_UP);
    if (!free_play() && tb_synth_selected() == TB_PATCH_TARGET && ui.screen != S_MAP && ui.screen != S_SETTINGS) b |= BTN(B_SEL);
    if (edit && g == GROUP_FX) b |= BTN(B_FX);
    if (edit && g == GROUP_ENV) b |= BTN(B_ENV);
    if (edit && g == GROUP_LFO) b |= BTN(B_LFO);
    if (edit && (g == GROUP_OSC || g == GROUP_FILTER)) b |= BTN(B_EDIT);
    if (ui.screen == S_SETTINGS) b |= BTN(B_GLO);
    if (ui.screen == S_MAP) b |= BTN(B_HOME);
    if (ui.playing) b |= BTN(B_PLAY);
    uint64_t all = (uint64_t)b | ((uint64_t)lit << 14);
    uint64_t diff = all ^ ui.led_cache;
    for (unsigned i = 0; i < 41; ++i)
        if (diff & ((uint64_t)1 << i)) fm1_led_set(i, (int)((all >> i) & 1u));
    ui.led_cache = all;
}
static void to_edit(void)
{
    if (ui.screen != S_EDIT) { ui.screen = S_EDIT; ui.dirty = 1; }
}
static void buttons(uint32_t now_b, const int16_t *enc)
{
    uint32_t down = now_b & ~ui.prev_buttons, up = ~now_b & ui.prev_buttons;
    uint32_t now = fm1_millis();
    ui.prev_buttons = now_b;
    if (ui.screen == S_BOOT) { if (down || enc[0] || enc[1] || enc[2] || enc[3] || enc[4] || enc[5] || enc[6]) { ui.screen = S_MAP; ui.dirty = 1; } return; }

    if ((down & BTN(B_OCT_DOWN)) && (now_b & BTN(B_OCT_UP))) ui.octave = 0;
    else if ((down & BTN(B_OCT_UP)) && (now_b & BTN(B_OCT_DOWN))) ui.octave = 0;
    else if (down & BTN(B_OCT_DOWN)) { if (ui.octave > -2) --ui.octave; }
    else if (down & BTN(B_OCT_UP)) { if (ui.octave < 2) ++ui.octave; }
    if (down & (BTN(B_OCT_DOWN) | BTN(B_OCT_UP))) {
        char t[20], *o = t; o = s_cat(o, "OCTAVE "); if (ui.octave > 0) o = s_cat(o, "+"); else if (ui.octave < 0) o = s_cat(o, "-");
        s_num(o, (unsigned)(ui.octave < 0 ? -ui.octave : ui.octave)); notice(t, 900);
    }

    /* settings */
    if (down & BTN(B_GLO)) {
        if (ui.screen == S_SETTINGS) { ui.screen = ui.return_screen; tb_progress_save(&progress); }
        else { ui.return_screen = ui.screen; ui.screen = S_SETTINGS; }
        ui.dirty = 1; return;
    }
    if (ui.screen == S_SETTINGS) {
        if (enc[E_K1]) { int d = (int)progress.difficulty + (enc[E_K1] > 0 ? 1 : -1); progress.difficulty = (uint8_t)(d < 0 ? 0 : d > 2 ? 2 : d); ui.dirty = 1; }
        if (enc[E_K1 + 1]) { progress.unlock_all = enc[E_K1 + 1] > 0; ui.dirty = 1; }
        if (enc[E_K1 + 2]) {
            int m = (int)tb_synth_diag() + (enc[E_K1 + 2] > 0 ? 1 : -1);
            tb_synth_set_diag((unsigned)(m < 0 ? 0 : m >= DIAG_COUNT ? DIAG_COUNT - 1 : m)); ui.dirty = 1;
        }
        if (enc[E_K1 + 3]) {   /* KNOB 4: float self test */
            tb_selftest_faults(); notice("FAULT TEST PASSED: NO RESET", 4000);
            ui.dirty = 1;
        }
        if (down & BTN(B_REC)) ui.rec_down_at = now;
        if ((now_b & BTN(B_REC)) && ui.rec_down_at && now - ui.rec_down_at > 3000u) {
            uint8_t d = progress.difficulty;
            tb_progress_defaults(&progress); progress.difficulty = d;
            tb_progress_save(&progress); ui.rec_down_at = 0;
            notice("PROGRESS RESET", 1500);
        }
        if (up & BTN(B_REC)) ui.rec_down_at = 0;
        if (down & BTN(B_HOME)) { tb_progress_save(&progress); ui.screen = S_MAP; ui.dirty = 1; }
        return;
    }

    if (down & BTN(B_HOME)) {
        tb_phrase_stop(); ui.playing = 0; tb_all_notes_off();
        ui.screen = S_MAP; ui.map_cursor = ui.lesson; ui.map_challenge = ui.challenge; ui.dirty = 1; return;
    }
    if (ui.screen == S_MAP) {
        int move = enc[E_SELECT] + enc[E_ALGO];
        if (move) {
            int c = (int)ui.map_cursor + (move > 0 ? 1 : -1);
            int last = (int)tb_lesson_count();
            ui.map_cursor = (uint8_t)(c < 0 ? 0 : c > last ? last : c);
            ui.map_challenge = 0;
            if (ui.map_cursor < tb_lesson_count())
                for (unsigned i = 0; i < tb_lesson(ui.map_cursor)->count; ++i)
                    if (!progress.stars[ui.map_cursor][i]) { ui.map_challenge = (uint8_t)i; break; }
            ui.dirty = 1;
        }
        if (enc[E_PRESETS] && ui.map_cursor < tb_lesson_count()) {
            int c = (int)ui.map_challenge + (enc[E_PRESETS] > 0 ? 1 : -1), n = (int)tb_lesson(ui.map_cursor)->count;
            ui.map_challenge = (uint8_t)(c < 0 ? 0 : c >= n ? n - 1 : c);
            ui.dirty = 1;
        }
        if (down & BTN(B_PLAY)) {
            if (unlocked(ui.map_cursor)) load_challenge(ui.map_cursor, ui.map_challenge);
            else notice(G_LOCK " FINISH THE LESSON BEFORE IT", 1500);
        }
        if (down & (BTN(B_EDIT) | BTN(B_ENV) | BTN(B_LFO) | BTN(B_FX) | BTN(B_SAVE) | BTN(B_REC) | BTN(B_SEL)))
            notice("PLAY/STOP STARTS A SOUND", 1200);
        return;
    }

    /* within a challenge or free play */
    if (down & BTN(B_SEL)) {
        ui.matched_at = 0;   /* comparing after a match: stay on this sound */
        if (tb_phrase_playing()) { tb_phrase_stop(); ui.playing = 0; }   /* SEL: stop the phrase, play the keys */
        if (free_play()) notice("FREE PLAY HAS NO TARGET", 1200);
        else tb_synth_select(tb_synth_selected() == TB_PATCH_TARGET ? TB_PATCH_USER : TB_PATCH_TARGET);
        ui.dirty = 1;
    }
    static const struct { uint8_t button, group; } groups[] = {{B_EDIT, GROUP_OSC}, {B_FX, GROUP_FX}, {B_ENV, GROUP_ENV}, {B_LFO, GROUP_LFO}};
    for (unsigned i = 0; i < 4; ++i)
        if (down & BTN(groups[i].button)) {
            if (open_group(groups[i].group)) to_edit();
            else notice("NOTHING TO CHANGE THERE YET", 1300);
            ui.dirty = 1;
        }
    if (down & BTN(B_PLAY)) {
        if (ui.screen == S_MATCHED) { if (!advance_after_match()) notice("COURSE COMPLETE!", 1500); ui.dirty = 1; return; }
        if (ui.playing) { tb_phrase_stop(); ui.playing = 0; } else phrase_start();
        ui.dirty = 1;
    }
    if (down & BTN(B_SEQ)) {
        ui.phrase = (uint8_t)((ui.phrase + 1u) % PHRASE_COUNT);
        char t[32], *o = t; o = s_cat(o, "PHRASE: "); s_cat(o, tb_phrase_name(ui.phrase));
        notice(t, 1200);
        if (ui.playing) phrase_start();
    }
    if (down & BTN(B_ARP)) notice("ARP IS NOT USED HERE", 1000);
    if (down & BTN(B_REC)) {
        if (free_play()) notice("FREE PLAY HAS NO HINTS", 1200);
        else if (ui.screen == S_MATCHED) notice("ALREADY MATCHED!", 1000);
        else {
            tb_match(target, user, lesson()->edit, progress.difficulty, &result);
            if (ui.hint_level < 3) ++ui.hint_level;
            if (ui.hint_level > ui.hints) ui.hints = ui.hint_level;
            ui.screen = S_HINT; ui.dirty = 1;
        }
    }
    if (down & BTN(B_SAVE)) { ui.save_down_at = now; ui.save_used = 0; }
    if ((now_b & BTN(B_SAVE)) && !ui.save_used && now - ui.save_down_at >= 400u && ui.screen != S_MATCHED) {
        ui.save_used = 1; check_now();
    }
    if ((up & BTN(B_SAVE)) && !ui.save_used && ui.screen != S_MATCHED) notice("HOLD SAVE TO CHECK", 1000);

    /* encoders */
    if (enc[E_PRESETS]) next_challenge(enc[E_PRESETS] > 0 ? 1 : -1);
    if (enc[E_ALGO]) {
        tb_phrase_stop(); ui.playing = 0;
        ui.screen = S_MAP; ui.map_cursor = ui.lesson; ui.map_challenge = ui.challenge; ui.dirty = 1;
        return;
    }
    if (enc[E_SELECT] && ui.page_count) {
        int p = (int)ui.page + (enc[E_SELECT] > 0 ? 1 : -1), n = (int)ui.page_count;
        ui.page = (uint8_t)((p % n + n) % n);
        to_edit(); ui.dirty = 1;
    }
    for (unsigned k = 0; k < 4; ++k)
        if (enc[E_K1 + k]) {
            if (ui.screen == S_MATCHED) continue;
            to_edit();
            edit_param(k, enc[E_K1 + k]);
        }
}
static void master(unsigned adc)
{
    if (adc > 1023) return;
    if (!ui.master_seen) { ui.master_seen = 1; ui.master_adc = (uint16_t)adc; tb_master_set(adc * 127u / 1023u); return; }
    int d = (int)adc - (int)ui.master_adc;
    if (d > -8 && d < 8) return;
    ui.master_adc = (uint16_t)adc;
    unsigned level = adc * 127u / 1023u;
    tb_master_set(level);
    char t[20], *o = t; o = s_cat(o, "VOLUME "); o = s_num(o, level * 100u / 127u); s_cat(o, "%");
    notice(t, 900);
}

void groove_screen_init(void)
{
    uint8_t *b = (uint8_t *)&ui;
    for (unsigned i = 0; i < sizeof ui; ++i) b[i] = 0;
    ui.touched = -1;
    tb_crumb_boot();   /* read the last run's breadcrumbs before anything can crash */
    tb_patch_init(sandbox);
    tb_synth_init();
    tb_progress_load(&progress);
    ui.lesson = progress.last_lesson < tb_lesson_count() ? progress.last_lesson : 0;
    ui.challenge = progress.last_challenge;
    if (ui.challenge >= tb_lesson(ui.lesson)->count) ui.challenge = 0;
    tb_challenge_build(ui.lesson, ui.challenge, progress.difficulty, target, user);
    tb_synth_set_patches(target, user);
    ui.map_cursor = ui.lesson; ui.map_challenge = ui.challenge;
    ui.screen = S_BOOT; ui.boot_at = fm1_millis();
    if (tb_crumb_last()) {
        char t[40], *o = t;
        o = s_cat(o, "LAST RUN: CHECKPOINT "); o = s_num(o, tb_crumb_last());
        o = s_cat(o, " BLK "); s_num(o, tb_crumb_blocks());
        notice(t, 60000);
    }
    fm1_controls_init();
    for (unsigned k = 0; k < 41; ++k) fm1_led_set(k, 0);
    tb_audio_pump();
    fm1_screen_init();
    gfx_invalidate();
    draw();
    gfx_flush(20);
}
void groove_screen_control(void)
{
    tb_audio_pump();   /* first: keep TIMBRE's audio ahead of the interrupt */
    struct fm1_controls c;
    fm1_controls_read(&c);
    uint32_t now = fm1_millis();
    master(c.knob);
    keys(c.keys);
    buttons(c.buttons, c.encoders);
    if (ui.screen == S_BOOT && now - ui.boot_at > BOOT_MS) { ui.screen = S_MAP; ui.dirty = 1; }
    /* matched: show it for a moment, then the next sound (longer when a lesson finishes) */
    if (ui.screen != S_MATCHED) ui.matched_at = 0;
    else if (ui.matched_at && (int32_t)(now - ui.matched_at) > (passed(ui.lesson) == lesson()->count ? 4000 : 2500)) {
        if (!advance_after_match()) ui.dirty = 1;
    }
    if (ui.notice[0] && (int32_t)(now - ui.notice_until) >= 0) { ui.notice[0] = 0; ui.dirty = 1; }
    if (ui.touched >= 0 && now - ui.touched_at >= 1500u && now - ui.touched_at < 1600u) ui.dirty = 1;
    unsigned phrase = tb_phrase_playing() != 0;
    if (phrase != ui.playing) { ui.playing = (uint8_t)phrase; ui.dirty = 1; }
    leds(c.keys);
    /* CPU guard: if the audio interrupt overran, play fewer voices. */
    if (now - ui.guard_at >= 500u) {
        struct fm1_audio_stats st;
        fm1_audio_stats_read(&st);
        unsigned under = tb_audio_underruns();
        if (ui.guard_at && st.overruns > ui.overruns && tb_synth_budget() > 16) {
            tb_synth_set_budget(tb_synth_budget() - 8);
            notice("CPU GUARD: FEWER VOICES", 1500);
        }
        ui.overruns = st.overruns; ui.underruns = under; ui.guard_at = now | 1u;
    }
    if (ui.dirty || now - ui.frame_at > (ui.screen == S_BOOT ? 33u : 250u)) {   /* ~30 fps while animating */
        ui.dirty = 0; ui.frame_at = now;
        draw();
    }
    tb_audio_pump();
    gfx_flush(3);
    tb_audio_pump();
}
/* The stock transfer code forwards MIDI Machine Control here. */
void groove_screen_mmc(unsigned command)
{
    if (command == 1) { tb_phrase_stop(); ui.playing = 0; }
    else if (command == 2) phrase_start();
}
#ifdef FM1_HOST_TEST
tb_ui_t *timbre_ui(void) { return &ui; }
/* Jump straight to Free play, skipping the startup animation: used by the
 * web emulator's ?mode=free link (the "editor" in fmhub.json). */
void timbre_free_play(void)
{
    ui.map_cursor = (uint8_t)tb_lesson_count(); ui.map_challenge = 0;
    load_challenge(tb_lesson_count(), 0);
}
uint8_t *timbre_target(void) { return target; }
uint8_t *timbre_user(void) { return user; }
tb_progress_t *timbre_progress(void) { return &progress; }
#endif

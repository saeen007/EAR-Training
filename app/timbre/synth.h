/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * TIMBRE synth engine: 2 oscillators + sub + noise, 2 filters, 2 envelopes,
 * 2 LFOs, 8-slot mod matrix, unison up to 7, glide, chorus and delay.
 *
 * Threading: the control task edits patches and posts note events; the audio
 * interrupt drains the event ring and renders. Parameter bytes are read
 * directly from the active patch, so edits are heard within one block. */
#ifndef TIMBRE_SYNTH_H
#define TIMBRE_SYNTH_H
#include <stdint.h>
#include "params.h"

enum {
    TB_MAX_NOTES = 8,      /* note voices */
    TB_MAX_UNISON = 7,
    TB_BLOCK = 128
};
enum { TB_PATCH_TARGET, TB_PATCH_USER };

void tb_synth_init(void);
/* The two patches the engine can play. Pointers stay owned by the caller. */
void tb_synth_set_patches(const uint8_t *target, const uint8_t *user);
void tb_synth_select(unsigned which);   /* TB_PATCH_TARGET or TB_PATCH_USER */
unsigned tb_synth_selected(void);

/* Control task or MIDI routing task. Lock-free single-producer rings. */
void tb_note_on(unsigned note, unsigned velocity);
void tb_note_off(unsigned note);
void tb_all_notes_off(void);
void tb_mod_wheel(unsigned value);       /* 0..127 */
void tb_pitch_bend(int value);           /* -8192..8191, +-2 semitones */
void tb_midi_note_on(unsigned note, unsigned velocity);  /* MIDI task ring */
void tb_midi_note_off(unsigned note);
void tb_midi_all_off(void);
/* Complete short MIDI message from the routing task (any channel). */
void tb_midi_message(const uint8_t *m, unsigned n);

/* Test phrase player, running inside the audio callback. */
enum { PHRASE_HELD, PHRASE_STACCATO, PHRASE_MELODY, PHRASE_BASS, PHRASE_COUNT };
void tb_phrase_play(unsigned phrase);       /* loops until stopped */
void tb_phrase_play_once(unsigned phrase);  /* one pass, then stops */
void tb_phrase_stop(void);
unsigned tb_phrase_playing(void);       /* 0 or phrase+1 */
uint32_t tb_phrase_keys(void);          /* bit per FM-1 key (0..26) sounding now */
const char *tb_phrase_name(unsigned phrase);

/* Render 128 stereo frames of signed Q23. Runs in the control task via
 * tb_audio_pump; the audio interrupt only calls tb_audio_pop. */
int tb_synth_render(int32_t *out, unsigned frames);
void tb_audio_pump(void);            /* control task: keep the ring topped up */
int tb_audio_pop(int32_t *out);      /* audio interrupt: copy one block, 0 ok, -1 underrun (silence) */
unsigned tb_audio_underruns(void);
/* Master volume from the MASTER pot, 0..127. */
void tb_master_set(unsigned level);
unsigned tb_master_level(void);
/* CPU guard: total cost units per sample (about one oscillator each).
 * The screen lowers it if the audio interrupt ever overruns. */
enum { TB_COST_BUDGET_DEFAULT = 56 };
void tb_synth_set_budget(unsigned units);
unsigned tb_synth_budget(void);
/* Diagnostics */
enum { DIAG_NORMAL, DIAG_NO_NOTES, DIAG_TONE, DIAG_S1_START, DIAG_S2_ENV, DIAG_S3_MOD,
       DIAG_S4A_PITCH, DIAG_S4B_UNISON, DIAG_S4C_LEVELS, DIAG_S4D_FILTERS, DIAG_S4E_AMP,
       DIAG_S5_OSC, DIAG_S6_FILTER, DIAG_COUNT };
void tb_synth_set_diag(unsigned mode);
unsigned tb_synth_diag(void);
unsigned tb_active_voices(void);
#endif

/* Records a scripted EAR TRAINING session from the real firmware code, for
 * the how-to video: 240x240 RGB frames at 30 fps (frames.raw), the synth's
 * audio (audio.raw, s16 stereo 44.1 kHz) and a caption/press timeline
 * (timeline.txt). Build and run with tools/video/make_video.sh. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "fm1.h"
#include "ui_state.h"
#include "timbre/synth.h"

extern uint32_t stub_ms; extern struct fm1_controls stub_in; extern uint16_t stub_fb[240 * 240];
void stub_flash_clear(void);
void groove_screen_init(void); void groove_screen_control(void);

enum { B_OCT_DOWN, B_OCT_UP, B_FX, B_SEL, B_ENV, B_LFO, B_EDIT, B_GLO, B_HOME, B_SAVE, B_ARP, B_SEQ, B_PLAY, B_REC };
static FILE *vf, *af, *tf;
static uint64_t samples;      /* audio samples written */
static unsigned frames;       /* video frames written */

static void tick1(void)        /* one millisecond of device time */
{
    ++stub_ms;
    groove_screen_control();
    while (samples + 128 <= (uint64_t)stub_ms * 441 / 10) {
        int32_t o[256]; int16_t s[256];
        tb_audio_pop(o);
        for (int i = 0; i < 256; ++i) s[i] = (int16_t)(o[i] >> 8);
        fwrite(s, 2, 256, af); samples += 128;
    }
    while ((uint64_t)frames * 1000 <= (uint64_t)stub_ms * 30) {
        static unsigned char rgb[240 * 240 * 3];
        for (int i = 0; i < 240 * 240; ++i) {
            uint16_t c = stub_fb[i];
            rgb[3 * i] = (unsigned char)((c >> 11) << 3 | (c >> 13));
            rgb[3 * i + 1] = (unsigned char)(((c >> 5) & 63) << 2 | ((c >> 9) & 3));
            rgb[3 * i + 2] = (unsigned char)((c & 31) << 3 | ((c >> 2) & 7));
        }
        fwrite(rgb, 1, sizeof rgb, vf); ++frames;
    }
}
static void wait(unsigned ms) { while (ms--) tick1(); }
static void cap(const char *title, const char *control, const char *body) { fprintf(tf, "%u|CAP|%s|%s|%s\n", frames, title, control, body); }
static void press(unsigned b, unsigned hold, const char *name)
{
    fprintf(tf, "%u|PRESS|%s|%u\n", frames, name, hold * 30 / 1000 + 3);
    stub_in.buttons |= 1u << b; wait(hold); stub_in.buttons &= ~(1u << b); wait(40);
}
static void turn(unsigned enc, int steps, unsigned gap, const char *name)
{
    for (int i = 0; i < (steps < 0 ? -steps : steps); ++i) {
        fprintf(tf, "%u|PRESS|%s|8\n", frames, name);
        stub_in.encoders[enc] = steps < 0 ? -1 : 1; wait(gap);
    }
}
static void key(unsigned k, unsigned hold)
{
    fprintf(tf, "%u|PRESS|KEYS|%u\n", frames, hold * 30 / 1000);
    stub_in.keys |= 1u << k; wait(hold); stub_in.keys &= ~(1u << k); wait(60);
}

int main(void)
{
    vf = fopen("frames.raw", "wb"); af = fopen("audio.raw", "wb"); tf = fopen("timeline.txt", "w");
    if (!vf || !af || !tf) return 1;
    stub_flash_clear(); stub_in.knob = 900;
    groove_screen_init();

    cap("EAR TRAINING", "", "Learn synthesis by ear on the M-VAVE FM-1.");
    wait(3300);
    cap("Pick a lesson", "ALGORITHM", "Turn it to choose a lesson. The next one unlocks when you finish this one.");
    wait(900); turn(1, 1, 700, "ALGORITHM"); turn(1, -1, 900, "ALGORITHM");
    cap("Pick a sound", "PRESETS", "Each lesson has four or five sounds to recreate.");
    wait(500); turn(6, 1, 700, "PRESETS"); turn(6, -1, 900, "PRESETS");
    cap("Hear the target", "PLAY / STOP", "Starts the sound. It plays the TARGET once: the sound you have to recreate.");
    wait(300); press(B_PLAY, 120, "PLAY / STOP"); wait(3000);
    cap("Hear yours", "SEL", "Switches between the target and your sound. Play the keys to hear it.");
    wait(300); press(B_SEL, 120, "SEL"); wait(300); key(7, 900); key(11, 700); wait(400);
    cap("Change your sound", "KNOB 1-4", "The knobs change the controls this lesson is about. Here: oscillator 1's wave.");
    wait(500); turn(2, 1, 600, "KNOB 1"); key(7, 900); wait(300);
    cap("Compare", "SEL", "Flip between the target and yours until they sound the same.");
    wait(300); press(B_SEL, 120, "SEL"); key(7, 900); press(B_SEL, 120, "SEL"); key(7, 900); wait(200);
    cap("Check", "SAVE (hold)", "Hold SAVE to check. Not right yet? It says how close you are.");
    wait(300); press(B_SAVE, 650, "SAVE (hold)"); wait(2300);
    cap("Stuck? Get a hint", "REC", "Each press gives a stronger hint: what to listen for, which control, which way.");
    wait(300); press(B_REC, 120, "REC"); wait(1700); press(B_REC, 120, "REC"); wait(1500); press(B_REC, 120, "REC"); wait(1900);
    cap("Fix it", "KNOB 1", "Turn until it sounds right, then play it again.");
    wait(300); turn(2, -3, 450, "KNOB 1"); key(7, 1000); wait(200);
    cap("Matched!", "SAVE (hold)", "Fewer tries and hints earn more stars. The next sound loads by itself.");
    wait(300); press(B_SAVE, 650, "SAVE (hold)"); wait(3400);
    cap("Keep going", "", "16 lessons, 71 sounds: waves, filters, envelopes, LFOs, unison and effects.");
    wait(2600);
    fprintf(tf, "%u|END\n", frames);
    fclose(vf); fclose(af); fclose(tf);
    fprintf(stderr, "%u frames, %.1f s\n", frames, frames / 30.0);
    return 0;
}

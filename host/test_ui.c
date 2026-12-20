#define _GNU_SOURCE
#include <fenv.h>
/* Drives the real TIMBRE screen code through a scripted session. */
#include "fm1.h"
#include "../app/timbre/synth.h"
#include "../app/timbre/ui_state.h"
#include "../app/timbre/progress.h"
#include "../app/timbre/lessons.h"
#include "../app/timbre/match.h"
#include "wav.h"
#include <stdio.h>
#include <string.h>
extern uint32_t stub_ms; extern struct fm1_controls stub_in; extern uint8_t stub_led[41]; extern unsigned stub_submits, stub_flash_writes;
void stub_save_ppm(const char *); void stub_flash_clear(void);
void groove_screen_init(void); void groove_screen_control(void);
tb_ui_t *timbre_ui(void); uint8_t *timbre_target(void); uint8_t *timbre_user(void); tb_progress_t *timbre_progress(void);
enum { B_OCT_DOWN, B_OCT_UP, B_FX, B_SEL, B_ENV, B_LFO, B_EDIT, B_GLO, B_HOME, B_SAVE, B_ARP, B_SEQ, B_PLAY, B_REC };
static int shot_n, fails;
#define CHECK(c, ...) do { if (!(c)) { ++fails; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)
static int32_t audio[44100 * 2 * 12]; static unsigned audio_frames;
static void run(unsigned ms)
{
    for (unsigned i = 0; i < ms; i += 3) {
        stub_ms += 3; int32_t o[256]; tb_audio_pop(o); /* like the audio interrupt */
        if (audio_frames + 128 < sizeof audio / 8) { memcpy(audio + audio_frames * 2, o, sizeof o); audio_frames += 128; }
        groove_screen_control();
    }
}
static void shot(const char *name) { run(60); char p[128]; snprintf(p, sizeof p, "../out/shots/%02d_%s.ppm", ++shot_n, name); stub_save_ppm(p); }
static void press(unsigned b, unsigned hold) { stub_in.buttons |= 1u << b; run(hold); stub_in.buttons &= ~(1u << b); run(30); }
static void turn(unsigned enc, int steps) { for (int i = 0; i < (steps < 0 ? -steps : steps); ++i) { stub_in.encoders[enc] = steps < 0 ? -1 : 1; run(80); } }
int main(void)
{
    feenableexcept(FE_DIVBYZERO | FE_INVALID);  /* like the FM-1 */

    stub_flash_clear(); stub_in.knob = 800;
    groove_screen_init(); tb_ui_t *ui = timbre_ui();
    run(400); shot("boot_wave");
    run(500); shot("boot_wave2");
    run(450); shot("boot_ear");
    run(700); shot("boot_training");
    run(400); shot("boot");   /* each shot adds 60 ms: this one is at about 2.6 s */
    CHECK(ui->screen == S_BOOT, "boot animation ended too soon");
    run(500); CHECK(ui->screen == S_MAP, "boot did not reach map"); shot("map");
    turn(6, 2); shot("map_challenge3");
    turn(6, -2);
    turn(1, 1); press(B_PLAY, 50); CHECK(ui->screen == S_MAP, "locked lesson started"); shot("map_locked");
    turn(1, -1);
    press(B_PLAY, 50); CHECK(ui->screen == S_INTRO && ui->lesson == 0, "challenge did not start"); shot("intro");
    CHECK(tb_synth_selected() == TB_PATCH_TARGET, "should start on target");
    run(600);
    CHECK(stub_led[14 + 7] == 1, "phrase key LED (C4) not lit");
    CHECK(tb_phrase_playing(), "target preview not playing");
    run(2500); CHECK(!tb_phrase_playing(), "target preview should play once, then stop");
    press(B_PLAY, 50); run(5000); CHECK(tb_phrase_playing(), "PLAY should loop the phrase");
    press(B_SEL, 50); CHECK(!tb_phrase_playing(), "SEL should stop the phrase");
    CHECK(tb_synth_selected() == TB_PATCH_USER, "SEL should switch to yours");
    press(B_SEL, 50);   /* back to target */
    press(B_PLAY, 50); run(300); CHECK(tb_phrase_playing(), "PLAY again");
    /* a key press stops the phrase, and your note keeps sounding even if it is the phrase's note (C4) */
    stub_in.keys |= 1u << 7; run(200);
    CHECK(!tb_phrase_playing(), "a key should stop the phrase");
    CHECK(tb_active_voices() > 0, "your C4 was cut off by the phrase stopping");
    stub_in.keys &= ~(1u << 7); run(1500);
    turn(2, 1); CHECK(ui->screen == S_EDIT, "knob did not open edit"); CHECK(tb_synth_selected() == TB_PATCH_USER, "edit did not switch to yours");
    shot("edit_wave");
    turn(3, 1); shot("edit_locked_notice");
    press(B_SEL, 50); CHECK(tb_synth_selected() == TB_PATCH_TARGET, "SEL did not switch"); press(B_SEL, 50);
    press(B_SAVE, 100); CHECK(ui->screen == S_EDIT, "short save checked");
    press(B_SAVE, 500); CHECK(ui->screen == S_RESULT, "hold save did not check"); shot("not_quite");
    press(B_REC, 50); CHECK(ui->screen == S_HINT && ui->hint_level == 1, "hint 1"); shot("hint1");
    press(B_REC, 50); press(B_REC, 50); CHECK(ui->hint_level == 3, "hint 3"); shot("hint3");
    turn(2, -3); CHECK(timbre_user()[0] == 0, "wave not SIN (%d)", timbre_user()[0]);
    press(B_SAVE, 500); CHECK(ui->screen == S_MATCHED, "should match (screen %d, challenge %d)", ui->screen, ui->challenge); shot("matched");
    CHECK(timbre_progress()->stars[0][0] == 1, "stars not saved (%d)", timbre_progress()->stars[0][0]);
    CHECK(stub_flash_writes > 0, "progress not written");
    run(2000); CHECK(ui->screen == S_MATCHED, "matched screen left too soon");
    run(700); CHECK(ui->challenge == 1 && ui->screen == S_INTRO, "no auto advance to the next sound");
    for (unsigned c = 1; c < tb_lesson(0)->count; ++c) {
        uint8_t *T = timbre_target(), *U = timbre_user(); U[0] = T[0];
        press(B_SAVE, 500); CHECK(ui->screen == S_MATCHED, "c%u not matched", c);
        if (c == 1) {   /* SEL after a match stays on this sound; PLAY moves on */
            press(B_SEL, 50); run(3000); CHECK(ui->screen == S_MATCHED && ui->challenge == 1, "SEL did not pause auto advance");
            press(B_SEL, 50);
        }
        if (c + 1 < tb_lesson(0)->count) press(B_PLAY, 50);
    }
    shot("lesson_complete");
    run(2600); CHECK(ui->screen == S_MATCHED, "lesson complete screen left too soon");
    run(1600); CHECK(ui->lesson == 1 && ui->challenge == 0, "lesson 2 not opened after completing lesson 1 (lesson %d)", ui->lesson);
    timbre_progress()->unlock_all = 1;
    press(B_HOME, 50); turn(1, 1); press(B_PLAY, 50); CHECK(ui->lesson == 2, "lesson 3"); shot("intro_filter");
    press(B_EDIT, 50); shot("edit_osc_page"); turn(0, 1); turn(3, -20); shot("edit_filter_curve");
    press(B_HOME, 50); turn(1, 3); press(B_PLAY, 50); press(B_ENV, 50); turn(2, 30); shot("edit_env");
    press(B_HOME, 50); turn(1, 4); press(B_PLAY, 50); press(B_LFO, 50); turn(2, 2); shot("edit_lfo");
    turn(0, 1); turn(3, 1); shot("edit_mod");
    press(B_HOME, 50); turn(1, 30); press(B_PLAY, 50); CHECK(ui->screen == S_EDIT, "free play edit"); shot("freeplay");
    press(B_FX, 50); shot("freeplay_fx");
    press(B_GLO, 50); turn(2, 1); shot("settings"); press(B_GLO, 50);
    { extern unsigned stub_overruns; unsigned b0 = tb_synth_budget(); stub_overruns += 3; run(1200);
      CHECK(tb_synth_budget() == b0 - 8, "CPU guard did not lower budget (%u -> %u)", b0, tb_synth_budget()); }
    unsigned stars = timbre_progress()->stars[0][0];
    groove_screen_init(); CHECK(timbre_progress()->stars[0][0] == stars && timbre_progress()->difficulty == 2, "progress not reloaded");
    wav_write("../out/ui_session.wav", audio, audio_frames);
    printf("screens: %d shots, %u LCD band writes, %u flash writes\n%d failures\n", shot_n, stub_submits, stub_flash_writes, fails);
    return fails != 0;
}

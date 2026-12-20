#define _GNU_SOURCE
#include <fenv.h>
#include "synth.h"
#include "params.h"
#include "wav.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static uint8_t T[P_COUNT], U[P_COUNT];
static int32_t buf[44100*2*8];
static unsigned render_seconds(float sec, int32_t *dst, double *peak, int *bad){
  unsigned blocks=(unsigned)(sec*44100/128), f=0;
  for(unsigned b=0;b<blocks;++b){int32_t o[256]; tb_synth_render(o,128);
    for(int i=0;i<256;++i){ if(o[i]!=o[i]) *bad=1; double a=fabs(o[i]/8388608.0); if(a>*peak)*peak=a; if(dst) dst[f*2+i]=o[i];}
    f+=128;}
  return f;}
int main(void){
    /* like the FM-1: stop on any float division by zero or invalid operation */
    feenableexcept(FE_DIVBYZERO | FE_INVALID);

  tb_synth_init(); tb_patch_init(T); tb_patch_init(U);
  tb_synth_set_patches(T,U); tb_synth_select(TB_PATCH_TARGET);
  double peak=0; int bad=0;
  /* 1: default saw, held phrase 2.3s */
  tb_phrase_play(PHRASE_MELODY); unsigned n=render_seconds(3.0f,buf,&peak,&bad); tb_phrase_stop();
  wav_write("../out/default_melody.wav",buf,n); printf("default melody peak %.3f bad %d\n",peak,bad);
  /* 2: supersaw chord */
  tb_synth_init(); tb_synth_set_patches(T,U);
  T[P_UNI_VOICES]=6; T[P_UNI_DETUNE]=70; T[P_UNI_SPREAD]=127; T[P_F1_CUT]=105; T[P_CH_MIX]=60; T[P_DL_MIX]=40;
  T[P_O2_LVL]=90; T[P_O2_OCT]=4; T[P_AE_A]=30; T[P_AE_R]=70;
  tb_note_on(60,100);tb_note_on(64,100);tb_note_on(67,100); peak=0;
  n=render_seconds(1.5f,buf,&peak,&bad); tb_note_off(60);tb_note_off(64);tb_note_off(67);
  n+=render_seconds(1.5f,buf+n*2,&peak,&bad);
  wav_write("../out/supersaw_chord.wav",buf,n); printf("supersaw chord peak %.3f bad %d voices %u\n",peak,bad,tb_active_voices());
  /* 3: acid bass: saw, LP24 reso, env2 */
  tb_synth_init(); tb_patch_init(T); tb_synth_set_patches(T,U);
  T[P_F1_CUT]=40; T[P_F1_RES]=100; T[P_F1_ENV]=110; T[P_E2_D]=55; T[P_AE_D]=60; T[P_AE_S]=0; T[P_MODE]=MODE_LEGATO; T[P_GLIDE]=40; T[P_F1_DRIVE]=60;
  peak=0; tb_phrase_play(PHRASE_BASS); n=render_seconds(3.2f,buf,&peak,&bad); tb_phrase_stop();
  wav_write("../out/acid.wav",buf,n); printf("acid peak %.3f bad %d\n",peak,bad);
  /* 4: PWM pad with LFO */
  tb_synth_init(); tb_patch_init(T); tb_synth_set_patches(T,U);
  T[P_O1_WAVE]=WAVE_SQR; T[P_M1_SRC]=MS_LFO1; T[P_M1_DST]=MD_PW1; T[P_M1_AMT]=110; T[P_L1_RATE]=45; T[P_AE_A]=70; T[P_AE_R]=80;
  T[P_SUB_LVL]=80; T[P_NZ_LVL]=30; T[P_NZ_COLOR]=40; T[P_F1_CUT]=95;
  peak=0; tb_phrase_play(PHRASE_HELD); n=render_seconds(3.0f,buf,&peak,&bad); tb_phrase_stop();
  wav_write("../out/pwm_pad.wav",buf,n); printf("pwm pad peak %.3f bad %d\n",peak,bad);
  /* 5: random patch fuzz */
  srand(1); int fails=0; double maxpk=0;
  for(int t=0;t<300;++t){ tb_synth_init();
    for(int i=0;i<P_COUNT;++i){ const tb_param_t*p=tb_param(i); T[i]=rand()%(p->max+1);} T[P_VOLUME]=100;
    tb_synth_set_patches(T,U); double pk=0; int b=0;
    for(int k=0;k<6;++k) tb_note_on(36+rand()%48, 1+rand()%127);
    render_seconds(0.4f,0,&pk,&b); tb_all_notes_off(); render_seconds(0.3f,0,&pk,&b);
    if(b) {fails++;} if(pk>maxpk) maxpk=pk; }
  printf("fuzz: %d patches with NaN, max peak %.3f\n",fails,maxpk);
  /* 6: worst-case CPU on host: 16 subvoices saw+saw, both filters, stereo, fx */
  tb_synth_init(); tb_patch_init(T); tb_synth_set_patches(T,U);
  T[P_UNI_VOICES]=6; T[P_O2_LVL]=100; T[P_SUB_LVL]=60; T[P_NZ_LVL]=40; T[P_O2_ROUTE]=ROUTE_BOTH; T[P_F1_TYPE]=FT_LP24; T[P_F1_DRIVE]=50; T[P_UNI_SPREAD]=100; T[P_CH_MIX]=50; T[P_DL_MIX]=50;
  for(int k=0;k<8;++k) tb_note_on(48+k*3,100);
  int32_t o[256]; clock_t c0=clock(); for(int i=0;i<3445;++i) tb_synth_render(o,128); double s=(double)(clock()-c0)/CLOCKS_PER_SEC;
  printf("worst case: %u voices active, 10s audio rendered in %.3fs on host (%.1f%% of realtime)\n",tb_active_voices(),s,s*10);
  return fails!=0;}

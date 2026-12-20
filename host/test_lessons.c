#define _GNU_SOURCE
#include <fenv.h>
#include "lessons.h"
#include "match.h"
#include "synth.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
static int fails;
#define CHECK(c, ...) do { if (!(c)) { ++fails; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)
/* log band energies per 512-sample frame: a rough "how it sounds" print */
enum { FR = 512, NB = 20, NF = 140 };
static void spectrum(const uint8_t *P, unsigned phrase, float bands[NF][NB], double *peak){
  static uint8_t dummy[P_COUNT]; static float x[NF*FR]; tb_synth_init(); tb_synth_set_patches(P,dummy); tb_synth_select(TB_PATCH_TARGET);
  tb_phrase_play(phrase); *peak=0;
  for(int b=0;b<NF*FR/128;b++){ int32_t o[256]; tb_synth_render(o,128); for(int i=0;i<128;i++){ x[b*128+i]=(o[2*i]+o[2*i+1])/16777216.0f; if(fabs(x[b*128+i])>*peak)*peak=fabs(x[b*128+i]);}}
  for(int f=0;f<NF;f++){ float e[NB]={0};
    for(int k=1;k<FR/2;k++){ double re=0,im=0; for(int n=0;n<FR;n+=2){ double w=0.5-0.5*cos(2*M_PI*n/FR); double a=2*M_PI*k*n/FR; re+=x[f*FR+n]*w*cos(a); im-=x[f*FR+n]*w*sin(a);} 
      int band=(int)(log2((double)k)*NB/8.0); if(band>=NB)band=NB-1; e[band]+=re*re+im*im; }
    for(int b=0;b<NB;b++) bands[f][b]=10*log10(e[b]+1e-9); } }
static double spec_diff(float a[NF][NB], float b[NF][NB]){ double d=0; int n=0; for(int f=0;f<NF;f++) for(int k=0;k<NB;k++){ float x=a[f][k]<-60?-60:a[f][k], y=b[f][k]<-60?-60:b[f][k]; d+=fabs(x-y); n++;} return d/n; }
int main(void){
    feenableexcept(FE_DIVBYZERO | FE_INVALID);  /* like the FM-1 */

  uint8_t T[P_COUNT], U[P_COUNT]; tb_match_t m;
  { /* pitch is judged as one total: OCT +1 == SEMI +12, and 1 semitone == 100 cents of fine tune */
    static const int16_t ed[] = {P_O1_OCT, P_O1_SEMI, P_O1_FINE, -1};
    tb_patch_init(T); tb_patch_init(U);
    T[P_O1_OCT] = 4;                      /* target: one octave up */
    U[P_O1_SEMI] = 24;                    /* yours: twelve semitones up */
    for (unsigned d = 0; d < DIFF_COUNT; ++d) { tb_match(T, U, ed, d, &m); CHECK(m.pass, "OCT+1 vs SEMI+12 should match (difficulty %u)", d); }
    U[P_O1_SEMI] = 23; tb_match(T, U, ed, DIFF_EASY, &m);
    CHECK(!m.pass && m.wrong_count == 1 && m.wrong[0].param == P_O1_SEMI && m.wrong[0].dir == -1, "one semitone low should name SEMI, too low");
    U[P_O1_FINE] = 100; U[P_O1_SEMI] = 23; tb_match(T, U, ed, DIFF_NORMAL, &m);   /* 11 semis + 50 cents: half a semi low */
    CHECK(!m.pass && m.wrong[0].param == P_O1_SEMI, "half a semitone off names SEMI");
    tb_patch_init(U); U[P_O1_OCT] = 4; U[P_O1_FINE] = 54; tb_match(T, U, ed, DIFF_NORMAL, &m);
    CHECK(m.pass, "4 cents sharp is within normal tolerance");
    U[P_O1_FINE] = 70; tb_match(T, U, ed, DIFF_NORMAL, &m);
    CHECK(!m.pass && m.wrong[0].param == P_O1_FINE && m.wrong[0].dir == 1, "20 cents sharp names FINE, too sharp");
    static const int16_t ed_oct[] = {P_O1_OCT, -1};   /* only octave editable */
    tb_patch_init(U); U[P_O1_OCT] = 2; tb_match(T, U, ed_oct, DIFF_EASY, &m);
    CHECK(!m.pass && m.wrong[0].param == P_O1_OCT && m.wrong[0].dir == -1, "octave-only lesson names OCT");
  }
  unsigned total=0; double min_diff=1e9; const char *min_name="";
  for(unsigned li=0; li<tb_lesson_count(); ++li){ const tb_lesson_t *l=tb_lesson(li);
    CHECK(l->count<=TB_MAX_CHALLENGES,"%s too many",l->title);
    for(unsigned ci=0; ci<l->count; ++ci){ const tb_challenge_t *c=&l->challenges[ci]; ++total;
      for(int e=0;l->edit[e]>=0;e++) CHECK(tb_param(l->edit[e]),"bad edit");
      for(unsigned k=0;k<c->count;k++) CHECK(c->sets[k].value<=tb_param(c->sets[k].param)->max,"%s/%s value out of range",l->title,c->name);
      for(unsigned d=0; d<DIFF_COUNT; ++d){
        tb_challenge_build(li,ci,d,T,U);
        CHECK(tb_patch_valid(T)&&tb_patch_valid(U),"%s/%s invalid patch",l->title,c->name);
        tb_match(T,U,l->edit,d,&m);
        CHECK(!m.pass,"%s/%s d%u starts already matched",l->title,c->name,d);
        /* every non-editable param identical */
        for(int p=0;p<P_COUNT;p++) if(!tb_lesson_edits(l,p)) CHECK(T[p]==U[p],"%s/%s locked param %d differs",l->title,c->name,p);
        /* copy editable params from target -> pass */
        uint8_t S[P_COUNT]; memcpy(S,U,P_COUNT); for(int e=0;l->edit[e]>=0;e++) S[l->edit[e]]=T[l->edit[e]];
        tb_match(T,S,l->edit,d,&m); CHECK(m.pass,"%s/%s d%u exact copy fails (%u wrong)",l->title,c->name,d,m.wrong_count);
        /* each challenge-set param that is relevant: nudge beyond tolerance -> fail and names it */
        for(unsigned k=0;k<c->count;k++){ unsigned p=c->sets[k].param; if(!tb_lesson_edits(l,p)||!tb_param_relevant(T,p)) continue;
          const tb_param_t *pd=tb_param(p); unsigned tol=tb_tolerance(p,d); uint8_t V[P_COUNT]; memcpy(V,S,P_COUNT);
          int nv = T[p]+(int)tol+1; if(nv>pd->max) nv=T[p]-(int)tol-1; if(nv<0) continue; V[p]=(uint8_t)nv;
          tb_match(T,V,l->edit,d,&m);
          if(p>=P_M1_SRC&&p<=P_M8_AMT){ CHECK(!m.pass,"%s/%s mod nudge passes",l->title,c->name); continue; }
          int named=0; for(unsigned w=0;w<m.wrong_count&&w<TB_MAX_WRONG;w++) if(m.wrong[w].param==(int)p) named=1;
          CHECK(!m.pass&&named,"%s/%s d%u nudge of %s not caught",l->title,c->name,d,pd->longname);
          /* within tolerance passes */
          int iv=T[p]+(int)tol; if(iv>pd->max) iv=T[p]-(int)tol; V[p]=(uint8_t)iv; tb_match(T,V,l->edit,d,&m);
          CHECK(m.pass,"%s/%s d%u within-tolerance of %s fails",l->title,c->name,d,pd->longname);
        }
      }
      /* audible difference between start and target (normal difficulty) */
      tb_challenge_build(li,ci,DIFF_NORMAL,T,U);
      static float A[NF][NB], B[NF][NB]; double p1,p2; spectrum(T,c->phrase,A,&p1); spectrum(U,c->phrase,B,&p2);
      double diff=spec_diff(A,B);
      if(diff<min_diff){min_diff=diff;min_name=c->name;}
      printf("%-16s %-16s peak %.2f/%.2f  spectral diff %5.1f dB\n",l->title,c->name,p1,p2,diff);
      CHECK(p1>0.05,"%s/%s target nearly silent",l->title,c->name);
      int pitchy=!strcmp(l->title,"GLIDE AND MONO")||!strcmp(c->name,"VIBRATO"); /* pitch motion: spectral bands miss it */
      CHECK(pitchy||diff>1.5,"%s/%s target and start sound too alike",l->title,c->name);
    }
  }
  /* oscillator swap equivalence */
  { const int16_t ed[]={P_O1_WAVE,P_O1_OCT,P_O1_LVL,P_O2_WAVE,P_O2_OCT,P_O2_LVL,-1};
    tb_patch_init(T); T[P_O2_LVL]=100; T[P_O2_WAVE]=WAVE_SQR; T[P_O2_OCT]=4; memcpy(U,T,P_COUNT);
    U[P_O1_WAVE]=WAVE_SQR; U[P_O1_OCT]=4; U[P_O1_LVL]=100; U[P_O2_WAVE]=WAVE_SAW; U[P_O2_OCT]=3; U[P_O2_LVL]=T[P_O1_LVL];
    tb_match(T,U,ed,DIFF_NORMAL,&m); CHECK(m.pass,"osc swap not accepted"); }
  /* mod slot order independence and extra-mod detection */
  { const int16_t ed[]={P_M1_SRC,P_M1_DST,P_M1_AMT,P_M2_SRC,P_M2_DST,P_M2_AMT,-1};
    tb_patch_init(T); T[P_M1_SRC]=MS_LFO1; T[P_M1_DST]=MD_PITCH; T[P_M1_AMT]=80; memcpy(U,T,P_COUNT);
    U[P_M1_SRC]=0;U[P_M1_DST]=0;U[P_M1_AMT]=64; U[P_M2_SRC]=MS_LFO1; U[P_M2_DST]=MD_PITCH; U[P_M2_AMT]=82;
    tb_match(T,U,ed,DIFF_NORMAL,&m); CHECK(m.pass,"mod in other slot not accepted");
    U[P_M1_SRC]=MS_LFO2; U[P_M1_DST]=MD_CUT1; U[P_M1_AMT]=110; tb_match(T,U,ed,DIFF_NORMAL,&m); CHECK(!m.pass,"extra mod not caught");
    char t[40]; tb_wrong_text(&m.wrong[0],t); printf("extra mod verdict: %s\n",t); }
  /* hints */
  tb_challenge_build(2,0,DIFF_NORMAL,T,U); tb_match(T,U,tb_lesson(2)->edit,DIFF_NORMAL,&m);
  for(unsigned lv=1;lv<=3;lv++){ char a[40],b[40],c[40]; tb_hint(&m,lv,a,b,c); printf("hint %u: %s | %s | %s\n",lv,a,b,c);}
  printf("%u challenges, least different: %s (%.2f)\n%d failures\n",total,min_name,min_diff,fails);
  return fails!=0; }

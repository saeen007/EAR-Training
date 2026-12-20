#include "tbmath.h"
#include <math.h>
#include <stdio.h>
int main(void){
  double e1=0,e2=0,e3=0,e4=0,e5=0;
  for(float x=-10;x<10;x+=0.013f){double t=pow(2,x);double r=fabs(tb_exp2(x)-t)/t; if(r>e1)e1=r;}
  for(float x=0.001f;x<30000;x*=1.01f){double r=fabs(tb_log2(x)-log2(x)); if(r>e2)e2=r;}
  for(float p=0;p<1;p+=0.001f){double r=fabs(tb_sin1(p)-sin(2*M_PI*p)); if(r>e3)e3=r;}
  for(float x=0;x<1.3f;x+=0.001f){double r=fabs(tb_tan(x)-tan(x))/tan(x+1e-9); if(r>e4)e4=r;}
  for(float x=-3;x<3;x+=0.01f){double r=fabs(tb_tanh(x)-tanh(x)); if(r>e5)e5=r;}
  printf("exp2 rel %.2e  log2 abs %.2e  sin abs %.4f  tan rel %.4f  tanh abs %.4f\n",e1,e2,e3,e4,e5);
  printf("cutoff 0=%.1f 64=%.1f 127=%.1f  env 0=%.4f 127=%.2f  lfo 0=%.3f 127=%.2f\n",tb_cutoff_hz(0),tb_cutoff_hz(64),tb_cutoff_hz(127),tb_env_seconds(0),tb_env_seconds(127),tb_lfo_hz(0),tb_lfo_hz(127));
  return 0;}

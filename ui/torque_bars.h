#pragma once
#include <stdint.h>
/* Existing 800x480 wheel-side geometry; both sides represent axle share. */
template<class Rect> inline void draw_torque_bars(unsigned rear,Rect rect){
 const unsigned r=(rear*8u+50u)/100u, f=8u-r;
 for(unsigned i=0;i<8u;++i){
  const int w=19-(int)i, fy=224-(int)i*6, ry=329-(int)i*6;
  const uint32_t fc=i<f?0xff58ddf8u:0xff294b6bu;
  const uint32_t rc=i<r?0xff58ddf8u:0xff294b6bu;
  rect(632-w,fy,w,4,fc);rect(752,fy,w,4,fc);
  rect(632-w,ry,w,4,rc);rect(752,ry,w,4,rc);
 }
}


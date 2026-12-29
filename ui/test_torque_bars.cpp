#include <cassert>
#include <cstdio>
#include "torque_bars.h"
int main(){
 for(unsigned rear=0;rear<=100;++rear){
  unsigned calls=0,front=0,back=0;uint32_t prev=0;
  draw_torque_bars(rear,[&](int x,int y,int w,int h,uint32_t c){
   unsigned i=calls/4, k=calls%4;assert(i<8);
   assert(w==19-(int)i&&h==4);
   assert(x==(k%2?752:632-w));
   assert(y==(k<2?224:329)-(int)i*6);
   assert(x>=606&&x+w<=776&&y>=182&&y+h<=333);
   if(k%2)assert(c==prev);else prev=c;
   if(c==0xff58ddf8u){if(k<2)++front;else ++back;}
   else assert(c==0xff294b6bu);
   ++calls;
  });
  assert(calls==32&&front+back==16);
  assert(back==2*((rear*8+50)/100));
 }
 puts("PASS: all 101 percentages, 32 existing rectangles, mirrored and complementary axle fills");
}


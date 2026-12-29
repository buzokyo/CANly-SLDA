#include <assert.h>
#include <stdio.h>
#include "torque_split.h"
int main(void){
 torque_split s={0};uint8_t b[2]={0,0};
 assert(torque_split_percent(&s)==0);
 for(unsigned q=0;q<256u;++q){
  b[1]=(uint8_t)q;torque_split_frame(&s,0x1b0,b,2);
  for(unsigned raw=0;raw<16384u;++raw){
   b[0]=(uint8_t)((raw>>8)|0xc0u);b[1]=(uint8_t)raw;
   torque_split_frame(&s,0x129,b,2);assert(s.total_nm==(int)raw-4000);
   s.rear=37;unsigned expected=37;
   if(!q)expected=0;
   else if(raw>4000){
    uint64_t n=(uint64_t)q*520u*43u*100u,d=(uint64_t)(raw-4000)*255u*15u;
    uint64_t p=(2*n+d)/(2*d);expected=p>100u?100u:(unsigned)p;
   }
   assert(torque_split_percent(&s)==expected);
  }
 }
 s.total_nm=1000;s.demand=101;s.rear=0;assert(torque_split_percent(&s)==59);
 s.total_nm=0;assert(torque_split_percent(&s)==59);
 s.total_nm=-10;assert(torque_split_percent(&s)==59);
 b[1]=0;torque_split_frame(&s,0x1b0,b,1);assert(s.demand==101);
 torque_split_frame(&s,0x1b0,b,2);assert(torque_split_percent(&s)==0);
 puts("PASS: 4194304 raw combinations, rounding, hold, zero demand, short payload");
}


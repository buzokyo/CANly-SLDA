#include <assert.h>
#include <stdio.h>
#include "awd_model.h"
static void seal(uint8_t *b){b[3]&=0xf0;unsigned sum=0;for(int i=0;i<6;i++)sum+=(b[i]>>4)+(b[i]&15);b[3]|=(0u-sum)&15;}
int main(void){assert(awd_selftest()==0);awd_model a={0};int m,r,c,w;uint8_t x[8]={0};
 awd_snapshot(&a,0,&m,&r,&c,&w);assert(m==-1&&r==-1&&c==-1&&w==-1);
 for(int mode=0;mode<4;mode++){x[0]=mode<<4;x[2]=43;x[3]=2;awd_frame(&a,0x3b0,x,4,100);awd_snapshot(&a,100,&m,&r,&c,&w);assert(m==mode&&c==860&&w==2);}
 for(int i=0;i<256;i++){x[1]=i;seal(x);assert(awd_checksum(x));awd_frame(&a,0x1b0,x,8,200);awd_snapshot(&a,200,&m,&r,&c,&w);assert(r==i);}
 x[1]^=1;awd_frame(&a,0x1b0,x,8,300);assert(a.ratio==255&&a.ratio_ms==200);
 awd_snapshot(&a,701,&m,&r,&c,&w);assert(r==-1&&m==3);awd_snapshot(&a,1101,&m,&r,&c,&w);assert(m==-1&&c==-1&&w==-1);
 /* Firmware-derived synthetic wire examples: idle, max command, former invalid seal. */
 uint8_t idle[8]={0,0,0,3,15,255,0,0};
 uint8_t maximum[8]={0,255,255,7,15,255,0,0};
 assert(awd_checksum(idle)&&awd_checksum(maximum));
 idle[3]=2;assert(!awd_checksum(idle));
 for(unsigned counter=0;counter<4;counter++)for(unsigned value=0;value<256;value++){
  uint8_t frame[8]={(uint8_t)(counter<<2),(uint8_t)value,(uint8_t)value,0,15,255,0,0};
  seal(frame);assert(awd_checksum(frame));
  for(unsigned byte=0;byte<6;byte++)for(unsigned bit=0;bit<8;bit++){
   frame[byte]^=(uint8_t)(1u<<bit);assert(!awd_checksum(frame));frame[byte]^=(uint8_t)(1u<<bit);
  }
 }
 puts("AWD decoder PASS: all 256 ratios, 4 modes, checksum rejection, independent freshness, 1024 seals and 49152 bit flips");return 0;}


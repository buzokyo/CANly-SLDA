/* Passive AWD display. 38885-86R11 evidence: AWD_TX_AND_LID08_MAP_20261204,
 * BCM_CAN1AE_RECEIVER_20261203. Control quantity, NOT axle torque. */
#ifndef CANLY_AWD_MODEL_H
#define CANLY_AWD_MODEL_H
#include <stdint.h>
#include "torque_split.h"
typedef struct { uint64_t ratio_ms, mode_ms; int ratio,mode,current,warning; int have_ratio,have_mode; torque_split split; } awd_model;
/* DD909-DD942 negates the nibble sum with B3 low nibble cleared. */
static inline int awd_checksum(const uint8_t *b){ unsigned sum=0;for(int i=0;i<6;i++)sum+=(b[i]>>4)+(b[i]&15);return (sum&15)==0; }
static inline void awd_frame(awd_model *a,uint32_t id,const uint8_t *b,unsigned dlc,uint64_t t){
 /* Torque estimate bypasses the pre-existing artwork checksum/age path. */
 torque_split_frame(&a->split,id,b,dlc);
 if(id==0x1b0&&dlc==8&&awd_checksum(b)){a->ratio=b[1];a->ratio_ms=t;a->have_ratio=1;}
 if(id==0x3b0&&dlc==4){a->mode=(b[0]>>4)&3;a->current=20*b[2];a->warning=b[3]&31;a->mode_ms=t;a->have_mode=1;}
}
static inline int awd_recent(int have,uint64_t stamp,uint64_t now,unsigned limit){return have&&now>=stamp&&now-stamp<=limit;}
static inline void awd_snapshot(const awd_model *a,uint64_t t,int *mode,int *ratio,int *current,int *warning){
 int m=awd_recent(a->have_mode,a->mode_ms,t,1000),r=awd_recent(a->have_ratio,a->ratio_ms,t,500);
 *mode=m?a->mode:-1;*current=m?a->current:-1;*warning=m?a->warning:-1;*ratio=r?a->ratio:-1;
}
static inline int awd_selftest(void){
 awd_model a={0};uint8_t r[8]={0,0x80,0,8,0,0,0,0};
 int m,q,c,w;awd_frame(&a,0x1b0,r,8,100);
 awd_snapshot(&a,100,&m,&q,&c,&w);if(q!=128||m!=-1)return 1;
 r[1]^=1;awd_frame(&a,0x1b0,r,8,200);if(a.ratio!=128||a.ratio_ms!=100)return 2;
 uint8_t b[4]={0x20,0,43,0};awd_frame(&a,0x3b0,b,4,200);
 awd_snapshot(&a,200,&m,&q,&c,&w);if(m!=2||q!=128||c!=860||w!=0)return 3;
 awd_snapshot(&a,601,&m,&q,&c,&w);if(m!=2||q!=-1)return 4;
 awd_snapshot(&a,1201,&m,&q,&c,&w);if(m!=-1||q!=-1||c!=-1||w!=-1)return 5;
 return 0;
}
#endif


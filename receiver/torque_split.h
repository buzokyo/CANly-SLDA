#ifndef CANLY_TORQUE_SPLIT_H
#define CANLY_TORQUE_SPLIT_H
#include <stdint.h>
/* D061: optional capacity-based estimate, never measured axle torque. */
typedef struct { int total_nm; unsigned demand, rear; } torque_split;
static inline void torque_split_frame(torque_split *s,uint32_t id,const uint8_t *b,unsigned dlc){
 if(dlc<2)return;
 if(id==0x129u)s->total_nm=(int)(((unsigned)(b[0]&0x3fu)<<8)|b[1])-4000;
 else if(id==0x1b0u)s->demand=b[1];
}
/* Called at the existing 100 ms HUD snapshot, not on every CAN frame. */
static inline unsigned torque_split_percent(torque_split *s){
 if(!s->demand)s->rear=0;
 else if(s->total_nm>0){
  unsigned d=153u*(unsigned)s->total_nm;
  unsigned p=(s->demand*89440u+d/2u)/d;
  s->rear=p>100u?100u:p;
 }
 return s->rear;
}
#endif


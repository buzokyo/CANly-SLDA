/* Native port of PROJECT_YFA_fuel 467dcb55 fuel and range arithmetic.
 * Host monotonic timestamps; IPC diagnostic initialization not implemented.
 * Persistent state is handled separately by hud_state.h. Never present unknown as zero.
 */
#ifndef HUD_MODEL_H
#define HUD_MODEL_H
#include <stdint.h>
#include <string.h>
typedef struct {
 int speed,ect,fuel,up,down;
 uint64_t speed_ms,ect_ms,fuel_ms,shift_ms;
 int have_speed,have_ect,have_fuel,have_shift;
 int pending,prev,age,active,gate,window,displayed,target,old,interp;
 int ring[10],ri,sum,raw_speed,counter,raw_fuel;
 uint64_t tick,slot,last314;int slot_set,have314;
 uint64_t D,F,winD,winF;
 int avg,avg_valid;
 int tank,tank_age,range_valid,range_timer,smoothed,range;
 uint64_t bins[30],partialD,partialF,longD,longF,ipc_binF;
 int bi,ready;
} hud_model;
static uint64_t hmin(uint64_t a,uint64_t b){return a<b?a:b;}
static uint64_t hmax(uint64_t a,uint64_t b){return a>b?a:b;}
static int hclamp(int x,int lo,int hi){return x<lo?lo:x>hi?hi:x;}
static unsigned hbe(const uint8_t *p){return (unsigned)p[0]*256+p[1];}
static void hud_init(hud_model *h){
 memset(h,0,sizeof(*h));h->prev=-1;h->age=26;h->interp=4;h->tank_age=31;
 h->longD=80000000;h->longF=72000000;
}
/* Explicit user reset, not an ignition or acquisition reset. Preserve live
 * telemetry, instantaneous window and the distance-counter baseline. */
static inline void hud_reset_fuel(hud_model *h){
 h->D=h->F=0;h->avg=h->avg_valid=0;
 memset(h->bins,0,sizeof h->bins);h->bi=h->ready=0;
 h->partialD=h->partialF=h->ipc_binF=0;
 h->longD=80000000;h->longF=72000000;
 h->range_valid=h->range_timer=h->smoothed=h->range=0;
}
static void hud_gap(hud_model *h){
 h->prev=-1;h->age=26;h->active=h->gate=h->window=h->displayed=h->target=h->old=0;
 h->interp=4;h->winD=h->winF=0;memset(h->ring,0,sizeof h->ring);h->ri=h->sum=0;
 h->pending=0;h->tick=0;h->tank_age=31;h->range_valid=h->range_timer=0;
}
static int hreciprocal(uint64_t q){return (int)((hmin(q?1000000/q:3000,3000)+5)/10);}
static int hud_avg(uint64_t d,uint64_t f){
 if(d<800||!f)return -1;
 uint64_t t=1000*(d/800000)+1000*(d%800000)/800000,w=f/720000,r=f%720000,n,den;
 if(t<5965&&w<5965){n=t*720000;den=w*720000+r;}
 else if(t<5964233&&w<5964233){n=t*720;den=w*720+r/1000;}
 else{n=t;den=w;}
 if(!den||n/den>=0x02222222)return -1;
 return hreciprocal(n/den);
}
static void hud_range_tick(hud_model *h,uint64_t d,uint64_t f,int qualified){
 if(h->tank_age<31)h->tank_age++;
 if(!qualified||h->tank_age>30){h->range_valid=h->range_timer=0;return;}
 h->partialD+=d;h->partialF=hmin(h->partialF+f,3600000);
 if(h->partialD>=400000){
  h->bins[h->bi++]=hmax(h->partialF,72000);
  if(h->bi==30){h->bi=0;h->ready=1;}
  h->partialF=0;h->partialD-=400000;if(h->partialD>=400000)h->partialD=0;
 }
 h->longD+=d;h->longF+=f;
 if(h->longD>400000000||h->longF>1440000000){h->longD>>=1;h->longF>>=1;}
 if(!h->ready&&!h->ipc_binF){h->range_valid=h->range_timer=0;return;}
 if(h->range_timer>0){h->range_timer--;return;}
 uint64_t total=h->partialF;for(int i=0;i<30;i++)total+=h->bins[i];
 if(!h->ready)total+=(30-h->bi)*h->ipc_binF;
 unsigned sh=(unsigned)hmin((1728000000ULL+144*h->partialD)/hmax(total,54493),480);
 unsigned shift=h->longD>0x1c71c71?4:0;
 uint64_t den=h->longF>>shift;
 unsigned lo=den?(unsigned)hmin(144*(h->longD>>shift)/den,65535):65535;
 int level=h->tank,w=level<77?100:level<242?100-(100*(level-76)+83)/166:0;
 unsigned q=((100-w)*lo+w*sh+50)/100;
 uint64_t coord=level<27?0:(uint64_t)level*100-2550;
 uint64_t r=(47*coord/255)*q/100+(level>=242?160:0);
 int raw=r>=0x80000?32767:(int)(r>>4);
 if(!h->range_valid)h->smoothed=h->range=raw;
 else{
  int n=(raw-h->smoothed)*10,step=n/20;
  if(!step&&n)step=n>0?1:-1;
  h->smoothed+=step;
  int delta=h->smoothed-h->range;
  delta=delta<-4?-5:delta<0?delta:delta<=30?(delta>0?(delta-1)/5:0):delta;
  h->range=hclamp(h->range+delta,0,32767);
 }
 h->range_valid=1;h->range_timer=5999;
}
static void hud_tick(hud_model *h){
 h->tick++;int delta=0;uint64_t f=0;
 if(h->pending){
  h->pending=0;h->age=0;
  if(h->prev>=0){delta=(h->counter-h->prev)&8191;f=h->raw_fuel;}
  h->prev=h->counter;
 }else if(h->age<26)h->age++;
 if(h->age>25){
  h->prev=-1;h->active=h->gate=h->window=h->displayed=h->target=h->old=0;
  h->interp=4;h->winD=h->winF=0;memset(h->ring,0,sizeof h->ring);h->ri=h->sum=0;
 }
 h->sum+=delta;h->ring[h->ri]=delta;h->ri=(h->ri+1)%10;h->sum-=h->ring[h->ri];
 uint64_t d=h->sum<67&&h->age<=25?(uint64_t)delta*100:0;
 if(delta&&!d)f=0;
 h->D=hmin(h->D+d,1600000799999ULL);h->F=hmin(h->F+f,14400000719999ULL);
 if(h->tick%1000==0&&h->age<=25){h->avg=hud_avg(h->D,h->F);h->avg_valid=h->avg>=0;}
 hud_range_tick(h,d,f,h->age<=25&&h->sum<67);
 if(h->age>25)return;
 h->gate=(h->gate+1)%10;h->window=(h->window+1)%50;
 if(!h->gate){
  int centi=h->raw_speed*100/128;
  int next=h->active?centi>300:centi>=500;
  if(next&&!h->active){h->target=h->displayed=h->window=0;}
  else if(!next&&h->active)h->displayed=0;
  h->active=next;
 }
 if(h->winD<=720000)h->winD+=d;
 if(h->winF<=983025)h->winF+=f;
 if(!h->window){
  if(h->active){h->old=h->target;uint64_t q=h->winF?900*h->winD/h->winF:0xffffffff;
   h->target=!h->winD?0:hreciprocal(q>=0x02222222?0xffffffff:q);h->interp=0;}
  h->winD=h->winF=0;
 }
 if(h->active&&!h->gate){
  if(h->interp<4){int n=(h->target-h->old)*4,step=n/20;if(!step&&n)step=n>0?1:-1;
   h->displayed=hclamp(h->displayed+step,0,300);}
  else h->displayed=h->target;
  h->interp++;
 }
}
static void hud_advance(hud_model *h,uint64_t now){
 uint64_t slot=now/10;
 if(!h->slot_set){h->slot=slot;h->slot_set=1;return;}
 if(slot<h->slot||slot-h->slot>26){hud_gap(h);h->slot=slot;return;}
 while(h->slot<slot){hud_tick(h);h->slot++;}
}
static void hud_frame(hud_model *h,uint32_t id,const uint8_t *b,unsigned dlc,uint64_t now){
 hud_advance(h,now);
 if(id==0x314&&dlc==8){
  unsigned sp=hbe(b+1);
  if(h->have314&&(now<h->last314||now-h->last314>150))hud_gap(h);
  h->have314=1;h->last314=now;
  if(sp<=38400){h->speed=(sp+64)/128;h->speed_ms=now;h->have_speed=1;}
  else {h->have_speed=0;hud_gap(h);return;}
  h->raw_speed=sp;h->counter=hbe(b+3)&8191;h->raw_fuel=hbe(b+5);h->pending=1;
 }else if(id==0x310&&dlc>=2){int e=b[1]-40;h->have_ect=e<=160;h->ect=e;h->ect_ms=now;}
 else if(id==0x3b9&&dlc==6){
  h->have_fuel=!(b[0]&0x80);h->fuel=(b[5]*100+127)/255;h->fuel_ms=now;
  h->tank=b[5];h->tank_age=h->have_fuel&&b[5]?0:31;
  if(h->tank_age>30)h->range_valid=h->range_timer=0;
 }else if(id==0x32f&&dlc>=1){h->up=(b[0]>>6)&1;h->down=(b[0]>>4)&1;h->have_shift=1;h->shift_ms=now;}
}
static int hud_fresh(int have,uint64_t stamp,uint64_t now){return have&&now>=stamp&&now-stamp<=2500;}
static int hud_format(hud_model *h,uint64_t now,char *out,size_t cap){
 hud_advance(h,now);
 if(h->have314&&now-h->last314>150){h->pending=0;h->active=0;}
 return snprintf(out,cap,"HUD %d %d %d %d %d %d %d %d %d\n",
  hud_fresh(h->have_speed,h->speed_ms,now)?h->speed:-1,
  hud_fresh(h->have_ect,h->ect_ms,now)?h->ect:-999,
  hud_fresh(h->have_fuel,h->fuel_ms,now)?h->fuel:-1,
  hud_fresh(h->have_shift,h->shift_ms,now)?h->up:0,
  hud_fresh(h->have_shift,h->shift_ms,now)?h->down:0,
  h->active&&h->age<=25?h->displayed:-1,
  h->avg_valid?h->avg:-1,
  h->range_valid&&h->tank_age<=30?hclamp(h->range,0,999):-1,
  h->ready?30:h->bi);
}
static inline void hud_emit(hud_model *h,uint64_t now,FILE *out){char b[160];int n=hud_format(h,now,b,sizeof b);if(n>0&&n<(int)sizeof b)fwrite(b,1,(size_t)n,out);}
#endif


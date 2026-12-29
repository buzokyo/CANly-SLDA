/* Bidirectional speed announcements. CAN 314 raw units: 1/128 km/h. */
#ifndef SPEED_BIDIR_H
#define SPEED_BIDIR_H
typedef struct {
 unsigned up,down,pending_up,pending_down,have,initialized,previous;
 uint64_t last;
} speed_alert;
static const unsigned speed_points[]={50,60,70,80,90,100};
static const char *const speed_assets[]={"speed-50","speed-60","speed-70","speed-80","speed-90","speed-100"};
static void speed_gap(speed_alert *s){s->have=0;s->pending_up=s->pending_down=0;}
static void speed_accept(speed_alert *s,unsigned raw,uint64_t now){
 if(raw==65535){speed_gap(s);return;}
 if(s->have&&(now<s->last||now-s->last>500))speed_gap(s);
 for(unsigned i=0;i<6;i++){
  unsigned bit=1u<<i,p=speed_points[i]*128u,lo=p-640u,hi=p+640u;
  if(!s->initialized){
   if(raw<p)s->up|=bit;
   if(raw>p)s->down|=bit;
  }
  if(raw<lo){s->up|=bit;s->pending_up&=~bit;}
  if(raw>hi){s->down|=bit;s->pending_down&=~bit;}
  if(!s->have){
   /* No artificial crossings over a missing sample interval or on START. */
   if(raw>=p)s->up&=~bit;
   if(raw<=p)s->down&=~bit;
  }else{
   if(s->previous<p&&raw>=p&&(s->up&bit)){
    s->up&=~bit;s->pending_up|=bit;s->pending_down&=~bit;
   }
   if(s->previous>p&&raw<=p&&(s->down&bit)){
    s->down&=~bit;s->pending_down|=bit;s->pending_up&=~bit;
   }
  }
 }
 s->previous=raw;s->last=now;s->have=s->initialized=1;
}
static void speed_frame(speed_alert *s,uint32_t id,const uint8_t *b,unsigned dlc,uint64_t now){
 if(id==0x314){if(dlc==8)speed_accept(s,hbe(b+1),now);else speed_gap(s);}
}
/* 0..5 upward, 6..11 downward. Ascending/descending order within each direction. */
static int speed_next(speed_alert *s,uint64_t now){
 if(!s->have||now<s->last||now-s->last>500){speed_gap(s);return -1;}
 for(int i=5;i>=0;i--)if(s->pending_down&(1u<<i))return i+6;
 for(int i=0;i<6;i++)if(s->pending_up&(1u<<i))return i;
 return -1;
}
static void speed_pop(speed_alert *s,int index){
 if(index>=6)s->pending_down&=~(1u<<(index-6));
 else if(index>=0)s->pending_up&=~(1u<<index);
}
static int speed_selftest(void){
 speed_alert s={0};
 speed_accept(&s,49*128,1000);
 speed_accept(&s,50*128-1,1100);if(speed_next(&s,1100)!=-1)return 1;
 speed_accept(&s,50*128,1200);if(speed_next(&s,1200)!=0)return 2;speed_pop(&s,0);
 speed_accept(&s,45*128,1300);speed_accept(&s,50*128,1400);if(speed_next(&s,1400)!=-1)return 3;
 speed_accept(&s,45*128-1,1500);speed_accept(&s,50*128,1600);if(speed_next(&s,1600)!=0)return 4;speed_pop(&s,0);
 speed_accept(&s,55*128,1700);speed_accept(&s,50*128,1800);if(speed_next(&s,1800)!=-1)return 5;
 speed_accept(&s,55*128+1,1900);speed_accept(&s,50*128,2000);if(speed_next(&s,2000)!=6)return 6;speed_pop(&s,6);
 speed_accept(&s,55*128,2100);speed_accept(&s,50*128,2200);if(speed_next(&s,2200)!=-1)return 7;
 speed_accept(&s,55*128+1,2300);speed_accept(&s,50*128,2400);if(speed_next(&s,2400)!=6)return 8;speed_pop(&s,6);
 memset(&s,0,sizeof s);speed_accept(&s,40*128,1000);speed_accept(&s,110*128,1100);
 for(int i=0;i<6;i++){if(speed_next(&s,1100)!=i)return 9;speed_pop(&s,i);}
 speed_accept(&s,40*128,1200);
 for(int i=11;i>=6;i--){if(speed_next(&s,1200)!=i)return 10;speed_pop(&s,i);}
 speed_accept(&s,110*128,1300);if(speed_next(&s,1801)!=-1)return 11;
 speed_accept(&s,40*128,1900);if(speed_next(&s,1900)!=-1)return 12;
 memset(&s,0,sizeof s);speed_accept(&s,75*128,1000);
 if(speed_next(&s,1000)!=-1||s.up!=56||s.down!=7)return 13;
 speed_accept(&s,70*128,1100);if(speed_next(&s,1100)!=8)return 14;speed_pop(&s,8);
 speed_accept(&s,65535,1200);if(speed_next(&s,1200)!=-1)return 15;
 /* Every threshold: exact boundaries, rearm one raw count past 5 km/h. */
 for(unsigned i=0;i<6;i++){
  unsigned p=speed_points[i]*128u,bit=1u<<i;
  memset(&s,0,sizeof s);speed_accept(&s,p-1,1000);speed_accept(&s,p,1100);
  if(!(s.pending_up&bit))return 16;
  s.pending_up=s.pending_down=0;
  speed_accept(&s,p-640,1200);speed_accept(&s,p,1300);if(s.pending_up&bit)return 17;
  speed_accept(&s,p-641,1400);speed_accept(&s,p,1500);if(!(s.pending_up&bit))return 18;
  memset(&s,0,sizeof s);speed_accept(&s,p+1,1000);speed_accept(&s,p,1100);
  if(!(s.pending_down&bit))return 19;
  s.pending_up=s.pending_down=0;
  speed_accept(&s,p+640,1200);speed_accept(&s,p,1300);if(s.pending_down&bit)return 20;
  speed_accept(&s,p+641,1400);speed_accept(&s,p,1500);if(!(s.pending_down&bit))return 21;
 }
 fprintf(stderr,"SPEED BIDIR SELFTEST PASS: 12 crossings, strict +/-5 rearm, independent latches, ordered queue, startup and stale gates\n");return 0;
}
#endif


/* Port of Android ActiveGearEstimator and vehicle_profiles.json, 2026-12-08.
 * 0 unknown, 1..5 forward, 6 reverse. No CAN TX or invented gear inputs. */
#ifndef GEAR_MODEL_H
#define GEAR_MODEL_H
typedef struct {
 double rpm,speed;
 unsigned clutch,reverse,mask;
 uint64_t t[4],hold,since;
 unsigned current,candidate,known;
 int candidate_set;
} gear_model;
static double gear_abs(double x){return x<0?-x:x;}
static unsigned gear_eval(const gear_model *g,uint64_t now){
 static const double ratio[]={127.815,68.532,45.212,32.727,26.010};
 if(g->mask!=15)return 0;
 for(int i=0;i<4;i++)if(now<g->t[i]||now-g->t[i]>500)return 0;
 if(g->reverse)return 6;
 if(g->clutch||now<g->hold||g->speed<2||g->rpm<=0)return 0;
 double r=g->rpm/g->speed;unsigned best=0;
 for(unsigned i=1;i<5;i++)if(gear_abs(r-ratio[i])<gear_abs(r-ratio[best]))best=i;
 return gear_abs(r-ratio[best])/ratio[best]<=(best==1?.08:.05)?best+1:0;
}
static unsigned gear_update(gear_model *g,uint64_t now){
 unsigned e=gear_eval(g,now);
 if(!g->candidate_set||e!=g->candidate){g->candidate_set=1;g->candidate=e;g->since=now;return 0;}
 if(e==g->current||now<g->since||now-g->since<150)return 0;
 g->current=e;
 if(e&&e!=g->known){g->known=e;return e;}
 return 0;
}
static unsigned gear_frame(gear_model *g,uint32_t id,const uint8_t *b,unsigned dlc,uint64_t now){
 unsigned i;
 if(id==0x124&&dlc>=3){i=0;g->rpm=hbe(b+1)*.25;}
 else if(id==0x314&&dlc>=3){i=1;g->speed=hbe(b+1)/128.;}
 else if(id==0x1e3&&dlc>=1){i=2;unsigned c=(b[0]>>7)&1;if((g->mask&4)&&g->clutch&&!c)g->hold=now+200;g->clutch=c;}
 else if(id==0x3a1&&dlc>=2){i=3;g->reverse=(b[1]>>6)&1;}
 else return 0;
 g->mask|=1u<<i;g->t[i]=now;return gear_update(g,now);
}
static void gear_gap(gear_model *g){unsigned known=g->known;memset(g,0,sizeof *g);g->known=known;}
static int gear_selftest(void){
 gear_model g={0};uint8_t b[8]={0,0x20,0x20}; /* 2056 rpm */
 if(gear_frame(&g,0x124,b,8,1000))return 1;
 b[1]=15;b[2]=0;if(gear_frame(&g,0x314,b,8,1000))return 2; /* 30 km/h */
 b[0]=0;if(gear_frame(&g,0x1e3,b,8,1000))return 3;
 b[1]=0;if(gear_frame(&g,0x3a1,b,8,1000))return 4;
 if(gear_update(&g,1149)||gear_update(&g,1150)!=2||g.current!=2)return 5;
 if(gear_update(&g,1501)||gear_update(&g,1651)||g.current)return 6;
 b[1]=0x20;b[2]=0x20;gear_frame(&g,0x124,b,8,1700);
 b[1]=15;b[2]=0;gear_frame(&g,0x314,b,8,1700);
 b[0]=0;gear_frame(&g,0x1e3,b,8,1700);b[1]=0;gear_frame(&g,0x3a1,b,8,1700);
 if(gear_update(&g,1850)||g.current!=2)return 7;
 b[0]=128;gear_frame(&g,0x1e3,b,8,1900);
 if(gear_eval(&g,1900))return 8;
 b[0]=0;gear_frame(&g,0x1e3,b,8,1950);
 if(gear_eval(&g,2149)||gear_eval(&g,2150)!=2)return 9;
 b[1]=64;gear_frame(&g,0x3a1,b,8,1960);
 if(gear_eval(&g,1960)!=6||gear_update(&g,2110)!=6)return 10;
 g.reverse=0;g.hold=0;g.rpm=68.532*30*1.07;
 if(gear_eval(&g,2110)!=2)return 11;
 g.rpm=68.532*30*1.09;if(gear_eval(&g,2110))return 12;
 g.speed=1.9;if(gear_eval(&g,2110))return 13;
 gear_gap(&g);if(g.mask||g.current||g.known!=6)return 14;
 fprintf(stderr,"GEAR SELFTEST PASS: raw decode, all inputs, stability, stale, clutch, reverse, 2nd tolerance, dedup\n");return 0;
}
#endif


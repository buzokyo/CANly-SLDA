#define main receiver_main
#define CANLY_AUDIO_TEST_SCRIPT "./yfa-roadtest-audio-mock.sh"
#include "slda_gsusb_rx_dash_cluster.c"
#undef main
#include <assert.h>
static void frame(decoder *d,unsigned id,unsigned flag,const uint8_t *data,uint64_t t){
 uint8_t raw[20]={0};put(raw,0xffffffffu);put(raw+4,id);raw[8]=8;raw[10]=flag;memcpy(raw+12,data,8);feed(d,raw,20,t);
}
int main(void){
 assert(selftest()==0);
 hud_mode=1;hud_init(&hud);trip_init(&trip);
 decoder d={0};uint8_t ig[8]={0,0,0,0,0,128},b[8]={0,0x28,0},rpm[8]={0,0x20,0};
 frame(&d,0x3d1,0,ig,100);frame(&d,0x3d1,0,ig,200);
 frame(&d,0x124,0,rpm,200);
 assert(rpm_display(&tachometer,200)==-1&&gear.rpm==2048);
 for(unsigned i=0;i<4;i++)frame(&d,0x13f,0,rpm,200+i);
 frame(&d,0x314,0,b,203);
 assert(rpm_display(&tachometer,203)==2048&&tachometer.stamp==203);
 frame(&d,0x314,1,b,300);
 assert(d.overflow==1&&rpm_display(&tachometer,300)==2048&&trip.ig_seen);
 /* 40 km, 320000 increments, with one 314 missing every 50 samples.
    Overflow flag occurs on first recovered frame; IG frames remain available. */
 unsigned c=0;uint64_t t=300;
 for(unsigned i=1;i<=20000;i++){
  t+=100;c=(c+16)&8191;
  frame(&d,0x3d1,0,ig,t);
  if(i%50==1)continue;
  b[3]=c>>8;b[4]=c&255;frame(&d,0x314,i%50==2,b,t);
 }
 assert(trip.counts==320000&&trip.bridged==12800&&d.overflow==401);
 assert(trip.discarded==0);
 uint8_t rr[8]={0,128,0,8,0,0,0,0};frame(&d,0x1b0,0,rr,t);
 assert(awd.have_ratio&&awd.ratio==128&&awd.ratio_ms==t);
 rr[1]^=1;frame(&d,0x1b0,0,rr,t+1);assert(awd.ratio==128&&awd.ratio_ms==t);
 uint8_t mode_record[20]={0};put(mode_record,0xffffffffu);put(mode_record+4,0x3b0);mode_record[8]=4;mode_record[12]=0x20;mode_record[14]=43;feed(&d,mode_record,20,t+2);
 int am,ar,ac,aw;awd_snapshot(&awd,t+2,&am,&ar,&ac,&aw);
 assert(am==2&&ar==128&&ac==860&&aw==0);awd_snapshot(&awd,t+501,&am,&ar,&ac,&aw);assert(am==2&&ar==-1);
 fprintf(stderr,"AWD RECEIVER FEED PASS\n");
 fprintf(stderr,"ROADTEST 40km exact: %llu counts, recovered %llu counts over 400 injected gaps\n",(unsigned long long)trip.counts,(unsigned long long)trip.bridged);
 /* Async audio submission must not wait for mock playback. */
 assert(audio_start()==0);uint64_t a=ms();assert(audio_spawn(&shift_sound,"gear-1"));
 assert(ms()-a<250&&shift_sound.child);
 assert(!audio_spawn(&shift_sound,"gear-2"));
 while(ms()-a<500){shift_reap(&shift_sound);assert(shift_sound.child);struct timespec delay={0,10000000};nanosleep(&delay,NULL);}
 while(shift_sound.child&&ms()-a<4000){shift_reap(&shift_sound);struct timespec delay={0,10000000};nanosleep(&delay,NULL);}
 assert(!shift_sound.child&&!audio_errors&&audio_max_ms>=800);
 audio_stop();fprintf(stderr,"ROADTEST AUDIO WORKER PASS: slow mock %llu ms, nonblocking submit and single-flight\n",(unsigned long long)audio_max_ms);
 return 0;
}


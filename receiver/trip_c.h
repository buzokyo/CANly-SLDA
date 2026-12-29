/* Trip C: nominal 0.125 m/count, 13-bit ECM 0x314; no speed integration.
 * 3D1 B5.7 IG1; boot-local state preserves receiver restarts.
 * Only verified contiguous moving intervals contribute driving time. */
#ifndef TRIP_C_H
#define TRIP_C_H
#include <stdint.h>
#include <string.h>
typedef struct {
 uint64_t counts, moving_ms,last_ms,ig_ms;
 unsigned prev,prev_speed,cycle;
 int have,ig,ig_candidate,ig_samples,ig_seen,cycle_valid,uncertain,rx_gap;
 uint64_t bridged,discarded,qualified_resets;
} trip_c;
static void trip_init(trip_c *t){memset(t,0,sizeof *t);t->ig=-1;t->ig_candidate=-1;}
static void trip_gap(trip_c *t){t->have=0;t->ig_samples=0;t->ig_seen=0;t->rx_gap=0;}
static void trip_overflow(trip_c *t){t->rx_gap=1;}
static void trip_reset(trip_c *t){t->counts=t->moving_ms=0;t->have=0;t->uncertain=0;t->rx_gap=0;}
static void trip_frame(trip_c *t,uint32_t id,const uint8_t *b,unsigned dlc,uint64_t now){
 if(id==0x3d1&&dlc>=6){
  int ig=(b[5]>>7)&1;
  if(!t->ig_samples||ig!=t->ig_candidate||now<t->ig_ms||now-t->ig_ms>350){t->ig_candidate=ig;t->ig_samples=1;}
  else if(t->ig_samples<2)t->ig_samples++;
  t->ig_ms=now;
  if(t->ig_samples>=2){
   if(t->ig==0&&ig==1)trip_reset(t);
   if(ig==0)t->have=0;
   t->ig=ig;t->ig_seen=1;
  }
  return;
 }
 if(id!=0x314||dlc!=8)return;
 unsigned c=((unsigned)b[3]*256+b[4])&8191u,s=(unsigned)b[1]*256+b[2];
 if(!t->ig_seen||t->ig!=1||now<t->ig_ms||now-t->ig_ms>500){t->have=0;return;}
 /* B3.6/B3.7 are distance reinitialization/invalid, not UI resets.
  * Rebaseline both during qualification and at first clear sample. */
 if(b[3]&0xc0){t->have=0;t->rx_gap=0;t->qualified_resets++;return;}
 if(t->have&&now>=t->last_ms&&now-t->last_ms<=1000){
  unsigned delta=(c-t->prev)&8191u;
  uint64_t dt=now-t->last_ms;
  /* 0.125m/count, generous 300 km/h envelope + small batching tolerance.
     Reject ECU reset/discontinuity, never bridge stale acquisition gaps. */
  if(delta<=67+dt*2/3){
   if(t->counts<=8000000000ULL-delta)t->counts+=delta;
   if(t->rx_gap||dt>300)t->bridged+=delta;
   else if(t->prev_speed>=128&&s>=128&&t->moving_ms<=3600000000ULL-dt)t->moving_ms+=dt;
  }else t->discarded++;
 }else if(t->have)t->discarded++;
 t->rx_gap=0;
 t->prev=c;t->prev_speed=s;t->last_ms=now;t->have=1;
}
static int trip_current(const trip_c *t,uint64_t now){return t->ig_seen&&t->ig==1&&now>=t->ig_ms&&now-t->ig_ms<=500;}
/* Independent checksummed persistent state. Do not store baseline or timestamps. */
#define TRIP_WORDS 7
static uint64_t trip_hash(const uint64_t *a){uint64_t x=14695981039346656037ULL;for(unsigned i=0;i<TRIP_WORDS-1;i++)for(unsigned j=0;j<8;j++){x^=(a[i]>>(j*8))&255;x*=1099511628211ULL;}return x;}
static void trip_pack(const trip_c *t,uint64_t *a){a[0]=0x5946415452495001ULL;a[1]=t->counts;a[2]=t->moving_ms;a[3]=t->cycle_valid?(uint64_t)t->cycle+1:0;a[4]=(uint64_t)(t->ig+1);a[5]=t->uncertain?1:0;a[6]=trip_hash(a);}
static int trip_valid(const uint64_t *a){return a[0]==0x5946415452495001ULL&&a[1]<=8000000000ULL&&a[2]<=3600000000ULL&&a[3]<=65536&&a[4]<=2&&a[5]<=1&&a[6]==trip_hash(a);}
static int trip_load(trip_c *t,const char *path,uint64_t *saved){
 int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);if(fd<0)return errno==ENOENT?0:-1;
 uint64_t a[TRIP_WORDS];char extra;ssize_t n=read(fd,a,sizeof a),end=read(fd,&extra,1);close(fd);
 if(n!=(ssize_t)sizeof a||end!=0||!trip_valid(a))return -1;
 t->counts=a[1];t->moving_ms=a[2];t->cycle_valid=a[3]!=0;t->cycle=t->cycle_valid?(unsigned)(a[3]-1):0;t->ig=(int)a[4]-1;
 /* Only /run state is loaded by the passive receiver. Same-boot resume. */
 t->uncertain=(int)a[5];memcpy(saved,a,sizeof a);return 1;
}
static int trip_save(const trip_c *t,const char *path,uint64_t *saved){
 uint64_t a[TRIP_WORDS];trip_pack(t,a);if(!memcmp(a,saved,sizeof a))return 0;
 if(!trip_valid(a))return -1;
 char tmp[512];if(snprintf(tmp,sizeof tmp,"%s.XXXXXX",path)>=(int)sizeof tmp)return -1;
 int fd=mkstemp(tmp);if(fd<0)return -1;
 int ok=write(fd,a,sizeof a)==(ssize_t)sizeof a&&fsync(fd)==0;if(close(fd))ok=0;
 if(ok)ok=rename(tmp,path)==0;
 if(!ok){unlink(tmp);return -1;}
 char dir[512];snprintf(dir,sizeof dir,"%s",path);char *slash=strrchr(dir,'/');if(slash){*slash=0;fd=open(dir,O_RDONLY|O_DIRECTORY|O_CLOEXEC);if(fd<0)return -1;ok=fsync(fd)==0;close(fd);if(!ok)return -1;}
 memcpy(saved,a,sizeof a);return 0;
}
static int trip_selftest(void){
 trip_c t;trip_init(&t);uint8_t ig[8]={0,0,0,0,0,128},b[8]={0,10,0,31,250};
 trip_frame(&t,0x3d1,ig,8,100);trip_frame(&t,0x3d1,ig,8,200);trip_frame(&t,0x314,b,8,200);
 b[3]=0;b[4]=2;trip_frame(&t,0x314,b,8,300);if(t.counts!=8||t.moving_ms!=100)return 1;
 b[1]=0;b[4]=3;trip_frame(&t,0x314,b,8,400);if(t.counts!=9||t.moving_ms!=100)return 2;
 trip_gap(&t);trip_frame(&t,0x314,b,8,500);if(t.counts!=9)return 3;
 trip_frame(&t,0x3d1,ig,8,600);trip_frame(&t,0x3d1,ig,8,700);trip_frame(&t,0x314,b,8,700);
 b[3]=16;trip_frame(&t,0x314,b,8,800);if(t.counts!=9)return 4;
 t.counts=123;t.moving_ms=456;
 t.counts=100;ig[5]=0;trip_frame(&t,0x3d1,ig,8,900);trip_frame(&t,0x3d1,ig,8,1000);
 ig[5]=128;trip_frame(&t,0x3d1,ig,8,1100);trip_frame(&t,0x3d1,ig,8,1200);if(t.counts||t.moving_ms||!trip_current(&t,1200))return 7;
 uint64_t a[TRIP_WORDS];trip_pack(&t,a);if(!trip_valid(a))return 8;a[1]++;if(trip_valid(a))return 9;
 /* Recovery across short transport loss, reset pulse, invalid and long gap. */
 trip_init(&t);trip_frame(&t,0x3d1,ig,8,100);trip_frame(&t,0x3d1,ig,8,200);
 memset(b,0,8);b[1]=10;b[4]=100;trip_frame(&t,0x314,b,8,200);
 trip_overflow(&t);trip_frame(&t,0x3d1,ig,8,600);b[4]=140;trip_frame(&t,0x314,b,8,600);
 if(t.counts!=40||t.bridged!=40||t.moving_ms)return 10;
 b[3]=0x40;b[4]=0;trip_frame(&t,0x314,b,8,700);
 b[3]=0;b[4]=4;trip_frame(&t,0x314,b,8,800);b[4]=12;trip_frame(&t,0x314,b,8,900);
 if(t.counts!=48||t.qualified_resets!=1)return 11;
 trip_frame(&t,0x3d1,ig,8,1000);b[3]=0x80;trip_frame(&t,0x314,b,8,1000);b[3]=0;b[4]=20;trip_frame(&t,0x314,b,8,1100);
 if(t.counts!=48)return 12;
 trip_frame(&t,0x3d1,ig,8,2100);trip_frame(&t,0x3d1,ig,8,2200);b[4]=25;trip_frame(&t,0x314,b,8,2200);
 if(t.counts!=48)return 13;
 fprintf(stderr,"TRIP C SELFTEST PASS: rollover, movement time, gap, discontinuity, ignition edge, checksum\n");return 0;
}
#endif


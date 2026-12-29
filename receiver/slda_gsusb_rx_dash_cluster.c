/* SLDA gs_usb passive test. ARM Linux usbfs, no kernel CAN driver.
 * Port of CANly-Logger capability/timing and RX validation. No bulk OUT.
 * Single adapter, single channel, classic non-timestamped records only.
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <glob.h>
#include <signal.h>
#include <time.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <linux/usbdevice_fs.h>
#define USBROOT "/sys/bus/usb/devices"
#define VID 0x1209
#define PID 0xca01
#define FRAME 20
#include "hud_model_ipc.h"
#include "hud_state.h"
#include <sys/prctl.h>
#define HUD_STATE "/var/opt/bosch/dynamic/canly-public/usb-hud-fuel-v1.bin"
static hud_model hud;
static int hud_mode;
static volatile sig_atomic_t stopped,fuel_reset_requested;
static void on_fuel_reset(int s){(void)s;fuel_reset_requested=1;}
static void on_signal(int s){(void)s;stopped=1;}
static uint32_t le(const uint8_t *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static void put(uint8_t *p,uint32_t n){for(int i=0;i<4;i++)p[i]=(uint8_t)(n>>(i*8));}
static uint64_t ms(void){struct timespec t;if(clock_gettime(CLOCK_MONOTONIC,&t))return 0;return (uint64_t)t.tv_sec*1000+t.tv_nsec/1000000;}
static int attr(const char *dir,const char *name,int base,unsigned *out){
 char path[1024],buf[100],*end; if(snprintf(path,sizeof path,"%s/%s",dir,name)>=(int)sizeof path)return -1;
 FILE *f=fopen(path,"r");if(!f)return -1;
 int ok=fgets(buf,sizeof buf,f)!=NULL;fclose(f);if(!ok)return -1;
 errno=0;unsigned long n=strtoul(buf,&end,base);if(errno||end==buf||n>0xffffffffUL)return -1;*out=(unsigned)n;return 0;
}
typedef struct {unsigned bus,dev,iface,ep;char node[128];} target;
static int discover(target *t){
 glob_t g={0}; int matches=0;char device[512]={0};unsigned v,p;
 if(glob(USBROOT "/*",0,NULL,&g))return -1;
 for(size_t i=0;i<g.gl_pathc;i++){
  const char *s=g.gl_pathv[i];if(attr(s,"idVendor",16,&v)||attr(s,"idProduct",16,&p)||v!=VID||p!=PID)continue;
  if(strlen(s)>=sizeof device){globfree(&g);return -1;}strcpy(device,s);matches++;
 }
 globfree(&g);
 if(matches!=1){fprintf(stderr,"Expected exactly one 1209:ca01, found %d\n",matches);return -1;}
 if(attr(device,"busnum",10,&t->bus)||attr(device,"devnum",10,&t->dev))return -1;
 snprintf(t->node,sizeof t->node,"/dev/bus/usb/%03u/%03u",t->bus,t->dev);
 char pattern[600];snprintf(pattern,sizeof pattern,"%s:*",device);
 memset(&g,0,sizeof g);if(glob(pattern,0,NULL,&g))return -1;
 matches=0;
 for(size_t i=0;i<g.gl_pathc;i++){
  unsigned iface,cls;if(attr(g.gl_pathv[i],"bInterfaceNumber",16,&iface)||attr(g.gl_pathv[i],"bInterfaceClass",16,&cls)||cls!=0xff)continue;
  char epglob[800];if(snprintf(epglob,sizeof epglob,"%s/ep_*",g.gl_pathv[i])>=(int)sizeof epglob)continue;
  glob_t e={0};unsigned ep=0;int inputs=0,outputs=0;
  if(!glob(epglob,0,NULL,&e)){
   for(size_t j=0;j<e.gl_pathc;j++){
    unsigned a,b;if(attr(e.gl_pathv[j],"bEndpointAddress",16,&a)||attr(e.gl_pathv[j],"bmAttributes",16,&b)||(b&3)!=2)continue;
    if(a&0x80){ep=a;inputs++;}else outputs++;
   }
  }globfree(&e);
  if(inputs!=1||outputs<1||outputs>2)continue;
  char driver[800];struct stat st;if(snprintf(driver,sizeof driver,"%s/driver",g.gl_pathv[i])>=(int)sizeof driver)continue;
  if(!lstat(driver,&st)){fprintf(stderr,"Adapter interface already bound to a kernel driver; not detaching\n");globfree(&g);return -1;}
  t->iface=iface;t->ep=ep;matches++;
 }
 globfree(&g);if(matches!=1){fprintf(stderr,"Expected one vendor interface with one bulk IN and one or two bulk OUT, found %d\n",matches);return -1;}
 fprintf(stderr,"USB %s iface=%u bulk-in=0x%02x\n",t->node,t->iface,t->ep);return 0;
}
static int ctl(int fd,unsigned iface,int in,unsigned req,void *buf,unsigned len){
 struct usbdevfs_ctrltransfer c={.bRequestType=in?0xc1:0x41,.bRequest=req,.wValue=0,.wIndex=iface,.wLength=len,.timeout=1000,.data=buf};
 int n=ioctl(fd,USBDEVFS_CONTROL,&c);
 if(n!=(int)len){if(n<0)perror("USB control");fprintf(stderr,"request=%u expected=%u actual=%d\n",req,len,n);return -1;}return 0;
}
static int mode(int fd,unsigned iface,uint32_t m,uint32_t f){if(!((m==0&&f==0)||(m==1&&f==1))){errno=EINVAL;return -1;}uint8_t b[8];put(b,m);put(b+4,f);return ctl(fd,iface,0,2,b,8);}
static int bulk(int fd,unsigned ep,void *buf,unsigned len,unsigned timeout){
 if(!(ep&0x80)) {errno=EINVAL;return -1;} /* No CAN TX endpoint permitted. */
 struct usbdevfs_bulktransfer b={.ep=ep,.len=len,.timeout=timeout,.data=buf};return ioctl(fd,USBDEVFS_BULK,&b);
}
static int timing(const uint32_t *l,uint32_t *t){
 /* Same exact-bitrate, closest-to-87.5% sample point policy as Android. */
 if(!l[1]||l[2]<2||l[3]<l[2]||l[3]>1024||!l[4]||l[5]<l[4]||l[5]>1024||!l[6]||!l[7]||l[8]<l[7]||l[8]>65536||!l[9]||l[9]>65536)return -1;
 double best=2;int found=0;
 for(uint32_t b=l[7];b<=l[8];b+=l[9]){
  /* derive total time quanta rather than iterate all impossible values */
  uint64_t denom=(uint64_t)500000*b;if(l[1]%denom)continue;
  uint32_t q=(uint32_t)(l[1]/denom);
  for(uint32_t a=l[2];a<=l[3];a++){
   if(q<=1+a)continue;
   uint32_t s=q-1-a;
   if(s<l[4]||s>l[5])continue;
   double delta=(1.0+a)/q-.875;if(delta<0)delta=-delta;
   if(delta<best){best=delta;found=1;t[0]=a>2?a-2:1;t[1]=a-t[0];t[2]=s;t[3]=1;t[4]=b;}
  }
 }return found?0:-1;
}
static int valid(const uint8_t *p){
 uint32_t id=le(p+4),allowed=(id&0x80000000u)?0xdfffffffu:0x400007ffu;
 return le(p)==0xffffffffu&&p[8]<=8&&p[9]==0&&!(p[10]&0xfe)&&p[11]==0&&!(id&~allowed);
}
#include "shift_gear_tones.h"
static shift_audio shift_sound;
#include "gear_model.h"
static gear_model gear;
static unsigned pending_gear;
static uint64_t pending_since;
#include "speed_bidir.h"
static speed_alert speed_sound;
#include "trip_c.h"
static trip_c trip;
#include "awd_model.h"
static awd_model awd;
 #include "ipc_rpm.h"
 static ipc_rpm tachometer;
 static uint64_t range_stamp,max_loop_gap,pipe_drops;
 static int last_range=-1;
 static int recent(uint64_t now,uint64_t stamp,uint64_t limit){return now>=stamp&&now-stamp<=limit;}
#define TRIP_STATE "/run/canly-public-usb-dash/trip-c-boot-v1.bin"
typedef struct {uint8_t pending[FRAME];unsigned used;uint64_t good,bad,overflow,bytes;unsigned ids[2048];} decoder;
static void feed(decoder *d,const uint8_t *p,size_t n,uint64_t elapsed){
 d->bytes+=n;
 while(n){size_t take=FRAME-d->used;if(take>n)take=n;memcpy(d->pending+d->used,p,take);p+=take;n-=take;d->used+=take;
  if(d->used==FRAME){uint8_t *f=d->pending;
   if(valid(f)){uint32_t id=le(f+4);d->good++;
    if(f[10]&1){d->overflow++;if(hud_mode){hud_gap(&hud);gear_gap(&gear);pending_gear=0;speed_gap(&speed_sound);trip_overflow(&trip);}}
    if(hud_mode&&!(id&0xc0000000u)){hud_frame(&hud,id,f+12,f[8],elapsed);
     /* Overflow marks lost preceding records, not malformed current payload. */
     trip_frame(&trip,id,f+12,f[8],elapsed);
     rpm_frame(&tachometer,id,f+12,f[8],elapsed);
     awd_frame(&awd,id,f+12,f[8],elapsed);
     if(!(f[10]&1)){speed_frame(&speed_sound,id,f+12,f[8],elapsed);unsigned confirmed=gear_frame(&gear,id,f+12,f[8],elapsed);if(confirmed){pending_gear=confirmed;pending_since=elapsed;}shift_audio_frame(&shift_sound,id,f+12,f[8],elapsed);}}
    if(!(id&0x80000000u))d->ids[id&0x7ff]++;
   }else {d->bad++;if(hud_mode){hud_gap(&hud);gear_gap(&gear);pending_gear=0;speed_gap(&speed_sound);trip_gap(&trip);}}
   d->used=0;
  }
 }
}
/* Bounded receipt written only after acquisition, not on the RX path. */
static void roadtest_receipt(const decoder *d,int rc){
 char tmp[]="/var/opt/bosch/dynamic/canly-public/.usb-hud-roadtest-XXXXXX";
 int fd=mkstemp(tmp);if(fd<0)return;
 int n=dprintf(fd,"exit=%d\nvalid=%llu\ninvalid=%llu\noverflow=%llu\ntrip_counts=%llu\nbridged_counts=%llu\nrejected=%llu\nreset_frames=%llu\nloop_max_ms=%llu\npipe_drops=%llu\naudio_max_ms=%llu\naudio_errors=%llu\n",rc,
 (unsigned long long)d->good,(unsigned long long)d->bad,(unsigned long long)d->overflow,
 (unsigned long long)trip.counts,(unsigned long long)trip.bridged,(unsigned long long)trip.discarded,
 (unsigned long long)trip.qualified_resets,(unsigned long long)max_loop_gap,(unsigned long long)pipe_drops,
 (unsigned long long)audio_max_ms,(unsigned long long)audio_errors);
 int ok=n>0&&fsync(fd)==0;if(close(fd))ok=0;
 if(!ok||rename(tmp,"/var/opt/bosch/dynamic/canly-public/usb-hud-roadtest.txt"))unlink(tmp);
}
static int selftest(void){
 uint8_t guard[24]={0};errno=0;
 if(mode(-1,0,1,0x10)!=-1||errno!=EINVAL)return 1;
 errno=0;if(bulk(-1,2,guard,sizeof guard,1)!=-1||errno!=EINVAL)return 1;
 fprintf(stderr,"PASSIVE GUARD SELFTEST PASS\n");
 hud_model check;hud_init(&check);check.D=1000;check.F=2000;check.avg_valid=1;check.ready=1;check.bins[0]=72000;check.partialD=500;check.ipc_binF=72000;check.range_valid=1;check.winD=333;check.winF=444;check.prev=123;check.have_speed=1;
 hud_reset_fuel(&check);
 if(check.D||check.F||check.avg_valid||check.ready||check.bins[0]||check.partialD||check.ipc_binF||check.range_valid||check.winD!=333||check.winF!=444||check.prev!=123||!check.have_speed)return 1;
 fprintf(stderr,"FUEL RESET SELFTEST PASS\n");
 if(awd_selftest()||rpm_selftest()||shift_selftest()||gear_selftest()||speed_selftest()||trip_selftest())return 1;
 uint32_t l[10]={1,8000000,2,16,1,8,4,1,1024,1},t[5]={0};
 if(timing(l,t)||500000ULL*t[4]*(1+t[0]+t[1]+t[2])!=8000000||t[2]!=2||t[4]!=1)return 1;
 uint8_t f[40]={0};put(f,0xffffffffu);put(f+4,0x314);f[8]=8;memcpy(f+20,f,20);f[29]=1;
 decoder d={0};feed(&d,f,7,0);feed(&d,f+7,33,0);
 if(d.good!=1||d.bad!=1||d.used||d.ids[0x314]!=1)return 1;
 put(f+4,0x20000314u);if(valid(f))return 1;
 l[1]=12345;if(!timing(l,t))return 1;
 fprintf(stderr,"SELFTEST PASS: timing, split frames, invalid channel/error frame, impossible bitrate\n");return 0;
}
int main(int argc,char **argv){
 if(argc==2&&!strcmp(argv[1],"--selftest"))return selftest();
 if(argc<2||argc>3||(strcmp(argv[1],"--probe")&&strcmp(argv[1],"--rx")&&strcmp(argv[1],"--hud"))){fprintf(stderr,"usage: %s --probe | --rx [seconds 1..120] | --hud | --selftest\n",argv[0]);return 64;}
 hud_mode=!strcmp(argv[1],"--hud");int rx=hud_mode||!strcmp(argv[1],"--rx"),secs=hud_mode?0:20;hud_init(&hud);trip_init(&trip);
 if(argc==3){char *end;long s=strtol(argv[2],&end,10);if(!rx||*end||s<1||s>120)return 64;secs=(int)s;}
 struct sigaction reset_action={0};reset_action.sa_handler=on_fuel_reset;
 if(sigemptyset(&reset_action.sa_mask)||sigaction(SIGUSR1,&reset_action,NULL))return 9;
 signal(SIGINT,on_signal);signal(SIGTERM,on_signal);signal(SIGPIPE,on_signal);
 pid_t parent=getppid();
 if(prctl(PR_SET_PDEATHSIG,SIGTERM)||getppid()!=parent)return 9;
 int fl=fcntl(STDERR_FILENO,F_GETFL);
 if(fl>=0&&fcntl(STDERR_FILENO,F_SETFL,fl|O_NONBLOCK)<0)return 9;
 setvbuf(stderr,NULL,_IONBF,0);
 uint64_t saved[STATE_WORDS]={0},trip_saved[TRIP_WORDS]={0};int persistence=0,trip_persistence=0,last_saved_ig=-2;
 if(hud_mode){
  int tl=trip_load(&trip,TRIP_STATE,trip_saved);trip_persistence=tl>=0;
  if(tl<0){trip.uncertain=1;fprintf(stderr,"TRIP STATE INVALID - NOT OVERWRITING\n");}
  int loaded=state_load(&hud,HUD_STATE);
  persistence=loaded>=0;
  if(loaded<0)fprintf(stderr,"STATE INVALID - NOT OVERWRITING\n");
  else{state_pack(&hud,saved);fprintf(stderr,"STATE %s\n",loaded?"RESTORED":"NEW");}
 }
 if(hud_mode&&audio_start())fprintf(stderr,"AUDIO WORKER UNAVAILABLE\n");
 target t={0};if(discover(&t))return 3;
 int fd=open(t.node,O_RDWR|O_CLOEXEC);if(fd<0){perror("open usbfs");return 4;}
 unsigned iface=t.iface;if(ioctl(fd,USBDEVFS_CLAIMINTERFACE,&iface)<0){perror("claim");close(fd);return 4;}
 int rc=5,reset_needed=0;uint8_t b[4096];uint32_t l[10],bt[5];decoder d={0};
 if(ctl(fd,iface,1,4,b,40))goto done;
 for(int i=0;i<10;i++)l[i]=le(b+4*i);
 fprintf(stderr,"features=0x%08X clock=%u tseg1=%u..%u tseg2=%u..%u sjw_max=%u brp=%u..%u inc=%u\n",l[0],l[1],l[2],l[3],l[4],l[5],l[6],l[7],l[8],l[9]);
 if(!(l[0]&1)){fprintf(stderr,"REFUSED: no advertised hardware listen-only feature\n");goto done;}
 if(timing(l,bt)){fprintf(stderr,"No exact 500000 bit/s timing\n");goto done;}
 fprintf(stderr,"timing prop=%u phase1=%u phase2=%u sjw=%u brp=%u\n",bt[0],bt[1],bt[2],bt[3],bt[4]);
 if(!rx){fprintf(stderr,"PROBE PASS; no mode changes issued\n");rc=0;goto done;}
 if(stopped)goto done;
 reset_needed=1;if(mode(fd,iface,0,0))goto done;
 /* Discard old RX data before enabling listen-only; fail closed if not quiet. */
 unsigned quiet=0;uint64_t drain=ms();
 for(unsigned k=0;k<512&&quiet<3&&ms()-drain<500&&!stopped;k++){
  int n=bulk(fd,t.ep,b,sizeof b,10);
  if(n>0)quiet=0;else if(n==0||errno==ETIMEDOUT)quiet++;else if(errno!=EINTR){perror("drain");goto done;}
 }
 if(quiet<3||stopped){fprintf(stderr,"RX queue did not become quiet\n");goto done;}
 for(int i=0;i<5;i++)put(b+4*i,bt[i]);
 if(ctl(fd,iface,0,1,b,20)||stopped||mode(fd,iface,1,1))goto done;
 /* Match Android PROJECT YFA runtime USER LED disable, after mode reset.
    Unsupported firmware must not prevent passive acquisition. */
 put(b,1);
 if(ctl(fd,iface,0,0xf2,b,4))fprintf(stderr,"USER LED disable unavailable; continuing RX\n");
 else fprintf(stderr,"USER LED disabled\n");
 if(hud_mode)fprintf(stderr,"CAPABILITY PASSIVE_FUEL_RESET_V1\n");
 fprintf(stderr,"START: hardware LISTEN_ONLY, timestamps disabled, %s\n",hud_mode?"continuous":"20-second diagnostic");
 uint64_t start=ms(),last_progress=start,last_hud=start,last_save=start,prev_good=0,last_loop=start;rc=0;
 while(!stopped&&(!secs||ms()-start<(uint64_t)secs*1000)){
  int n=bulk(fd,t.ep,b,sizeof b,50);
  if(n>0)feed(&d,b,(size_t)n,ms()-start);
  else if(n<0&&errno!=ETIMEDOUT&&errno!=EINTR){perror("bulk IN");rc=6;break;}
  uint64_t tick=ms();if(tick-last_loop>max_loop_gap)max_loop_gap=tick-last_loop;last_loop=tick;shift_reap(&shift_sound);
  if(hud_mode&&fuel_reset_requested){
   fuel_reset_requested=0;
   uint64_t at=tick-start;
   if(!persistence||!trip_current(&trip,at)||!hud.have_speed||hud.raw_speed!=0||!recent(at,hud.speed_ms,150)){
    fprintf(stderr,"STATE FUEL RESET REFUSED\n");
   }else{
    hud_advance(&hud,at);
    hud_model candidate=hud;
    hud_reset_fuel(&candidate);
    if(state_save(&candidate,HUD_STATE,saved))fprintf(stderr,"STATE FUEL RESET SAVE FAILED\n");
    else{hud=candidate;last_range=-1;range_stamp=0;last_save=tick;fprintf(stderr,"STATE FUEL RESET OK\n");}
   }
  }
  if(hud_mode){
   uint64_t now=tick-start;unsigned confirmed=gear_update(&gear,now);
   if(confirmed){pending_gear=confirmed;pending_since=now;}
   if(pending_gear&&(now-pending_since>2500||gear_eval(&gear,now)!=pending_gear))pending_gear=0;
   int speed_index=speed_next(&speed_sound,now);
   if(speed_index>=0&&!shift_sound.child&&!stopped){
    if(audio_spawn(&shift_sound,speed_assets[speed_index%6]))speed_pop(&speed_sound,speed_index);
   }
   if(pending_gear&&!shift_sound.child&&!stopped){
    static const char *assets[]={"","gear-1","gear-2","gear-3","gear-4","gear-5","gear-r"};
    if(audio_spawn(&shift_sound,assets[pending_gear]))pending_gear=0;
   }
  }
  if(hud_mode&&tick-last_hud>=100){
   char snap[160];uint64_t at=tick-start;hud_advance(&hud,at);
    if(hud.range_valid&&hud.tank_age<=30){last_range=hclamp(hud.range,0,999);range_stamp=at;}
    /* Display-only grace; do not mark arithmetic qualified or retain stale tank data. */
    int saved_valid=hud.range_valid,saved_range=hud.range,saved_age=hud.tank_age;
    if(!hud.range_valid&&last_range>=0&&recent(at,range_stamp,1500)&&hud_fresh(hud.have_fuel,hud.fuel_ms,at)){
     hud.range_valid=1;hud.range=last_range;hud.tank_age=0;
    }
    int len=hud_format(&hud,at,snap,sizeof snap);
    hud.range_valid=saved_valid;hud.range=saved_range;hud.tank_age=saved_age;
   if(len>0&&len<(int)sizeof snap){ssize_t w=write(STDERR_FILENO,snap,(size_t)len);if(w!=len)pipe_drops++;if(w<0&&errno==EPIPE)stopped=1;}
   char gl[112];uint64_t now=tick-start;
   int rpm_value=rpm_display(&tachometer,now);
   unsigned gear_value=gear_eval(&gear,now)==gear.current?gear.current:0;
   int qualified=trip.ig_seen&&trip.ig==1&&recent(now,trip.ig_ms,1500);
   int gn=snprintf(gl,sizeof gl,"CLUSTER %u %d %lld %lld %d\n",gear_value,rpm_value,
      qualified?(long long)(trip.counts/800):-1LL,qualified?(long long)(trip.moving_ms/60000):-1LL,trip.uncertain);
   if(gn>0&&(size_t)gn<sizeof gl&&write(STDERR_FILENO,gl,(size_t)gn)!=gn)pipe_drops++;
   int am,ar,ac,aw;awd_snapshot(&awd,now,&am,&ar,&ac,&aw);
   char al[80];int an=snprintf(al,sizeof al,"AWD %d %d %d %d\nTORQUE %u\n",am,ar,ac,aw,torque_split_percent(&awd.split));
   if(an>0&&(size_t)an<sizeof al){ssize_t w=write(STDERR_FILENO,al,(size_t)an);if(w!=an)pipe_drops++;if(w<0&&errno==EPIPE)stopped=1;}
   last_hud=tick;
  }
  if(tick-last_progress>=500){
   unsigned unique=0;for(unsigned i=0;i<2048;i++)if(d.ids[i])unique++;
   char stats[192];int len=snprintf(stats,sizeof stats,"PROGRESS %llu %llu %llu %u %llu %u %u %u %u\n",
    (unsigned long long)d.good,(unsigned long long)d.bad,(unsigned long long)d.overflow,unique,
    (unsigned long long)((d.good-prev_good)*1000/(tick-last_progress)),d.ids[0x124],d.ids[0x314],d.ids[0x1e9],d.ids[0x1ef]);
   if(len>0&&len<(int)sizeof stats){ssize_t w=write(STDERR_FILENO,stats,(size_t)len);if(w<0&&errno==EPIPE)stopped=1;}
   if(hud_mode)fprintf(stderr,"ROADTEST loop_max_ms=%llu bridged_counts=%llu rejected=%llu reset_frames=%llu pipe_drops=%llu audio_max_ms=%llu audio_errors=%llu\n",(unsigned long long)max_loop_gap,(unsigned long long)trip.bridged,(unsigned long long)trip.discarded,(unsigned long long)trip.qualified_resets,(unsigned long long)pipe_drops,(unsigned long long)audio_max_ms,(unsigned long long)audio_errors);
   last_progress=tick;prev_good=d.good;
  }
  if(hud_mode&&trip_persistence&&trip.ig_seen&&trip.ig!=last_saved_ig){
   last_saved_ig=trip.ig;
   if(trip_save(&trip,TRIP_STATE,trip_saved))fprintf(stderr,"TRIP STATE SAVE FAILED\n");
  }
  if(hud_mode&&tick-last_save>=60000){
   if(persistence&&state_save(&hud,HUD_STATE,saved))fprintf(stderr,"STATE SAVE FAILED\n");
   if(trip_persistence&&trip_save(&trip,TRIP_STATE,trip_saved))fprintf(stderr,"TRIP STATE SAVE FAILED\n");
   last_save=tick;
  }
 }
 fprintf(stderr,"SUMMARY valid=%llu invalid=%llu overflow=%llu bytes=%llu trailing=%u\n",(unsigned long long)d.good,(unsigned long long)d.bad,(unsigned long long)d.overflow,(unsigned long long)d.bytes,d.used);
 fprintf(stderr,"ID 124 count=%u\nID 314 count=%u\nID 1E9 count=%u\nID 1EF count=%u\n",d.ids[0x124],d.ids[0x314],d.ids[0x1e9],d.ids[0x1ef]);
 if(!rc)rc=d.bad||d.used||d.overflow?7:d.good?0:2;
done:
 if(reset_needed){if(mode(fd,iface,0,0)){fprintf(stderr,"WARNING reset failed: unplug adapter to stop session\n");rc=8;}else fprintf(stderr,"Adapter reset OK\n");}
 if(ioctl(fd,USBDEVFS_RELEASEINTERFACE,&iface)<0){perror("release");if(!rc)rc=8;}
 close(fd);
 audio_stop();
 if(hud_mode&&reset_needed&&persistence&&state_save(&hud,HUD_STATE,saved))fprintf(stderr,"STATE SAVE FAILED\n");
 if(hud_mode&&reset_needed&&trip_persistence&&trip_save(&trip,TRIP_STATE,trip_saved))fprintf(stderr,"TRIP STATE SAVE FAILED\n");
 if(hud_mode&&reset_needed)roadtest_receipt(&d,rc);
 fprintf(stderr,"RESULT exit=%d\n",rc);return rc;
}


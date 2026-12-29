#pragma once
// Standalone bounded USB receiver child, no shell commands or CAN TX.
#include <spawn.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
extern char **environ;
#if defined(__arm__) && defined(SLDA_LEGACY_WAYLAND)
extern "C" int usb_scan(const char*,const char*,...) asm("__isoc99_sscanf");
#else
#define usb_scan sscanf
#endif
struct UsbCanUi {
 const char* binary="/run/canly-public-usb-dash/slda_gsusb_rx_dash";
 pid_t pid=0;
 int logfd=-1;
 bool probed=false,rx=false,stopping=false,reset_ok=false,hud=false,fuel_reset_supported=false;
 int dash_speed=-1,dash_ect=-999,dash_fuel=-1,dash_up=0,dash_down=0,dash_inst=-1,dash_avg=-1,dash_range=-1,dash_bins=0;
 uint64_t last_hud=0,last_cluster=0,last_awd=0;
 int awd_mode=-1,awd_ratio=-1,awd_current=-1,awd_warning=-1;
 unsigned rear_torque_percent=0;
 int dash_gear=0,dash_rpm=-1,trip_uncertain=0;
 long long dash_trip=-1,dash_minutes=-1;
 bool stage(){
  if(access(binary,X_OK)==0)return true;
  int in=open("/var/opt/bosch/dynamic/canly-public/usb-hud-receiver",O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
  if(in<0)return false;
  // /run is executable; store is noexec. Copy bounded trusted helper.
  if(mkdir("/run/canly-public-usb-dash",0700)&&errno!=EEXIST){close(in);return false;}
  char tmp[]="/run/canly-public-usb-dash/receiver-XXXXXX";
  int out=mkstemp(tmp);bool ok=out>=0;char b[16384];ssize_t n;size_t total=0;
  while(ok&&(n=read(in,b,sizeof b))>0){
   total+=size_t(n);if(total>2*1024*1024){ok=false;break;}
   ssize_t done=0;while(done<n){ssize_t w=write(out,b+done,n-done);if(w<=0){ok=false;break;}done+=w;}
  }
  if(ok&&(n<0||!total))ok=false;
  if(out>=0){if(fchmod(out,0700))ok=false;close(out);}
  close(in);
  if(ok)ok=rename(tmp,binary)==0;
  if(!ok)unlink(tmp);
  return ok;
 }
 unsigned long long good=0,bad=0,overflow=0,rate=0;
 unsigned unique=0,rpm=0,speed=0,abs=0,esp=0;
 unsigned clock=0,features=0;
 char status[90]="CONNECT RP2350 - PROBE FIRST";
 char line[512]{};
 bool dirty=false,was_fresh=false;
 char state_status[40]="FUEL STATE NOT LOADED";
 unsigned used=0;
 uint64_t last_tick=0,began=0;
 int result=-1;
 void msg(const char* s){if(strcmp(status,s)){snprintf(status,sizeof(status),"%s",s);dirty=true;}}
 void parse(const char* s){
  if(!strcmp(s,"CAPABILITY PASSIVE_FUEL_RESET_V1")){fuel_reset_supported=true;dirty=true;return;}
  if(!strncmp(s,"TORQUE ",7)){
   unsigned rear;int n=0;
   if(usb_scan(s,"TORQUE %u %n",&rear,&n)==1&&n>0&&!s[n]&&rear<=100u){
    if(rear!=rear_torque_percent)dirty=true;
    rear_torque_percent=rear;
   }
   return;
  }
  if(!strncmp(s,"AWD ",4)){
   int am,ar,ac,aw,n=0;
   if(usb_scan(s,"AWD %d %d %d %d %n",&am,&ar,&ac,&aw,&n)!=4||n<=0||s[n])return;
   if(am< -1||am>3||ar< -1||ar>255||ac< -1||ac>5100||aw< -1||aw>31)return;
   if((am<0)!=(ac<0)||(am<0)!=(aw<0))return;
   if(am!=awd_mode||ar!=awd_ratio||ac!=awd_current||aw!=awd_warning||!last_awd)dirty=true;
   awd_mode=am;awd_ratio=ar;awd_current=ac;awd_warning=aw;last_awd=last_tick;return;
  }
  int v[9],g,r,q;long long distance,minutes;
  if(usb_scan(s,"CLUSTER %d %d %lld %lld %d",&g,&r,&distance,&minutes,&q)==5){
   if(g<0||g>6||r< -1||r>16384||distance< -1||distance>10000000||minutes< -1||minutes>60000||q<0||q>1)return;
   if(g!=dash_gear||r!=dash_rpm||distance!=dash_trip||minutes!=dash_minutes||q!=trip_uncertain)dirty=true;
   dash_gear=g;dash_rpm=r;dash_trip=distance;dash_minutes=minutes;trip_uncertain=q;last_cluster=last_tick;return;
  }
  if(!strncmp(s,"TRIP STATE ",11)){trip_uncertain=1;dirty=true;return;}
  if(usb_scan(s,"HUD %d %d %d %d %d %d %d %d %d",v,v+1,v+2,v+3,v+4,v+5,v+6,v+7,v+8)==9){
   int* dst[]={&dash_speed,&dash_ect,&dash_fuel,&dash_up,&dash_down,&dash_inst,&dash_avg,&dash_range,&dash_bins};
   for(int i=0;i<9;i++)if(*dst[i]!=v[i]){*dst[i]=v[i];dirty=true;}
   last_hud=last_tick;return;
  }
  if(!strncmp(s,"STATE ",6)){snprintf(state_status,sizeof state_status,"%s",s);dirty=true;return;}
  if(usb_scan(s,"PROGRESS %llu %llu %llu %u %llu %u %u %u %u",&good,&bad,&overflow,&unique,&rate,&rpm,&speed,&abs,&esp)==9){dirty=true;return;}
  if(usb_scan(s,"features=0x%x clock=%u",&features,&clock)==2)return;
  if(!strncmp(s,"PROBE PASS",10)){msg("PROBE PASS");return;}
  if(!strncmp(s,"START:",6)){msg("RECEIVING - LISTEN ONLY");return;}
  if(!strncmp(s,"Adapter reset OK",16)){reset_ok=true;return;}
  if(!strncmp(s,"SUMMARY",7)){
   unsigned long long bytes;unsigned trailing;
   if(usb_scan(s,"SUMMARY valid=%llu invalid=%llu overflow=%llu bytes=%llu trailing=%u",&good,&bad,&overflow,&bytes,&trailing)==5)rate=0;
   return;
  }
  unsigned id,count;
  if(usb_scan(s,"ID %x count=%u",&id,&count)==2){
   if(id==0x124)rpm=count;
   if(id==0x314)speed=count;
   if(id==0x1e9)abs=count;
   if(id==0x1ef)esp=count;
   return;
  }
  if(!strncmp(s,"Expected ",9)||!strncmp(s,"REFUSED",7)||!strncmp(s,"WARNING",7)||!strncmp(s,"USB control",11)||!strncmp(s,"open usbfs",10)||!strncmp(s,"claim",5))msg(s);
 }
 void drain(){
  if(logfd<0)return;
  char b[4096];ssize_t n;
  for(int k=0;k<16&&(n=read(logfd,b,sizeof b))>0;k++){
   for(ssize_t i=0;i<n;i++){
    if(b[i]=='\n'){line[used]=0;parse(line);used=0;}
    else if(used+1<sizeof line)line[used++]=b[i];
   }
  }
 }
 bool start(bool capture,uint64_t now,bool dashboard=false){
  if(pid)return false;
  if(capture&&!probed&&!dashboard){msg("RUN PROBE FIRST");return false;}
  if(!stage()){msg("RECEIVER NOT STAGED");return false;}
  if(!capture)probed=false;
  int p[2];
  if(pipe(p)){msg("CANNOT CREATE STATUS PIPE");return false;}
  bool ok=true;
  for(int i=0;i<2;i++)if(fcntl(p[i],F_SETFD,FD_CLOEXEC)<0||fcntl(p[i],F_SETFL,O_NONBLOCK)<0)ok=false;
  if(!ok){close(p[0]);close(p[1]);msg("PIPE SETUP FAILED");return false;}
  logfd=p[0];dirty=true;was_fresh=false;fuel_reset_supported=false;
  snprintf(state_status,sizeof state_status,"FUEL STATE NOT LOADED");
  used=0;good=bad=overflow=rate=0;last_cluster=0;last_awd=0;awd_mode=awd_ratio=awd_current=awd_warning=-1;rear_torque_percent=0;dash_gear=trip_uncertain=0;dash_rpm=-1;dash_trip=dash_minutes=-1;
  dash_speed=dash_fuel=dash_inst=dash_avg=dash_range=-1;dash_ect=-999;dash_up=dash_down=dash_bins=0;last_hud=0;unique=rpm=speed=abs=esp=0;reset_ok=false;result=-1;
  if(!capture)clock=features=0;
  char prog[]="/run/canly-public-usb-dash/slda_gsusb_rx_dash",probe[]="--probe",receive[]="--rx",seconds[]="20",dash[]="--hud";
  char* argv[]={prog,dashboard?dash:capture?receive:probe,dashboard?nullptr:capture?seconds:nullptr,nullptr};
  posix_spawn_file_actions_t a;
  int r=posix_spawn_file_actions_init(&a);
  if(!r){
   r=posix_spawn_file_actions_addopen(&a,1,"/dev/null",O_WRONLY,0);
   if(!r)r=posix_spawn_file_actions_adddup2(&a,p[1],2);
   if(!r)r=posix_spawn_file_actions_addclose(&a,p[0]);
   if(!r)r=posix_spawn_file_actions_addclose(&a,p[1]);
   if(!r)r=posix_spawn(&pid,prog,&a,nullptr,argv,environ);
   posix_spawn_file_actions_destroy(&a);
  }
  close(p[1]);
  if(r){pid=0;close(logfd);logfd=-1;msg("RECEIVER LAUNCH FAILED");return false;}
  began=now;last_tick=0;rx=capture;hud=dashboard;stopping=false;msg(capture?"STARTING LISTEN ONLY":"PROBING USB ADAPTER");
  return true;
 }
 bool reset_fuel(uint64_t now){
  if(!fuel_reset_supported||!pid||!hud||stopping||!last_hud||now<last_hud||now-last_hud>=500||dash_speed!=0){
   snprintf(state_status,sizeof state_status,"STATE FUEL RESET REFUSED");dirty=true;return false;
  }
  if(kill(pid,SIGUSR1)){snprintf(state_status,sizeof state_status,"STATE FUEL RESET FAILED");dirty=true;return false;}
  snprintf(state_status,sizeof state_status,"STATE FUEL RESET PENDING");dirty=true;return true;
 }
 void stop(){if(pid&&!stopping){kill(pid,SIGTERM);stopping=true;msg("STOPPING - RESET PENDING");}}
 bool tick(uint64_t now){
  if(!pid||now-last_tick<(hud?50u:250u))return false;
  last_tick=now;drain();
  int st=0;pid_t p=waitpid(pid,&st,WNOHANG);
  if(p==0){
   bool fresh=last_hud&&now-last_hud<1500;
   if(last_cluster&&now-last_cluster>=1500){last_cluster=0;dash_gear=0;dash_rpm=-1;dash_trip=dash_minutes=-1;dirty=true;}
   if(last_awd&&(now<last_awd||now-last_awd>=1500)){last_awd=0;awd_mode=awd_ratio=awd_current=awd_warning=-1;dirty=true;}
   bool changed=dirty||fresh!=was_fresh;was_fresh=fresh;dirty=false;return changed;
  }
  if(p<0&&errno==EINTR)return true;
  drain();if(logfd>=0)close(logfd);logfd=-1;pid=0;
  result=p>0&&WIFEXITED(st)?WEXITSTATUS(st):-1;
  if(!rx){probed=result==0;if(probed)msg("PROBE PASS - READY");else if(result==3)msg("ADAPTER NOT FOUND / INTERFACE");else if(result==4)msg("USB ACCESS / CLAIM FAILED");else msg("PROBE FAILED");}
  else{
   if(result==0)msg(stopping?"STOPPED - RESET OK":"CAPTURE PASS - RESET OK");
   else if(result==2)msg("NO VALID FRAMES - RESET OK");
   else if(result==3)msg("ADAPTER NOT FOUND / INTERFACE");
   else if(result==7)msg("RX ERRORS / OVERFLOW");
   else if(result==8||!reset_ok)msg("RESET NOT CONFIRMED - UNPLUG");
   else msg("CAPTURE FAILED");
   if(result!=0&&result!=2&&result!=7)probed=false;
  }
  stopping=false;return true;
 }
};


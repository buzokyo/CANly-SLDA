#pragma once
// One private Navit producer, no Wayland/ILM or ScreenBroker in the child.
#include "navit_gpu_bridge.h"
#include "navit_gpu_notify.h"
#include "inc_nmea_epoch.h"
#include <spawn.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <dirent.h>
#include <signal.h>
#include <cerrno>
#include <algorithm>
extern char** environ;
#include "canly_stat.h"
#include "oem_dr_v5.h"
struct CanlyNavitSession {
 static constexpr int X=0,Y=0,W=800,H=480,TOOLBAR_H=48;
 const char* root="/run/canly-public-nav-runtime";
 char dir[64]{},frame[128]{},input[128]{},nmea[128]{};
 uint64_t sent_epoch=0;
 bool gnss_active=false;
 oem_dr_v5::Observer dr_observer;
 oem_dr_v5::Selector<IncNmeaEpoch> position_selector;
 unsigned published_source=0;
 bool dr_selected=false;
 NavitGpuBridge gpu;
 NavitGpuNotify notify;
 pid_t pid=0;
 bool want=false,want3d=false,mode3d=false,ready=false,failed=false,stopping=false;
 uint64_t began=0,stop_at=0,last_read=0;
 int touch_id=-1,last_x=0,last_y=0;
 bool available() const {
  char p[256];int n=snprintf(p,sizeof(p),"%s/canly-engine.sh",root);
  return n>0&&n<int(sizeof(p))&&access(p,R_OK)==0;
 }
 static bool hit(int x,int y){return x>=X&&x<X+W&&y>=TOOLBAR_H&&y<Y+H;}
 static int mapx(int x){return (std::max(X,std::min(X+W-1,x))-X)*799/(W-1);}
 static int mapy(int y){return (std::max(Y,std::min(Y+H-1,y))-Y)*479/(H-1);}
 bool send(const char* cmd,int x,int y){
  if(!pid||!input[0])return false;
  int fd=open(input,O_WRONLY|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW);
  if(fd<0)return false;
  CanlyStat st{};char msg[48];int n=snprintf(msg,sizeof(msg),"%s %d %d\n",cmd,x,y);
  bool ok=canly_fstat(fd,&st)==0&&S_ISFIFO(st.st_mode)&&n>0&&n<int(sizeof(msg))&&write(fd,msg,n)==n;
  close(fd);return ok;
 }
 bool down(int id,int x,int y){
  if(!ready||stopping||touch_id>=0||!hit(x,y))return false;
  last_x=mapx(x);last_y=mapy(y);
  if(!send("down",last_x,last_y))return false;
  touch_id=id;return true;
 }
 void move(int id,int x,int y){
  if(touch_id!=id||id<0)return;
  int nx=mapx(x),ny=mapy(y);if(nx==last_x&&ny==last_y)return;
  if(send("move",nx,ny)){last_x=nx;last_y=ny;}
 }
 void up(int id){if(id<0||id!=touch_id)return;send("up",last_x,last_y);touch_id=-1;}
 void cancel(){if(touch_id>=0)up(touch_id);}
 // Only remove files beneath our mkdtemp-owned directory. No symlink traversal.
 static void clear_dir(const char* path,unsigned depth=0){
  if(depth>4)return;
  DIR* d=opendir(path);if(!d)return;
  while(auto* e=readdir(d)){
   if(!strcmp(e->d_name,".")||!strcmp(e->d_name,".."))continue;
   char p[512];int n=snprintf(p,sizeof(p),"%s/%s",path,e->d_name);
   if(n<=0||n>=int(sizeof(p)))continue;
   CanlyStat st{};if(canly_lstat(p,&st)!=0)continue;
   if(S_ISDIR(st.st_mode)){clear_dir(p,depth+1);rmdir(p);}else unlink(p);
  }
  closedir(d);
 }
 bool position(const IncNmeaEpoch& e,uint64_t now){
  bool fresh=e.len&&now>=e.observed_ms&&now-e.observed_ms<=3000;
  bool active=false;
  if(pid&&!stopping&&fresh){
   if(e.serial!=sent_epoch){
    int fd=open(nmea,O_WRONLY|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW);
    if(fd>=0){
     CanlyStat st{};
     if(canly_fstat(fd,&st)==0&&S_ISFIFO(st.st_mode)&&write(fd,e.bytes,e.len)==int(e.len))sent_epoch=e.serial;
     close(fd);
    }
   }
   active=e.active&&sent_epoch==e.serial;
  }
  bool changed=active!=gnss_active;gnss_active=active;return changed;
 }
 bool position_from_sources(const IncNmeaEpoch& gnss,const oem_dr_v5::Fix& dr,uint64_t now,int64_t wall,bool use_dr){
  bool mode_changed=dr_selected!=use_dr;
  dr_selected=use_dr;
  const auto& selected=position_selector.select(gnss,dr,now,wall,use_dr);
  bool changed=position(selected,now)||mode_changed;
  unsigned source=gnss_active?position_selector.source:0;
  if(source!=published_source){
   fprintf(stderr,"NAVIT position source %u->%u qualified=%u epoch=%u tick=%u wall_age_s=%lld observation_age_ms=%lld selected=%u sent=%llu\n",published_source,source,unsigned(dr.qualified),unsigned(dr.epoch),unsigned(dr.tick),static_cast<long long>(wall-int64_t(dr.epoch)),dr.observed&&now>=dr.observed?static_cast<long long>(now-dr.observed):-1LL,position_selector.source,static_cast<unsigned long long>(sent_epoch));
   published_source=source;changed=true;
  }
  return changed;
 }
 bool position_selected(const IncNmeaEpoch& gnss,uint64_t now,bool use_dr){
  bool enable=pid&&!stopping&&use_dr;
  if(enable)dr_observer.begin();else if(dr_observer.started)dr_observer.end();
  const auto dr=enable?dr_observer.get():oem_dr_v5::Fix{};
  // Sample the clock after obtaining the producer snapshot.
  const uint64_t sampled=oem_dr_v5::mono();
  return position_from_sources(gnss,dr,sampled?sampled:now,time(nullptr),use_dr);
 }
 const char* position_label() const {
  return dr_selected?(published_source==2?"NAVIT - OEM DR (TEST)":"NAVIT - OEM DR UNAVAILABLE"):
                     (published_source==1?"NAVIT - NMEA ACTIVE":"NAVIT - NMEA UNAVAILABLE");
 }
 void release(){
  dr_observer.end();position_selector={};published_source=0;
  cancel();notify.stop();gpu.cleanup();ready=false;
  if(dir[0]){clear_dir(dir);rmdir(dir);}
  dir[0]=frame[0]=input[0]=nmea[0]=0;sent_epoch=0;gnss_active=false;pid=0;stopping=false;last_read=0;
 }
 bool start(uint64_t now){
  if(!available())return false;
  strcpy(dir,"/dev/shm/canly-navit-XXXXXX");
  if(!mkdtemp(dir)){dir[0]=0;return false;}
  snprintf(frame,sizeof(frame),"%s/frame.gpu",dir);
  snprintf(input,sizeof(input),"%s/input",dir);
  snprintf(nmea,sizeof(nmea),"%s/nmea",dir);
  char script[256],log[128];
  snprintf(script,sizeof(script),"%s/canly-engine.sh",root);
  snprintf(log,sizeof(log),"%s/engine.log",dir);
  gpu.path=frame;notify.start(frame);
  char shell[]="/bin/sh",m2[]="2d",m3[]="3d";
  char* argv[]={shell,script,dir,want3d?m3:m2,nullptr};
  posix_spawn_file_actions_t a;
  int r=posix_spawn_file_actions_init(&a);
  if(r){release();return false;}
  r=posix_spawn_file_actions_addopen(&a,1,log,O_WRONLY|O_CREAT|O_TRUNC,0600);
  if(!r)r=posix_spawn_file_actions_adddup2(&a,1,2);
  if(!r)r=posix_spawn(&pid,shell,&a,nullptr,argv,environ);
  posix_spawn_file_actions_destroy(&a);
  if(r){fprintf(stderr,"NAVIT engine spawn error=%d\n",r);pid=0;release();return false;}
  mode3d=want3d;began=now;last_read=0;
  fprintf(stderr,"NAVIT engine pid=%d mode=%s path=%s\n",int(pid),mode3d?"3d":"2d",dir);
  return true;
 }
 void request(bool on,bool three){
  if(on!=want||three!=want3d){failed=false;want=on;want3d=three;cancel();}
 }
 void stop_async(uint64_t now){
  if(!pid||stopping)return;
  cancel();kill(pid,SIGTERM);stopping=true;stop_at=now;ready=false;
 }
 bool tick(uint64_t now,void* lib,bool event){
  bool redraw=false;
  if(pid){
   int status=0;pid_t r=waitpid(pid,&status,WNOHANG);
   if(r==pid||(r<0&&errno==ECHILD)){
    fprintf(stderr,"NAVIT engine exit status=%d expected=%u\n",status,unsigned(stopping));
    if(!stopping&&want)failed=true;
    pid=0;release();redraw=true;
   }
  }
  if(pid&&(stopping||!want||mode3d!=want3d||failed)){
   stop_async(now);
   if(now-stop_at>=2000)kill(pid,SIGKILL);
   return redraw;
  }
  if(!pid&&want&&!failed){
   if(!start(now))failed=true;
   return true;
  }
  if(pid&&!ready&&now-began>15000){failed=true;stop_async(now);return true;}
  if(pid&&(event||((!ready||notify.fd<0)&&now-last_read>=250))){
   last_read=now;
   if(gpu.refresh()){
    if(!ready){
     if(!gpu.setup(lib,H)){failed=true;stop_async(now);return true;}
     ready=true;fprintf(stderr,"NAVIT shared EGL context ready mode=%s vertices=%zu\n",mode3d?"3d":"2d",gpu.count);
    }
    redraw=true;
   }
  }
  return redraw;
 }
 void shutdown(){
  cancel();
  if(pid){
   kill(pid,SIGTERM);
   for(int i=0;i<30;++i){pid_t r=waitpid(pid,nullptr,WNOHANG);if(r==pid||(r<0&&errno==ECHILD)){pid=0;break;}usleep(10000);}
   if(pid){kill(pid,SIGKILL);while(waitpid(pid,nullptr,0)<0&&errno==EINTR){}pid=0;}
  }
  release();
 }
};


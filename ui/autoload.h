#pragma once
#include "ui_navigation.h"
#include "canly_stat.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>

struct DashSetting {
 const char* path="/var/opt/bosch/dynamic/canly-public/autoload-dash";
 bool enabled=false,failed=false;

 void load(){
  enabled=false;
  int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
  if(fd<0)return;
  CanlyStat st{};
  char bytes[4];
  enabled=canly_fstat(fd,&st)==0&&S_ISREG(st.st_mode)&&st.st_size==3&&
          read(fd,bytes,sizeof bytes)==3&&!memcmp(bytes,"ON\n",3);
  close(fd);
 }
 bool toggle(){
  failed=true;
  char tmp[512];
  int n=snprintf(tmp,sizeof tmp,"%s.XXXXXX",path);
  if(n<0||size_t(n)>=sizeof tmp)return false;
  int fd=mkstemp(tmp);
  if(fd<0)return false;
  const char* value=enabled?"OFF\n":"ON\n";
  bool ok=write(fd,value,strlen(value))==ssize_t(strlen(value))&&fsync(fd)==0;
  if(close(fd))ok=false;
  if(!ok||rename(tmp,path)){unlink(tmp);return false;}
  enabled=!enabled;failed=false;
  char* slash=strrchr(tmp,'/');
  if(slash)*slash=0;
  int dir=open(slash?tmp:".",O_RDONLY|O_DIRECTORY|O_CLOEXEC);
  if(dir>=0){if(fsync(dir))perror("autoload directory sync");close(dir);}
  return true;
 }
};

// Creating the marker also disarms later same-boot service starts when OFF.
struct DashBoot {
 enum Phase { Idle, Waiting, Activating, Confirming };
 Phase phase=Idle;
 uint64_t deadline=0;
 void begin(bool enabled,uint64_t now,const char* marker="/run/canly-public-autoload.once"){
  if(mkdir(marker,0700)==0&&enabled){phase=Waiting;deadline=now+60000;}
 }
 void cancel(){phase=Idle;}
 bool pending() const {return phase==Waiting||phase==Confirming;}
 bool claim(uint64_t now){
  if(phase!=Waiting||now>=deadline){cancel();return false;}
  phase=Activating;
  return true;
 }
 void presented(bool success,uint64_t now){
  if(phase!=Activating||!success){cancel();return;}
  phase=Confirming;deadline=now+3000;
 }
 template<class Start> void confirmed(uint64_t now,UiPage page,bool busy,Start start){
  bool launch=phase==Confirming&&now<deadline&&page==UiPage::Dash&&!busy;
  cancel(); // Consume before START, including failed stage/reset or missing adapter.
  if(launch)start();
 }
};

inline bool dash_manual_key(unsigned code){
 return code==102||code==158; // HOME, BACK; MUTE hold is handled separately
}

struct StableHmi {
 uint32_t previous=0;
 bool sample(uint32_t surface){
  bool ready=(surface==301||surface==53)&&surface==previous;
  previous=surface;
  return ready;
 }
};


#pragma once
#include "autoload.h"
#include <dlfcn.h>
#include <spawn.h>
#include <sys/wait.h>
#include <signal.h>
#include <cerrno>
extern char** environ;

// Same read-only factory ABI as ilm-state-observer.cpp. Isolate ILM connections
// and library-owned lists in a short-lived child. No registration or setters.
struct DashObserver {
 using Visibility=int(*)(uint32_t,uint32_t*);
 using Children=int(*)(uint32_t,uint32_t*,uint32_t**);
 Visibility layer,surface;
 Children children;
 uint32_t visible() const {
  uint32_t v=0,n=0,*ids=nullptr,found=0;
  if(layer(4000,&v)||v!=1||children(4000,&n,&ids)||!ids||n>128)return 0;
  for(uint32_t i=0;i<n;i++){
   if(surface(ids[i],&v)||v>1)return 0;
   if(v){if(found)return 0;found=ids[i];}
  }
  return found;
 }
 static int observe(uint32_t own){
  alarm(own?3:60);
  CanlyStat st{};
  while(canly_lstat("/tmp/wayland-0",&st)||!S_ISSOCK(st.st_mode))sleep(1);
  void* common=dlopen("libilmCommon.so",RTLD_NOW|RTLD_LOCAL);
  void* control=dlopen("libilmControl.so",RTLD_NOW|RTLD_LOCAL);
  void* client=dlopen("libilmClient.so",RTLD_NOW|RTLD_LOCAL);
  if(!common||!client||!control)return 1;
  using Init=int(*)();
  auto init=reinterpret_cast<Init>(dlsym(common,"ilm_init"));
  auto destroy=reinterpret_cast<Init>(dlsym(common,"ilm_destroy"));
  DashObserver api{
   reinterpret_cast<Visibility>(dlsym(control,"ilm_layerGetVisibility")),
   reinterpret_cast<Visibility>(dlsym(client,"ilm_surfaceGetVisibility")),
   reinterpret_cast<Children>(dlsym(control,"ilm_getSurfaceIDsOnLayer"))};
  if(!init||!destroy||!api.layer||!api.surface||!api.children)return 1;
  while(init()!=0)sleep(1);
  StableHmi hmi;
  for(;;){
   uint32_t id=api.visible();
   if(own?id==own:hmi.sample(id))break;
   usleep(own?100000:1000000);
  }
  return destroy()==0?0:1;
 }
};

struct DashProbe {
 pid_t pid=0;
 uint64_t next=0;
 bool launch(uint32_t own){
  char exe[]="/proc/self/exe",option[]="--observe-dash",id[16];
  snprintf(id,sizeof id,"%u",own);
  char* args[]={exe,option,id,nullptr};
  pid_t child=0;
  if(posix_spawn(&child,exe,nullptr,nullptr,args,environ))return false;
  pid=child;next=0;return true;
 }
 void stop(){
  if(pid>0){
   kill(pid,SIGKILL);
   while(waitpid(pid,nullptr,0)<0&&errno==EINTR){}
   pid=0;
  }
 }
 bool ready(DashBoot& boot,uint64_t now){
  if(!boot.pending()||now>=boot.deadline){boot.cancel();stop();return false;}
  if(now<next)return false;
  next=now+100;
  int status=0;
  pid_t rc=waitpid(pid,&status,WNOHANG);
  if(!rc||(rc<0&&errno==EINTR))return false;
  pid=0;
  if(rc>0&&WIFEXITED(status)&&WEXITSTATUS(status)==0)return true;
  boot.cancel();return false;
 }
 ~DashProbe(){stop();}
};


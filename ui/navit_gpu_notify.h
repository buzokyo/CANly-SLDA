#pragma once
/* Directory watch survives atomic frame-file replacement. No timer on idle. */
#include <sys/inotify.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
struct NavitGpuNotify {
 int fd=-1;
 char name[256]={};
 bool start(const char*path){
  if(!path||!*path)return false;
  const char*slash=strrchr(path,'/');const char*base=slash?slash+1:path;
  if(!*base||strlen(base)>=sizeof name)return false;
  char dir[4096];size_t n=slash?size_t(slash-path):0;
  if(n>=sizeof dir)return false;
  if(n){memcpy(dir,path,n);dir[n]=0;}else strcpy(dir,slash?"/":".");
  strcpy(name,base);
  fd=inotify_init1(IN_NONBLOCK|IN_CLOEXEC);if(fd<0)return false;
  if(inotify_add_watch(fd,dir,IN_MOVED_TO|IN_CLOSE_WRITE|IN_DELETE_SELF|IN_MOVE_SELF|IN_ONLYDIR)<0){stop();return false;}
  return true;
 }
 void stop(){if(fd>=0)close(fd);fd=-1;}
 bool drain(){
  if(fd<0)return false;
  alignas(inotify_event) char buf[4096];bool changed=false;
  for(;;){
   ssize_t n=read(fd,buf,sizeof buf);
   if(n<0){if(errno==EINTR)continue;if(errno!=EAGAIN){stop();return true;}break;}
   if(!n){stop();return true;}
   for(size_t i=0;i+sizeof(inotify_event)<=size_t(n);){
    const auto*e=reinterpret_cast<const inotify_event*>(buf+i);
    size_t k=sizeof(*e)+e->len;if(k>size_t(n)-i){stop();return true;}
    if(e->mask&(IN_IGNORED|IN_DELETE_SELF|IN_MOVE_SELF)){stop();return true;}
    if((e->mask&IN_Q_OVERFLOW)||(e->len&&memchr(e->name,0,e->len)&&!strcmp(e->name,name)))changed=true;
    i+=k;
   }
  }
  return changed;
 }
};


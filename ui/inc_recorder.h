#pragma once
// Passive two-interface SLDA PCAP recorder using the factory tcpdump executable.
// All files stay on the separately mounted writable dynamic eMMC partition.
// No INC application endpoint, injection, interface reconfiguration, or shell.
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <sys/statvfs.h>
#include <signal.h>
#include <unistd.h>
#include <errno.h>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <cstdint>
#include <cstdlib>

struct IncRecorder {
 static constexpr const char* root="/var/opt/bosch/dynamic";
 static constexpr const char* directory="/var/opt/bosch/dynamic/canly-public/captures";
 static constexpr uint64_t minimum_free=300ULL*1024*1024;
 static constexpr uint64_t maximum_session=200ULL*1024*1024;
 pid_t scc=-1,adr3=-1;
 bool active=false;
 uint64_t started_ms=0,stopped_ms=0,completed_bytes=0;
 char scc_path[256]{},adr3_path[256]{};
 char status[48]="READY";
};
static inline uint64_t inc_rec_now_ms(){
 timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);
 return uint64_t(t.tv_sec)*1000+uint64_t(t.tv_nsec)/1000000;
}
static inline void inc_rec_status(IncRecorder& r,const char* s){
 snprintf(r.status,sizeof(r.status),"%s",s);
}
// Parse procfs text without C23 fscanf (which requires GLIBC_2.38).
static inline bool inc_rec_mount_is_writable(){
 FILE* f=fopen("/proc/mounts","r");
 if(!f)return false;
 char line[1024];
 bool found=false;
 while(fgets(line,sizeof(line),f)){
  char* save=nullptr;
  char* dev=strtok_r(line," \t\n",&save);
  char* mount=strtok_r(nullptr," \t\n",&save);
  char* type=strtok_r(nullptr," \t\n",&save);
  char* opts=strtok_r(nullptr," \t\n",&save);
  if(!dev||!mount||!type||!opts||strcmp(mount,IncRecorder::root)!=0)continue;
  // Exact device name: do not mistake mmcblk1p60 for mmcblk1p6.
  found=strcmp(dev,"/dev/mmcblk1p6")==0&&strcmp(type,"ext4")==0&&
        opts[0]=='r'&&opts[1]=='w'&&(opts[2]==','||opts[2]==0);
  break;
 }
 fclose(f);return found;
}
static inline bool inc_rec_space_ok(){
 struct statvfs v{};
 return statvfs(IncRecorder::root,&v)==0 &&
  uint64_t(v.f_bavail)*uint64_t(v.f_frsize)>=IncRecorder::minimum_free;
}
// Avoid modern stat/lstat GLIBC_2.33 wrappers: use existing open/mkdir calls.
static inline bool inc_rec_mkdir(const char* p){
 if(mkdir(p,0750)!=0&&errno!=EEXIST)return false;
 int fd=open(p,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
 if(fd<0)return false;
 close(fd);return true;
}
static inline uint64_t inc_rec_file_bytes(const char* path){
 if(!path[0])return 0;
 int fd=open(path,O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
 if(fd<0)return 0;
 off_t end=lseek(fd,0,SEEK_END);
 close(fd);
 return end>0?uint64_t(end):0;
}
static inline uint64_t inc_rec_total_bytes(const IncRecorder& r){
 return inc_rec_file_bytes(r.scc_path)+inc_rec_file_bytes(r.adr3_path);
}
static inline const char* inc_rec_tcpdump(){
 const char* paths[]={"/usr/sbin/tcpdump","/usr/bin/tcpdump","/sbin/tcpdump","/bin/tcpdump"};
 for(const char* p:paths)if(access(p,X_OK)==0)return p;
 return nullptr;
}
static inline pid_t inc_rec_spawn(const char* binary,const char* iface,const char* path){
 pid_t p=fork();
 if(p!=0)return p;
 // Explicit argv: never invoke a shell; -p disables interface promiscuity.
 execl(binary,binary,"-i",iface,"-p","-s","0","-U","-w",path,(char*)nullptr);
 _exit(127);
}
static inline void inc_rec_stop_child(pid_t& pid){
 if(pid<=0)return;
 int status=0;
 pid_t w=waitpid(pid,&status,WNOHANG);
 if(w==0){
  kill(pid,SIGINT); // tcpdump writes and closes its pcap header/records
  for(int i=0;i<30;++i){
   w=waitpid(pid,&status,WNOHANG);
   if(w==pid||w<0)break;
   usleep(100000);
  }
  if(w==0){
   kill(pid,SIGTERM);
   for(int i=0;i<10;++i){
    w=waitpid(pid,&status,WNOHANG);
    if(w==pid||w<0)break;
    usleep(100000);
   }
  }
  if(w==0){kill(pid,SIGKILL);waitpid(pid,&status,0);}
 }
 pid=-1;
}
static inline void inc_rec_stop(IncRecorder& r,const char* why="STOPPED"){
 if(r.scc>0)inc_rec_stop_child(r.scc);
 if(r.adr3>0)inc_rec_stop_child(r.adr3);
 r.completed_bytes=inc_rec_total_bytes(r);
 if(r.active)r.stopped_ms=inc_rec_now_ms();
 r.active=false;
 inc_rec_status(r,why);
}
static inline bool inc_rec_start(IncRecorder& r){
 if(r.active)return true;
 if(!inc_rec_mount_is_writable()){inc_rec_status(r,"DYNAMIC NOT RW");return false;}
 if(!inc_rec_space_ok()){inc_rec_status(r,"LOW DISK SPACE");return false;}
 const char* tcp=inc_rec_tcpdump();
 if(!tcp){inc_rec_status(r,"TCPDUMP MISSING");return false;}
 if(!inc_rec_mkdir("/var/opt/bosch/dynamic/canly-public")||
    !inc_rec_mkdir(IncRecorder::directory)){
  inc_rec_status(r,"CAPTURE DIR ERROR");return false;
 }
 time_t seconds=time(nullptr);tm utc{};
 if(seconds<0||!gmtime_r(&seconds,&utc)){inc_rec_status(r,"UTC CLOCK ERROR");return false;}
 char stamp[32]{};
 if(!strftime(stamp,sizeof(stamp),"%Y%m%dT%H%M%SZ",&utc)){
  inc_rec_status(r,"UTC FORMAT ERROR");return false;
 }
 // Do not overwrite an earlier session when START is pressed twice in one second.
 for(int attempt=0;attempt<100;++attempt){
  char suffix[8]{};
  if(attempt)snprintf(suffix,sizeof(suffix),"-%02d",attempt);
  snprintf(r.scc_path,sizeof(r.scc_path),"%s/%s%s_inc-scc.pcap",IncRecorder::directory,stamp,suffix);
  snprintf(r.adr3_path,sizeof(r.adr3_path),"%s/%s%s_inc-adr3.pcap",IncRecorder::directory,stamp,suffix);
  if(access(r.scc_path,F_OK)!=0&&errno==ENOENT&&
     access(r.adr3_path,F_OK)!=0&&errno==ENOENT)break;
  if(attempt==99){inc_rec_status(r,"FILENAME CONFLICT");return false;}
 }
 r.scc=inc_rec_spawn(tcp,"inc-scc",r.scc_path);
 if(r.scc<=0){r.scc=-1;inc_rec_status(r,"SCC SPAWN FAILED");return false;}
 r.adr3=inc_rec_spawn(tcp,"inc-adr3",r.adr3_path);
 if(r.adr3<=0){r.adr3=-1;inc_rec_stop_child(r.scc);inc_rec_status(r,"ADR3 SPAWN FAILED");return false;}
 // Check immediate exec / packet-socket failures before showing RECORDING.
 usleep(250000);
 int status=0;
 pid_t a=waitpid(r.scc,&status,WNOHANG),b=waitpid(r.adr3,&status,WNOHANG);
 if(a!=0||b!=0){
  if(a!=0)r.scc=-1;
  if(b!=0)r.adr3=-1;
  inc_rec_stop(r,"CAPTURE START ERROR");return false;
 }
 r.started_ms=inc_rec_now_ms();r.stopped_ms=0;r.completed_bytes=0;r.active=true;
 inc_rec_status(r,"RECORDING");
 return true;
}
static inline void inc_rec_tick(IncRecorder& r){
 if(!r.active)return;
 int status=0;
 pid_t a=waitpid(r.scc,&status,WNOHANG),b=waitpid(r.adr3,&status,WNOHANG);
 if(a!=0||b!=0){
  if(a!=0)r.scc=-1;
  if(b!=0)r.adr3=-1;
  inc_rec_stop(r,"CAPTURE EXITED");return;
 }
 if(inc_rec_total_bytes(r)>=IncRecorder::maximum_session){
  inc_rec_stop(r,"200MB SESSION LIMIT");
 }else if(!inc_rec_mount_is_writable()||!inc_rec_space_ok()){
  inc_rec_stop(r,"STORAGE UNAVAILABLE");
 }
}


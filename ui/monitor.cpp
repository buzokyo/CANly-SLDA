// Passive steering-button monitor. Does not grab, inject or consume OEM input.
#include "key_logic.h"
#include <linux/input.h>
#include <sys/ioctl.h>
#include <poll.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <time.h>
#include <errno.h>
#include <cstdio>
#include <cstring>
#include <string>
static volatile sig_atomic_t running=1;
static void stop(int){running=0;}
static uint64_t now(){timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);return uint64_t(t.tv_sec)*1000+t.tv_nsec/1000000;}
static int device(){
 DIR* d=opendir("/dev/input");if(!d)return -1;
 int result=-1; dirent* e=nullptr;
 while((e=readdir(d))) {
  if(strncmp(e->d_name,"event",5))continue;
  std::string path=std::string("/dev/input/")+e->d_name;
  int fd=open(path.c_str(),O_RDONLY|O_NONBLOCK|O_CLOEXEC);if(fd<0)continue;
  char name[256]{};input_id id{};
  if(ioctl(fd,EVIOCGNAME(sizeof(name)),name)>=0&&ioctl(fd,EVIOCGID,&id)>=0
      &&strcmp(name,"input_scc")==0&&id.version==0) {
    fprintf(stderr,"Steering input: %s\n",path.c_str());result=fd;break;
  }
  close(fd);
 }
 closedir(d);return result;
}
int main(int argc,char** argv){
 KeyState state{};
 if(argc==3&&!strcmp(argv[1],"--replay")){
  FILE* in=fopen(argv[2],"r");if(!in){perror(argv[2]);return 2;}
  unsigned long long ms;unsigned code;int value;uint64_t last=0;
  while(fscanf(in,"%llu %u %d",&ms,&code,&value)==3){
   if(ms<last){fputs("Unsorted timestamps\n",stderr);fclose(in);return 2;}
   if(on_tick(state,ms))puts("ACTIVATE MODE HOLD (replay)");
   on_key(state,code,value,ms);
   printf("%llu %s %u %s\n",ms,key_name(code),code,value_name(value));last=ms;
  }
  fclose(in);return 0;
 }
 if(argc!=1){fprintf(stderr,"Usage: %s [--replay FILE]\n",argv[0]);return 2;}
 signal(SIGINT,stop);signal(SIGTERM,stop);
 int fd=device();if(fd<0){fputs("No readable steering input_scc v0\n",stderr);return 3;}
 puts("Read-only steering monitor. Hold MODE 1.5s. Ctrl-C exits.");fflush(stdout);
 while(running){
  pollfd p{fd,POLLIN,0};int r=poll(&p,1,40);
  if(r<0){if(errno==EINTR)continue;perror("poll");break;}
  if(p.revents&(POLLERR|POLLHUP|POLLNVAL))break;
  if(p.revents&POLLIN){
   input_event e{};ssize_t n;
   while((n=read(fd,&e,sizeof(e)))==(ssize_t)sizeof(e)){
    if(e.type!=EV_KEY)continue;
    on_key(state,e.code,e.value,now());
    printf("%s %u %s\n",key_name(e.code),e.code,value_name(e.value));fflush(stdout);
   }
   if(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK){perror("read");break;}
  }
  if(on_tick(state,now())){puts("ACTIVATE MODE HOLD (monitor only)");fflush(stdout);}
 }
 close(fd);return 0;
}


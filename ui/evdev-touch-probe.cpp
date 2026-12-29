// Read-only SLDA Neonode zForce evdev touchscreen probe.
// Never EVIOCGRAB, never injects events or alters driver state.
#include <linux/input.h>
#include <sys/ioctl.h>
#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <errno.h>
#include <cstdio>
#include <cstdint>
static uint64_t monotonic_ms(){timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);return uint64_t(t.tv_sec)*1000+t.tv_nsec/1000000;}
static const char* absname(int c){
 switch(c){
 case ABS_X:return "ABS_X";case ABS_Y:return "ABS_Y";
 case ABS_MT_SLOT:return "MT_SLOT";
 case ABS_MT_POSITION_X:return "MT_POSITION_X";
 case ABS_MT_POSITION_Y:return "MT_POSITION_Y";
 case ABS_MT_TRACKING_ID:return "MT_TRACKING_ID";
 case ABS_MT_PRESSURE:return "MT_PRESSURE";
 default:return "ABS_OTHER";
 }
}
int main(){
 const char* path="/dev/input/event4";
 int fd=open(path,O_RDONLY|O_NONBLOCK|O_CLOEXEC);
 if(fd<0){perror("OPEN event4");return 2;}
 char name[256]{};
 if(ioctl(fd,EVIOCGNAME(sizeof(name)),name)<0){perror("EVIOCGNAME");close(fd);return 3;}
 fprintf(stderr,"TOUCH_PROBE input=%s name=%s duration=10s read-only\n",path,name);
 if(__builtin_strstr(name,"Neonode zForce")==nullptr){
  fputs("Refusing unknown event4 device (expected Neonode zForce)\n",stderr);close(fd);return 4;
 }
 for(int code=0;code<ABS_CNT;++code){
  input_absinfo axis{};
  if(ioctl(fd,EVIOCGABS(code),&axis)==0)
   fprintf(stderr,"AXIS %s code=%d min=%d max=%d value=%d fuzz=%d flat=%d resolution=%d\n",
    absname(code),code,axis.minimum,axis.maximum,axis.value,axis.fuzz,axis.flat,axis.resolution);
 }
 fputs("Touch or drag the SLDA panel now. No grabbing or writes.\n",stderr);
 uint64_t until=monotonic_ms()+10000;unsigned n=0;
 while(monotonic_ms()<until){
  pollfd p={fd,POLLIN,0};
  int timeout=int(until-monotonic_ms());if(timeout<0)timeout=0;if(timeout>200)timeout=200;
  int rc=poll(&p,1,timeout);
  if(rc<0){if(errno==EINTR)continue;perror("poll");break;}
  if(rc==0)continue;
  if(p.revents&(POLLERR|POLLHUP|POLLNVAL)){fputs("Input device disconnected\n",stderr);break;}
  input_event e{};
  while(read(fd,&e,sizeof(e))==sizeof(e)){
   if((e.type==EV_ABS||e.type==EV_KEY||e.type==EV_SYN)&&n<1200){
    if(e.type==EV_ABS)printf("ABS %s code=%u value=%d\n",absname(e.code),e.code,e.value);
    else if(e.type==EV_KEY)printf("KEY code=%u value=%d\n",e.code,e.value);
    else if(e.code==SYN_REPORT)puts("SYN REPORT");
    ++n;
   }
  }
  fflush(stdout);
 }
 fprintf(stderr,"TOUCH_PROBE complete sampled_events=%u\n",n);
 close(fd);return 0;
}


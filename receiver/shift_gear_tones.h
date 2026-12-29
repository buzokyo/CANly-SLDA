/* Nonblocking gear recommendation audio; only a fixed local asset. */
#ifndef SHIFT_AUDIO_H
#define SHIFT_AUDIO_H
#include <sys/wait.h>
#include <spawn.h>
#include <sys/socket.h>
extern char **environ;
typedef struct {unsigned state;uint64_t last,played;int have;pid_t child;} shift_audio;
static int shift_edge(shift_audio *s,unsigned v,uint64_t now){
 if(s->have&&(now<s->last||now-s->last>1000))s->state=0;
 s->last=now;s->have=1;
 unsigned old=s->state;s->state=v;
 if(v==0||v==3||v==old)return 0;
 if(s->played&&now-s->played<1500)return 0;
 return 1;
}
static int playback_spawn(shift_audio *s,const char *asset){
 if(s->child||stopped)return 0;
 #ifndef CANLY_AUDIO_TEST_SCRIPT
 const char *script="/var/opt/bosch/dynamic/canly-public/audio/play.sh";
 #else
 const char *script=CANLY_AUDIO_TEST_SCRIPT;
 #endif
 if(access(script,R_OK))return 0;
 char *argv[]={"sh",(char*)script,(char*)asset,NULL};
 posix_spawn_file_actions_t a;
 if(posix_spawn_file_actions_init(&a))return 0;
 int rc=posix_spawn_file_actions_addopen(&a,0,"/dev/null",O_RDONLY,0);
 if(!rc)rc=posix_spawn_file_actions_addopen(&a,1,"/dev/null",O_WRONLY,0);
 if(!rc)rc=posix_spawn_file_actions_addopen(&a,2,"/dev/null",O_WRONLY,0);
 if(!rc)rc=posix_spawn(&s->child,"/bin/sh",&a,NULL,argv,environ);
 posix_spawn_file_actions_destroy(&a);
 if(rc){s->child=0;return 0;}return 1;
}
/* One persistent worker, created before opening USB. The acquisition
 * process never starts or waits for an audio executable while receiving CAN. */
 static int audio_fd=-1;
 static pid_t audio_pid=0;
 static uint64_t audio_started=0,audio_max_ms=0,audio_errors=0;
 static const char *audio_assets[]={"shift-up","shift-down","gear-1","gear-2","gear-3","gear-4","gear-5","gear-r","speed-50","speed-60","speed-70","speed-80","speed-90","speed-100"};
 static void audio_worker(int fd,pid_t parent){
  struct sigaction sa={0};sa.sa_handler=on_signal;sigemptyset(&sa.sa_mask);sigaction(SIGTERM,&sa,NULL);
  if(prctl(PR_SET_PDEATHSIG,SIGTERM)||getppid()!=parent)_exit(1);
  int nullfd=open("/dev/null",O_RDWR);
  if(nullfd>=0){dup2(nullfd,0);dup2(nullfd,1);dup2(nullfd,2);if(nullfd>2)close(nullfd);}
  while(!stopped){
   unsigned char cmd,ack=0;ssize_t n=recv(fd,&cmd,1,0);
   if(n<0&&errno==EINTR)continue;
   if(n!=1)break;
   if(cmd>=sizeof audio_assets/sizeof *audio_assets)break;
   shift_audio local={0};
   if(playback_spawn(&local,audio_assets[cmd])){
    int status=0;pid_t r;
    if(stopped)kill(local.child,SIGTERM);
    do{r=waitpid(local.child,&status,0);if(r<0&&errno==EINTR&&stopped)kill(local.child,SIGTERM);}while(r<0&&errno==EINTR);
    ack=r==local.child&&WIFEXITED(status)&&WEXITSTATUS(status)==0;
   }
   if(send(fd,&ack,1,MSG_NOSIGNAL)!=1)break;
  }
  close(fd);_exit(0);
 }
 static int audio_start(void){
  int f[2];if(socketpair(AF_UNIX,SOCK_DGRAM,0,f))return -1;
  if(fcntl(f[0],F_SETFD,FD_CLOEXEC)||fcntl(f[1],F_SETFD,FD_CLOEXEC)||
     fcntl(f[0],F_SETFL,O_NONBLOCK)){close(f[0]);close(f[1]);return -1;}
  pid_t parent=getpid(),p=fork();
  if(p==0){close(f[0]);audio_worker(f[1],parent);}
  close(f[1]);if(p<0){close(f[0]);return -1;}
  audio_fd=f[0];audio_pid=p;return 0;
 }
 static void shift_reap(shift_audio *s){
  if(audio_pid<=0)return;
  unsigned char ack;ssize_t n=recv(audio_fd,&ack,1,MSG_DONTWAIT);
  if(n==1){uint64_t duration=ms()-audio_started;if(duration>audio_max_ms)audio_max_ms=duration;if(!ack)audio_errors++;s->child=0;}
  int status;pid_t p=waitpid(audio_pid,&status,WNOHANG);
  if(p==audio_pid||(p<0&&errno==ECHILD)){close(audio_fd);audio_fd=-1;audio_pid=0;s->child=0;audio_errors++;}
 }
 static int audio_spawn(shift_audio *s,const char *asset){
  if(s->child||stopped||audio_fd<0)return 0;
  for(unsigned i=0;i<sizeof audio_assets/sizeof *audio_assets;i++)if(!strcmp(asset,audio_assets[i])){
   unsigned char cmd=i;if(send(audio_fd,&cmd,1,MSG_DONTWAIT|MSG_NOSIGNAL)!=1){audio_errors++;return 0;}
   s->child=1;audio_started=ms();return 1;
  }
  return 0;
 }
 static void audio_stop(void){
  if(audio_pid>0){kill(audio_pid,SIGTERM);close(audio_fd);audio_fd=-1;/* worker owns route cleanup */audio_pid=0;}
 }
 static void shift_audio_frame(shift_audio *s,uint32_t id,const uint8_t *b,unsigned dlc,uint64_t now){
 if(id!=0x32f||dlc<1)return;
 unsigned v=((b[0]>>6)&1)|(((b[0]>>4)&1)<<1);
 int edge=shift_edge(s,v,now);
 shift_reap(s);
 if(edge&&audio_spawn(s,v==1?"shift-up":"shift-down"))s->played=now?now:1;
}
static int shift_selftest(void){
 shift_audio s={0};
 if(shift_edge(&s,0,100)||!shift_edge(&s,1,200))return 1;
 s.played=200;
 if(shift_edge(&s,1,300)||shift_edge(&s,3,400)||shift_edge(&s,2,500))return 1;
 if(shift_edge(&s,0,1800)||!shift_edge(&s,2,1900)||shift_edge(&s,2,2000))return 1;
 if(shift_edge(&s,0,2100)||!shift_edge(&s,1,2200))return 1;
 fprintf(stderr,"SHIFT SELFTEST PASS: edge, hold, conflict, cooldown, rearm\n");return 0;
}
#endif


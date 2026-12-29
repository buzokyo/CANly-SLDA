/* Versioned fixed-size state only; no telemetry or traffic history log.
 * Single receiver owner, little-endian ARM. Checksummed and atomically replaced.
 */
#ifndef HUD_STATE_H
#define HUD_STATE_H
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#define STATE_WORDS 41
static uint64_t state_hash(const uint64_t *a){
 uint64_t x=14695981039346656037ULL;
 for(unsigned i=0;i<STATE_WORDS-1;i++)for(unsigned j=0;j<8;j++){x^=(a[i]>>(j*8))&255;x*=1099511628211ULL;}
 return x;
}
static void state_pack(const hud_model *h,uint64_t *a){
 memset(a,0,STATE_WORDS*sizeof(*a));
 a[0]=0x5946414855440001ULL;a[1]=h->D;a[2]=h->F;
 a[3]=h->avg_valid?(uint64_t)h->avg+1:0;
 a[4]=h->bi;a[5]=h->ready;a[6]=h->partialD;a[7]=h->partialF;a[8]=h->longD;a[9]=h->longF;
 for(int i=0;i<30;i++)a[10+i]=h->bins[i];
 a[40]=state_hash(a);
}
static int state_valid(const uint64_t *a){
 if(a[0]!=0x5946414855440001ULL||a[40]!=state_hash(a)||a[1]>1600000799999ULL||a[2]>14400000719999ULL||a[3]>301||a[4]>29||a[5]>1||a[6]>=400000||a[7]>3600000||a[8]>400000000||a[9]>1440000000)return 0;
 for(unsigned i=0;i<30;i++){
  uint64_t b=a[10+i];
  if(b&&(b<72000||b>3600000))return 0;
  if((a[5]||i<a[4])?!b:b!=0)return 0;
 }
 return 1;
}
static int state_load(hud_model *h,const char *path){
 uint64_t a[STATE_WORDS];int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
 if(fd<0)return errno==ENOENT?0:-1;
 ssize_t n=read(fd,a,sizeof a);char extra;ssize_t end=read(fd,&extra,1);close(fd);
 if(n!=(ssize_t)sizeof a||end!=0||!state_valid(a))return -1;
 h->D=a[1];h->F=a[2];h->avg_valid=a[3]!=0;h->avg=h->avg_valid?(int)a[3]-1:0;
 h->bi=a[4];h->ready=a[5];h->partialD=a[6];h->partialF=a[7];h->longD=a[8];h->longF=a[9];
 for(int i=0;i<30;i++)h->bins[i]=a[10+i];
 return 1;
}
static int state_save(const hud_model *h,const char *path,uint64_t *previous){
 uint64_t a[STATE_WORDS];state_pack(h,a);
 if(!memcmp(a,previous,sizeof a))return 0;
 if(!state_valid(a))return -1;
 char tmp[512];if(snprintf(tmp,sizeof tmp,"%s.XXXXXX",path)>=(int)sizeof tmp)return -1;
 int fd=mkstemp(tmp);if(fd<0)return -1;
 int ok=write(fd,a,sizeof a)==(ssize_t)sizeof a&&fsync(fd)==0;
 if(close(fd))ok=0;
 if(ok)ok=rename(tmp,path)==0;
 if(ok){
  char dir[512];snprintf(dir,sizeof dir,"%s",path);char *slash=strrchr(dir,'/');
  if(slash){*slash=0;fd=open(dir,O_RDONLY|O_DIRECTORY|O_CLOEXEC);if(fd>=0){if(fsync(fd))ok=0;close(fd);}else ok=0;}
 }
 if(!ok){unlink(tmp);return -1;}
 memcpy(previous,a,sizeof a);return 0;
}
#endif


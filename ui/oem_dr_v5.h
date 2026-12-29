#pragma once
// Experimental passive POSFI source. No OEM API, queue, or shared-memory writes.
#include <pthread.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <ctime>
#include <cmath>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include "canly_stat.h"

namespace oem_dr_v5 {
constexpr size_t pool_size=2048052, message_size=93;
constexpr int64_t max_epoch_age_s=3;
constexpr uint64_t max_observation_age_ms=2500;
constexpr const char* pool_path="/dev/shm/OSAL_MSG_MEMORY_NAME";
inline uint16_t u16(const uint8_t*p){return uint16_t(p[0]|uint16_t(p[1])<<8);}
inline uint32_t u32(const uint8_t*p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
inline int32_t i32(const uint8_t*p){uint32_t v=u32(p);return v<=INT32_MAX?int32_t(v):int32_t(int64_t(v)-4294967296LL);}
inline int i16(const uint8_t*p){unsigned v=u16(p);return v<=32767?int(v):int(v)-65536;}
inline uint64_t mono(){timespec t{};return clock_gettime(CLOCK_MONOTONIC,&t)==0?uint64_t(t.tv_sec)*1000+t.tv_nsec/1000000:0;}
struct Fix { uint32_t epoch=0,tick=0; int32_t lon=0,lat=0; unsigned heading=0; int speed=0; uint64_t observed=0; bool qualified=false; };
inline bool decode(const uint8_t*m,size_t n,int64_t wall,Fix& f){
 if(!m||n!=message_size||u16(m)!=1||u16(m+2)!=0x121||u32(m+4)!=93||u16(m+8)!=2||m[11]!=0x45||u16(m+20)!=0x1e||u16(m+24)!=0x24||m[26]!=6)return false;
 const uint8_t*p=m+32;
 int64_t age=wall-u32(p+5);
 if(age<0||age>max_epoch_age_s)return false;
 // Signed speed wire field: reverse is not translated into a course.
 f.qualified=p[0]==1&&i32(p+15)>=-1073741824&&i32(p+15)<=1073741824&&u16(p+29)<36000&&i16(p+31)>=0&&i16(p+31)<=4500&&i32(p+19)>=0&&i32(p+19)<=200&&i32(p+23)>=0&&i32(p+23)<=200&&u16(p+55)!=65535&&u16(p+57)!=65535&&u16(p+59)!=65535&&i16(p+37)>=0;
 f.epoch=u32(p+5);f.tick=u32(p+1);f.lon=i32(p+11);f.lat=i32(p+15);f.heading=u16(p+29);f.speed=i16(p+37);return true;
}
inline bool newer(const Fix&a,const Fix&b){return a.epoch>b.epoch||(a.epoch==b.epoch&&(a.tick>b.tick||(a.tick==b.tick&&!a.qualified&&b.qualified)));}
inline bool fresh(const Fix&f,uint64_t now,int64_t wall){return f.qualified&&f.epoch&&f.observed&&now>=f.observed&&now-f.observed<=max_observation_age_ms&&wall>=f.epoch&&wall-int64_t(f.epoch)<=max_epoch_age_s;}
inline bool read_at(int fd,uint8_t*b,size_t n,off_t off){while(n){ssize_t k=pread(fd,b,n,off);if(k<0&&errno==EINTR)continue;if(k<=0)return false;b+=k;n-=size_t(k);off+=k;}return true;}
inline bool scan(int fd,uint8_t*buf,int64_t wall,Fix&best){
 CanlyStat st{};if(canly_fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size!=off_t(pool_size)||!read_at(fd,buf,pool_size,0))return false;
 bool have=false;uint8_t again[message_size];
 for(size_t i=0;i+message_size<=pool_size;++i){const uint8_t*m=buf+i;Fix f{};
  if(m[24]!=0x24||m[25]!=0||m[26]!=6||!decode(m,message_size,wall,f)||(have&&!newer(f,best)))continue;
  if(!read_at(fd,again,sizeof again,off_t(i))||memcmp(m,again,sizeof again))continue;
  best=f;have=true;
 }return have;
}
inline bool sentence(char*out,size_t cap,const char*body){unsigned sum=0;for(const char*p=body;*p;++p)sum^=uint8_t(*p);int n=snprintf(out,cap,"$%s*%02X\r\n",body,sum);return n>0&&size_t(n)<cap;}
inline bool coord(char*out,size_t cap,int32_t raw,bool lat){
 // Rounded integer hundred-thousandths of a minute; no locale-sensitive float formatting.
 int64_t a=raw<0?-int64_t(raw):int64_t(raw);uint64_t scaled=(uint64_t(a)*1080000000ULL+1073741824ULL)/2147483648ULL; // 1e5 minute units
 unsigned deg=unsigned(scaled/6000000),min=unsigned(scaled/100000%60),frac=unsigned(scaled%100000);
 int n=snprintf(out,cap,lat?"%02u%02u.%05u,%c":"%03u%02u.%05u,%c",deg,min,frac,raw<0?(lat?'S':'W'):(lat?'N':'E'));return n>0&&size_t(n)<cap;
}
// GGA quality 6 = estimated/dead reckoning, RMC mode E. No invented satellite count,
// HDOP, altitude or magnetic variation. The speed scale is 0.01 m/s (static evidence).
template<class Epoch> bool encode(const Fix&f,Epoch&out){
 if(!f.qualified||f.speed<0||f.heading>=36000)return false;
 time_t t=time_t(f.epoch);tm utc{};if(int64_t(t)!=int64_t(f.epoch)||!gmtime_r(&t,&utc))return false;
 char lat[32],lon[32],time[16],date[16],body[192];
 if(!coord(lat,sizeof lat,f.lat,true)||!coord(lon,sizeof lon,f.lon,false))return false;
 if(strftime(time,sizeof time,"%H%M%S",&utc)!=6||strftime(date,sizeof date,"%d%m%y",&utc)!=6)return false;
 Epoch e{};int n=snprintf(body,sizeof body,"GPGGA,%s,%s,%s,6,,,,M,,M,,",time,lat,lon);
 if(n<=0||size_t(n)>=sizeof body||!sentence(e.bytes,sizeof e.bytes,body))return false;
 size_t k=strlen(e.bytes);unsigned knots100=unsigned((int64_t(f.speed)*3600+926)/1852); // 0.01 m/s -> 0.01 knots
 n=snprintf(body,sizeof body,"GPRMC,%s,A,%s,%s,%u.%02u,%u.%02u,%s,,,E",time,lat,lon,knots100/100,knots100%100,f.heading/100,f.heading%100,date);
 if(n<=0||size_t(n)>=sizeof body||!sentence(e.bytes+k,sizeof e.bytes-k,body))return false;
 e.len=unsigned(strlen(e.bytes));e.active=true;e.observed_ms=f.observed;out=e;return true;
}
struct Observer {
 pthread_t thread{};pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;std::atomic<bool> stop{false};bool started=false;Fix latest{};
 Observer()=default;Observer(const Observer&)=delete;Observer&operator=(const Observer&)=delete;
 ~Observer(){end();pthread_mutex_destroy(&lock);}
 static void* entry(void*arg){static_cast<Observer*>(arg)->loop();return nullptr;}
 void loop(){
  uint8_t*buf=static_cast<uint8_t*>(malloc(pool_size));if(!buf)return;
  Fix last{};int fd=-1;
  while(!stop.load()){
   if(fd<0)fd=open(pool_path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
   Fix f{};time_t wall=time(nullptr);uint64_t now=mono();
   if(fd>=0&&wall>0&&now&&scan(fd,buf,wall,f)&&newer(f,last)){
    f.observed=now;last=f;pthread_mutex_lock(&lock);latest=f;pthread_mutex_unlock(&lock);
   }
   // Reopen each poll to avoid retaining a replaced pool across OEM restart.
   if(fd>=0){close(fd);fd=-1;}
   for(int i=0;i<5&&!stop.load();++i){timespec d{0,100000000};nanosleep(&d,nullptr);}
  }free(buf);
 }
 void begin(){if(started)return;stop.store(false);if(pthread_create(&thread,nullptr,entry,this)==0)started=true;}
 void end(){if(started){stop.store(true);pthread_join(thread,nullptr);started=false;}pthread_mutex_lock(&lock);latest=Fix{};pthread_mutex_unlock(&lock);}
 Fix get(){pthread_mutex_lock(&lock);Fix f=latest;pthread_mutex_unlock(&lock);return f;}
};
// One serial namespace across DR and unchanged GNSS epochs; duplicates cannot
// refresh observation timestamps. The existing FIFO remains single-writer.
template<class Epoch> struct Selector {
 uint64_t sequence=0,gnss_serial=0;uint32_t dr_epoch=0;unsigned source=0;Epoch current{};
 const Epoch& select(const Epoch&gnss,const Fix&dr,uint64_t now,int64_t wall,bool use_dr){
  Epoch next{};unsigned wanted=0;
  if(use_dr){
   if(fresh(dr,now,wall)&&encode(dr,next))wanted=2;
  }else if(gnss.len&&now>=gnss.observed_ms&&now-gnss.observed_ms<=3000){next=gnss;wanted=1;}
  if(!wanted){source=0;current=Epoch{};return current;}
  if(source!=wanted||(wanted==2?dr.epoch!=dr_epoch:gnss.serial!=gnss_serial)){
   source=wanted;dr_epoch=dr.epoch;gnss_serial=gnss.serial;next.serial=++sequence;current=next;
  }return current;
 }
};
} // namespace oem_dr_v5


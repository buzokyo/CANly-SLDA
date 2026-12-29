#include "canly_navit_session.h"
#include <cassert>
int main(){
 signal(SIGPIPE,SIG_IGN);
 CanlyNavitSession s;
 char root[]="/tmp/canly-dr-fifo-XXXXXX";assert(mkdtemp(root));
 snprintf(s.nmea,sizeof s.nmea,"%s/nmea",root);assert(mkfifo(s.nmea,0600)==0);
 s.pid=getpid(); // Exercise the real publisher only, not child lifecycle.
 IncNmeaEpoch n{};const char*msg="$GPGGA,test*00\r\n$GPRMC,test*00\r\n";
 n.len=strlen(msg);memcpy(n.bytes,msg,n.len);n.active=true;n.serial=1;n.observed_ms=1000;
 oem_dr_v5::Fix f{};f.epoch=1700000000;f.tick=1;f.observed=1000;f.qualified=true;f.heading=23512;
 assert(s.position_from_sources(n,f,1000,f.epoch,true)&&s.sent_epoch==0);
 assert(strstr(s.position_label(),"OEM DR UNAVAILABLE"));
 int fd=open(s.nmea,O_RDWR|O_NONBLOCK);assert(fd>=0);
 assert(s.position_from_sources(n,f,1100,f.epoch,true)&&s.published_source==2&&s.gnss_active);
 char buf[384]{};ssize_t k=read(fd,buf,sizeof buf-1);assert(k>0&&strstr(buf,",235.12,")&&strstr(buf,",,,E*"));
 assert(!s.position_from_sources(n,f,1200,f.epoch,true)&&read(fd,buf,sizeof buf)<0&&errno==EAGAIN);
 assert(!s.position_from_sources(n,f,2350,f.epoch+2,true)&&s.published_source==2&&s.gnss_active);
 assert(read(fd,buf,sizeof buf)<0&&errno==EAGAIN);
 assert(s.position_from_sources(n,f,3501,f.epoch+3,true)&&s.published_source==0&&!s.gnss_active);
 assert(strstr(s.position_label(),"OEM DR UNAVAILABLE"));
 assert(read(fd,buf,sizeof buf)<0&&errno==EAGAIN); // fresh NMEA must not leak into DR mode
 assert(s.position_from_sources(n,f,3501,f.epoch+3,false)&&s.published_source==1&&s.gnss_active);
 assert(read(fd,buf,sizeof buf)==int(n.len)&&!memcmp(buf,msg,n.len));
 assert(s.position_from_sources(n,f,4001,f.epoch+3,false)&&!s.gnss_active&&s.published_source==0);
 n.serial=2;n.observed_ms=4100;n.active=false;
 assert(!s.position_from_sources(n,f,4100,f.epoch+3,false)&&s.sent_epoch==3);
 assert(read(fd,buf,sizeof buf)==int(n.len));
 close(fd);unlink(s.nmea);rmdir(root);s.pid=0;s.release();
 puts("PASS actual V5 FIFO publisher: absent reader retry, OEM pair, duplicate suppression, no automatic fallback, manual NMEA selection, invalid/stale status, reset");
}


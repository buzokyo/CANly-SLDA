#pragma once
// Passive inc-scc -> GPRMC field extraction for CANly SLDA.
// No INC application endpoint, transmit, promiscuous mode or interface changes.
#include "nmea_rmc.h"
#include "inc_nmea_epoch.h"
#include "vehicle_tilt.h"
#include "inc_odometer.h"
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <linux/if_packet.h>
#include <linux/if_ether.h>
#include <linux/if.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <ctime>
#include <cstdio>
#include <cstring>
#include <cstdint>
struct IncGnss {
 int fd=-1;
 unsigned received=0,rmc_count=0,invalid=0,rmc_cut=0,rmc_bad_checksum=0;
 uint64_t observed_ms=0;
 bool dirty=false,has_fix=false;
 RmcFix fix{};
 IncNmeaEpoch epoch{};
 VehicleTilt tilt{};
 IncOdometer odometer{};
};
static inline uint64_t inc_gnss_now_ms(){
 timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);
 return uint64_t(t.tv_sec)*1000+uint64_t(t.tv_nsec)/1000000;
}
static inline bool inc_gnss_open(IncGnss& g){
 int fd=socket(AF_PACKET,SOCK_DGRAM|SOCK_NONBLOCK|SOCK_CLOEXEC,htons(ETH_P_ALL));
 if(fd<0){fprintf(stderr,"INC GNSS: packet socket errno=%d (%s)\n",errno,strerror(errno));return false;}
 ifreq req{};strncpy(req.ifr_name,"inc-scc",IFNAMSIZ-1);
 if(ioctl(fd,SIOCGIFINDEX,&req)<0){
  fprintf(stderr,"INC GNSS: interface lookup errno=%d\n",errno);
  close(fd);return false;
 }
 sockaddr_ll addr{};addr.sll_family=AF_PACKET;
 addr.sll_protocol=htons(ETH_P_ALL);addr.sll_ifindex=req.ifr_ifindex;
 if(bind(fd,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))<0){
  fprintf(stderr,"INC GNSS: bind errno=%d\n",errno);close(fd);return false;
 }
 g.fd=fd;
 fprintf(stderr,"INC GNSS: attached passive to inc-scc, all protocols; 06 41 odometer/tilt and 08 41 GNSS parsed; no raw trace recording\n");
 return true;
}
static inline void inc_gnss_close(IncGnss& g){
 if(g.fd>=0){close(g.fd);g.fd=-1;}
}
static inline void inc_gnss_capture(IncGnss& g){
 if(g.fd<0)return;
 uint8_t buffer[2048];
 // Bound each receive batch so rapid sensor traffic cannot delay touch UP.
 // Subsequent poll iterations drain the remaining packets without loss.
 for(unsigned i=0;i<24;++i){
  sockaddr_ll from{};socklen_t flen=sizeof(from);
  const ssize_t n=recvfrom(g.fd,buffer,sizeof(buffer),MSG_DONTWAIT|MSG_TRUNC,
     reinterpret_cast<sockaddr*>(&from),&flen);
  if(n<0){
   if(errno!=EAGAIN&&errno!=EWOULDBLOCK&&g.invalid<5)
    fprintf(stderr,"INC GNSS: recv errno=%d\n",errno);
   break;
  }
  ++g.received;
  if(from.sll_pkttype==PACKET_OUTGOING)continue;
  size_t size=size_t(n)<sizeof(buffer)?size_t(n):sizeof(buffer);
  // Odometer and accelerometer records can coexist in the same 06 41
  // packet. Parse both independently before considering GNSS 08 41.
  const uint64_t sample_now=inc_gnss_now_ms();
  const bool odo_record=inc_odo_parse(g.odometer,buffer,size,sample_now);
  const bool accel_record=vehicle_tilt_parse_inc(g.tilt,buffer,size,sample_now);
  if(odo_record||accel_record)continue;
  if(size<16||buffer[0]!=0xff||buffer[1]!=0xff||
     buffer[2]!=0xff||buffer[3]!=8||buffer[4]!=0x41)continue;
  if(size_t(n)<=sizeof(buffer)&&from.sll_protocol==htons(0x00cc))inc_nmea_epoch(buffer,size,sample_now,g.epoch);
  RmcFix fix{};
  if(rmc_parse_inc_scc(buffer,size,fix)){
   if(fix.sentence_truncated)++g.rmc_cut;
   if(fix.checksum_complete&&!fix.checksum_ok)++g.rmc_bad_checksum;
   // Monitor the newly decoded NMEA tail without logging user coordinates,
   // UTC timestamps or raw GNSS payloads to the system journal.
   const bool changed=!g.has_fix||
      fix.course_quality!=g.fix.course_quality||
      fix.date_quality!=g.fix.date_quality||
      fix.variation_quality!=g.fix.variation_quality||
      fix.variation_dir_quality!=g.fix.variation_dir_quality||
      fix.mode_quality!=g.fix.mode_quality||
      fix.nav_quality!=g.fix.nav_quality||
      fix.sentence_truncated!=g.fix.sentence_truncated||
      fix.checksum_seen!=g.fix.checksum_seen||
      fix.checksum_complete!=g.fix.checksum_complete||
      fix.checksum_ok!=g.fix.checksum_ok;
   ++g.rmc_count;
   if(changed||g.rmc_count%60==0){
    const char* cs=!fix.checksum_seen?
       (fix.sentence_truncated?"CUT":"MISSING"):
       !fix.checksum_complete?"CUT":fix.checksum_ok?"OK":"BAD";
    fprintf(stderr,
      "INC GNSS RMC TAIL #%u packet=%uB rmc=%uB course=%s date=%s "
      "mag=%s dir=%s mode=%s nav=%s end=%s checksum=%s "
      "cut_count=%u bad_checksum_count=%u\n",
      g.rmc_count,fix.packet_bytes,fix.rmc_bytes,
      rmc_quality_label(fix.course_quality),rmc_quality_label(fix.date_quality),
      rmc_quality_label(fix.variation_quality),rmc_quality_label(fix.variation_dir_quality),
      rmc_quality_label(fix.mode_quality),rmc_quality_label(fix.nav_quality),
      fix.sentence_truncated?"CUT":"FOUND",cs,g.rmc_cut,g.rmc_bad_checksum);
   }
   g.fix=fix;g.has_fix=true;g.observed_ms=inc_gnss_now_ms();
   g.dirty=true;
  }else{
   ++g.invalid;
  }
 }
}


#include "inc_nmea_epoch.h"
#include <cassert>
#include <string>
#include <cstdio>
static std::string sentence(const std::string& s){
 unsigned c=0;for(unsigned char ch:s)c^=ch;
 char tail[8];snprintf(tail,sizeof tail,"*%02X\r\n",c);
 return "$"+s+tail;
}
static bool decode(const std::string& p,uint64_t t,IncNmeaEpoch& e){
 std::string b("\xff\xff\xff\x08\x41\x00\x00\x00\x00",9);b+=p;
 return inc_nmea_epoch(reinterpret_cast<const uint8_t*>(b.data()),b.size(),t,e);
}
int main(){
 const auto r=sentence("GPRMC,120000.000,A,1020.0000,N,02030.0000,E,12.0,90.0,150124,,,A");
 const auto g=sentence("GPGGA,120000.0,1020.0000,N,02030.0000,E,1,08,1.1,150.4,M,30.0,M,,");
 const auto other=sentence("GPGSA,A,3,,,,,,,,,,,,,1.0,0.8,0.6");
 IncNmeaEpoch e{};
 assert(decode(r+other+g,100,e)&&e.active&&e.serial==1&&e.observed_ms==100);
 assert(std::string(e.bytes,e.len)==g+r);
 assert(!decode(r,200,e)&&e.serial==1);
 auto bad=g;bad[10]='9';assert(!decode(r+bad,200,e)&&e.serial==1);
 assert(!decode(r+g+g,200,e));
 auto mismatch=sentence("GPGGA,120001.000,1020.0000,N,02030.0000,E,1,08,1.1,150.4,M,30.0,M,,");
 assert(!decode(r+mismatch,200,e));
 assert(!decode(r+g.substr(0,g.size()-4),200,e));
 auto v=sentence("GPRMC,120000.000,V,,,,,,,150124,,,N");
 auto z=sentence("GPGGA,120000.000,,,,,0,00,,,,,,,");
 assert(decode(v+z,300,e)&&!e.active&&e.serial==2);
 assert(std::string(e.bytes,e.len)==z+v);
 puts("PASS exact OEM sentence preservation, reversed pair ordering, checksum rejection, missing/duplicate/truncated/mismatched epochs, void fix");
}


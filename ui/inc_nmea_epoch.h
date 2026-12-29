#pragma once
#include "nmea_rmc.h"
// One coherent, checksum-verified OEM RMC/GGA pair. Original sentence bytes
// preserved; only CRLF added and order chosen to commit on RMC in Navit.
struct IncNmeaEpoch {
 char bytes[384]{};
 unsigned len=0;
 uint64_t serial=0,observed_ms=0;
 bool active=false;
};
static inline bool inc_nmea_epoch(const uint8_t* data,size_t n,uint64_t now,IncNmeaEpoch& out){
 if(!data||n<16||n>2048||memcmp(data,"\xff\xff\xff\x08\x41",5))return false;
 const char* rmc=nullptr,*gga=nullptr;size_t rn=0,gn=0;
 for(size_t i=9;i+7<n;i++){
  if(data[i]!='$')continue;
  const char* p=reinterpret_cast<const char*>(data+i);
  bool r=!memcmp(p,"$GPRMC,",7),g=!memcmp(p,"$GPGGA,",7);
  if(!r&&!g)continue;
  size_t j=i+1;unsigned sum=0;
  for(;j<n&&j-i<160;j++){
   uint8_t c=data[j];if(c=='*')break;
   if(c<32||c>126||c=='$')break;
   sum^=c;
  }
  if(j+2>=n||data[j]!='*')continue;
  int a=rmc_hex(char(data[j+1])),b=rmc_hex(char(data[j+2]));
  if(a<0||b<0||unsigned(a*16+b)!=sum)continue;
  if(j+3<n&&data[j+3]!='\r'&&data[j+3]!='\n'&&data[j+3]!=0&&data[j+3]!='$')continue;
  if(r){if(rmc)return false;rmc=p;rn=j+3-i;}
  else {if(gga)return false;gga=p;gn=j+3-i;}
  i=j+2;
 }
 if(!rmc||!gga||rn+gn+4>sizeof(out.bytes))return false;
 // Require identical UTC time (allow trailing fractional zero padding).
 const char* rt=rmc+7,*gt=gga+7;
 const char* re=static_cast<const char*>(memchr(rt,',',rn-7));
 const char* ge=static_cast<const char*>(memchr(gt,',',gn-7));
 if(!re||!ge||re-rt<6||ge-gt<6||re-rt>10||ge-gt>10)return false;
 auto millis=[](const char* t,const char* e,unsigned& v){
  v=0;for(int i=0;i<6;i++){if(t[i]<'0'||t[i]>'9')return false;v=v*10+unsigned(t[i]-'0');}
  unsigned h=v/10000,m=v/100%100,s=v%100;
  if(h>23||m>59||s>60)return false;
  v=(h*3600+m*60+s)*1000;
  if(e==t+6)return true;
  if(t[6]!='.'||e==t+7)return false;
  unsigned k=100;for(const char* q=t+7;q<e;q++,k/=10){if(*q<'0'||*q>'9')return false;v+=unsigned(*q-'0')*k;}
  return true;
 };
 unsigned a=0,b=0;if(!millis(rt,re,a)||!millis(gt,ge,b)||a!=b)return false;
 if(re+2>=rmc+rn||re[2]!=','||(re[1]!='A'&&re[1]!='V'))return false;
 const char* quality=gt;
 for(int k=0;k<5;k++){quality=static_cast<const char*>(memchr(quality,',',gga+gn-quality));if(!quality)return false;++quality;}
 if(quality+1>=gga+gn||quality[1]!=','||quality[0]<'0'||quality[0]>'8')return false;
 bool active=re[1]=='A'&&quality[0]!='0';
 if(active){
  RmcFix f{};
  if(!rmc_parse_prefix(rmc,rn,f)||!f.active||!f.checksum_ok||f.date_quality!=RMC_OK)return false;
  if(f.mode_quality==RMC_OK&&(f.mode=='N'||f.mode=='S'||f.mode=='M'))active=false;
 }
 IncNmeaEpoch e{};memcpy(e.bytes,gga,gn);memcpy(e.bytes+gn,"\r\n",2);
 memcpy(e.bytes+gn+2,rmc,rn);memcpy(e.bytes+gn+2+rn,"\r\n",2);
 e.len=unsigned(gn+rn+4);e.serial=out.serial+1;e.observed_ms=now;e.active=active;out=e;return true;
}


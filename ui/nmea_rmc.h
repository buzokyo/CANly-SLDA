#pragma once
// Bounded, allocation-free NMEA RMC decoder for passive SLDA INC-SCC packets.
// The archived monitor saved just 64 bytes of a ~660-byte packet; this decoder
// reads the full received packet but stops at the FIRST RMC sentence boundary.
// Optional fields are never inferred from a partial, empty or missing prefix.
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <cstring>

enum RmcQuality : uint8_t {
 RMC_MISSING=0, RMC_CUT=1, RMC_EMPTY=2, RMC_OK=3, RMC_BAD=4
};
static inline const char* rmc_quality_label(RmcQuality q){
 switch(q){
  case RMC_MISSING:return "MISSING";
  case RMC_CUT:return "CUT";
  case RMC_EMPTY:return "EMPTY";
  case RMC_OK:return "OK";
  default:return "BAD";
 }
}
struct RmcField {
 const char* ptr=nullptr;
 size_t len=0;
 bool terminated=false;
};
struct RmcFix {
 bool valid=false; // Mandatory received fields decoded; NOT proof of active GNSS.
 bool active=false; // RMC status A; V means void.
 bool course_present=false;
 unsigned hour=0,minute=0,second=0,millisecond=0;
 double latitude=0.0,longitude=0.0,speed_knots=0.0,course_deg=0.0;
 char ns='?',ew='?';

 RmcQuality course_quality=RMC_MISSING;
 RmcQuality date_quality=RMC_MISSING;
 RmcQuality variation_quality=RMC_MISSING;
 RmcQuality variation_dir_quality=RMC_MISSING;
 RmcQuality mode_quality=RMC_MISSING;
 RmcQuality nav_quality=RMC_MISSING;
 unsigned day=0,month=0,year2=0; // ddmmyy: century is deliberately unknown.
 double variation_deg=0.0;
 char variation_dir='?',mode='?',nav_status='?';

 // Sentence integrity and truncation diagnostics. Never logs raw coordinates.
 bool sentence_ended=false; // '$' followed by an explicit sentence delimiter.
 bool sentence_truncated=false; // available data ended before NMEA delimiter.
 bool checksum_seen=false,checksum_complete=false,checksum_ok=false;
 unsigned checksum_received=0,checksum_calculated=0;
 unsigned packet_bytes=0,rmc_bytes=0;
};
static inline bool rmc_digits(const RmcField& f,size_t n,size_t end,unsigned& v){
 if(!f.ptr||n>=end||end>f.len)return false;
 unsigned x=0;
 for(size_t i=n;i<end;++i){char c=f.ptr[i];if(c<'0'||c>'9')return false;x=x*10u+unsigned(c-'0');}
 v=x;return true;
}
static inline bool rmc_decimal(const RmcField& f,double& result){
 if(!f.ptr||!f.len)return false;
 size_t i=0;double num=0,div=1;bool digit=false,point=false;
 for(;i<f.len;++i){
  char c=f.ptr[i];
  if(c=='.'&&!point){point=true;continue;}
  if(c<'0'||c>'9')return false;
  digit=true;
  if(!point)num=num*10.0+double(c-'0');
  else{div*=10.0;num+=double(c-'0')/div;}
  if(num>1e9||div>1e15)return false;
 }
 if(!digit||!std::isfinite(num))return false;
 result=num;return true;
}
static inline bool rmc_coordinate(const RmcField& f,unsigned degdigits,double max,double& value){
 if(f.len<degdigits+3||f.ptr[degdigits+2]!='.')return false;
 unsigned degrees=0,minutes=0;
 if(!rmc_digits(f,0,degdigits,degrees)||!rmc_digits(f,degdigits,degdigits+2,minutes))return false;
 if(minutes>=60)return false;
 double fraction=0,div=1;
 for(size_t i=degdigits+3;i<f.len;++i){
  char c=f.ptr[i];if(c<'0'||c>'9')return false;
  div*=10;fraction+=double(c-'0')/div;
 }
 value=double(degrees)+(double(minutes)+fraction)/60.0;
 return value<=max && (value<max || (minutes==0&&fraction==0));
}
static inline RmcQuality rmc_field_quality(const RmcField& f){
 if(!f.ptr)return RMC_MISSING;
 if(!f.terminated)return RMC_CUT;
 if(!f.len)return RMC_EMPTY;
 return RMC_OK;
}
static inline int rmc_hex(char c){
 if(c>='0'&&c<='9')return c-'0';
 if(c>='A'&&c<='F')return c-'A'+10;
 if(c>='a'&&c<='f')return c-'a'+10;
 return -1;
}
static inline bool rmc_date(const RmcField& f,unsigned& day,unsigned& month,unsigned& year){
 if(f.len!=6||!rmc_digits(f,0,2,day)||!rmc_digits(f,2,4,month)||!rmc_digits(f,4,6,year))return false;
 if(month<1||month>12||day<1)return false;
 static const unsigned days[12]={31,29,31,30,31,30,31,31,30,31,30,31};
 return day<=days[month-1];
}
static inline bool rmc_letter(const RmcField& f,char& c){
 if(f.len!=1||f.ptr[0]<'A'||f.ptr[0]>'Z')return false;
 c=f.ptr[0];return true;
}
static inline const char* rmc_mode_name(char c){
 switch(c){
  case 'A':return "AUTONOMOUS";
  case 'D':return "DIFFERENTIAL";
  case 'E':return "ESTIMATED";
  case 'F':return "RTK FLOAT";
  case 'M':return "MANUAL";
  case 'N':return "INVALID";
  case 'P':return "PRECISE";
  case 'R':return "RTK FIX";
  case 'S':return "SIMULATED";
  default:return "OTHER";
 }
}
static inline const char* rmc_nav_name(char c){
 // NMEA 4.10 navigation safety is NOT the FAA positioning-mode field.
 // S=safe, C=caution, U=unsafe, V=not valid (IEC 61108).
 switch(c){
  case 'S':return "SAFE";
  case 'C':return "CAUTION";
  case 'U':return "UNSAFE";
  case 'V':return "NOT VALID";
  default:return "OTHER";
 }
}
static inline bool rmc_parse_prefix(const char* text,size_t n,RmcFix& result){
 if(!text||n<7||std::memcmp(text,"$GPRMC,",7)!=0)return false;
 // NMEA sentence is short; allow extended coordinate precision but do not
 // scan arbitrary binary data or a second embedded NMEA sentence.
 static constexpr size_t RMC_LIMIT=160;
 const size_t limit=n<RMC_LIMIT?n:RMC_LIMIT;
 size_t end=0;
 char term=0;
 for(;end<limit;++end){
  const char c=text[end];
  if(c=='*'||c=='\r'||c=='\n'||c=='\0'||(end>0&&c=='$')){term=c;break;}
 }
 // A frame ending at a physical buffer boundary is NOT a completed field.
 const bool explicit_end=end<limit && (term=='*'||term=='\r'||term=='\n'||term=='\0');
 RmcField f[14]{};
 size_t start=0,index=0;
 for(size_t i=0;i<end;++i){
  if(text[i]==','){
   if(index<14)f[index]={text+start,i-start,true};
   ++index;start=i+1;
  }
 }
 if(index<14&&(start<end||explicit_end))
  f[index]={text+start,end-start,explicit_end};
 if(f[0].len!=6||!f[0].terminated||std::memcmp(f[0].ptr,"$GPRMC",6)!=0)return false;

 RmcFix out{};
 out.rmc_bytes=static_cast<unsigned>(end);
 out.sentence_ended=explicit_end;
 out.sentence_truncated=!explicit_end;
 if(term=='*'){
  out.checksum_seen=true;
  out.checksum_calculated=0;
  for(size_t i=1;i<end;++i)out.checksum_calculated^=static_cast<uint8_t>(text[i]);
  if(end+2<n){
   const int a=rmc_hex(text[end+1]),b=rmc_hex(text[end+2]);
   if(a>=0&&b>=0){
    out.checksum_complete=true;
    out.checksum_received=static_cast<unsigned>((a<<4)|b);
    out.checksum_ok=out.checksum_received==out.checksum_calculated;
    out.rmc_bytes=static_cast<unsigned>(end+3);
   }else out.sentence_truncated=true;
  }else out.sentence_truncated=true;
 }

 const RmcField& tm=f[1];
 if(!tm.terminated||tm.len<6||tm.len>10)return false;
 if(!rmc_digits(tm,0,2,out.hour)||!rmc_digits(tm,2,4,out.minute)||!rmc_digits(tm,4,6,out.second))return false;
 if(tm.len>6){
  if(tm.ptr[6]!='.'||tm.len==7)return false;
  unsigned ms=0;
  size_t places=tm.len-7;if(places>3)return false;
  if(!rmc_digits(tm,7,tm.len,ms))return false;
  for(;places<3;++places)ms*=10;
  out.millisecond=ms;
 }
 if(out.hour>23||out.minute>59||out.second>60)return false;
 if(f[2].len!=1||!f[2].terminated||(f[2].ptr[0]!='A'&&f[2].ptr[0]!='V'))return false;
 out.active=f[2].ptr[0]=='A';
 // The known capture always contains coordinates and speed, even in void
 // status. Keep this established prefix contract; do not synthesize a fix.
 if(!f[3].terminated||!rmc_coordinate(f[3],2,90,out.latitude))return false;
 if(f[4].len!=1||!f[4].terminated)return false;
 out.ns=f[4].ptr[0];if(out.ns!='N'&&out.ns!='S')return false;
 if(!f[5].terminated||!rmc_coordinate(f[5],3,180,out.longitude))return false;
 if(f[6].len!=1||!f[6].terminated)return false;
 out.ew=f[6].ptr[0];if(out.ew!='E'&&out.ew!='W')return false;
 if(!f[7].terminated||!rmc_decimal(f[7],out.speed_knots)||out.speed_knots>1000.0)return false;
 if(out.ns=='S')out.latitude=-out.latitude;
 if(out.ew=='W')out.longitude=-out.longitude;

 out.course_quality=rmc_field_quality(f[8]);
 if(out.course_quality==RMC_OK){
  // Preserve the deployed decoder's safety rule: a malformed complete
  // course rejects the packet, unlike newly added diagnostic tail fields.
  if(!rmc_decimal(f[8],out.course_deg)||out.course_deg>360.0)return false;
  out.course_present=true;
 }
 out.date_quality=rmc_field_quality(f[9]);
 if(out.date_quality==RMC_OK&&!rmc_date(f[9],out.day,out.month,out.year2))
  out.date_quality=RMC_BAD;
 out.variation_quality=rmc_field_quality(f[10]);
 if(out.variation_quality==RMC_OK&&
    (!rmc_decimal(f[10],out.variation_deg)||out.variation_deg>180.0))
  out.variation_quality=RMC_BAD;
 out.variation_dir_quality=rmc_field_quality(f[11]);
 if(out.variation_dir_quality==RMC_OK){
  if(!rmc_letter(f[11],out.variation_dir)||
     (out.variation_dir!='E'&&out.variation_dir!='W'))
   out.variation_dir_quality=RMC_BAD;
 }
 out.mode_quality=rmc_field_quality(f[12]);
 if(out.mode_quality==RMC_OK&&!rmc_letter(f[12],out.mode))out.mode_quality=RMC_BAD;
 out.nav_quality=rmc_field_quality(f[13]);
 if(out.nav_quality==RMC_OK&&!rmc_letter(f[13],out.nav_status))out.nav_quality=RMC_BAD;
 // A field not yet reached when the packet cuts off is unknown because the
 // sentence was truncated. Reserve MISSING for an explicitly ended legacy
 // sentence which legitimately lacks newer RMC fields.
 if(out.sentence_truncated){
  if(out.course_quality==RMC_MISSING)out.course_quality=RMC_CUT;
  if(out.date_quality==RMC_MISSING)out.date_quality=RMC_CUT;
  if(out.variation_quality==RMC_MISSING)out.variation_quality=RMC_CUT;
  if(out.variation_dir_quality==RMC_MISSING)out.variation_dir_quality=RMC_CUT;
  if(out.mode_quality==RMC_MISSING)out.mode_quality=RMC_CUT;
  if(out.nav_quality==RMC_MISSING)out.nav_quality=RMC_CUT;
 }

 out.valid=true;
 result=out;
 return true;
}
static inline bool rmc_parse_inc_scc(const uint8_t* data,size_t length,RmcFix& out){
 // Incoming protocol 0x00CC: FF FF FF 08 41 <4 opaque bytes> $GPRMC...
 // Caller separately validates interface direction, prefix and protocol.
 if(!data||length<16||data[0]!=0xff||data[1]!=0xff||
    data[2]!=0xff||data[3]!=0x08||data[4]!=0x41)return false;
 if(!rmc_parse_prefix(reinterpret_cast<const char*>(data+9),length-9,out))return false;
 out.packet_bytes=static_cast<unsigned>(length);
 return true;
}


#include "nmea_rmc.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
static bool near(double a,double b){return std::fabs(a-b)<0.00001;}
static bool parse(const char* s,RmcFix& f){return rmc_parse_prefix(s,std::strlen(s),f);}
int main(){
 RmcFix f{};
 assert(parse("$GPRMC,150439.000,A,1020.12345,N,02030.54321,E,0.1,0.0,",f));
 assert(f.valid&&f.active&&f.hour==15&&f.minute==4&&f.second==39&&f.millisecond==0);
 assert(near(f.latitude,10.335390833333)&&near(f.longitude,20.5090535));
 assert(near(f.speed_knots,0.1)&&f.course_present&&near(f.course_deg,0));
 assert(parse("$GPRMC,150440.000,A,1020.12354,N,02030.54320,E,0.0,0.0,",f));
 assert(f.second==40&&near(f.speed_knots,0));
 // The synthetic 64-byte fixture ends with a partial course in two rows.
 assert(parse("$GPRMC,150441.000,A,1020.12360,N,02030.54320,E,0.2,12",f));
 assert(f.valid&&!f.course_present&&near(f.speed_knots,0.2));
 assert(parse("$GPRMC,235959.999,V,3355.00000,S,15130.00000,W,1.5,245.7,",f));
 assert(!f.active&&f.hour==23&&f.millisecond==999);
 assert(near(f.latitude,-33.9166666667)&&near(f.longitude,-151.5));
 assert(f.course_present&&near(f.course_deg,245.7));
 assert(!parse("$GPRMC,256199.000,A,1020.12345,N,02030.54321,E,0.1,0.0,",f));
 assert(!parse("$GPRMC,150439.000,A,1060.12345,N,02030.54321,E,0.1,0.0,",f));
 assert(!parse("$GPRMC,150439.000,A,1020.12345,N,18111.48559,E,0.1,0.0,",f));
 assert(!parse("$GPRMC,150439.000,A,1020.12345,X,02030.54321,E,0.1,0.0,",f));
 assert(!parse("$GPRMC,150439.000,A,1020.12345,N,02030.54321,E,0.1,400.1,",f));
 assert(!parse("$GPRMC,150439.000,A,1020.12345,N,02030.54321,E,",f));
 uint8_t packet[512]{};
 packet[0]=packet[1]=packet[2]=0xff;packet[3]=8;packet[4]=0x41;
 const char* s="$GPRMC,150439.000,A,1020.12345,N,02030.54321,E,0.1,0.0,";
 std::memcpy(packet+9,s,std::strlen(s));
 assert(rmc_parse_inc_scc(packet,9+std::strlen(s),f));
 packet[4]=0x40;assert(!rmc_parse_inc_scc(packet,9+std::strlen(s),f));
 // Full NMEA RMC: the truncated fixture does not expose these fields.
 const std::string full_base="$GPRMC,150442.000,A,1020.12345,N,02030.54321,E,0.2,147.9,150124,3.1,E,A,V";
 auto checksummed=[](const std::string& prefix){
  unsigned cs=0;
  for(size_t i=1;i<prefix.size();++i)cs^=static_cast<unsigned char>(prefix[i]);
  char trailer[8];std::snprintf(trailer,sizeof(trailer),"*%02X\r\n",cs);
  return prefix+trailer;
 };
 std::string full=checksummed(full_base);
 assert(parse(full.c_str(),f));
 assert(f.valid&&f.sentence_ended&&!f.sentence_truncated&&f.checksum_seen);
 assert(f.checksum_complete&&f.checksum_ok&&f.checksum_received==f.checksum_calculated);
 assert(f.date_quality==RMC_OK&&f.day==15&&f.month==1&&f.year2==24);
 assert(f.variation_quality==RMC_OK&&near(f.variation_deg,3.1));
 assert(f.variation_dir_quality==RMC_OK&&f.variation_dir=='E');
 assert(f.mode_quality==RMC_OK&&f.mode=='A');
 assert(f.nav_quality==RMC_OK&&f.nav_status=='V');
 assert(f.course_quality==RMC_OK&&near(f.course_deg,147.9));
 assert(std::strcmp(rmc_mode_name(f.mode),"AUTONOMOUS")==0);
 assert(std::strcmp(rmc_nav_name(f.nav_status),"NOT VALID")==0);
 assert(std::strcmp(rmc_nav_name('S'),"SAFE")==0);
 assert(std::strcmp(rmc_nav_name('C'),"CAUTION")==0);
 assert(std::strcmp(rmc_nav_name('U'),"UNSAFE")==0);
 assert(std::strcmp(rmc_nav_name('A'),"OTHER")==0); // not FAA mode

 // Old RMC variant ends after magnetic-variation direction; absent mode/nav
 // are not the same as explicitly empty fields.
 const std::string legacy=checksummed(
  "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W");
 assert(parse(legacy.c_str(),f));
 assert(f.date_quality==RMC_OK&&f.day==23&&f.month==3&&f.year2==94);
 assert(f.variation_dir=='W'&&f.mode_quality==RMC_MISSING&&f.nav_quality==RMC_MISSING);
 assert(f.checksum_ok);

 // Full sentence with empty magnetic variation and E/W fields is not CUT.
 const std::string empty=checksummed(
  "$GPRMC,150442.000,A,1020.12345,N,02030.54321,E,0.2,147.9,150124,,,A,V");
 assert(parse(empty.c_str(),f));
 assert(f.date_quality==RMC_OK&&f.variation_quality==RMC_EMPTY);
 assert(f.variation_dir_quality==RMC_EMPTY);
 assert(f.mode_quality==RMC_OK&&f.nav_quality==RMC_OK&&f.checksum_ok);

 const char* cut_date="$GPRMC,150442.000,A,1020.12345,N,02030.54321,E,0.2,147.9,1501";
 assert(parse(cut_date,f));
 assert(f.course_present&&f.date_quality==RMC_CUT&&!f.sentence_ended);
 assert(f.sentence_truncated&&f.variation_quality==RMC_CUT);

 const char* cut_variation="$GPRMC,150442.000,A,1020.12345,N,02030.54321,E,0.2,147.9,150124,13";
 assert(parse(cut_variation,f));
 assert(f.date_quality==RMC_OK&&f.variation_quality==RMC_CUT);
 assert(f.variation_dir_quality==RMC_CUT); // following fields inaccessible after cut

 const std::string bad_date=checksummed(
  "$GPRMC,150442.000,A,1020.12345,N,02030.54321,E,0.2,147.9,321399,,,A,V");
 assert(parse(bad_date.c_str(),f));
 assert(f.valid&&f.date_quality==RMC_BAD&&f.checksum_ok);

 // A missing/truncated checksum cannot be reported as verified.
 const std::string truncated_cs=full.substr(0,full.find('*')+2);
 assert(rmc_parse_prefix(truncated_cs.data(),truncated_cs.size(),f));
 assert(f.checksum_seen&&!f.checksum_complete&&!f.checksum_ok);
 assert(f.sentence_truncated);

 // If the checksum is bad, record the mismatch instead of claiming success.
 std::string corrupted=full;
 corrupted[corrupted.find("150124")]='2';
 assert(parse(corrupted.c_str(),f));
 assert(f.checksum_complete&&!f.checksum_ok);

 // The real INC packet is ~660 bytes and may contain further NMEA sentences.
 // Decoder must stop at the FIRST RMC line and not use following sentence data.
 uint8_t large[663]{};
 large[0]=large[1]=large[2]=0xff;large[3]=8;large[4]=0x41;
 std::memcpy(large+9,full.data(),full.size());
 const char* after="$GPGGA,001122.00,...\r\n";
 std::memcpy(large+9+full.size(),after,std::strlen(after));
 assert(rmc_parse_inc_scc(large,sizeof(large),f));
 assert(f.packet_bytes==sizeof(large)&&f.rmc_bytes==full.find('*')+3);
 assert(f.date_quality==RMC_OK&&f.mode=='A'&&f.nav_status=='V'&&f.checksum_ok);
 assert(f.sentence_ended&&!f.sentence_truncated);

 puts("PASS: RMC full date/mag/mode/nav/checksum, 64B truncation, 663B INC and negative cases");
}


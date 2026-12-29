#include "vehicle_tilt.h"
#include "vitara_assets.h"
#include "vitara_cache.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
static bool near(double a,double b,double err=0.02){return std::fabs(a-b)<err;}
int main(){
 VehicleTilt tilt{};
 vehicle_tilt_init(tilt);
 assert(tilt.frame.valid);
 assert(vehicle_tilt_process_raw(tilt,2038,1543,1162,1000));
 assert(near(tilt.pitch,0));assert(near(tilt.roll,0));
 assert(vehicle_tilt_process_raw(tilt,2038,1464,1214,2000));
 // Immediate unfiltered physical angle (no artwork or numeric EMA).
 assert(near(tilt.pitch,-5.318820430970976));
 assert(near(tilt.roll,0));
 VehicleTilt rear{};vehicle_tilt_init(rear);
 assert(vehicle_tilt_process_raw(rear,2038,1464,1214,1000));
 assert(near(rear.pitch,-5.318820430970976));assert(near(rear.roll,0));
 VehicleTilt left{};vehicle_tilt_init(left);
 assert(vehicle_tilt_process_raw(left,2097,1506,1193,1000));
 assert(near(left.pitch,-2.688495520906726));assert(near(left.roll,3.3340471362572894));
 // Header 06 41 / subtype 0d; 01 pulse record + 04 accelerometer record.
 const uint8_t packet[]={
  0xff,0xff,0xff,0x06,0x41,0x0d,0,
  1,0,0,0,0x19,0,1,
  4,1,0,0,0xf6,0x07,0x07,0x06,0x8a,0x04
 };
 // 0x07f6 =2038, 0x0607=1543, 0x048a=1162
 VehicleTilt stream{};vehicle_tilt_init(stream);
 assert(vehicle_tilt_parse_inc(stream,packet,sizeof(packet),5000));
 assert(stream.accel_samples==1);
 assert(stream.last_accel_ms==5000);
 assert(near(stream.pitch,0));assert(near(stream.roll,0));
 assert(!vehicle_tilt_parse_inc(stream,packet,sizeof(packet)-2,5100));
 assert(stream.accel_samples==1);assert(stream.parse_errors==1);
 // Pixel-level rotation checks, opaque red marker in a transparent 5x5 image.
 VitaraAsset asset{};
 uint32_t buf[25]{};
 buf[2]=0xffff0000u; // top midpoint
 asset.pixels=buf;asset.width=5;asset.height=5;asset.loaded=true;
 uint32_t fb[20*20];
 for(auto& v:fb)v=0xff000000u;
 vitara_draw_rotated(fb,20,20,asset,7,13,0);
 assert(fb[8*20+9]==0xffff0000u);
 for(auto& v:fb)v=0xff000000u;
 vitara_draw_rotated(fb,20,20,asset,7,13,90);
 // Angle clamp is +/-40, and the center-top marker should shift right.
 bool shifted=false;
 for(int y=7;y<15;++y)for(int x=10;x<15;++x)
  if((fb[y*20+x]&0x00ff0000u)!=0)shifted=true;
 assert(shifted);
 // Image cache must not recompute for <=0.15-degree changes.
 VitaraRotationCache cache{};
 VitaraAsset source{};
 uint32_t red[25]{};
 red[2]=0xffff0000u;
 source.pixels=red;source.width=5;source.height=5;source.loaded=true;
 assert(vitara_cache_build(cache,source,20,20,7,13,4.0));
 assert(cache.valid&&near(cache.angle,4.0));
 assert(!vitara_cache_needs_update(cache,4.14));
 assert(vitara_cache_needs_update(cache,4.16));
 assert(vitara_cache_build(cache,source,20,20,7,13,4.14));
 assert(near(cache.angle,4.0)); // unchanged inside deadband
 assert(vitara_cache_build(cache,source,20,20,7,13,4.16));
 assert(near(cache.angle,4.16));
 uint32_t dest[400];
 for(auto& v:dest)v=VITARA_MAIN_BACKGROUND;
 vitara_cache_blit(dest,20,20,cache);
 bool colored=false;
 for(const auto v:dest)if(v!=VITARA_MAIN_BACKGROUND)colored=true;
 assert(colored);
 vitara_cache_release(cache);
 assert(!cache.valid&&cache.pixels==nullptr);
 puts("PASS SCC 06 41 raw calibration (no smoothing), >0.15-degree cache deadband, rotations");
 return 0;
}


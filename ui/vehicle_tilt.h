#pragma once
// Experimental SLDA INC-SCC accelerometer vehicle-frame projection.
// Exact basis construction and pitch/roll equations from slda_inc_scc_live.py
// (2026-11-15), with nominal KDS accel center/gain.
// This is gravity-only static attitude, NOT a factory runtime-calibrated
// orientation and NOT reliable under acceleration/turning/rocking.
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <cstdio>
struct VehicleVec3 {double x=0,y=0,z=0;};
inline VehicleVec3 vv_sub(VehicleVec3 a,VehicleVec3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline VehicleVec3 vv_mul(VehicleVec3 a,double b){return {a.x*b,a.y*b,a.z*b};}
inline double vv_dot(VehicleVec3 a,VehicleVec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline VehicleVec3 vv_cross(VehicleVec3 a,VehicleVec3 b){
 return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
inline bool vv_unit(VehicleVec3 a,VehicleVec3& result){
 const double d=std::sqrt(vv_dot(a,a));
 if(!std::isfinite(d)||d<1e-10)return false;
 result=vv_mul(a,1.0/d);return true;
}
static constexpr double VEHICLE_ACCEL_CENTER=2048.0;
static constexpr double VEHICLE_ACCEL_GAIN=104.41796875;
static constexpr double VEHICLE_RAD_TO_DEG=57.295779513082320876;
struct VehicleFrame {
 VehicleVec3 longitudinal{},lateral{},up{};
 bool valid=false;
};
inline VehicleVec3 vehicle_convert_raw(uint16_t a,uint16_t b,uint16_t c){
 return {(double(a)-VEHICLE_ACCEL_CENTER)/VEHICLE_ACCEL_GAIN,
         (double(b)-VEHICLE_ACCEL_CENTER)/VEHICLE_ACCEL_GAIN,
         (double(c)-VEHICLE_ACCEL_CENTER)/VEHICLE_ACCEL_GAIN};
}
inline bool vehicle_frame_init(VehicleFrame& frame){
 // Level / rear up / left-rear up: experimental vehicle calibration,
 // sampled from the same physical installation as the Python monitor.
 const VehicleVec3 level_raw=vehicle_convert_raw(2038,1543,1162);
 const VehicleVec3 rear_raw=vehicle_convert_raw(2038,1464,1214);
 const VehicleVec3 left_raw=vehicle_convert_raw(2097,1506,1193);
 VehicleVec3 level{},rear{},left{};
 if(!vv_unit(level_raw,level)||!vv_unit(rear_raw,rear)||!vv_unit(left_raw,left))return false;
 // Rear-up is nose-down, therefore level minus rear is vehicle +X.
 VehicleVec3 delta=vv_sub(level,rear);
 VehicleVec3 longitudinal{};
 if(!vv_unit(vv_sub(delta,vv_mul(level,vv_dot(delta,level))),longitudinal))return false;
 VehicleVec3 lateral{};
 if(!vv_unit(vv_cross(level,longitudinal),lateral))return false;
 if(!vv_unit(vv_cross(lateral,level),longitudinal))return false;
 if(vv_dot(left,lateral)<0)return false;
 frame.longitudinal=longitudinal;frame.lateral=lateral;frame.up=level;
 frame.valid=true;return true;
}
struct VehicleTilt {
 VehicleFrame frame{};
 double pitch=0,roll=0; // exact Python-equivalent angles
 uint64_t last_accel_ms=0;
 unsigned accel_samples=0,parse_errors=0;
 bool has_accel=false,dirty=false;
};
inline void vehicle_tilt_init(VehicleTilt& tilt){
 tilt.frame.valid=vehicle_frame_init(tilt.frame);
 if(!tilt.frame.valid)fputs("VEHICLE TILT: invalid experimental calibration\n",stderr);
}
inline bool vehicle_tilt_process_raw(VehicleTilt& tilt,uint16_t a,uint16_t b,uint16_t c,uint64_t now){
 if(!tilt.frame.valid)return false;
 VehicleVec3 v{};
 if(!vv_unit(vehicle_convert_raw(a,b,c),v))return false;
 const double x=vv_dot(v,tilt.frame.longitudinal);
 const double y=vv_dot(v,tilt.frame.lateral);
 const double z=vv_dot(v,tilt.frame.up);
 const double pitch=std::atan2(x,z)*VEHICLE_RAD_TO_DEG;
 const double roll=std::atan2(y,std::hypot(x,z))*VEHICLE_RAD_TO_DEG;
 if(!std::isfinite(pitch)||!std::isfinite(roll))return false;
 // Reject clearly non-gravity readings but leave calibration unchanged.
 const double magnitude=std::sqrt(vv_dot(vehicle_convert_raw(a,b,c),
                                         vehicle_convert_raw(a,b,c)));
 if(magnitude<6.0||magnitude>14.0)return false;
 // No low-pass: publish the exact Python-equivalent calibrated angles.
 // Drawing-rate / 0.15 degree deadband is applied against the *last
 // rendered* image in the UI, not against the previous sensor sample.
 if(!tilt.has_accel||pitch!=tilt.pitch||roll!=tilt.roll)
  tilt.dirty=true;
 tilt.pitch=pitch;tilt.roll=roll;
 tilt.has_accel=true;tilt.last_accel_ms=now;++tilt.accel_samples;
 if(tilt.accel_samples==1||tilt.accel_samples%500==0)
  fprintf(stderr,"VEHICLE TILT samples=%u pitch=%+.2f roll=%+.2f deg (experimental level reference)\n",
    tilt.accel_samples,tilt.pitch,tilt.roll);
 return true;
}
// Parse SCC 06 41 record 04 at offset 7, packed [type:1,tick:3,payload:6].
// The stream also carries odometer type01, gyro type02, temp type03.
inline bool vehicle_tilt_parse_inc(VehicleTilt& tilt,const uint8_t* b,size_t n,uint64_t now){
 if(n<7||b[0]!=0xff||b[1]!=0xff||b[2]!=0xff||
    b[3]!=0x06||b[4]!=0x41||b[6]!=0 ||
    (b[5]!=0x0d&&b[5]!=0x0e&&b[5]!=0x0f))return false;
 size_t pos=7;bool updated=false;
 while(pos<n){
  const uint8_t type=b[pos];
  const unsigned len=type==1?3:type==2?6:type==3?2:type==4?6:0;
  if(!len||pos+4+len>n){++tilt.parse_errors;break;}
  if(type==4){
   const uint8_t* p=b+pos+4;
   const uint16_t a=uint16_t(p[0])|uint16_t(uint16_t(p[1])<<8);
   const uint16_t bb=uint16_t(p[2])|uint16_t(uint16_t(p[3])<<8);
   const uint16_t c=uint16_t(p[4])|uint16_t(uint16_t(p[5])<<8);
   updated=vehicle_tilt_process_raw(tilt,a,bb,c,now)||updated;
  }
  pos+=4+len;
 }
 return updated;
}


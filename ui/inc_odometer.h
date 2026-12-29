#pragma once
// Experimental passive vehicle speed from INC-SCC 06 41 type-01 records.
// Verified by Linux factory reader: payload u16le pulse counter modulo
// 1024, then direction enumeration 1=forward selection / 2=reverse selection.
// The selection is NOT verified measured actual direction.
// Historical live rolling showed a constant counter; report NO PULSES
// rather than treating it as a proved zero speed.
// Nominal 2.548 pulses/m is an UNVALIDATED speed-input scale, not a verified
// calibration of this particular type-01 channel. Compare against GNSS/CAN.
#include <cstdint>
#include <cstddef>
#include <cmath>
struct IncOdometer {
 static constexpr double PULSES_PER_METRE=2.548;
 static constexpr uint32_t CLOCK_MOD=1u<<24;
 static constexpr uint32_t COUNTER_MOD=1024u;
 static constexpr uint32_t WINDOW_MS=1000;
 // Allow short receive/render scheduling gaps; report >1.2 s as stale.
 static constexpr uint32_t STALE_MS=1200;
 static constexpr uint32_t EXPECTED_PERIOD_MS=70;
 static constexpr uint32_t GAP_WARN_MS=250;
 // Bounded recovery across receive stalls; 3s at 130 km/h is ~276
 // pulses with the provisional scale, below the 512-count ambiguity.
 static constexpr uint32_t MAX_RECOVER_GAP_MS=3000;
 struct Sample {uint32_t tick=0;uint32_t total=0;};
 Sample samples[32]{};
 unsigned head=0,count=0;
 uint16_t last_counter=0;
 uint32_t last_tick=0,total=0;
 uint64_t last_receive_ms=0;
 double kmh=0;
 unsigned packets=0,pulse_events=0,invalid=0,clock_resets=0;
 unsigned host_gaps=0,max_host_gap_ms=0,tick_gaps=0,max_tick_gap_ms=0;
 bool initialized=false,ready=false,dirty=false;
 uint8_t reverse_select=0;
};
// Distance travelled since this CANly process first observed a valid
// odometer record. Both forward and reverse pulse increments contribute:
// this is a trip-distance meter, not signed displacement. Does not
// persist over service restarts and relies on an uncalibrated pulse scale.
inline double inc_odo_trip_km(const IncOdometer& o){
 return double(o.total)/(IncOdometer::PULSES_PER_METRE*1000.0);
}
inline uint32_t inc_odo_elapsed(uint32_t now,uint32_t then){
 return (now-then)&(IncOdometer::CLOCK_MOD-1);
}
inline bool inc_odo_fresh(const IncOdometer& o,uint64_t now){
 return o.initialized&&now>=o.last_receive_ms&&now-o.last_receive_ms<IncOdometer::STALE_MS;
}
// The one-second speed estimator needs warm-up, but zero pulses during
// that period are normal stationary readings, NOT missing data.
// Return false only before receiving any valid odometer record or when
// a previously nonzero speed has been stale beyond the brief grace window.
inline bool inc_odo_display_speed(const IncOdometer& o,uint64_t now,double& kmh){
 kmh=0.0;
 if(!o.initialized)return false;
 if(!inc_odo_fresh(o,now) && o.kmh>0.05)return false;
 if(o.ready&&inc_odo_fresh(o,now))kmh=o.kmh;
 return true;
}
inline bool inc_odo_receive(IncOdometer& o,uint16_t pulse,uint8_t selection,
                            uint32_t tick,uint64_t receive_ms){
 ++o.packets;
 tick&=IncOdometer::CLOCK_MOD-1;
 if(selection!=1&&selection!=2){++o.invalid;return false;}
 if(o.initialized&&receive_ms>=o.last_receive_ms){
  const uint64_t gap=receive_ms-o.last_receive_ms;
  if(gap>o.max_host_gap_ms)
   o.max_host_gap_ms=gap>UINT32_MAX?UINT32_MAX:uint32_t(gap);
  if(gap>IncOdometer::GAP_WARN_MS)++o.host_gaps;
 }
 const bool direction_changed=o.initialized&&o.reverse_select!=selection;
 o.reverse_select=selection;
 if(direction_changed)o.dirty=true;
 pulse&=1023;
 if(!o.initialized){
  o.initialized=true;o.last_counter=pulse;o.last_tick=tick;
  o.last_receive_ms=receive_ms;o.samples[0]={tick,0};o.count=1;o.head=1;
  o.dirty=true;return true;
 }
 const uint32_t dt=inc_odo_elapsed(tick,o.last_tick);
 if(dt>o.max_tick_gap_ms)o.max_tick_gap_ms=dt;
 if(dt>IncOdometer::GAP_WARN_MS && dt<=IncOdometer::MAX_RECOVER_GAP_MS)++o.tick_gaps;
 // The embedded timebase is ~1 ms; reject duplicates/out-of-order and
 // very long discontinuities rather than generating speed spikes.
 // Bounded gaps still recover pulse increments for trip distance.
 if(dt==0||dt>IncOdometer::MAX_RECOVER_GAP_MS){
  if(dt>IncOdometer::MAX_RECOVER_GAP_MS)++o.clock_resets;
  o.last_counter=pulse;o.last_tick=tick;o.last_receive_ms=receive_ms;
  o.head=0;o.count=1;o.samples[0]={tick,o.total};o.head=1;
  o.ready=false;o.kmh=0;o.dirty=true;return true;
 }
 const uint32_t delta=(uint32_t(pulse)+IncOdometer::COUNTER_MOD-
                       uint32_t(o.last_counter))%IncOdometer::COUNTER_MOD;
 // Counter is expected to advance monotonically; a > half-range jump
 // is ambiguous even with 70ms samples. Drop it and reset the window.
 if(delta>511){
  ++o.clock_resets;
  o.last_counter=pulse;o.last_tick=tick;o.last_receive_ms=receive_ms;
  o.head=0;o.count=1;o.samples[0]={tick,o.total};o.head=1;
  o.ready=false;o.kmh=0;o.dirty=true;return true;
 }
 if(delta){++o.pulse_events;o.total+=delta;}
 o.last_counter=pulse;o.last_tick=tick;o.last_receive_ms=receive_ms;
 o.samples[o.head]={tick,o.total};
 o.head=(o.head+1)%32;
 if(o.count<32)++o.count;
 // Use the oldest sample within ~1s; on start-up require at least 700ms
 // to avoid interpreting a single pulse over a short 70ms interval.
 bool found=false;
 uint32_t best_dt=0,best_total=0;
 for(unsigned i=0;i<o.count;++i){
  const auto& s=o.samples[i];
  uint32_t age=inc_odo_elapsed(tick,s.tick);
  if(age<=IncOdometer::WINDOW_MS&&age>best_dt){
   found=true;best_dt=age;best_total=s.total;
  }
 }
 const bool was_ready=o.ready;
 const double previous=o.kmh;
 o.ready=found&&best_dt>=700;
 if(o.ready)
  o.kmh=(double(o.total-best_total)/IncOdometer::PULSES_PER_METRE)*
        (3600.0/double(best_dt));
 else o.kmh=0;
 if(was_ready!=o.ready||std::fabs(o.kmh-previous)>=0.1||delta)
  o.dirty=true;
 return true;
}
inline bool inc_odo_parse(IncOdometer& odo,const uint8_t* p,size_t n,
                           uint64_t receive_ms){
 if(n<7||p[0]!=0xff||p[1]!=0xff||p[2]!=0xff||
    p[3]!=0x06||p[4]!=0x41||p[6]!=0||
    (p[5]!=0x0d&&p[5]!=0x0e&&p[5]!=0x0f))return false;
 // Pass 1: validate the ENTIRE container before touching odometer
 // state. A truncated tail must never partially update speed/trip.
 size_t pos=7;
 while(pos<n){
  if(n-pos<4){++odo.invalid;return false;}
  const uint8_t kind=p[pos];
  const size_t payload=kind==1?3:kind==2?6:kind==3?2:kind==4?6:0;
  if(!payload||payload>n-pos-4){++odo.invalid;return false;}
  if(kind==1&&(p[pos+6]!=1&&p[pos+6]!=2)){
   ++odo.invalid;return false;
  }
  pos+=4+payload;
 }
 // Pass 2: all records have valid boundaries and direction codes.
 pos=7;
 bool hit=false;
 while(pos<n){
  const uint8_t kind=p[pos];
  const size_t payload=kind==1?3:kind==2?6:kind==3?2:6;
  if(kind==1){
   const uint32_t tick=uint32_t(p[pos+1])|
     (uint32_t(p[pos+2])<<8)|(uint32_t(p[pos+3])<<16);
   const uint16_t count=uint16_t(p[pos+4])|(uint16_t(p[pos+5])<<8);
   hit=inc_odo_receive(odo,count,p[pos+6],tick,receive_ms)||hit;
  }
  pos+=4+payload;
 }
 return hit;
}


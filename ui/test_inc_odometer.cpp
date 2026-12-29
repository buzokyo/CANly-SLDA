#include "inc_odometer.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdint>

static void feed(IncOdometer& o,unsigned counter,unsigned direction,
                 uint32_t tick,uint64_t host_ms){
 assert(inc_odo_receive(o,uint16_t(counter),uint8_t(direction),tick,host_ms));
}
static bool near(double a,double b,double tolerance=0.08){
 return std::fabs(a-b)<tolerance;
}
int main(){
 IncOdometer o{};
 double shown=-1;
 assert(!inc_odo_display_speed(o,0,shown));
 assert(!inc_odo_fresh(o,0));
 feed(o,1,1,10000,2000);
 assert(o.initialized&&!o.ready&&o.kmh==0);
 assert(inc_odo_display_speed(o,2000,shown)&&shown==0.0);
 assert(inc_odo_display_speed(o,2600,shown)&&shown==0.0);
 // The first pulse is not a false unavailable reading during warm-up.
 feed(o,1,1,10070,2070);
 assert(inc_odo_display_speed(o,2080,shown)&&shown==0.0);
 assert(inc_odo_fresh(o,2200));
 // Last sample arrived at host t=2070; freshness is strictly <1200 ms.
 assert(inc_odo_fresh(o,3269));
 assert(!inc_odo_fresh(o,3270));
 // 1 second / 10 pulses gives 14.129 km/h at 2.548 pulses/m.
 for(unsigned i=1;i<=10;++i)
  feed(o,1+i,1,10000+i*100,2000+i*100);
 assert(o.ready&&near(o.kmh,10.0/2.548*3.6));
 assert(inc_odo_display_speed(o,3000,shown)&&near(shown,o.kmh)); 
 // Brief 1s reception stall should not turn a recent speed into dashes.
 assert(inc_odo_display_speed(o,4000,shown));
 assert(!inc_odo_display_speed(o,4200,shown));
 assert(o.total==10&&o.pulse_events==10);
 assert(near(inc_odo_trip_km(o),10.0/(2.548*1000.0),1e-8));

 // Rate goes to zero after a full window with no new pulses.
 for(unsigned i=11;i<=22;++i)
  feed(o,11,1,10000+i*100,2000+i*100);
 assert(o.ready&&near(o.kmh,0));
 // A skipped packet burst must not throw away 1-3 seconds of
 // accumulated distance. The speed window may re-warm, while the
 // continuously modulo-incrementing counter still preserves trip pulses.
 IncOdometer gap{};
 feed(gap,700,1,1000,1000);
 feed(gap,710,1,1700,1700);
 feed(gap,740,1,3200,3200); // 1.5 s receiver stall, 30 pulses
 assert(gap.total==40&&gap.clock_resets==0);
 assert(gap.host_gaps>=2&&gap.tick_gaps>=2);
 assert(gap.max_host_gap_ms==1500&&gap.max_tick_gap_ms==1500);
 feed(gap,760,1,6800,6800); // >3s: now ambiguous; drop increment
 assert(gap.total==40&&gap.clock_resets==1);
 // Counter modulo 1024 transition 1023->0.
 IncOdometer wrap{};
 feed(wrap,1022,1,0xFFFF00,1000);
 feed(wrap,1023,1,0xFFFF64,1100);
 feed(wrap,0,1,0xFFFFC8,1200);
 feed(wrap,1,2,0x00002C,1300);
 assert(wrap.total==3);
 assert(near(inc_odo_trip_km(wrap),3.0/(2.548*1000.0),1e-8));

 assert(wrap.reverse_select==2); // gear selection, NOT true motion direction
 assert(wrap.clock_resets==0);
 // Reject out-of-order/implausibly large backward counter jumps.
 feed(wrap,900,2,0x000090,1400);
 assert(wrap.clock_resets==1&&!wrap.ready&&wrap.total==3);
 // Decode multiple records sharing one 06 41 container.
 const uint8_t packet[]={
  0xff,0xff,0xff,0x06,0x41,0x0d,0,
  1,0x10,0x27,0,0x20,0,1, // tick 10000; count 32
  4,0x1a,0x27,0,0xf6,7,7,6,0x8a,4,
  1,0x54,0x27,0,0x21,0,2 // tick 10068; count 33
 };
 IncOdometer parsed{};
 assert(inc_odo_parse(parsed,packet,sizeof(packet),5000));
 assert(parsed.packets==2&&parsed.total==1&&parsed.reverse_select==2);
 // Truncated final record must reject the *entire* packet without
 // changing the previously calculated trip/speed/counter state.
 const uint32_t before_total=parsed.total;
 const unsigned before_packets=parsed.packets;
 const uint16_t before_counter=parsed.last_counter;
 const uint32_t before_tick=parsed.last_tick;
 const double before_kmh=parsed.kmh;
 assert(!inc_odo_parse(parsed,packet,sizeof(packet)-1,5100));
 assert(parsed.invalid==1);
 assert(parsed.total==before_total&&parsed.packets==before_packets);
 assert(parsed.last_counter==before_counter&&parsed.last_tick==before_tick);
 assert(parsed.kmh==before_kmh);
 // A short trailing fragment (<4 bytes) must also fail atomically.
 const uint8_t trailing[]={0xff,0xff,0xff,0x06,0x41,0x0d,0,0xaa};
 assert(!inc_odo_parse(parsed,trailing,sizeof(trailing),5200));
 assert(parsed.invalid==2&&parsed.packets==before_packets);
 // A later invalid direction must not apply an earlier valid pulse.
 uint8_t bad_direction[sizeof(packet)]{};
 for(size_t i=0;i<sizeof(packet);++i)bad_direction[i]=packet[i];
 bad_direction[sizeof(packet)-1]=9;
 assert(!inc_odo_parse(parsed,bad_direction,sizeof(bad_direction),5300));
 assert(parsed.invalid==3&&parsed.total==before_total);
 assert(parsed.last_counter==before_counter);
 // Invalid direction never masquerades as a physical pulse.
 IncOdometer invalid{};
 assert(!inc_odo_receive(invalid,100,0,1,100));
 assert(!invalid.initialized&&invalid.invalid==1);
 // Trip is accumulated from valid forward-moving counter increments.
 // Reverse selection does not subtract traveled distance; pauses,
 // missing data, and service restarts cannot invent extra distance.
 IncOdometer trip{};
 assert(inc_odo_trip_km(trip)==0);
 feed(trip,400,1,100,1000);
 feed(trip,655,1,170,1070);
 assert(trip.total==255);
 assert(near(inc_odo_trip_km(trip),255.0/2548.0,1e-8));
 feed(trip,655,2,240,1140);
 assert(trip.total==255);
 assert(near(inc_odo_trip_km(trip),255.0/2548.0,1e-8));

 puts("PASS INC odometer: pulse/direction parsing, 1s speed, session trip distance, zero decay, 1024/24-bit wrap, freshness and malformed record");
}


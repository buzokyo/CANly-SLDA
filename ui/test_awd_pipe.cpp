#include <cassert>
#include <cstdio>
#include "usb_can_ui.h"
int main(){
 UsbCanUi u;u.last_tick=100;
 u.parse("AWD 2 128 860 0");
 assert(u.awd_mode==2&&u.awd_ratio==128&&u.awd_current==860&&u.awd_warning==0&&u.last_awd==100&&u.dirty);
 u.dirty=false;u.last_tick=200;u.parse("AWD 2 128 860 0");assert(!u.dirty&&u.last_awd==200);
 u.parse("AWD 4 128 860 0");u.parse("AWD 2 256 860 0");u.parse("AWD 2 128 5120 0");u.parse("AWD 2 128 860 32");u.parse("AWD 2 0 0 0 garbage");
 assert(u.awd_mode==2&&u.awd_ratio==128&&u.awd_current==860&&!u.dirty);
 u.parse("CLUSTER 3 1900 327 48 1");u.parse("HUD 42 87 61 0 0 85 61 388 30");
 assert(u.dash_rpm==1900&&u.dash_trip==327&&u.trip_uncertain&&u.dash_avg==61&&u.awd_ratio==128);
 u.parse("AWD 2 -1 860 0");assert(u.awd_ratio==-1&&u.awd_mode==2);
 u.parse("AWD -1 128 -1 -1");assert(u.awd_mode==-1&&u.awd_ratio==128);
 u.parse("AWD -1 -1 -1 -1");assert(u.awd_mode==-1&&u.awd_ratio==-1&&u.awd_current==-1&&u.awd_warning==-1);
 u.dirty=false;u.parse("TORQUE 59");assert(u.rear_torque_percent==59&&u.dirty);
 u.dirty=false;u.parse("TORQUE 59");assert(!u.dirty);
 u.parse("TORQUE 101");u.parse("TORQUE -1");u.parse("TORQUE 0 garbage");
 assert(u.rear_torque_percent==59&&!u.dirty);
 u.parse("AWD -1 -1 -1 -1");assert(u.rear_torque_percent==59);
 u.parse("TORQUE 0");assert(u.rear_torque_percent==0&&u.dirty);
 puts("AWD PIPE PASS: valid/stale/malformed values and existing HUD/CLUSTER isolation");
}


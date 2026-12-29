#include <cassert>
#include <cstdio>
#include <usb_can_ui.h>
#include <cluster_graphics.h>
int main(){
 UsbCanUi u;
 u.last_tick=100;
 u.parse("HUD 78 87 72 1 0 78 56 486 30");
 u.parse("CLUSTER 4 2200 124 92 0");
 assert(u.dash_speed==78&&u.dash_gear==4&&u.dash_rpm==2200&&u.dash_trip==124&&u.dash_minutes==92&&u.last_cluster==100&&!u.trip_uncertain);
 u.dirty=false;u.last_tick=200;u.parse("CLUSTER 4 2200 124 92 0");assert(!u.dirty&&u.last_cluster==200);
 u.parse("CLUSTER 9 2200 124 92 0");assert(u.dash_gear==4);
 u.parse("CLUSTER 0 -1 -1 -1 1");assert(u.dash_rpm==-1&&u.dash_trip==-1&&u.trip_uncertain);
 static uint32_t pixels[800*480+2];pixels[0]=0x12345678;pixels[800*480+1]=0x9abcdef0;
 cluster_decode(pixels+1);assert(pixels[0]==0x12345678&&pixels[800*480+1]==0x9abcdef0);
 for(unsigned i=1;i<=800*480;i++)assert((pixels[i]>>24)==255);
 puts("CLUSTER PIPE AND RESOURCE PASS: decoding, update suppression, bounds and raster");
}


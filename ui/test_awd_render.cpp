#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include "torque_bars.h"
struct Ui{int pid=1,hud=1,awd_mode=2,awd_ratio=110,awd_warning=0,awd_current=860,dash_speed=42,dash_ect=87,dash_fuel=61,dash_gear=3,dash_rpm=1900,dash_up=0,dash_down=0,dash_avg=61,dash_range=388,dash_inst=85;unsigned rear_torque_percent=40;uint64_t last_awd=10;long long dash_minutes=48,dash_trip=327;}usb_can;
static int bars=0,lit=0,picture=-1;
void label_centered(int,int,int,int,const char*,int,uint32_t){} void label(int,int,const char*,int,uint32_t){} void dash_right(int,int,const char*,int,uint32_t){}
void rect(int x,int y,int,int h,uint32_t c){if(x>=613&&x<=752&&y>=182&&y<=329&&h==4){++bars;if(c==0xff58ddf8u)++lit;}}
void cluster_gauge(int,int,bool){} void dash_triangle(int,int,int,int,bool,uint32_t){} void cluster_bar(int,int,int,int){} void awd_picture(int level){picture=level;}
void draw(bool fresh,bool ext,bool controls,uint64_t now){uint32_t white=0,sub=0,cyan=0,green=0;bars=lit=0;picture=-1;
#include "awd_hud_render.inc"
 assert(bars==32&&lit==16);
}
int main(){draw(true,true,false,100);assert(picture==3);draw(true,true,true,100);assert(picture==3);draw(false,false,true,2000);assert(picture==0);usb_can.awd_ratio=255;draw(true,true,false,100);assert(picture==8);puts("PASS: permanent bars, controls and stale states, original highlight levels");}


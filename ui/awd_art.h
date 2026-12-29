#pragma once
#include <stdint.h>
#define AWD_ART_W 116
#define AWD_ART_H 210
// Public snapshot: original schematic, not the private raster artwork.
static inline uint32_t awd_rgb(unsigned i,int level){
 unsigned x=i%AWD_ART_W,y=i/AWD_ART_W;
 if(level<0)level=0;
 if(level>8)level=8;
 const bool wheel=((x>=12&&x<30)||(x>=86&&x<104))&&((y>=20&&y<55)||(y>=155&&y<190));
 const bool body=x>=37&&x<79&&y>=14&&y<196;
 const bool axle=x>=25&&x<92&&((y>=34&&y<41)||(y>=169&&y<176));
 const bool shaft=x>=55&&x<62&&y>=40&&y<170;
 if(wheel)return 0xff7c9aae;
 if(axle||shaft)return (y>105||shaft)?(0xff294457u+((unsigned)level*12u<<8)):0xff65d9ed;
 if(body)return 0xff1b3548;
 return 0xff0b1724;
}

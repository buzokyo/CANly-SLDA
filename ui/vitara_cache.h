#pragma once
// Cache expensive bilinear-rotated artwork, leaving touch-driven redraws cheap.
// Each source angle is rebuilt only when the last-rendered angle differs by
// more than 0.15 degrees. Original artwork and SHM presentation are unchanged.
#include "vitara_assets.h"
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <algorithm>
struct VitaraRotationCache {
 uint32_t* pixels=nullptr;
 int screen_w=0,screen_h=0;
 int left=0,top=0,right=0,bottom=0;
 double angle=0;
 bool valid=false;
};
static constexpr double VITARA_REDRAW_DEGREES=0.15;
static constexpr uint32_t VITARA_MAIN_BACKGROUND=0xff0a1018u;
inline void vitara_cache_release(VitaraRotationCache& c){
 free(c.pixels);c.pixels=nullptr;
 c.screen_w=0;c.screen_h=0;c.valid=false;
}
inline bool vitara_cache_needs_update(const VitaraRotationCache& c,
                                     double angle){
 return !c.valid||!std::isfinite(angle)||
        std::fabs(c.angle-angle)>VITARA_REDRAW_DEGREES;
}
inline bool vitara_cache_build(VitaraRotationCache& c,
     const VitaraAsset& asset,int screen_w,int screen_h,
     int x,int baseline,double degrees){
 if(!asset.loaded||screen_w<=0||screen_h<=0||!std::isfinite(degrees))return false;
 const size_t count=size_t(screen_w)*size_t(screen_h);
 if(!c.pixels||c.screen_w!=screen_w||c.screen_h!=screen_h){
  free(c.pixels);
  c.pixels=static_cast<uint32_t*>(malloc(count*sizeof(uint32_t)));
  c.screen_w=screen_w;c.screen_h=screen_h;c.valid=false;
  if(!c.pixels)return false;
 }
 if(!vitara_cache_needs_update(c,degrees))return true;
 // Transparent/untouched pixels are zero; the source renderer overwrites
 // only occupied pixels. Use the actual UI background for correct alpha.
 for(size_t i=0;i<count;++i)c.pixels[i]=VITARA_MAIN_BACKGROUND;
 vitara_draw_rotated(c.pixels,screen_w,screen_h,asset,x,baseline,degrees);
 // Bound the cheap compositing pass to a generous rotated image rectangle.
 // Clipping stays safe even for +/-40 degrees and sensor spikes.
 const double capped=std::max(-40.0,std::min(40.0,degrees));
 const double rad=capped*0.01745329251994329577;
 const double cs=std::cos(rad),sn=std::sin(rad);
 const double cx=x+(double(asset.width)-1.0)*0.5;
 const double cy=baseline-(double(asset.height)+1.0)*0.5;
 const double hw=double(asset.width)*0.5,hh=double(asset.height)*0.5;
 const double ex=std::fabs(hw*cs)+std::fabs(hh*sn)+3.0;
 const double ey=std::fabs(hw*sn)+std::fabs(hh*cs)+3.0;
 c.left=std::max(0,int(std::floor(cx-ex)));
 c.top=std::max(0,int(std::floor(cy-ey)));
 c.right=std::min(screen_w,int(std::ceil(cx+ex)));
 c.bottom=std::min(screen_h,int(std::ceil(cy+ey)));
 c.angle=degrees;c.valid=true;
 return true;
}
inline void vitara_cache_blit(uint32_t* dst,int screen_w,int screen_h,
                             const VitaraRotationCache& c){
 if(!c.valid||!dst||c.screen_w!=screen_w||c.screen_h!=screen_h)return;
 for(int y=c.top;y<c.bottom;++y){
  const size_t row=size_t(y)*size_t(screen_w);
  for(int x=c.left;x<c.right;++x){
   const uint32_t color=c.pixels[row+size_t(x)];
   if(color!=VITARA_MAIN_BACKGROUND)
    dst[row+size_t(x)]=color;
  }
 }
}


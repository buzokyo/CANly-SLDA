#pragma once
// Fixed-size, unscaled Vitara artwork for SLDA's XRGB8888 shared-memory display.
// File format: 4 bytes "YFAR", uint16 LE width, uint16 LE height,
//              width*height uint32 LE straight-alpha ARGB8888 pixels.
// No PNG library, image scaling, input routing, or extra ILM surface required.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <algorithm>
struct VitaraAsset {
 uint32_t* pixels=nullptr;
 unsigned width=0,height=0;
 bool loaded=false;
};
inline void vitara_release(VitaraAsset& a){
 free(a.pixels);a.pixels=nullptr;a.width=0;a.height=0;a.loaded=false;
}
inline bool vitara_load(VitaraAsset& a,const char* path,unsigned expected_width){
 vitara_release(a);
 FILE* f=fopen(path,"rb");
 if(!f){fprintf(stderr,"VITARA ASSET missing %s\n",path);return false;}
 unsigned char h[8];
 const bool header=fread(h,1,sizeof(h),f)==sizeof(h) && memcmp(h,"YFAR",4)==0;
 const unsigned w=header?unsigned(h[4])|(unsigned(h[5])<<8):0;
 const unsigned ht=header?unsigned(h[6])|(unsigned(h[7])<<8):0;
 if(!header||w!=expected_width||ht==0||ht>350||w>400){
  fprintf(stderr,"VITARA ASSET bad header %s width=%u height=%u expected=%u\n",path,w,ht,expected_width);
  fclose(f);return false;
 }
 const size_t n=size_t(w)*ht;
 uint32_t* pixels=static_cast<uint32_t*>(malloc(n*sizeof(uint32_t)));
 if(!pixels){fclose(f);return false;}
 const bool complete=fread(pixels,sizeof(uint32_t),n,f)==n && fgetc(f)==EOF;
 fclose(f);
 if(!complete){free(pixels);fprintf(stderr,"VITARA ASSET truncated %s\n",path);return false;}
 a.pixels=pixels;a.width=w;a.height=ht;a.loaded=true;
 fprintf(stderr,"VITARA ASSET loaded %s %ux%u\n",path,w,ht);
 return true;
}
inline uint32_t vitara_over(uint32_t dst,uint32_t src){
 const unsigned a=src>>24;
 if(a==255)return 0xff000000u|(src&0xffffffu);
 if(a==0)return dst;
 const unsigned inv=255-a;
 const unsigned r=(((src>>16)&255)*a+((dst>>16)&255)*inv+127)/255;
 const unsigned g=(((src>>8)&255)*a+((dst>>8)&255)*inv+127)/255;
 const unsigned b=((src&255)*a+(dst&255)*inv+127)/255;
 return 0xff000000u|(r<<16)|(g<<8)|b;
}
inline void vitara_draw(uint32_t* fb,int screen_w,int screen_h,
                        const VitaraAsset& asset,int x,int bottom_y){
 if(!asset.loaded||!fb)return;
 const int y0=bottom_y-int(asset.height);
 for(unsigned row=0;row<asset.height;++row){
  int dy=y0+int(row);
  if(dy<0||dy>=screen_h)continue;
  for(unsigned col=0;col<asset.width;++col){
   int dx=x+int(col);
   if(dx<0||dx>=screen_w)continue;
   const uint32_t src=asset.pixels[size_t(row)*asset.width+col];
   if(src>>24)fb[size_t(dy)*screen_w+dx]=vitara_over(fb[size_t(dy)*screen_w+dx],src);
  }
 }
}

// Rotate at native source resolution using inverse-mapped bilinear sampling.
// No resizing or persistent transformed image buffers. A positive angle is
// clockwise in display coordinates (Y down). The pivot stays at image center.
// Zero-angle path uses the original exact unscaled 1:1 image blit.
inline void vitara_draw_rotated(uint32_t* fb,int screen_w,int screen_h,
   const VitaraAsset& asset,int x,int bottom_y,double degrees){
 if(!asset.loaded||!fb)return;
 if(!std::isfinite(degrees))return;
 if(std::fabs(degrees)<0.005){
  vitara_draw(fb,screen_w,screen_h,asset,x,bottom_y);return;
 }
 // Keep corrupted/live-accelerating sensor inputs from sweeping across UI.
 if(degrees>40.0)degrees=40.0;
 if(degrees< -40.0)degrees= -40.0;
 const double rad=degrees*0.01745329251994329577;
 const double cs=std::cos(rad),sn=std::sin(rad);
 const double cx=x+(double(asset.width)-1.0)*0.5;
 const double cy=bottom_y-(double(asset.height)+1.0)*0.5;
 const double hw=double(asset.width)*0.5,hh=double(asset.height)*0.5;
 const double ex=std::fabs(hw*cs)+std::fabs(hh*sn)+2;
 const double ey=std::fabs(hw*sn)+std::fabs(hh*cs)+2;
 const int left=std::max(0,int(std::floor(cx-ex)));
 const int right=std::min(screen_w,int(std::ceil(cx+ex)));
 const int top=std::max(0,int(std::floor(cy-ey)));
 const int bottom=std::min(screen_h,int(std::ceil(cy+ey)));
 for(int dy=top;dy<bottom;++dy){
  for(int dx=left;dx<right;++dx){
   const double rx=double(dx)-cx,ry=double(dy)-cy;
   const double sx=cs*rx+sn*ry+(double(asset.width)-1.0)*0.5;
   const double sy=-sn*rx+cs*ry+(double(asset.height)-1.0)*0.5;
   if(sx< -1||sy< -1||sx>=double(asset.width)||sy>=double(asset.height))continue;
   const int ix=int(std::floor(sx)),iy=int(std::floor(sy));
   const double fx=sx-ix,fy=sy-iy;
   const double weights[4]={(1-fx)*(1-fy),fx*(1-fy),(1-fx)*fy,fx*fy};
   const int offsets_x[4]={0,1,0,1},offsets_y[4]={0,0,1,1};
   double aa=0,rr=0,gg=0,bb=0;
   for(int k=0;k<4;++k){
    const int px0=ix+offsets_x[k],py0=iy+offsets_y[k];
    if(px0<0||py0<0||px0>=int(asset.width)||py0>=int(asset.height))continue;
    const uint32_t sample=asset.pixels[size_t(py0)*asset.width+unsigned(px0)];
    const double a=double(sample>>24)/255.0*weights[k];
    aa+=a;
    rr+=double((sample>>16)&255)*a;
    gg+=double((sample>>8)&255)*a;
    bb+=double(sample&255)*a;
   }
   if(aa<=0.0001)continue;
   unsigned alpha=unsigned(aa*255.0+0.5);
   if(alpha>255)alpha=255;
   const uint32_t src=(uint32_t(alpha)<<24)|
      (uint32_t(std::min(255.0,rr/aa+0.5))<<16)|
      (uint32_t(std::min(255.0,gg/aa+0.5))<<8)|
      uint32_t(std::min(255.0,bb/aa+0.5));
   const size_t off=size_t(dy)*screen_w+dx;
   fb[off]=vitara_over(fb[off],src);
  }
 }
}


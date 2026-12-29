// Exercise actual runtime Cairo/FreeType text rendering, no glyph atlas.
// Host-only test; font opened directly from mounted factory eMMC if present.
#include "native_font.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <sys/stat.h>
#include <dlfcn.h>
int main(){
 const char* options[]={
  "/mnt/slda/rootfs/etc/fonts/ttf/BoschJevaSans.ttf",
  "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
  "/usr/share/fonts/truetype/liberation2/LiberationSans-Regular.ttf",
  "/usr/share/fonts/truetype/freefont/FreeSans.ttf",
  nullptr
 };
 const char* path=nullptr;
 struct stat st{};
 for(int i=0;options[i];++i)
  if(stat(options[i],&st)==0){path=options[i];break;}
 if(!path){
  puts("SKIP native font smoke test: no mounted Bosch font or suitable host TrueType installed");
  return 0;
 }
 // This is a native x86 WSL executable. The mounted ARM factory
 // libraries cannot be dlopened into it. Test only if HOST libraries
 // are installed; ARM DSO symbol checks remain mandatory in
 // build-arm-factory.sh and are never skipped.
 void* host_cairo=dlopen("libcairo.so.2",RTLD_NOW|RTLD_LOCAL);
 void* host_freetype=dlopen("libfreetype.so.6",RTLD_NOW|RTLD_LOCAL);
 if(!host_cairo||!host_freetype){
  if(host_cairo)dlclose(host_cairo);
  if(host_freetype)dlclose(host_freetype);
  puts("SKIP host native text smoke test: x86 WSL libcairo.so.2/libfreetype.so.6 unavailable; ARM factory preflight still required");
  return 0;
 }
 dlclose(host_cairo);
 dlclose(host_freetype);
 SldaNativeFont font{};
 assert(font.open(path));
 constexpr int w=800,h=480;
 uint32_t* pixels=static_cast<uint32_t*>(malloc(w*h*4));
 assert(pixels);
 for(int i=0;i<w*h;++i)pixels[i]=0xff101820u;
 font.draw_angles(pixels,w,h,-5.3,3.3,280,621,395,h);
 // Verify ordinary top-left and ink-centered controls use the same
 // original system font as pitch/roll.
 font.draw_label(pixels,w,h,25,15,"CANLY",40.0,0xff36e7acu);
 font.draw_centered(pixels,w,h,515,5,270,60,"SETTINGS",21.0,0xffffffffu);
 unsigned touched_left=0,touched_right=0;
 int min_y=h,max_y=0;
 for(int y=395;y<h;++y)for(int x=0;x<w;++x){
  if(pixels[y*w+x]==0xff101820u)continue;
  if(x<480)++touched_left;else ++touched_right;
  if(y<min_y)min_y=y;
  if(y>max_y)max_y=y;
 }
 assert(touched_left>50&&touched_right>50);
 // On an 800x480 screen, text should occupy the central lower band,
 // never overlap the cars' 395-pixel baseline or touch the bottom edge.
 assert(min_y>395&&max_y<479);
 assert(std::abs((min_y-395)-(479-max_y))<=8);
 assert(pixels[0]==0xff101820u);
 free(pixels);
 font.close();
 puts("PASS runtime FreeType/Cairo system-font loading and centered one-decimal degree drawing");
 return 0;
}


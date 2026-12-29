#pragma once
// Render the factory-installed BoschJevaSans.ttf directly via the factory
// FreeType and Cairo APIs, dynamically loaded to preserve SLDA's GLIBC 2.18 ABI.
// No custom glyph atlas, imported font file, or renderer replacement.
// Cairo RGB24 (format 1) uses the wl_shm XRGB8888 channel order.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <dlfcn.h>

struct NativeTextExtents {
 double x_bearing,y_bearing,width,height,x_advance,y_advance;
};
struct SldaNativeFont {
 void* freetype=nullptr;
 void* cairo=nullptr;
 void* ft_library=nullptr;
 void* ft_face=nullptr;
 void* cairo_face=nullptr;
 bool ready=false;
 using ft_init_t=int (*)(void**);
 using ft_new_face_t=int (*)(void*,const char*,long,void**);
 using ft_done_face_t=int (*)(void*);
 using ft_done_t=int (*)(void*);
 using ft_cairo_face_t=void* (*)(void*,int);
 using cairo_status_t=int (*)(void*);
 using cairo_face_destroy_t=void (*)(void*);
 using surface_create_t=void* (*)(unsigned char*,int,int,int,int);
 using surface_destroy_t=void (*)(void*);
 using surface_flush_t=void (*)(void*);
 using context_create_t=void* (*)(void*);
 using context_destroy_t=void (*)(void*);
 using set_face_t=void (*)(void*,void*);
 using set_size_t=void (*)(void*,double);
 using set_rgb_t=void (*)(void*,double,double,double);
 using extents_t=void (*)(void*,const char*,NativeTextExtents*);
 using move_t=void (*)(void*,double,double);
 using show_t=void (*)(void*,const char*);
 ft_init_t ft_init=nullptr;
 ft_new_face_t ft_new_face=nullptr;
 ft_done_face_t ft_done_face=nullptr;
 ft_done_t ft_done=nullptr;
 ft_cairo_face_t ft_cairo_face=nullptr;
 cairo_status_t cairo_face_status=nullptr;
 cairo_status_t context_status=nullptr;
 cairo_status_t surface_status=nullptr;
 cairo_face_destroy_t cairo_face_destroy=nullptr;
 surface_create_t surface_create=nullptr;
 surface_destroy_t surface_destroy=nullptr;
 surface_flush_t surface_flush=nullptr;
 context_create_t context_create=nullptr;
 context_destroy_t context_destroy=nullptr;
 set_face_t set_face=nullptr;
 set_size_t set_size=nullptr;
 set_rgb_t set_rgb=nullptr;
 extents_t extents=nullptr;
 move_t move=nullptr;
 show_t show=nullptr;

 template<typename F> static bool get(void* lib,const char* symbol,F& out){
  out=reinterpret_cast<F>(dlsym(lib,symbol));
  if(!out)fprintf(stderr,"NATIVE FONT missing symbol %s\n",symbol);
  return out!=nullptr;
 }
 void close(){
  ready=false;
  // The Cairo font face references the FT_Face; Cairo must release first.
  if(cairo_face&&cairo_face_destroy)cairo_face_destroy(cairo_face);
  cairo_face=nullptr;
  if(ft_face&&ft_done_face)ft_done_face(ft_face);
  ft_face=nullptr;
  if(ft_library&&ft_done)ft_done(ft_library);
  ft_library=nullptr;
  if(cairo)dlclose(cairo);
  if(freetype)dlclose(freetype);
  cairo=nullptr;freetype=nullptr;
 }
 bool open(const char* path="/etc/fonts/ttf/BoschJevaSans.ttf"){
  close();
  freetype=dlopen("libfreetype.so.6",RTLD_NOW|RTLD_LOCAL);
  cairo=dlopen("libcairo.so.2",RTLD_NOW|RTLD_LOCAL);
  if(!freetype||!cairo){
   fprintf(stderr,"NATIVE FONT factory Cairo/FreeType not available: %s\n",dlerror());
   close();return false;
  }
  const bool symbols=
   get(freetype,"FT_Init_FreeType",ft_init)&&
   get(freetype,"FT_New_Face",ft_new_face)&&
   get(freetype,"FT_Done_Face",ft_done_face)&&
   get(freetype,"FT_Done_FreeType",ft_done)&&
   get(cairo,"cairo_ft_font_face_create_for_ft_face",ft_cairo_face)&&
   get(cairo,"cairo_font_face_status",cairo_face_status)&&
   get(cairo,"cairo_font_face_destroy",cairo_face_destroy)&&
   get(cairo,"cairo_image_surface_create_for_data",surface_create)&&
   get(cairo,"cairo_surface_status",surface_status)&&
   get(cairo,"cairo_surface_destroy",surface_destroy)&&
   get(cairo,"cairo_surface_flush",surface_flush)&&
   get(cairo,"cairo_create",context_create)&&
   get(cairo,"cairo_status",context_status)&&
   get(cairo,"cairo_destroy",context_destroy)&&
   get(cairo,"cairo_set_font_face",set_face)&&
   get(cairo,"cairo_set_font_size",set_size)&&
   get(cairo,"cairo_set_source_rgb",set_rgb)&&
   get(cairo,"cairo_text_extents",extents)&&
   get(cairo,"cairo_move_to",move)&&
   get(cairo,"cairo_show_text",show);
  if(!symbols){close();return false;}
  if(ft_init(&ft_library)!=0||!ft_library){
   fputs("NATIVE FONT FT_Init_FreeType failed\n",stderr);
   close();return false;
  }
  if(ft_new_face(ft_library,path,0,&ft_face)!=0||!ft_face){
   fprintf(stderr,"NATIVE FONT cannot open factory font %s\n",path);
   close();return false;
  }
  cairo_face=ft_cairo_face(ft_face,0);
  if(!cairo_face||cairo_face_status(cairo_face)!=0){
   fputs("NATIVE FONT Cairo FreeType face failed\n",stderr);
   close();return false;
  }
  ready=true;
  fprintf(stderr,"NATIVE FONT loaded original Bosch TTF directly: %s\n",path);
  return true;
 }
 // Draw one line of OEM type, positioned using its actual ink bounds.
 // A single native font source is shared by every CANly screen and readout.
 // top is the top of the visible glyph ink, not its baseline.
 void draw_label(uint32_t* pixels,int width,int height,int left,int top,
                 const char* text,double font_size,uint32_t rgb){
  if(!ready||!pixels||!text||!*text||font_size<=0.0)return;
  void* surface=surface_create(reinterpret_cast<unsigned char*>(pixels),1,
                               width,height,width*4);
  if(!surface)return;
  if(surface_status(surface)!=0){surface_destroy(surface);return;}
  void* ctx=context_create(surface);
  if(ctx){
   set_face(ctx,cairo_face);
   set_size(ctx,font_size);
   set_rgb(ctx,double((rgb>>16)&255)/255.0,
               double((rgb>>8)&255)/255.0,
               double(rgb&255)/255.0);
   if(context_status(ctx)==0){
    NativeTextExtents e{};
    extents(ctx,text,&e);
    move(ctx,double(left)-e.x_bearing,double(top)-e.y_bearing);
    show(ctx,text);
   }
   context_destroy(ctx);
  }
  surface_flush(surface);
  surface_destroy(surface);
 }
 // Ink-centered label for the existing Settings, Back, Start and Stop
 // touch targets. Positioning no longer assumes a monospaced bitmap font.
 void draw_centered(uint32_t* pixels,int width,int height,
                    int x,int y,int w,int h,const char* text,
                    double font_size,uint32_t rgb){
  if(!ready||!pixels||!text||!*text||font_size<=0.0)return;
  void* surface=surface_create(reinterpret_cast<unsigned char*>(pixels),1,
                               width,height,width*4);
  if(!surface)return;
  if(surface_status(surface)!=0){surface_destroy(surface);return;}
  void* ctx=context_create(surface);
  if(ctx){
   set_face(ctx,cairo_face);
   set_size(ctx,font_size);
   set_rgb(ctx,double((rgb>>16)&255)/255.0,
               double((rgb>>8)&255)/255.0,
               double(rgb&255)/255.0);
   if(context_status(ctx)==0){
    NativeTextExtents e{};
    extents(ctx,text,&e);
    move(ctx,double(x)+(double(w)-e.width)*0.5-e.x_bearing,
             double(y)+(double(h)-e.height)*0.5-e.y_bearing);
    show(ctx,text);
   }
   context_destroy(ctx);
  }
  surface_flush(surface);
  surface_destroy(surface);
 }
 void draw_angles(uint32_t* pixels,int width,int height,double pitch,double roll,
                  int side_center_x,int rear_center_x,
                  int band_top,int band_bottom){
  if(!ready||!pixels||!std::isfinite(pitch)||!std::isfinite(roll))return;
  void* surface=surface_create(reinterpret_cast<unsigned char*>(pixels),1,
                               width,height,width*4);
  if(!surface)return;
  if(surface_status(surface)!=0){surface_destroy(surface);return;}
  void* ctx=context_create(surface);
  if(ctx){
   set_face(ctx,cairo_face);
   set_size(ctx,38.0);
   set_rgb(ctx,1.0,1.0,1.0);
   if(context_status(ctx)==0){
    const double values[2]={pitch,roll};
    const int centers[2]={side_center_x,rear_center_x};
    for(int i=0;i<2;++i){
     char label[32]{};
     const int n=snprintf(label,sizeof(label),"%.1f\xC2\xB0",values[i]);
     if(n<1||n>=int(sizeof(label)))continue;
     NativeTextExtents extent{};
     extents(ctx,label,&extent);
     // Center actual visible glyph ink in the space below the cars.
     // Equal space is left above and below the label, independent of
     // digits, minus signs, and the font's baseline/ascender metrics.
     const double ink_top=double(band_top)+
          (double(band_bottom-band_top)-extent.height)*0.5;
     move(ctx,double(centers[i])-extent.x_bearing-extent.width*0.5,
              ink_top-extent.y_bearing);
     show(ctx,label);
    }
    if(context_status(ctx)!=0)
     fprintf(stderr,"NATIVE FONT rendering failed status=%d\n",context_status(ctx));
   }else
    fprintf(stderr,"NATIVE FONT face selection failed status=%d\n",context_status(ctx));
   context_destroy(ctx);
  }
  surface_flush(surface);
  surface_destroy(surface);
 }
};


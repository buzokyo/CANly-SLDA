#pragma once
// Minimal factory-style GLES2/EGL window renderer. No external EGL headers
// required at build time. Never loads host Mesa on SLDA; dlopen targets OEM DSOs.
#include <wayland-client.h>
#include <dlfcn.h>
#include <cstdio>
#include <cstdint>
using EDisplay=void*;using EContext=void*;using ESurface=void*;using EConfig=void*;
using EBoolean=unsigned int;using EInt=int32_t;using EEnum=unsigned int;
static constexpr EInt E_NONE=0x3038,E_SURFACE_TYPE=0x3033,E_WINDOW_BIT=4;
static constexpr EInt E_RENDERABLE_TYPE=0x3040,E_OPENGL_ES2_BIT=4;
static constexpr EInt E_RED_SIZE=0x3024,E_GREEN_SIZE=0x3023,E_BLUE_SIZE=0x3022;
static constexpr EInt E_CONTEXT_CLIENT_VERSION=0x3098,E_OPENGL_ES_API=0x30a0;
struct EglRenderer {
 void *egl=nullptr,*gles=nullptr,*wlegl=nullptr,*window=nullptr;
 EDisplay display=nullptr;EContext context=nullptr;ESurface surface=nullptr;
 using window_create_t=void* (*)(wl_surface*,int,int);
 using window_destroy_t=void (*)(void*);
 using getdisplay_t=EDisplay (*)(void*);
 using init_t=EBoolean (*)(EDisplay,EInt*,EInt*);
 using choose_t=EBoolean (*)(EDisplay,const EInt*,EConfig*,EInt,EInt*);
 using bind_t=EBoolean (*)(EEnum);
 using createctx_t=EContext (*)(EDisplay,EConfig,EContext,const EInt*);
 using createsurface_t=ESurface (*)(EDisplay,EConfig,void*,const EInt*);
 using make_t=EBoolean (*)(EDisplay,ESurface,ESurface,EContext);
 using swap_t=EBoolean (*)(EDisplay,ESurface);
 using geterror_t=EInt (*)();
 using destroyctx_t=EBoolean (*)(EDisplay,EContext);
 using destroysurface_t=EBoolean (*)(EDisplay,ESurface);
 using terminate_t=EBoolean (*)(EDisplay);
 using clearcolor_t=void (*)(float,float,float,float);
 using clear_t=void (*)(unsigned);
 using viewport_t=void (*)(int,int,int,int);
 using scissor_t=void (*)(int,int,int,int);
 using enable_t=void (*)(unsigned);
 getdisplay_t getdisplay=nullptr;init_t init_egl=nullptr;choose_t choose=nullptr;
 bind_t bind=nullptr;createctx_t createctx=nullptr;createsurface_t createsurface=nullptr;
 make_t make=nullptr;swap_t swap=nullptr;geterror_t geterror=nullptr;
 destroyctx_t destroyctx=nullptr;destroysurface_t destroysurface=nullptr;terminate_t terminate=nullptr;
 window_destroy_t window_destroy=nullptr;
 clearcolor_t clearcolor=nullptr;clear_t clear=nullptr;viewport_t viewport=nullptr;
 scissor_t scissor=nullptr;enable_t enable=nullptr;
 unsigned frames=0;
 template<typename T> bool sym(void* lib,const char* name,T& value){
  value=reinterpret_cast<T>(dlsym(lib,name));
  if(!value)fprintf(stderr,"EGL symbol missing %s\n",name);
  return value!=nullptr;
 }
 static void* load_any(const char* purpose,const char* const* candidates){
  for(const char* const* p=candidates;*p;++p){
   dlerror();
   void* handle=dlopen(*p,RTLD_NOW|RTLD_LOCAL);
   if(handle){fprintf(stderr,"EGL LOADED %s name=%s\n",purpose,*p);return handle;}
   const char* why=dlerror();
   fprintf(stderr,"EGL LOAD FAILED %s name=%s detail=%s\n",purpose,*p,why?why:"unknown");
  }
  return nullptr;
 }
 bool setup(wl_display* native_display,wl_surface* wl,int width,int height,bool depth=false){
  const char* wayland_names[]={"libwayland-egl.so.1","libwayland-egl.so.0","libwayland-egl.so","libwayland-viv.so.0","libwayland-viv.so",nullptr};
  const char* egl_names[]={"libEGL.so.1","libEGL.so",nullptr};
  const char* gles_names[]={"libGLESv2.so.2","libGLESv2.so.1","libGLESv2.so",nullptr};
  wlegl=load_any("Wayland EGL",wayland_names);
  egl=load_any("EGL",egl_names);
  gles=load_any("GLES2",gles_names);
  if(!egl||!gles){
   fputs("EGL/GLES2 unavailable; aborting before activation\n",stderr);
   return false;
  }
  window_create_t window_create=nullptr;
  // On some embedded Vivante images wl_egl_window_* is exported directly
  // by libEGL or an existing library, not a standalone libwayland-egl.
  void* providers[]={wlegl,egl,gles,RTLD_DEFAULT};
  const char* providers_names[]={"Wayland integration","EGL","GLES2","process globals"};
  for(unsigned i=0;i<4;++i){
   if(i<3&&!providers[i])continue;
   dlerror();
   window_create=reinterpret_cast<window_create_t>(dlsym(providers[i],"wl_egl_window_create"));
   window_destroy=reinterpret_cast<window_destroy_t>(dlsym(providers[i],"wl_egl_window_destroy"));
   if(window_create&&window_destroy){
    fprintf(stderr,"WAYLAND EGL WINDOW symbols found in %s\n",providers_names[i]);break;
   }
   fprintf(stderr,"WAYLAND EGL WINDOW not exported from %s\n",providers_names[i]);
   window_create=nullptr;window_destroy=nullptr;
  }
  if(!window_create||!window_destroy){
   fputs("WAYLAND EGL WINDOW symbols unavailable; aborting before activation\n",stderr);
   return false;
  }
  if(!sym(egl,"eglGetDisplay",getdisplay)||
     !sym(egl,"eglInitialize",init_egl)||
     !sym(egl,"eglChooseConfig",choose)||
     !sym(egl,"eglBindAPI",bind)||
     !sym(egl,"eglCreateContext",createctx)||
     !sym(egl,"eglCreateWindowSurface",createsurface)||
     !sym(egl,"eglMakeCurrent",make)||
     !sym(egl,"eglSwapBuffers",swap)||
     !sym(egl,"eglGetError",geterror)||
     !sym(egl,"eglDestroyContext",destroyctx)||
     !sym(egl,"eglDestroySurface",destroysurface)||
     !sym(egl,"eglTerminate",terminate)||
     !sym(gles,"glClearColor",clearcolor)||
     !sym(gles,"glClear",clear)||
     !sym(gles,"glViewport",viewport)||
     !sym(gles,"glScissor",scissor)||
     !sym(gles,"glEnable",enable))return false;
  display=getdisplay(native_display);
  EInt major=0,minor=0;
  if(!display||!init_egl(display,&major,&minor)){
   fprintf(stderr,"EGL initialize failed error=%#x\n",geterror());return false;
  }
  fprintf(stderr,"FACTORY EGL initialized %d.%d\n",major,minor);
  const EInt configattrs[]={E_SURFACE_TYPE,E_WINDOW_BIT,E_RENDERABLE_TYPE,E_OPENGL_ES2_BIT,
    E_RED_SIZE,8,E_GREEN_SIZE,8,E_BLUE_SIZE,8,0x3025,depth?16:0,E_NONE};
  EConfig config=nullptr;EInt count=0;
  if(!choose(display,configattrs,&config,1,&count)||count<1){
   fprintf(stderr,"EGL choose config failed n=%d error=%#x\n",count,geterror());return false;
  }
  if(!bind(E_OPENGL_ES_API)){fprintf(stderr,"EGL bind API failed %#x\n",geterror());return false;}
  const EInt ctxattrs[]={E_CONTEXT_CLIENT_VERSION,2,E_NONE};
  context=createctx(display,config,nullptr,ctxattrs);
  if(!context){fprintf(stderr,"EGL context failed %#x\n",geterror());return false;}
  window=window_create(wl,width,height);
  if(!window){fputs("wl_egl_window_create failed\n",stderr);return false;}
  surface=createsurface(display,config,window,nullptr);
  if(!surface){fprintf(stderr,"EGL window surface failed %#x\n",geterror());return false;}
  if(!make(display,surface,surface,context)){
   fprintf(stderr,"EGL make current failed %#x\n",geterror());return false;
  }
  viewport(0,0,width,height);
  fputs("EGL READY: native Wayland EGL window created\n",stderr);
  return true;
 }
 bool present(){
  if(!surface||!display||!swap)return false;
  // Visible diagnostic pattern: bright cyan main panel, green top/bottom strips.
  enable(0x0c11); // GL_SCISSOR_TEST
  scissor(0,0,800,480);clearcolor(0.0f,0.72f,0.88f,1.0f);clear(0x4000);
  scissor(0,0,800,64);clearcolor(0.0f,0.95f,0.3f,1.0f);clear(0x4000);
  scissor(0,416,800,64);clearcolor(0.0f,0.95f,0.3f,1.0f);clear(0x4000);
  if(!swap(display,surface)){
   fprintf(stderr,"EGL swap failed error=%#x\n",geterror());return false;
  }
  fprintf(stderr,"EGL PRESENT frame=%u\n",++frames);
  return true;
 }
 void cleanup(){
  if(display&&make)make(display,nullptr,nullptr,nullptr);
  if(display&&surface&&destroysurface)destroysurface(display,surface);
  surface=nullptr;
  if(window&&window_destroy)window_destroy(window);
  window=nullptr;
  if(display&&context&&destroyctx)destroyctx(display,context);
  context=nullptr;
  if(display&&terminate)terminate(display);
  display=nullptr;
  if(gles)dlclose(gles);
  if(egl)dlclose(egl);
  if(wlegl)dlclose(wlegl);
  gles=egl=wlegl=nullptr;
 }
 ~EglRenderer(){cleanup();}
};


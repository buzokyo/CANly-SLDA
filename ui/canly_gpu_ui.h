#pragma once
// CANly alpha GPU dashboard: premultiplied RGBA textures and bounded text cache.
// Requires a current GLES2 context on the UI thread. No sensor/Wayland ownership.
#include "native_font.h"
#include "vitara_assets.h"
#include "cluster_graphics.h"
#include "awd_art.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <cstdio>
#include <dlfcn.h>

struct CanlyGpuUi {
 using U=unsigned; using I=int; using F=float;
 #define GL_FN(ret,name,...) ret (*name)(__VA_ARGS__)=nullptr
 GL_FN(U,createShader,U);
 GL_FN(void,shaderSource,U,I,const char* const*,const I*);
 GL_FN(void,compileShader,U); GL_FN(void,getShaderiv,U,U,I*);
 GL_FN(void,getShaderInfoLog,U,I,I*,char*); GL_FN(void,deleteShader,U);
 GL_FN(U,createProgram); GL_FN(void,attachShader,U,U);
 GL_FN(void,bindAttribLocation,U,U,const char*); GL_FN(void,linkProgram,U);
 GL_FN(void,getProgramiv,U,U,I*); GL_FN(void,getProgramInfoLog,U,I,I*,char*);
 GL_FN(void,deleteProgram,U); GL_FN(void,useProgram,U);
 GL_FN(I,getUniformLocation,U,const char*); GL_FN(void,uniform1i,I,I);
 GL_FN(void,uniform4f,I,F,F,F,F);
 GL_FN(void,genTextures,I,U*); GL_FN(void,deleteTextures,I,const U*);
 GL_FN(void,bindTexture,U,U); GL_FN(void,texParameteri,U,U,I);
 GL_FN(void,texImage2D,U,I,I,I,I,I,U,U,const void*);
 GL_FN(void,activeTexture,U); GL_FN(void,enable,U); GL_FN(void,disable,U);
 GL_FN(void,blendFunc,U,U); GL_FN(void,bindBuffer,U,U);
 GL_FN(void,enableVertexAttribArray,U); GL_FN(void,disableVertexAttribArray,U);
 GL_FN(void,vertexAttribPointer,U,I,U,unsigned char,I,const void*);
 GL_FN(void,drawArrays,U,I,I); GL_FN(U,getError);
 #undef GL_FN
 U program=0,white=0,side=0,rear=0,cluster_bg=0,cluster_gradient=0;
 U awd_tex[9]={};
 I tint=-1,sampler=-1;
 bool failed=false; uint64_t tick=0,uploads=0,hits=0,draws=0;
 struct Text {char value[112]{}; double size=0; int w=0,h=0; double ink_w=0,ink_h=0; U tex=0; uint64_t used=0;};
 static constexpr int CACHE=96;
 Text labels[CACHE]{};
 template<class T> bool load(void* lib,const char* name,T& out){
  out=reinterpret_cast<T>(dlsym(lib,name));
  if(!out)fprintf(stderr,"CANLY GPU missing %s\n",name);
  return out!=nullptr;
 }
 U shader(U kind,const char* src){
  U id=createShader(kind); if(!id)return 0;
  shaderSource(id,1,&src,nullptr);compileShader(id);I ok=0;getShaderiv(id,0x8b81,&ok);
  if(!ok){char log[512]{};getShaderInfoLog(id,sizeof(log),nullptr,log);fprintf(stderr,"CANLY GPU shader %s\n",log);deleteShader(id);return 0;}
  return id;
 }
 bool setup(void* lib){
 #define LOAD(x,Name) if(!load(lib,"gl" #Name,x))return false
  LOAD(createShader,CreateShader);LOAD(shaderSource,ShaderSource);LOAD(compileShader,CompileShader);
  LOAD(getShaderiv,GetShaderiv);LOAD(getShaderInfoLog,GetShaderInfoLog);LOAD(deleteShader,DeleteShader);
  LOAD(createProgram,CreateProgram);LOAD(attachShader,AttachShader);LOAD(bindAttribLocation,BindAttribLocation);
  LOAD(linkProgram,LinkProgram);LOAD(getProgramiv,GetProgramiv);LOAD(getProgramInfoLog,GetProgramInfoLog);
  LOAD(deleteProgram,DeleteProgram);LOAD(useProgram,UseProgram);LOAD(getUniformLocation,GetUniformLocation);
  LOAD(uniform1i,Uniform1i);LOAD(uniform4f,Uniform4f);LOAD(genTextures,GenTextures);LOAD(deleteTextures,DeleteTextures);
  LOAD(bindTexture,BindTexture);LOAD(texParameteri,TexParameteri);LOAD(texImage2D,TexImage2D);
  LOAD(activeTexture,ActiveTexture);LOAD(enable,Enable);LOAD(disable,Disable);LOAD(blendFunc,BlendFunc);
  LOAD(bindBuffer,BindBuffer);LOAD(enableVertexAttribArray,EnableVertexAttribArray);
  LOAD(disableVertexAttribArray,DisableVertexAttribArray);LOAD(vertexAttribPointer,VertexAttribPointer);
  LOAD(drawArrays,DrawArrays);LOAD(getError,GetError);
 #undef LOAD
  const char* vs="attribute vec2 p;attribute vec2 t;varying vec2 uv;void main(){uv=t;gl_Position=vec4(p.x/400.0-1.0,1.0-p.y/240.0,0.0,1.0);}";
  const char* fs="precision mediump float;varying vec2 uv;uniform sampler2D tex;uniform vec4 tint;void main(){gl_FragColor=texture2D(tex,uv)*tint;}";
  U v=shader(0x8b31,vs),f=shader(0x8b30,fs);
  if(!v||!f){if(v)deleteShader(v);if(f)deleteShader(f);return false;}
  program=createProgram();if(!program){deleteShader(v);deleteShader(f);return false;}
  attachShader(program,v);attachShader(program,f);bindAttribLocation(program,0,"p");bindAttribLocation(program,1,"t");
  linkProgram(program);deleteShader(v);deleteShader(f);I ok=0;getProgramiv(program,0x8b82,&ok);
  if(!ok){char log[512]{};getProgramInfoLog(program,sizeof(log),nullptr,log);fprintf(stderr,"CANLY GPU link %s\n",log);return false;}
  tint=getUniformLocation(program,"tint");sampler=getUniformLocation(program,"tex");
  if(tint<0||sampler<0)return false;
  const unsigned char rgba[]={255,255,255,255};white=texture(1,1,rgba);return white&&!failed;
 }
 U texture(int w,int h,const unsigned char* rgba){
  U id=0;genTextures(1,&id);if(!id){failed=true;return 0;}
  bindTexture(0x0de1,id);texParameteri(0x0de1,0x2801,0x2601);texParameteri(0x0de1,0x2800,0x2601);
  texParameteri(0x0de1,0x2802,0x812f);texParameteri(0x0de1,0x2803,0x812f);
  texImage2D(0x0de1,0,0x1908,w,h,0,0x1908,0x1401,rgba);
  U e=getError();if(e){fprintf(stderr,"CANLY GPU upload error %#x\n",e);deleteTextures(1,&id);failed=true;return 0;}
  ++uploads;return id;
 }
 bool begin(){
  if(!program||failed)return false;
  disable(0x0c11);disable(0x0b71);disable(0x0b44);
  enable(0x0be2);blendFunc(1,0x0303);activeTexture(0x84c0);
  useProgram(program);uniform1i(sampler,0);bindBuffer(0x8892,0);
  enableVertexAttribArray(0);enableVertexAttribArray(1);return true;
 }
 void quad(U tex,float x,float y,float w,float h,uint32_t color,double angle=0){
  if(!tex||w<=0||h<=0)return;
  float v[]={x,y,0,0,x+w,y,1,0,x,y+h,0,1,x+w,y+h,1,1};
  if(angle!=0){const double r=angle*0.01745329251994329577,c=std::cos(r),s=std::sin(r);
   const float cx=x+w*.5f,cy=y+h*.5f;for(int i=0;i<4;++i){double dx=v[i*4]-cx,dy=v[i*4+1]-cy;v[i*4]=cx+float(c*dx-s*dy);v[i*4+1]=cy+float(s*dx+c*dy);}}
  float a=float(color>>24)/255.f;
  uniform4f(tint,float((color>>16)&255)/255.f*a,float((color>>8)&255)/255.f*a,float(color&255)/255.f*a,a);
  bindTexture(0x0de1,tex);vertexAttribPointer(0,2,0x1406,0,16,v);vertexAttribPointer(1,2,0x1406,0,16,v+2);
  drawArrays(0x0005,0,4);++draws;
 }
 void rect(int x,int y,int w,int h,uint32_t c){quad(white,x,y,w,h,c);}
 bool awd_picture(int level){
  level=std::max(0,std::min(8,level));
  if(!awd_tex[level]){
   auto* bytes=static_cast<unsigned char*>(malloc(AWD_ART_W*AWD_ART_H*4));if(!bytes){failed=true;return false;}
   for(unsigned i=0;i<AWD_ART_W*AWD_ART_H;i++){uint32_t c=awd_rgb(i,level);bytes[4*i]=(c>>16)&255;bytes[4*i+1]=(c>>8)&255;bytes[4*i+2]=c&255;bytes[4*i+3]=255;}
   awd_tex[level]=texture(AWD_ART_W,AWD_ART_H,bytes);free(bytes);
  }
  if(!awd_tex[level])return false;
  quad(awd_tex[level],634,181,AWD_ART_W,AWD_ART_H,0xffffffff);return true;
 }
 bool cluster_background(){
  if(!cluster_bg){
   auto* buf=static_cast<uint32_t*>(malloc(800u*480u*4u));if(!buf)return false;
   cluster_decode(buf);
   auto* bytes=reinterpret_cast<unsigned char*>(buf);
   for(size_t i=0;i<800u*480u;i++){uint32_t c=buf[i];bytes[4*i]=(c>>16)&255;bytes[4*i+1]=(c>>8)&255;bytes[4*i+2]=c&255;bytes[4*i+3]=255;}
   cluster_bg=texture(800,480,bytes);free(buf);
  }
  if(!cluster_bg)return false;
  quad(cluster_bg,0,0,800,480,0xffffffff);return true;
 }
 void cluster_bar(int x,int y,int w,int h){
  if(w<=0||h<=0)return;
  if(!cluster_gradient){
   unsigned char a[128*4];for(int i=0;i<128;i++){a[4*i]=12+158*i/127;a[4*i+1]=173+67*i/127;a[4*i+2]=224+29*i/127;a[4*i+3]=255;}
   cluster_gradient=texture(128,1,a);
  }
  if(cluster_gradient)quad(cluster_gradient,x,y,w,h,0xffffffff);
  else rect(x,y,w,h,0xff44c9ed);
 }
 void triangle(int x,int y,int w,int h,bool up,uint32_t c){
  if(w<=0||h<=0||!white)return;
  const float l=float(x),r=float(x+w),m=float(x)+w*.5f,t=float(y),b=float(y+h);
  const float v[]={m,up?t:b,0,0,l,up?b:t,0,0,r,up?b:t,0,0};
  const float a=float(c>>24)/255.f;
  uniform4f(tint,float((c>>16)&255)/255.f*a,float((c>>8)&255)/255.f*a,float(c&255)/255.f*a,a);
  bindTexture(0x0de1,white);
  vertexAttribPointer(0,2,0x1406,0,16,v);vertexAttribPointer(1,2,0x1406,0,16,v+2);
  drawArrays(0x0004,0,3);++draws;
 }

 void asset(const VitaraAsset& a,U& id,int x,int bottom,double angle){
  if(!a.loaded||!std::isfinite(angle))return;
  if(!id){
   const size_t n=size_t(a.width)*a.height;auto* p=static_cast<unsigned char*>(malloc(n*4));if(!p){failed=true;return;}
   for(size_t i=0;i<n;++i){U c=a.pixels[i],alpha=c>>24;p[i*4]=((c>>16&255)*alpha+127)/255;p[i*4+1]=((c>>8&255)*alpha+127)/255;p[i*4+2]=((c&255)*alpha+127)/255;p[i*4+3]=alpha;}
   id=texture(a.width,a.height,p);free(p);
  }
  quad(id,x,bottom-int(a.height),a.width,a.height,0xffffffff,std::max(-40.,std::min(40.,angle)));
 }
 Text* text(SldaNativeFont& font,const char* s,double size){
  if(!font.ready||!s||!*s||strlen(s)>=sizeof(labels[0].value))return nullptr;
  Text* entry=&labels[0];
  for(auto& t:labels){if(t.tex&&t.size==size&&!strcmp(t.value,s)){t.used=++tick;++hits;return &t;}if(!t.tex||t.used<entry->used)entry=&t;}
  // Measure OEM ink bounds on a tiny Cairo A8 surface, then rasterize only
  // the label on cache miss. Cache preserves font kerning and positioning.
  unsigned char dummy[4]{};void* surf=font.surface_create(dummy,2,1,1,4);if(!surf)return nullptr;
  void* ctx=font.context_create(surf);NativeTextExtents e{};
  if(ctx){font.set_face(ctx,font.cairo_face);font.set_size(ctx,size);font.extents(ctx,s,&e);font.context_destroy(ctx);}
  font.surface_destroy(surf);
  if(!std::isfinite(e.width)||!std::isfinite(e.height)||e.width<=0||e.height<=0||e.width>2044||e.height>124)return nullptr;
  int w=int(std::ceil(e.width))+4,h=int(std::ceil(e.height))+4,stride=(w+3)&~3;
  auto* mask=static_cast<unsigned char*>(calloc(size_t(stride),h));auto* rgba=static_cast<unsigned char*>(malloc(size_t(w)*h*4));
  if(!mask||!rgba){free(mask);free(rgba);failed=true;return nullptr;}
  surf=font.surface_create(mask,2,w,h,stride);ctx=surf?font.context_create(surf):nullptr;
  bool ok=ctx&&font.surface_status(surf)==0&&font.context_status(ctx)==0;
  if(ok){font.set_face(ctx,font.cairo_face);font.set_size(ctx,size);font.set_rgb(ctx,1,1,1);font.move(ctx,2-e.x_bearing,2-e.y_bearing);font.show(ctx,s);ok=font.context_status(ctx)==0;}
  if(ctx)font.context_destroy(ctx);
  if(surf){font.surface_flush(surf);font.surface_destroy(surf);}
  if(ok)for(int j=0;j<h;++j)for(int i=0;i<w;++i)memset(rgba+(size_t(j)*w+i)*4,mask[j*stride+i],4);
  U id=ok?texture(w,h,rgba):0;free(mask);free(rgba);if(!id){failed=true;return nullptr;}
  if(entry->tex)deleteTextures(1,&entry->tex);
  *entry=Text{};strcpy(entry->value,s);entry->size=size;entry->w=w;entry->h=h;
  entry->ink_w=e.width;entry->ink_h=e.height;entry->tex=id;entry->used=++tick;return entry;
 }
 void label(SldaNativeFont& font,int x,int y,int w,int h,const char* s,double size,uint32_t c,bool centered){
  Text* t=text(font,s,size);if(!t)return;
  float left=centered?float(x+(w-t->ink_w)*.5):float(x),top=centered?float(y+(h-t->ink_h)*.5):float(y);
  quad(t->tex,left-2,top-2,t->w,t->h,c);
 }
 bool end(){disableVertexAttribArray(0);disableVertexAttribArray(1);U e=getError();if(e){fprintf(stderr,"CANLY GPU draw error %#x\n",e);failed=true;}return !failed;}
 void cleanup(){if(deleteTextures){for(auto& t:labels)if(t.tex){deleteTextures(1,&t.tex);t.tex=0;}if(white)deleteTextures(1,&white);if(side)deleteTextures(1,&side);if(rear)deleteTextures(1,&rear);if(cluster_bg)deleteTextures(1,&cluster_bg);if(cluster_gradient)deleteTextures(1,&cluster_gradient);for(auto &t:awd_tex){if(t)deleteTextures(1,&t);t=0;}}white=side=rear=cluster_bg=cluster_gradient=0;if(program&&deleteProgram)deleteProgram(program);program=0;}
};


#pragma once
// Read only atomic, bounded vertex streams. No framebuffer readback/upload.
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <fcntl.h>
#include <unistd.h>
#include <dlfcn.h>
struct NavitGpuBridge {
 struct Vertex {float x,y;uint32_t rgba;float u,v,z,space;};
 static_assert(sizeof(Vertex)==28,"wire layout");
 const char* path=nullptr;
 Vertex* vertices=nullptr;size_t count=0;
 unsigned program=0,vbo[3]={},texture=0;
 uint64_t range_hash[3]={};size_t range_size[3]={};bool range_valid[3]={};
 uint64_t atlas_version=0,geometry_hash=0;unsigned char* atlas=nullptr;bool atlas_changed=true;unsigned uploads=0,texture_uploads=0;int dirty_first=0,dirty_last=1023;size_t texture_bytes=0;
 bool changed=true;float camera[16]={};uint32_t ground_count=0,building_count=0;int camera_uniform=-1,height_uniform=-1;
 using U=unsigned;using I=int;using S=ptrdiff_t;
 #define GLFN(ret,name,...) ret (*name)(__VA_ARGS__)=nullptr
 GLFN(U,glCreateShader,U);GLFN(void,glShaderSource,U,I,const char*const*,const I*);
 GLFN(void,glCompileShader,U);GLFN(void,glGetShaderiv,U,U,I*);
 GLFN(void,glGetShaderInfoLog,U,I,I*,char*);GLFN(void,glDeleteShader,U);
 GLFN(U,glCreateProgram);GLFN(void,glAttachShader,U,U);GLFN(void,glBindAttribLocation,U,U,const char*);
 GLFN(void,glLinkProgram,U);GLFN(void,glGetProgramiv,U,U,I*);GLFN(void,glGetProgramInfoLog,U,I,I*,char*);
 GLFN(void,glUseProgram,U);GLFN(void,glDeleteProgram,U);GLFN(void,glGenBuffers,I,U*);
 GLFN(void,glDeleteBuffers,I,const U*);GLFN(void,glDeleteTextures,I,const U*);
 GLFN(void,glBindBuffer,U,U);GLFN(void,glBufferData,U,S,const void*,U);
 GLFN(void,glEnableVertexAttribArray,U);GLFN(void,glVertexAttribPointer,U,I,U,unsigned char,I,const void*);
 GLFN(void,glDrawArrays,U,I,I);GLFN(void,glClearColor,float,float,float,float);
 GLFN(void,glClear,U);GLFN(void,glDisable,U);GLFN(void,glEnable,U);GLFN(void,glBlendFunc,U,U);
 GLFN(void,glGenTextures,I,U*);GLFN(void,glBindTexture,U,U);GLFN(void,glTexParameteri,U,U,I);GLFN(void,glTexImage2D,U,I,I,I,I,I,U,U,const void*);GLFN(void,glTexSubImage2D,U,I,I,I,I,I,U,U,const void*);GLFN(void,glActiveTexture,U);GLFN(I,glGetUniformLocation,U,const char*);GLFN(void,glUniform1i,I,I);GLFN(void,glUniform1f,I,float);GLFN(void,glUniformMatrix4fv,I,I,unsigned char,const float*);GLFN(void,glDepthMask,unsigned char);GLFN(void,glDepthFunc,U);GLFN(void,glClearDepthf,float);
 GLFN(void,glGetIntegerv,U,I*);GLFN(U,glGetError);GLFN(const unsigned char*,glGetString,U);
 #undef GLFN
 bool enabled() const{return path&&*path;}
 static bool read_all(int fd,void*p,size_t n){size_t got=0;while(got<n){ssize_t k=read(fd,static_cast<char*>(p)+got,n-got);if(k<=0)return false;got+=size_t(k);}return true;}
 static uint64_t hash(const void*p,size_t n){uint64_t h=UINT64_C(14695981039346656037);auto*q=static_cast<const unsigned char*>(p);while(n--){h^=*q++;h*=UINT64_C(1099511628211);}return h;}
 unsigned char* read_atlas(uint64_t version){
  char name[4096];if(snprintf(name,sizeof name,"%s.atlas",path)>=(int)sizeof name)return nullptr;
  int fd=open(name,O_RDONLY|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW);if(fd<0)return nullptr;
  char magic[8];uint64_t v=0;constexpr size_t bytes=1024*1024*4;
  off_t len=lseek(fd,0,SEEK_END);if(len<4112||len>off_t(bytes+16)||(len-16)%4096||lseek(fd,0,SEEK_SET)!=0||!read_all(fd,magic,8)||memcmp(magic,"YFAATL02",8)||!read_all(fd,&v,8)||v!=version){close(fd);return nullptr;}
  auto*p=static_cast<unsigned char*>(calloc(1,bytes));bool ok=p&&read_all(fd,p,size_t(len-16));close(fd);if(!ok||hash(p,bytes)!=version){free(p);return nullptr;}return p;
 }
 bool refresh(){
  int fd=open(path,O_RDONLY|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW);if(fd<0)return false;
  off_t size=lseek(fd,0,SEEK_END);if(size<180||size>16777216||(size-96)%84||lseek(fd,0,SEEK_SET)!=0){close(fd);return false;}
  char magic[8];uint64_t av=0,gh=0;uint32_t ranges[2];float m[16];
  if(!read_all(fd,magic,8)||memcmp(magic,"YFAGPU03",8)||!read_all(fd,&av,8)||!read_all(fd,&gh,8)||!read_all(fd,ranges,8)||!read_all(fd,m,64)){close(fd);return false;}
  size_t n=size_t(size-96)/sizeof(Vertex);
 if(ranges[0]%3||ranges[1]%3||uint64_t(ranges[0])+ranges[1]>n){close(fd);return false;}
 for(float x:m)if(!std::isfinite(x)||fabsf(x)>1e8){close(fd);return false;}
 bool view_changed=memcmp(camera,m,64)||ground_count!=ranges[0]||building_count!=ranges[1];
 if(vertices&&count==n&&geometry_hash==gh&&atlas_version==av){close(fd);if(view_changed){memcpy(camera,m,64);if(ground_count!=ranges[0]||building_count!=ranges[1])changed=true;ground_count=ranges[0];building_count=ranges[1];}return view_changed;}
  Vertex*v=static_cast<Vertex*>(malloc(n*sizeof(Vertex)));bool ok=v&&read_all(fd,v,n*sizeof(Vertex));close(fd);
  if(!ok||hash(v,n*sizeof(Vertex))!=gh){free(v);return false;}
  for(size_t i=0;i<n;i++)if(!std::isfinite(v[i].x)||!std::isfinite(v[i].y)||fabsf(v[i].x)>1000000||fabsf(v[i].y)>1000000||!std::isfinite(v[i].u)||!std::isfinite(v[i].v)||v[i].u<0||v[i].u>1||v[i].v<0||v[i].v>1||!std::isfinite(v[i].z)||fabsf(v[i].z)>1000000||(v[i].space!=0&&v[i].space!=1)){free(v);return false;}
  if(!atlas||atlas_version!=av){auto*p=read_atlas(av);if(!p){free(v);return false;}int first=1024,last=-1;
 if(atlas){for(int y=0;y<1024;y++)if(memcmp(atlas+y*4096,p+y*4096,4096)){if(first==1024)first=y;last=y;}}
 else{first=0;last=1023;}
 if(first<=last){if(!atlas_changed){dirty_first=first;dirty_last=last;}else{if(first<dirty_first)dirty_first=first;if(last>dirty_last)dirty_last=last;}atlas_changed=true;}
 free(atlas);atlas=p;atlas_version=av;}
  memcpy(camera,m,64);if(ground_count!=ranges[0]||building_count!=ranges[1])changed=true;ground_count=ranges[0];building_count=ranges[1];if(vertices&&count==n&&geometry_hash==gh){free(v);return true;}
  free(vertices);vertices=v;count=n;geometry_hash=gh;changed=true;return true;
 }
 unsigned shader(unsigned type,const char*src){
  unsigned sh=glCreateShader(type);glShaderSource(sh,1,&src,nullptr);glCompileShader(sh);int ok=0;glGetShaderiv(sh,0x8b81,&ok);
  if(!ok){char log[512]{};glGetShaderInfoLog(sh,sizeof log,nullptr,log);fprintf(stderr,"GPU shader: %s\n",log);glDeleteShader(sh);return 0;}return sh;
 }
 bool setup(void*lib,int height=480){
 if(height!=480&&height!=432)return false;
 #define LOAD(n) n=reinterpret_cast<decltype(n)>(dlsym(lib,#n));if(!n)return false
 LOAD(glCreateShader);LOAD(glShaderSource);LOAD(glCompileShader);LOAD(glGetShaderiv);LOAD(glGetShaderInfoLog);LOAD(glDeleteShader);
 LOAD(glCreateProgram);LOAD(glAttachShader);LOAD(glBindAttribLocation);LOAD(glLinkProgram);LOAD(glGetProgramiv);LOAD(glGetProgramInfoLog);LOAD(glUseProgram);LOAD(glDeleteProgram);
 LOAD(glGenBuffers);LOAD(glDeleteBuffers);LOAD(glDeleteTextures);LOAD(glBindBuffer);LOAD(glBufferData);LOAD(glEnableVertexAttribArray);LOAD(glVertexAttribPointer);LOAD(glDrawArrays);LOAD(glClearColor);LOAD(glClear);LOAD(glDisable);LOAD(glEnable);LOAD(glBlendFunc);LOAD(glGetError);LOAD(glGetString);LOAD(glGetIntegerv);LOAD(glGenTextures);LOAD(glBindTexture);LOAD(glTexParameteri);LOAD(glTexImage2D);LOAD(glTexSubImage2D);LOAD(glActiveTexture);LOAD(glGetUniformLocation);LOAD(glUniform1i);LOAD(glUniform1f);LOAD(glUniformMatrix4fv);LOAD(glDepthMask);LOAD(glDepthFunc);LOAD(glClearDepthf);
 #undef LOAD
 const char*vs="attribute vec2 pos; attribute vec4 color; attribute vec2 uv; attribute vec2 world; uniform mat4 camera; uniform float halfHeight; varying lowp vec4 col; varying mediump vec2 tex; void main(){gl_Position=world.y>0.5?camera*vec4(pos,world.x,1.0):vec4(pos.x/400.0-1.0,1.0-pos.y/halfHeight,0.0,1.0);col=color;tex=uv;}";
 const char*fs="precision mediump float; varying lowp vec4 col; varying mediump vec2 tex; uniform sampler2D atlas; void main(){gl_FragColor=col*texture2D(atlas,tex);}";
 unsigned a=shader(0x8b31,vs),b=shader(0x8b30,fs);if(!a||!b)return false;
 program=glCreateProgram();glAttachShader(program,a);glAttachShader(program,b);glBindAttribLocation(program,0,"pos");glBindAttribLocation(program,1,"color");glBindAttribLocation(program,2,"uv");glBindAttribLocation(program,3,"world");glLinkProgram(program);glDeleteShader(a);glDeleteShader(b);
 int ok=0;glGetProgramiv(program,0x8b82,&ok);if(!ok){char log[512]{};glGetProgramInfoLog(program,sizeof log,nullptr,log);fprintf(stderr,"GPU link: %s\n",log);return false;}
 glGenBuffers(3,vbo);glGenTextures(1,&texture);glActiveTexture(0x84c0);glBindTexture(0x0de1,texture);glTexParameteri(0x0de1,0x2801,0x2601);glTexParameteri(0x0de1,0x2800,0x2601);glTexParameteri(0x0de1,0x2802,0x812f);glTexParameteri(0x0de1,0x2803,0x812f);glUseProgram(program);glUniform1i(glGetUniformLocation(program,"atlas"),0);camera_uniform=glGetUniformLocation(program,"camera");height_uniform=glGetUniformLocation(program,"halfHeight");if(height_uniform<0)return false;glUniform1f(height_uniform,height*.5f);I depth=0,texture_max=0;glGetIntegerv(0x0d56,&depth);glGetIntegerv(0x0d33,&texture_max);
 fprintf(stderr,"GPU vendor=%s renderer=%s version=%s depth_bits=%d max_texture=%d\n",glGetString(0x1f00),glGetString(0x1f01),glGetString(0x1f02),depth,texture_max);
 fprintf(stderr,"GPU extensions=%s\n",glGetString(0x1f03));
 if(depth<16||texture_max<1024){fputs("GPU requirements not met; refusing display\n",stderr);return false;}return vbo[0]!=0&&vbo[1]!=0&&vbo[2]!=0&&texture!=0&&glGetError()==0;
 }
 bool draw(){
 if(!program||!vbo[0]||!vbo[1]||!vbo[2]||!texture||!atlas||!vertices||!count)return false;
 glDisable(0x0c11);glDisable(0x0b71);glEnable(0x0be2);glBlendFunc(0x0302,0x0303);
 glClearColor(0,0,0,1);glClear(0x4000);glUseProgram(program);
 glActiveTexture(0x84c0);glBindTexture(0x0de1,texture);if(atlas_changed){if(!texture_uploads)glTexImage2D(0x0de1,0,0x1908,1024,1024,0,0x1908,0x1401,atlas);else glTexSubImage2D(0x0de1,0,0,dirty_first,1024,dirty_last-dirty_first+1,0x1908,0x1401,atlas+dirty_first*4096);if(glGetError()!=0)return false;texture_bytes+=texture_uploads?size_t(dirty_last-dirty_first+1)*4096:4194304;atlas_changed=false;texture_uploads++;dirty_first=1024;dirty_last=-1;}
 glUniformMatrix4fv(camera_uniform,1,0,camera);
 size_t offsets[3]={0,ground_count,size_t(ground_count)+building_count};
 size_t sizes[3]={ground_count,building_count,count-offsets[2]};
 for(int i=0;i<3;i++){
  if(!sizes[i]){range_valid[i]=false;continue;}
  glBindBuffer(0x8892,vbo[i]);
  size_t bytes=sizes[i]*sizeof(Vertex);
  if(changed||!range_valid[i]||range_size[i]!=sizes[i]){
   uint64_t h=hash(vertices+offsets[i],bytes);
   if(!range_valid[i]||range_hash[i]!=h||range_size[i]!=sizes[i]){
    glBufferData(0x8892,bytes,vertices+offsets[i],0x88e8);if(glGetError()!=0)return false;
    range_hash[i]=h;range_size[i]=sizes[i];range_valid[i]=true;uploads++;
   }
  }
  glEnableVertexAttribArray(0);glEnableVertexAttribArray(1);glVertexAttribPointer(0,2,0x1406,0,sizeof(Vertex),nullptr);glVertexAttribPointer(1,4,0x1401,1,sizeof(Vertex),reinterpret_cast<void*>(8));
  glEnableVertexAttribArray(2);glVertexAttribPointer(2,2,0x1406,0,sizeof(Vertex),reinterpret_cast<void*>(12));glEnableVertexAttribArray(3);glVertexAttribPointer(3,2,0x1406,0,sizeof(Vertex),reinterpret_cast<void*>(20));
  if(i==1){glDepthMask(1);glClearDepthf(1);glClear(0x0100);glEnable(0x0b71);glDepthFunc(0x0203);}
  glDrawArrays(4,0,int(sizes[i]));if(i==1)glDisable(0x0b71);
 }
 changed=false;
 return glGetError()==0;
 }
 void cleanup(){
  if(glDeleteBuffers)glDeleteBuffers(3,vbo);
  if(texture&&glDeleteTextures)glDeleteTextures(1,&texture);
  if(program&&glDeleteProgram)glDeleteProgram(program);
  free(vertices);free(atlas);*this=NavitGpuBridge{};
 }
};


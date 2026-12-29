#include "canly_gpu_ui.h"
#include <cassert>
#include <cmath>
static unsigned next_id=1,upload_count=0,deleted=0,draw_count=0;
static unsigned char sample[8]{};
static float verts[8]{};
static unsigned err=0;
static void gen(int n,unsigned* p){while(n--)*p++=next_id++;}
static void del(int n,const unsigned*){deleted+=n;}
static void bind(unsigned,unsigned){}
static void param(unsigned,unsigned,int){}
static void image(unsigned,int,int,int w,int h,int,unsigned,unsigned,const void* p){++upload_count;if(w*h==2)memcpy(sample,p,8);}
static unsigned error(){auto e=err;err=0;return e;}
static void tint(int,float,float,float,float){}
static void vertex(unsigned i,int,unsigned,unsigned char,int stride,const void* p){assert(stride==16);if(i==0){auto* v=static_cast<const float*>(p);for(int j=0;j<4;++j){verts[j*2]=v[j*4];verts[j*2+1]=v[j*4+1];}}}
static void draw(unsigned mode,int first,int count){assert(mode==5&&first==0&&count==4);++draw_count;}
static bool near(float a,float b){return std::fabs(a-b)<.001;}
int main(){
 CanlyGpuUi g;
 g.genTextures=gen;g.deleteTextures=del;g.bindTexture=bind;g.texParameteri=param;g.texImage2D=image;g.getError=error;
 g.uniform4f=tint;g.vertexAttribPointer=vertex;g.drawArrays=draw;
 unsigned char white[4]={255,255,255,255};g.white=g.texture(1,1,white);
 assert(g.white&&upload_count==1);
 uint32_t pixels[2]={0x80804020u,0x0000ffffu};VitaraAsset a;a.loaded=true;a.width=2;a.height=1;a.pixels=pixels;
 g.asset(a,g.side,10,20,0);
 assert(g.side&&upload_count==2&&sample[0]==64&&sample[1]==32&&sample[2]==16&&sample[3]==128);
 assert(sample[4]==0&&sample[5]==0&&sample[6]==0&&sample[7]==0);
 assert(near(verts[0],10)&&near(verts[1],19)&&near(verts[6],12)&&near(verts[7],20));
 unsigned id=g.side;
 for(int i=-40;i<=40;++i)g.asset(a,g.side,10,20,i);
 assert(g.side==id&&upload_count==2&&g.uploads==2);
 g.asset(a,g.side,10,20,90);float x=verts[0],y=verts[1];
 g.asset(a,g.side,10,20,40);assert(near(x,verts[0])&&near(y,verts[1]));
 g.rect(4,5,6,7,0xffffffff);assert(near(verts[0],4)&&near(verts[1],5)&&near(verts[6],10)&&near(verts[7],12));
 auto& t=g.labels[0];strcpy(t.value,"123");t.size=40;t.tex=next_id++;t.used=1;
 SldaNativeFont f;f.ready=true;
 assert(g.text(f,"123",40)==&t&&g.hits==1);
 unsigned before=upload_count;
 for(int i=0;i<9;i++){assert(g.awd_picture(i));assert(g.awd_tex[i]);}
 assert(upload_count==before+9);
 for(int i=0;i<90;i++)assert(g.awd_picture(i%9));
 assert(upload_count==before+9&&near(verts[0],634)&&near(verts[1],181)&&near(verts[6],750)&&near(verts[7],391));
 err=0x0505;assert(g.texture(1,1,white)==0&&g.failed);
 g.cleanup();assert(g.side==0&&g.white==0&&t.tex==0&&deleted==13);for(auto t0:g.awd_tex)assert(!t0);
 printf("PASS GPU asset premultiply, one-time upload, 81 rotation updates, clamp, rectangles, cache hit, upload error, cleanup; draws=%u\n",draw_count);
}


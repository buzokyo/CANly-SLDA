#include "vitara_assets.h"
#include <cassert>
#include <cstdio>
#include <cstring>
int main(){
 const char* fn="/tmp/slda-vitara-asset-unit-test.argb";
 FILE* f=fopen(fn,"wb");assert(f);
 const unsigned char hdr[]={ 'Y','F','A','R',2,0,1,0 };
 const uint32_t words[]={0x80ff0000u,0xff00ff00u};
 assert(fwrite(hdr,1,sizeof(hdr),f)==sizeof(hdr));
 assert(fwrite(words,sizeof(words[0]),2,f)==2);fclose(f);
 VitaraAsset a{};
 assert(vitara_load(a,fn,2));assert(a.width==2&&a.height==1);
 uint32_t pix[12];for(auto& x:pix)x=0xff000000u;
 vitara_draw(pix,4,3,a,1,2);
 assert(pix[1+4]==0xff800000u); // 50%-transparent red blended over black
 assert(pix[2+4]==0xff00ff00u); // opaque green
 assert(pix[0]==0xff000000u);
 vitara_release(a);assert(!a.loaded);
 assert(!vitara_load(a,fn,195)); // refuse wrong width
 remove(fn);
 puts("PASS: alpha blending, baseline alignment, exact-width asset validation");
 return 0;
}


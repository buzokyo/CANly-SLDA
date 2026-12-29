#include "dash_overlay.h"
#include <cassert>
int main(){
 DashOverlay o;
 assert(o.visible);o.sync(false,false,100);
 o.sync(true,false,200);assert(o.visible);
 assert(!o.sync(true,false,5199));assert(o.visible);
 assert(o.sync(true,false,5200)&&!o.visible);
 assert(o.reveal(5300)&&o.visible);
 assert(!o.sync(true,true,11000)&&o.visible);
 o.reveal(11000);assert(o.sync(true,false,16000)&&!o.visible);
 assert(o.sync(false,false,16001)&&o.visible);
 o.sync(true,false,17000);assert(o.visible);
 assert(o.sync(true,false,22000)&&!o.visible);
}


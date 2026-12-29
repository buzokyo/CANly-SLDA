#pragma once
#include <cstdint>
struct DashOverlay {
 uint64_t until=0;
 bool running=false,visible=true;
 bool sync(bool active,bool touch,uint64_t now){
  bool before=visible;
  if(active&&!running)until=now+5000;
  if(!active)until=0;
  running=active;
  visible=!active||touch||now<until;
  return visible!=before;
 }
 bool reveal(uint64_t now){
  bool hidden=!visible;
  until=now+5000;visible=true;
  return hidden;
 }
};


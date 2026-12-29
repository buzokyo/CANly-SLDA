#pragma once
#include <stdint.h>
// Touch tracking is independent of Wayland so it can be tested offline.
struct TouchState {
 bool down=false,dirty=false;
 int32_t id=-1,x=0,y=0;
 uint32_t downs=0,ups=0,moves=0,cancels=0,taps=0;
 bool target_pressed=false;
};
static constexpr int TOUCH_TARGET_X=530,TOUCH_TARGET_Y=338;
static constexpr int TOUCH_TARGET_W=235,TOUCH_TARGET_H=87;
inline bool touch_in_target(int x,int y){
 return x>=TOUCH_TARGET_X&&x<TOUCH_TARGET_X+TOUCH_TARGET_W&&y>=TOUCH_TARGET_Y&&y<TOUCH_TARGET_Y+TOUCH_TARGET_H;
}
inline void touch_down(TouchState& s,int32_t id,int32_t x,int32_t y){
 if(s.down)return; // Diagnostic tracks one finger; additional fingers ignored.
 s.down=true;s.dirty=true;s.id=id;s.x=x;s.y=y;++s.downs;
 s.target_pressed=touch_in_target(x,y);
}
inline void touch_move(TouchState& s,int32_t id,int32_t x,int32_t y){
 if(!s.down||id!=s.id)return;
 ++s.moves;
 if(s.x==x&&s.y==y)return; // Noise/repeated reports must not trigger a redraw.
 s.x=x;s.y=y;s.dirty=true;
 if(!touch_in_target(x,y))s.target_pressed=false;
}
inline void touch_up(TouchState& s,int32_t id){
 if(!s.down||id!=s.id)return;
 if(s.target_pressed&&touch_in_target(s.x,s.y))++s.taps;
 s.down=false;s.target_pressed=false;s.dirty=true;++s.ups;s.id=-1;
}
inline void touch_cancel(TouchState& s){
 s.down=false;s.target_pressed=false;s.id=-1;s.dirty=true;++s.cancels;
}


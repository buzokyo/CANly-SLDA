#pragma once
#include <stdint.h>
// Read-only steering MODE long-hold state machine. Uses monotonic milliseconds.
struct KeyState {
 bool active=false,mode_down=false,mode_fired=false,mute_down=false,mute_fired=false;
 uint64_t mode_down_ms=0,mute_down_ms=0,last_event_ms=0;
 uint32_t last_code=0,event_count=0; int32_t last_value=0;
};
static constexpr uint32_t MODE_KEY=373;
static constexpr uint32_t MUTE_KEY=113;
static constexpr uint64_t MODE_HOLD_MS=1500;
static constexpr uint64_t MUTE_HOLD_MS=1500;
inline const char* key_name(uint32_t c) {
 switch(c){case 105:return "LEFT";case 106:return "RIGHT";case 113:return "MUTE";
 case 114:return "VOL-";case 115:return "VOL+";case 169:return "ANSWER";
 case 223:return "HANGUP";case 248:return "VOICE";case 373:return "MODE";
 default:return "UNKNOWN";}
}
inline const char* value_name(int32_t v){
 switch(v){case 0:return "RELEASED";case 1:return "PRESSED";case 2:return "REPEAT";default:return "OTHER";}
}
inline void on_key(KeyState& s,uint32_t code,int32_t val,uint64_t ms){
 s.last_code=code;s.last_value=val;s.last_event_ms=ms;++s.event_count;
 if(code==MUTE_KEY){
  if(val==1&&!s.mute_down){s.mute_down=true;s.mute_fired=false;s.mute_down_ms=ms;}
  else if(val==0){s.mute_down=false;s.mute_fired=false;}
 }
 if(code!=MODE_KEY)return;
 if(val==1&&!s.mode_down){s.mode_down=true;s.mode_fired=false;s.mode_down_ms=ms;}
 else if(val==0){s.mode_down=false;s.mode_fired=false;}
}
inline bool on_tick(KeyState& s,uint64_t ms){
 if(s.mode_down&&!s.mode_fired&&ms>=s.mode_down_ms&&ms-s.mode_down_ms>=MODE_HOLD_MS){
  s.mode_fired=true;s.active=true;return true;
 }return false;
}

inline bool on_mute_hold_tick(KeyState& s,uint64_t ms){
 if(s.mute_down&&!s.mute_fired&&ms>=s.mute_down_ms&&ms-s.mute_down_ms>MUTE_HOLD_MS){
  s.mute_fired=true;return true;
 }return false;
}


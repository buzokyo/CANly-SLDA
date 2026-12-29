// SLDA prototype: passive steering evdev + Wayland SHM + optional ILM/ScreenBroker.
// No EVIOCGRAB, no factory service changes. ARM build requires factory sysroot.
#include "key_logic.h"
#include "touch_state.h"
#include "ui_navigation.h"
#include "autoload.h"
#ifdef SLDA_WITH_ILM
#include "dash_observer.h"
#endif
#include "usb_can_ui.h"
#include "dash_overlay.h"
#include "cluster_graphics.h"
#include "awd_art.h"
#include "torque_bars.h"
#include "vitara_assets.h"
#include "vitara_cache.h"
#include "native_font.h"
#include "inc_gnss.h"
#include "inc_sensor_worker.h"
#include "inc_recorder.h"
#ifdef SLDA_WITH_ILM
#include "screenbroker_activation.h"
#include "egl_renderer.h"
#include "canly_gpu_ui.h"
#include "canly_navit_session.h"
static CanlyGpuUi* gpu_ui=nullptr;
#endif
#include <wayland-client.h>
#ifdef SLDA_LEGACY_WAYLAND
#include "legacy_wayland_compat.h"
#endif
#include <linux/input.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <errno.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
// Parse unsigned CLI options without Debian 13's __isoc23_strtoul symbol.
// Accepts decimal and 0x hexadecimal (and traditional leading-zero octal).
static bool parse_u32(const char* p,uint32_t& value){
 if(!p||!*p)return false;
 unsigned base=10;
 if(p[0]=='0'){
  base=8;
  if(p[1]=='x'||p[1]=='X'){base=16;p+=2;if(!*p)return false;}
 }
 uint32_t n=0;
 for(;*p;++p){
  unsigned d;
  if(*p>='0'&&*p<='9')d=unsigned(*p-'0');
  else if(*p>='a'&&*p<='f')d=unsigned(*p-'a'+10);
  else if(*p>='A'&&*p<='F')d=unsigned(*p-'A'+10);
  else return false;
  if(d>=base||n>(UINT32_MAX-d)/base)return false;
  n=n*base+d;
 }
 value=n;return true;
}
static constexpr int W=800,H=480;
static constexpr int SHM_SLOTS=3;
static constexpr int SHM_FRAME_BYTES=W*H*4;
enum UiStage { STAGE_INSPECT, STAGE_COMMIT, STAGE_CREATE, STAGE_REGISTER, STAGE_ACTIVATE };
static volatile sig_atomic_t run=1;static void stop(int){run=0;}
static uint64_t now_ms(){timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);return uint64_t(t.tv_sec)*1000+t.tv_nsec/1000000;}
static uint32_t* px=nullptr;
static void rect(int x,int y,int w,int h,uint32_t color){
#ifdef SLDA_WITH_ILM
 if(gpu_ui){gpu_ui->rect(x,y,w,h,color);return;}
#endif
 int l=x<0?0:x,t=y<0?0:y,r=x+w>W?W:x+w,b=y+h>H?H:y+h;
 for(int j=t;j<b;++j)for(int i=l;i<r;++i)px[j*W+i]=color;
}
static SldaNativeFont native_font{};
static double font_size_for_scale(int scale){
 // Render visible Bosch glyphs near prior 5x7 text heights:
 // former scale 2 -> 14px ink, 3 -> 21px, 4 -> 28px.
 return scale==6?60.0:(scale==2?21.0:(scale==3?30.0:(scale==4?40.0:11.0*scale)));
}
static void label(int x,int y,const char* text,int scale,uint32_t color){
#ifdef SLDA_WITH_ILM
 if(gpu_ui){gpu_ui->label(native_font,x,y,0,0,text,font_size_for_scale(scale),color,false);return;}
#endif
 native_font.draw_label(px,W,H,x,y,text,font_size_for_scale(scale),color);
}
static void label_centered(int x,int y,int w,int h,const char* text,
                           int scale,uint32_t color){
#ifdef SLDA_WITH_ILM
 if(gpu_ui){gpu_ui->label(native_font,x,y,w,h,text,font_size_for_scale(scale),color,true);return;}
#endif
 native_font.draw_centered(px,W,H,x,y,w,h,text,font_size_for_scale(scale),color);
}
// Measure actual factory font ink (GPU cache or Cairo fallback).
static NativeTextExtents dash_ink(const char* text,int scale){
 NativeTextExtents e{};
#ifdef SLDA_WITH_ILM
 if(gpu_ui){
  auto* t=gpu_ui->text(native_font,text,font_size_for_scale(scale));
  if(t){e.width=t->ink_w;e.height=t->ink_h;}
  return e;
 }
#endif
 if(!native_font.ready)return e;
 unsigned char dummy[4]{};
 void* surface=native_font.surface_create(dummy,2,1,1,4);
 if(!surface)return e;
 void* ctx=native_font.context_create(surface);
 if(ctx){native_font.set_face(ctx,native_font.cairo_face);native_font.set_size(ctx,font_size_for_scale(scale));native_font.extents(ctx,text,&e);native_font.context_destroy(ctx);}
 native_font.surface_destroy(surface);
 return e;
}
static void dash_right(int right,int y,const char* text,int scale,uint32_t c){
 label(right-int(std::ceil(dash_ink(text,scale).width)),y,text,scale,c);
}
static void dash_triangle(int x,int y,int w,int h,bool up,uint32_t c){
#ifdef SLDA_WITH_ILM
 if(gpu_ui){gpu_ui->triangle(x,y,w,h,up,c);return;}
#endif
 if(h<1||w<1)return;
 for(int i=0;i<h;++i){
  int row=up?i:h-1-i;
  int width=1+(w-1)*row/(h>1?h-1:1);
  rect(x+(w-width)/2,y+i,width,1,c);
 }
}
static void cluster_background(){
#ifdef SLDA_WITH_ILM
 if(gpu_ui){if(!gpu_ui->cluster_background())rect(0,0,W,H,0xff081727);return;}
#endif
 if(px)cluster_decode(px);
}
static void awd_picture(int level){
#ifdef SLDA_WITH_ILM
 if(gpu_ui){gpu_ui->awd_picture(level);return;}
#endif
 if(px)for(unsigned y=0;y<AWD_ART_H;y++)for(unsigned x=0;x<AWD_ART_W;x++)px[(181+y)*W+634+x]=awd_rgb(y*AWD_ART_W+x,level);
}
static void cluster_bar(int x,int y,int w,int h){
 if(w<=0)return;
#ifdef SLDA_WITH_ILM
 if(gpu_ui){gpu_ui->cluster_bar(x,y,w,h);return;}
#endif
 for(int i=0;i<w;i++){unsigned k=unsigned(i)*127/unsigned(w);rect(x+i,y,1,h,0xff000000u|((12+158*k/127)<<16)|((173+67*k/127)<<8)|(224+29*k/127));}
}
static void cluster_gauge(int x,int pct,bool coolant){
 if(pct<0)return;
 pct=std::min(100,pct);
 for(int i=0;i<4;i++){
  int filled=std::max(0,std::min(37,(pct*164/100)-i*41));
  uint32_t col=coolant&&i==3?0xfff36c70:!coolant&&pct<=10?0xfff1ad53:0xff65d9ed;
  if(filled)rect(x+i*41,136,filled,6,col);
 }
}
struct Hist{uint32_t code;int32_t value;};
static Hist hist[9]{};static int hist_count=0;
static TouchState touch_state{};
static UiNavigation ui_nav{};
static UsbCanUi usb_can{};
static uint64_t fuel_reset_down_ms=0;
static DashSetting autoload_setting;
static DashSetting navit_source_setting{"/var/opt/bosch/dynamic/canly-public/navit-oem-dr"};
static DashBoot dash_boot;
static void dash_start(){
 if(!usb_can.pid)usb_can.start(true,now_ms(),true);
}
static DashOverlay dash_overlay{};
static int32_t dash_reveal_id=-1;
static VitaraAsset vitara_side{};
static VitaraAsset vitara_rear{};
static VitaraRotationCache side_rotation{};
static VitaraRotationCache rear_rotation{};
static constexpr int VITARA_BASELINE_Y=395;
static constexpr int VITARA_SIDE_X=80;
static constexpr int VITARA_REAR_X=524;
static IncGnss inc_gnss{}; // UI-only snapshot: never mutated by sensor thread
static IncSensorWorker sensor_worker{};
static IncRecorder inc_recorder{};
static uint32_t handled_capture_taps=0;
static bool gnss_display_mode=false;
// Two-second, event-driven footer notification; no persistent debug key panel.
static constexpr uint64_t KEY_FOOTER_DURATION_MS=2000;
static uint64_t last_key_event_ms=0;
static bool key_footer_visible=false;
static bool last_odo_fresh=false;
// Only motion exceeding the actual last-rendered image by 0.15 degrees
// should schedule an expensive Main redraw. GNSS/RMC data is invisible there.
static bool main_motion_needs_redraw(uint64_t now){
 if(ui_nav.page!=UiPage::Main)return false;
 const VehicleTilt& tilt=inc_gnss.tilt;
 const bool live=tilt.has_accel&&now>=tilt.last_accel_ms&&
                 now-tilt.last_accel_ms<2000;
 const double pitch=live?tilt.pitch:0.0;
 const double roll=live?tilt.roll:0.0;
 const bool motion=(vitara_side.loaded&&vitara_cache_needs_update(side_rotation,pitch))||
        (vitara_rear.loaded&&vitara_cache_needs_update(rear_rotation,-roll));
 const bool odo_fresh=inc_odo_fresh(inc_gnss.odometer,now);
 return motion||inc_gnss.odometer.dirty||odo_fresh!=last_odo_fresh;
}
static bool telemetry_needs_redraw(uint64_t now){
 if(ui_nav.page==UiPage::Navigation||ui_nav.page==UiPage::UsbCan||ui_nav.page==UiPage::Dash)return false;
 if(ui_nav.page==UiPage::Main)return main_motion_needs_redraw(now);
 return (gnss_display_mode&&inc_gnss.dirty)||inc_gnss.odometer.dirty;
}
static bool hello_only=false;
static void draw(const KeyState& s){
 if(hello_only){
  rect(0,0,W,H,0xff101e2c);
  label_centered(0,125,W,96,"HELLO SLDA",6,0xff7de3fa);
  label_centered(0,236,W,45,"Native Wayland / ILM example",3,0xffffffff);
  label_centered(0,302,W,40,"HOME: OEM screen   |   hold MUTE: return",2,0xffc0d4e5);
  return;
 }
 rect(0,0,W,H,0xff0a1018);if(dash_overlay.visible)rect(0,0,W,65,0xff15303a);
 char b[110];
 if(ui_nav.page==UiPage::Main){
  if(dash_overlay.visible){
  label(25,15,"CANLY",4,0xff36e7ac);
  rect(UI_DASH_X,8,UI_DASH_W,50,0xff28445a);
  label_centered(UI_DASH_X,8,UI_DASH_W,50,"VIRTUAL DASH",2,0xffffffff);
  rect(UI_SETTINGS_X,UI_SETTINGS_Y,UI_SETTINGS_W,UI_SETTINGS_H,
       ui_nav.down&&ui_nav.armed?0xff227f61:0xff28445a);
  label_centered(UI_SETTINGS_X,UI_SETTINGS_Y,UI_SETTINGS_W,UI_SETTINGS_H,
                 "SETTINGS",2,0xffffffff);
#ifdef SLDA_WITH_ILM
  if(gpu_ui&&ui_nav.nav_enabled){
   rect(UI_NAV_X,UI_NAV_Y,UI_NAV_W,UI_NAV_H,ui_nav.down&&ui_nav.target==UiTarget::Navigation&&ui_nav.armed?0xff227f61:0xff28445a);
   label_centered(UI_NAV_X,UI_NAV_Y,UI_NAV_W,UI_NAV_H,"NAVIGATION",2,0xffffffff);
  }
#endif
  }
  // Python convention: +pitch = nose up. Side silhouette faces left,
  // so clockwise screen rotation lifts its left (front) edge.
  // +roll = vehicle left up. Viewed from rear, left side is on screen right,
  // so counterclockwise screen rotation lifts the right edge.
  const VehicleTilt& tilt=inc_gnss.tilt;
  const bool live=tilt.has_accel&&now_ms()-tilt.last_accel_ms<2000;
  // Render raw angles: no EMA or presentation smoothing. Cache costly
  // bilinear artwork until the underlying axis changes by >0.15 degrees.
  const double pitch=live?tilt.pitch:0.0,roll=live?tilt.roll:0.0;
#ifdef SLDA_WITH_ILM
  if(gpu_ui){
   gpu_ui->asset(vitara_side,gpu_ui->side,VITARA_SIDE_X,VITARA_BASELINE_Y,pitch);
   gpu_ui->asset(vitara_rear,gpu_ui->rear,VITARA_REAR_X,VITARA_BASELINE_Y,-roll);
   side_rotation.angle=pitch;side_rotation.valid=true;
   rear_rotation.angle=-roll;rear_rotation.valid=true;
   char angles[2][32]{};
   snprintf(angles[0],sizeof(angles[0]),"%.1f\xC2\xB0",pitch);
   snprintf(angles[1],sizeof(angles[1]),"%.1f\xC2\xB0",roll);
   gpu_ui->label(native_font,VITARA_SIDE_X+200,VITARA_BASELINE_Y,0,H-VITARA_BASELINE_Y,angles[0],38,0xffffffff,true);
   gpu_ui->label(native_font,VITARA_REAR_X+97,VITARA_BASELINE_Y,0,H-VITARA_BASELINE_Y,angles[1],38,0xffffffff,true);
  }else
#endif
  {
  if(vitara_cache_needs_update(side_rotation,pitch))
   vitara_cache_build(side_rotation,vitara_side,W,H,VITARA_SIDE_X,VITARA_BASELINE_Y,pitch);
  if(vitara_cache_needs_update(rear_rotation,-roll))
   vitara_cache_build(rear_rotation,vitara_rear,W,H,VITARA_REAR_X,VITARA_BASELINE_Y,-roll);
  vitara_cache_blit(px,W,H,side_rotation);
  vitara_cache_blit(px,W,H,rear_rotation);
  // Center both readouts between the images' baseline and screen bottom.
  // Ink extents determine equal top and bottom gaps.
  native_font.draw_angles(px,W,H,pitch,roll,
                          VITARA_SIDE_X+200,VITARA_REAR_X+97,
                          VITARA_BASELINE_Y,H);
  }
  // The car artwork begins below this upper region. Keep both large
  // readouts inside the empty space without overlapping any vehicle pixels.
  const IncOdometer& odo=inc_gnss.odometer;
  const bool odo_fresh=inc_odo_fresh(odo,now_ms());
  double displayed_kmh=0.0;
  char speed_text[64]{};
  if(inc_odo_display_speed(odo,now_ms(),displayed_kmh))
   snprintf(speed_text,sizeof(speed_text),"%.1f KM/H",displayed_kmh);
  else
   snprintf(speed_text,sizeof(speed_text),"--.- KM/H");
  // Preserve existing 40px speed and 30px trip font sizes.
  label_centered(240,85,320,55,speed_text,4,0xffffffff);
  char trip_text[64]{};
  if(!odo.initialized)
   snprintf(trip_text,sizeof(trip_text),"--.- km");
  else
   snprintf(trip_text,sizeof(trip_text),"%.1f km",inc_odo_trip_km(odo));
  label_centered(240,153,320,36,trip_text,3,0xff93e9d1);
  last_odo_fresh=odo_fresh;

  if(!vitara_side.loaded||!vitara_rear.loaded)
   label(40,410,"VITARA ASSETS MISSING - SEE LOG",2,0xffffdd77);
  return;
 }
 if(dash_overlay.visible){
 rect(UI_BACK_X,UI_BACK_Y,UI_BACK_W,UI_BACK_H,
      ui_nav.down&&ui_nav.armed?0xff227f61:0xff28445a);
 label_centered(UI_BACK_X,UI_BACK_Y,UI_BACK_W,UI_BACK_H,"BACK",2,0xffffffff);
 }
 if(ui_nav.page==UiPage::Dash){
  constexpr uint32_t white=0xfff0f6ff,sub=0xffc0d4e5,cyan=0xff7de3fa,green=0xff93f0b6;
  cluster_background();
  const bool controls=dash_overlay.visible;
  const uint64_t now=now_ms();
  const bool fresh=usb_can.pid&&usb_can.hud&&usb_can.last_hud&&now-usb_can.last_hud<1500;
  const bool ext=fresh&&usb_can.last_cluster&&now-usb_can.last_cluster<1500;
  #include "awd_hud_render.inc"
  // Clock and Trip C symbols are static graphics; live values are never baked in.
  if(ext&&usb_can.dash_minutes>=0)snprintf(b,sizeof b,"%02lld:%02lld",usb_can.dash_minutes/60,usb_can.dash_minutes%60);else strcpy(b,"--:--");
  label_centered(350,418,100,35,b,3,white);
  if(ext&&usb_can.dash_trip>=0)snprintf(b,sizeof b,"%s%lld.%lld km",usb_can.trip_uncertain?"?":"",usb_can.dash_trip/10,usb_can.dash_trip%10);else strcpy(b,"--.- km");
  label_centered(575,416,190,39,b,3,white);
  if(controls){
   rect(0,0,W,61,0xff0b1c2e);
   rect(UI_BACK_X,UI_BACK_Y,UI_BACK_W,UI_BACK_H,0xff203b51);
   label_centered(UI_BACK_X,UI_BACK_Y,UI_BACK_W,UI_BACK_H,"BACK",2,cyan);
   rect(590,8,196,50,0xff203b51);
   label_centered(590,8,196,50,usb_can.pid?"STOP":"START",2,cyan);
   snprintf(b,sizeof b,"%s",fresh?(usb_can.dash_speed>=0?"CAN LIVE":"WAITING FOR CAN"):usb_can.status);
   label_centered(132,8,252,35,b,2,white);
   rect(UI_FUEL_RESET_X,UI_FUEL_RESET_Y,UI_FUEL_RESET_W,UI_FUEL_RESET_H,ui_nav.down&&ui_nav.target==UiTarget::FuelReset&&ui_nav.armed?0xff227f61:0xff203b51);
   label_centered(UI_FUEL_RESET_X,UI_FUEL_RESET_Y,UI_FUEL_RESET_W,UI_FUEL_RESET_H,"RESET FUEL",2,cyan);
   if(!strncmp(usb_can.state_status,"STATE FUEL RESET",16))label_centered(132,42,252,17,usb_can.state_status+6,1,0xffffa640);
   else if(!strncmp(usb_can.state_status,"STATE INVALID",13)||!strncmp(usb_can.state_status,"STATE SAVE FAILED",17))label_centered(132,42,252,17,usb_can.state_status,1,0xffffa640);
   else {snprintf(b,sizeof b,"RX %llu FPS%s",fresh?usb_can.rate:0ULL,ext&&usb_can.trip_uncertain?"  TRIP UNVERIFIED":"");label_centered(132,42,252,17,b,1,sub);}
  }
  return;
 }
 if(ui_nav.page==UiPage::UsbCan){
  if(dash_overlay.visible)label(155,15,"USB CAN DIAGNOSTICS",3,0xff36e7ac);
  label(20,75,"500 KBIT/S   HARDWARE LISTEN ONLY",2,0xff93e9d1);
  label(20,108,usb_can.status,2,0xffffffff);
  snprintf(b,sizeof(b),"CLOCK %u HZ   FEATURES %08X",usb_can.clock,usb_can.features);
  label(20,145,b,2,0xffc3d6e4);
  snprintf(b,sizeof(b),"RX %llu   RATE %llu FPS",usb_can.good,usb_can.rate);
  label(20,185,b,3,0xff36e7ac);
  snprintf(b,sizeof(b),"INVALID %llu   OVERFLOW %llu   STD IDS %u",usb_can.bad,usb_can.overflow,usb_can.unique);
  label(20,231,b,2,0xffc3d6e4);
  snprintf(b,sizeof(b),"124 RPM %u    314 SPEED %u",usb_can.rpm,usb_can.speed);
  label(20,266,b,2,0xffc3d6e4);
  snprintf(b,sizeof(b),"1E9 ABS %u    1EF ESP %u",usb_can.abs,usb_can.esp);
  label(20,299,b,2,0xffc3d6e4);
  const int xx[]={UI_USB_PROBE_X,UI_USB_RX_X,UI_USB_STOP_X};
  const char* names[]={"PROBE","RX 20 SEC","STOP"};
  const bool enabled[]={!usb_can.pid,!usb_can.pid&&usb_can.probed,usb_can.pid!=0&&!usb_can.stopping};
  for(int i=0;i<3;++i){
   rect(xx[i],UI_USB_BTN_Y,UI_USB_BTN_W,UI_USB_BTN_H,enabled[i]?0xff28445a:0xff202830);
   label_centered(xx[i],UI_USB_BTN_Y,UI_USB_BTN_W,UI_USB_BTN_H,names[i],2,enabled[i]?0xffffffff:0xff8a929a);
  }
  label(20,448,"PARKED BENCH TEST ONLY  |  LOGS IN /RUN",2,0xff93e9d1);
  return;
 }
 if(dash_overlay.visible){
 label(155,15,"CANLY SETTINGS",3,0xff36e7ac);
 rect(UI_USB_X,UI_USB_Y,UI_USB_W,UI_USB_H,0xff28445a);
 label_centered(UI_USB_X,UI_USB_Y,UI_USB_W,UI_USB_H,"USB CAN",2,0xffffffff);
 if(ui_nav.nav_enabled){
  rect(UI_SOURCE_X,UI_SOURCE_Y,UI_SOURCE_W,UI_SOURCE_H,navit_source_setting.enabled?0xff227f61:0xff28445a);
  label_centered(UI_SOURCE_X,UI_SOURCE_Y,UI_SOURCE_W,navit_source_setting.failed?26:UI_SOURCE_H,
                 navit_source_setting.enabled?"NAV: OEM DR":"NAV: NMEA",2,0xffffffff);
  if(navit_source_setting.failed)label_centered(UI_SOURCE_X,UI_SOURCE_Y+26,UI_SOURCE_W,24,"NOT SAVED",2,0xffffdd77);
 }
 }
 // Dedicated odometer health diagnostics for comparing reception against
 // the OEM diagnostic speed; show packet age and gap counters, not just CNT.
 const IncOdometer& odo=inc_gnss.odometer;
 label(520,70,"INC ODOMETER",2,0xff36e7ac);
 if(!odo.initialized){
  label(520,96,"NO ODO DATA",2,0xffffdd77);
 }else{
  snprintf(b,sizeof(b),"PULSES %u",odo.total);
  label(520,94,b,2,0xffc3d6e4);
  const uint64_t clock=now_ms();
  const uint64_t age=clock>=odo.last_receive_ms?
                     clock-odo.last_receive_ms:0;
  snprintf(b,sizeof(b),"CNT %u DIR %u AGE %llu",
           unsigned(odo.last_counter),unsigned(odo.reverse_select),
           (unsigned long long)age);
  label(520,117,b,2,0xffc3d6e4);
  snprintf(b,sizeof(b),"GAP H%u T%u MAX %u",
           odo.host_gaps,odo.tick_gaps,odo.max_host_gap_ms);
  label(520,140,b,2,0xffc3d6e4);
 }
 if(!gnss_display_mode){
 label(30,175,"RECENT EVENTS",2,0xff36e7ac);
 for(int i=0;i<hist_count&&i<5;++i){
  snprintf(b,sizeof(b),"%s  %u  %s",key_name(hist[i].code),hist[i].code,value_name(hist[i].value));
  label(30,207+i*28,b,2,i==0?0xffffdd77:0xffc3d6e4);
 }
 }else{
 label(26,87,"INC-SCC GNSS RMC",2,0xff36e7ac);
 if(!inc_gnss.has_fix){
  label(30,124,inc_gnss.fd>=0?"WAITING FOR RMC":"GNSS UNAVAILABLE",2,0xffffdd77);
 }else{
  const RmcFix& f=inc_gnss.fix;
  if(f.date_quality==RMC_OK){
   const unsigned year=f.year2>=80?1900u+f.year2:2000u+f.year2;
   snprintf(b,sizeof(b),"DATE %02u/%02u/%04u",f.day,f.month,year);
  }else snprintf(b,sizeof(b),"DATE %s",rmc_quality_label(f.date_quality));
  label(30,122,b,2,0xffffffff);
  snprintf(b,sizeof(b),"UTC %02u:%02u:%02u",f.hour,f.minute,f.second);
  label(30,148,b,2,0xffffffff);
  snprintf(b,sizeof(b),"FIX %s",f.active?"VALID":"VOID");
  label(30,174,b,2,f.active?0xff36e7ac:0xffffdd77);
  snprintf(b,sizeof(b),"LAT %.6f %c",f.latitude<0?-f.latitude:f.latitude,f.ns);
  label(30,200,b,2,0xffc3d6e4);
  snprintf(b,sizeof(b),"LON %.6f %c",f.longitude<0?-f.longitude:f.longitude,f.ew);
  label(30,226,b,2,0xffc3d6e4);
  snprintf(b,sizeof(b),"SPEED %.2f KMH",f.speed_knots*1.852);
  label(30,252,b,2,0xffffffff);
  if(f.course_quality==RMC_OK)snprintf(b,sizeof(b),"COURSE %.1f DEG",f.course_deg);
  else snprintf(b,sizeof(b),"COURSE %s",rmc_quality_label(f.course_quality));
  label(30,278,b,2,0xffc3d6e4);
  if(f.mode_quality==RMC_OK)snprintf(b,sizeof(b),"MODE %c %s",f.mode,rmc_mode_name(f.mode));
  else snprintf(b,sizeof(b),"MODE %s",rmc_quality_label(f.mode_quality));
  label(30,304,b,2,0xffc3d6e4);
 }
 }
 rect(UI_AUTO_X,UI_AUTO_Y,UI_AUTO_W,UI_AUTO_H,autoload_setting.enabled?0xff227f61:0xff28445a);
 label_centered(UI_AUTO_X,UI_AUTO_Y,UI_AUTO_W,UI_AUTO_H,
                autoload_setting.enabled?"AUTOLOAD VIRTUAL DASH   ON":"AUTOLOAD VIRTUAL DASH   OFF",2,0xffffffff);
 if(autoload_setting.failed)label(30,426,"SETTING NOT SAVED",2,0xffffdd77);
  rect(507,168,280,272,0xff1e2a38);
 label(520,183,"INC CAPTURE",2,0xff36e7ac);
 label(520,213,inc_recorder.status,2,inc_recorder.active?0xff36e7ac:0xffffdd77);
 uint64_t end_ms=inc_recorder.active?inc_rec_now_ms():inc_recorder.stopped_ms;
 uint64_t elapsed=inc_recorder.started_ms&&end_ms>=inc_recorder.started_ms?(end_ms-inc_recorder.started_ms)/1000:0;
 snprintf(b,sizeof(b),"TIME %02llu:%02llu:%02llu",
   (unsigned long long)(elapsed/3600),(unsigned long long)((elapsed/60)%60),(unsigned long long)(elapsed%60));
 label(520,245,b,2,0xffffffff);
 snprintf(b,sizeof(b),"SCC %.1f MB",double(inc_rec_file_bytes(inc_recorder.scc_path))/1048576.0);
 label(520,274,b,2,0xffc3d6e4);
 snprintf(b,sizeof(b),"ADR3 %.1f MB",double(inc_rec_file_bytes(inc_recorder.adr3_path))/1048576.0);
 label(520,303,b,2,0xffc3d6e4);
 rect(TOUCH_TARGET_X,TOUCH_TARGET_Y,TOUCH_TARGET_W,TOUCH_TARGET_H,
 touch_state.target_pressed?0xff227f61:(inc_recorder.active?0xff804538:0xff28445a));
 const char* capture_text=inc_recorder.active?"STOP":"START";
 label_centered(TOUCH_TARGET_X,TOUCH_TARGET_Y,TOUCH_TARGET_W,TOUCH_TARGET_H,
                capture_text,3,0xffffffff);
 rect(0,451,W,29,0xff15303a);
 if(key_footer_visible && last_key_event_ms &&
    now_ms()-last_key_event_ms<KEY_FOOTER_DURATION_MS){
  snprintf(b,sizeof(b),"WHEEL %s %u  %s",
           key_name(s.last_code),s.last_code,value_name(s.last_value));
  label(22,458,b,2,s.last_value==1?0xffffdd77:0xff93e9d1);
 }
}
static int steering(){
 DIR* d=opendir("/dev/input");if(!d)return -1;int chosen=-1;dirent* e=nullptr;
 while((e=readdir(d))){
  if(strncmp(e->d_name,"event",5))continue;
  char p[512];
  int len=snprintf(p,sizeof(p),"/dev/input/%s",e->d_name);
  if(len<0||static_cast<size_t>(len)>=sizeof(p))continue;
  int fd=open(p,O_RDONLY|O_NONBLOCK|O_CLOEXEC);if(fd<0)continue;
  char name[256]{};input_id id{};
  if(ioctl(fd,EVIOCGNAME(sizeof(name)),name)>=0&&ioctl(fd,EVIOCGID,&id)>=0
     &&strcmp(name,"input_scc")==0&&id.version==0){chosen=fd;fprintf(stderr,"Monitoring %s\n",p);break;}
  close(fd);
 }
 closedir(d);return chosen;
}
// Bosch uses the Wayland serverinfo connection-ID event for the upper 16 bits of the ILM handle.
// Probe the extension without mutating ScreenBroker or factory layer ownership.
static const wl_message serverinfo_requests[]={{"get_connection_id","",nullptr}};
static const wl_message serverinfo_events[]={{"connection_id","u",nullptr}};
static const wl_interface serverinfo_interface={"serverinfo",1,1,serverinfo_requests,1,serverinfo_events};
struct App{
 wl_display* d=nullptr;wl_compositor* c=nullptr;wl_shm* shm=nullptr;
 wl_seat* seat=nullptr;wl_touch* touch=nullptr;wl_keyboard* keyboard=nullptr;bool touch_capable=false;uint32_t seat_version=0;
 int evdev_touch_fd=-1;
 int raw_x=0,raw_y=0,min_x=0,max_x=4095,min_y=0,max_y=4095;
 bool evdev_pressed=false,evdev_has_xy=false;
 uint64_t evdev_last_ms=0;
 wl_shell* shell=nullptr;wl_shell_surface* shell_surface=nullptr;
 struct ShmSlot {wl_buffer* buffer=nullptr;bool busy=false;};
 wl_surface* surface=nullptr;ShmSlot slots[SHM_SLOTS]{};void* map=nullptr;int fd=-1;
 unsigned dropped_frames=0;
 bool visible=false; bool redraw_pending=false; uint64_t last_frame_ms=0; unsigned frame_count=0;
 wl_proxy* serverinfo=nullptr; uint32_t server_connection_id=0xffffffffu;
#ifdef SLDA_WITH_ILM
 SldaActivation activation;
 EglRenderer egl_renderer;
 CanlyGpuUi gpu;
 CanlyNavitSession navit;
 bool egl_mode=false;
 bool configure_own_surface=false;
 bool attach_empty_overlay_layer=false;
 bool set_destination_rectangle=false;
 bool commit_destination_rectangle=false;
#endif
};
static void shm_released(void* data,wl_buffer*){
 auto* slot=static_cast<App::ShmSlot*>(data);
 slot->busy=false;
}
static const wl_buffer_listener shm_callbacks={shm_released};
static void serverinfo_id(void* u,wl_proxy*,uint32_t id){
 auto& a=*static_cast<App*>(u);
 a.server_connection_id=id;
 fprintf(stderr,"WAYLAND SERVERINFO connection_id=%u\n",id);
}
// Use wl_proxy_marshal_constructor instead of modern generated request wrappers:
// the factory client uses an older Wayland ABI and legacy constructor layout.
static int map_axis(int raw,int lo,int hi,int pixels){
 if(hi<=lo)return 0;
 if(raw<lo)raw=lo;
 if(raw>hi)raw=hi;
 return int((int64_t(raw-lo)*(pixels-1)+(hi-lo)/2)/(hi-lo));
}
static bool open_evdev_touch(App& a){
 const char* path="/dev/input/event4";
 int fd=open(path,O_RDONLY|O_NONBLOCK|O_CLOEXEC);
 if(fd<0){perror("EVDEV_TOUCH OPEN");return false;}
 char name[256]{};
 if(ioctl(fd,EVIOCGNAME(sizeof(name)),name)<0||strcmp(name,"Neonode zForce touchscreen")!=0){
  fprintf(stderr,"EVDEV_TOUCH refused unverified device: %s\n",name);close(fd);return false;
 }
 input_absinfo ax{},ay{};
 if(ioctl(fd,EVIOCGABS(ABS_X),&ax)<0||ioctl(fd,EVIOCGABS(ABS_Y),&ay)<0
   ||ax.minimum>=ax.maximum||ay.minimum>=ay.maximum){
  fputs("EVDEV_TOUCH missing valid ABS_X/Y ranges\n",stderr);close(fd);return false;
 }
 a.evdev_touch_fd=fd;
 a.min_x=ax.minimum;a.max_x=ax.maximum;
 a.min_y=ay.minimum;a.max_y=ay.maximum;
 fprintf(stderr,"EVDEV_TOUCH READY name=%s x=[%d,%d] y=[%d,%d]; Wayland touch focus required\n",
  name,a.min_x,a.max_x,a.min_y,a.max_y);
 return true;
}
static void process_evdev_touch(App& a){
 if(a.evdev_touch_fd<0)return;
 input_event e{};
 bool changed=false;
 ssize_t n=0;
 while((n=read(a.evdev_touch_fd,&e,sizeof(e)))==ssize_t(sizeof(e))){
  if(e.type==EV_ABS&&e.code==ABS_X){a.raw_x=e.value;changed=true;a.evdev_has_xy=true;}
  else if(e.type==EV_ABS&&e.code==ABS_Y){a.raw_y=e.value;changed=true;a.evdev_has_xy=true;}
  else if(e.type==EV_KEY&&e.code==BTN_TOUCH){a.evdev_pressed=e.value!=0;changed=true;}
  else if(e.type==EV_SYN&&e.code==SYN_DROPPED){a.evdev_has_xy=false;changed=false;}
  else if(e.type==EV_SYN&&e.code==SYN_REPORT&&changed){
   a.evdev_last_ms=now_ms();
   bool navit_touch=false;
#ifdef SLDA_WITH_ILM
   navit_touch=a.navit.touch_id>=0;
#endif
   if(a.evdev_pressed&&a.evdev_has_xy&&(touch_state.down||ui_nav.down||navit_touch)){
    const int x=map_axis(a.raw_x,a.min_x,a.max_x,W);
    const int y=map_axis(a.raw_y,a.min_y,a.max_y,H);
    if(ui_nav.down)ui_nav_move(ui_nav,ui_nav.id,x,y);
#ifdef SLDA_WITH_ILM
    else if(navit_touch)a.navit.move(a.navit.touch_id,x,y);
#endif
    else touch_move(touch_state,touch_state.id,x,y);
    static uint64_t last_log=0;
    if(a.evdev_last_ms-last_log>=250){
     fprintf(stderr,"EVDEV TOUCH x=%d y=%d raw_x=%d raw_y=%d (Wayland focus verified)\n",
      x,y,a.raw_x,a.raw_y);
     last_log=a.evdev_last_ms;
    }
   }
   changed=false;
  }
 }
 if(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK){
  perror("EVDEV_TOUCH read");close(a.evdev_touch_fd);a.evdev_touch_fd=-1;
 }
}
static bool toolbar_can_hide(const App& a){
 if(!a.visible)return false;
 if(ui_nav.page==UiPage::Dash)
  return usb_can.pid&&usb_can.hud&&!usb_can.stopping&&!strcmp(usb_can.status,"RECEIVING - LISTEN ONLY")&&
    strncmp(usb_can.state_status,"STATE INVALID",13)&&strncmp(usb_can.state_status,"STATE SAVE FAILED",17);
#ifdef SLDA_WITH_ILM
 if(ui_nav.page==UiPage::Navigation)return a.navit.ready&&!a.navit.failed&&!a.navit.stopping;
#endif
 return true;
}
static bool toolbar_touch_active(const App& a){
#ifdef SLDA_WITH_ILM
 if(a.navit.touch_id>=0)return true;
#else
 (void)a;
#endif
 return ui_nav.down||touch_state.down||dash_reveal_id>=0;
}
static void touch_down_event(void* u,wl_touch*,uint32_t serial,uint32_t time,wl_surface* surface,int32_t id,wl_fixed_t fx,wl_fixed_t fy){
 (void)serial;(void)time;
 auto& a=*static_cast<App*>(u);
 if(hello_only)return;
 if(surface!=a.surface)return; // Never render touches directed at OEM surfaces.
 int32_t x=static_cast<int32_t>(fx)/256,y=static_cast<int32_t>(fy)/256;
 if(a.evdev_touch_fd>=0&&a.evdev_pressed&&a.evdev_has_xy
   &&now_ms()>=a.evdev_last_ms&&now_ms()-a.evdev_last_ms<300){
  x=map_axis(a.raw_x,a.min_x,a.max_x,W);
  y=map_axis(a.raw_y,a.min_y,a.max_y,H);
 }
 if(dash_reveal_id>=0||ui_nav.down||touch_state.down)return;
#ifdef SLDA_WITH_ILM
 if(a.navit.touch_id>=0)return;
#endif
 dash_boot.cancel();
 bool hidden=dash_overlay.reveal(now_ms());a.redraw_pending=true;
 if(hidden||(ui_nav.page==UiPage::Dash&&!ui_nav_hit(ui_nav,x,y))){dash_reveal_id=id;return;}
 if(ui_nav_down(ui_nav,id,x,y)){
  fuel_reset_down_ms=ui_nav.target==UiTarget::FuelReset?now_ms():0;
  a.redraw_pending=true;
  fprintf(stderr,"UI NAV DOWN page=%u id=%d x=%d y=%d\n",unsigned(ui_nav.page),id,x,y);
  return;
 }
#ifdef SLDA_WITH_ILM
 if(ui_nav.page==UiPage::Navigation){
  if(!ui_nav.down)a.navit.down(id,x,y);
  return;
 }
#endif
 if(ui_nav.page!=UiPage::Settings)return; // No capture controls on the Main page.
 touch_down(touch_state,id,x,y);
 fprintf(stderr,"TOUCH DOWN id=%d x=%d y=%d raw_x=%d raw_y=%d target=%u\n",id,x,y,int(fx),int(fy),unsigned(touch_state.target_pressed));
}
static void touch_up_event(void* u,wl_touch*,uint32_t serial,uint32_t time,int32_t id){
 (void)serial;(void)time;
 auto& a=*static_cast<App*>(u);
 if(dash_reveal_id>=0){if(dash_reveal_id==id){dash_reveal_id=-1;dash_overlay.reveal(now_ms());a.redraw_pending=true;}return;}
 if(ui_nav.down){
  UiTarget target=ui_nav.target;
  const bool was_usb=ui_nav.page==UiPage::UsbCan;
  const bool was_dash=ui_nav.page==UiPage::Dash;
  bool switched=ui_nav_up(ui_nav,id);
  const uint64_t released=now_ms();
  const bool held_reset=fuel_reset_down_ms&&released>=fuel_reset_down_ms&&released-fuel_reset_down_ms>=2000;
  if(!ui_nav.down)fuel_reset_down_ms=0;
  dash_overlay.reveal(released);
  if(switched&&target==UiTarget::Autoload)autoload_setting.toggle();
   if(switched&&target==UiTarget::NavSource)navit_source_setting.toggle();
  if(switched&&was_dash){
   if(target==UiTarget::DashStart){if(usb_can.pid)usb_can.stop();else dash_start();}
   else if(target==UiTarget::FuelReset){
    if(held_reset)usb_can.reset_fuel(released);
    else{snprintf(usb_can.state_status,sizeof usb_can.state_status,"STATE FUEL RESET HOLD 2S");usb_can.dirty=true;}
   }
   else if(target==UiTarget::Back)usb_can.stop();
  }
  if(switched&&was_usb){
   if(target==UiTarget::UsbProbe)usb_can.start(false,now_ms());
   else if(target==UiTarget::UsbReceive)usb_can.start(true,now_ms());
   else if(target==UiTarget::UsbStop||target==UiTarget::Back)usb_can.stop();
  }
  a.redraw_pending=true;
  if(switched)fprintf(stderr,"UI PAGE %s\n",ui_nav.page==UiPage::Main?"MAIN":ui_nav.page==UiPage::Settings?"SETTINGS":ui_nav.page==UiPage::UsbCan?"USB CAN":"NAVIGATION");
  return;
 }
#ifdef SLDA_WITH_ILM
 if(ui_nav.page==UiPage::Navigation){a.navit.up(id);dash_overlay.reveal(now_ms());a.redraw_pending=true;return;}
#endif
 touch_up(touch_state,id);
 dash_overlay.reveal(now_ms());a.redraw_pending=true;
 fprintf(stderr,"TOUCH UP id=%d taps=%u\n",id,touch_state.taps);
}
static void touch_motion_event(void* u,wl_touch*,uint32_t time,int32_t id,wl_fixed_t fx,wl_fixed_t fy){
 (void)time;
 auto& a=*static_cast<App*>(u);
 if(dash_reveal_id>=0)return;
 if(a.evdev_touch_fd>=0)return; // Hardware ABS_X/Y provide location, not zeroed Wayland values.
 int32_t x=static_cast<int32_t>(fx)/256,y=static_cast<int32_t>(fy)/256;
 if(ui_nav.down){ui_nav_move(ui_nav,id,x,y);a.redraw_pending=true;return;}
#ifdef SLDA_WITH_ILM
 if(ui_nav.page==UiPage::Navigation){a.navit.move(id,x,y);return;}
#endif
 touch_move(touch_state,id,x,y);
 static uint64_t last_log=0;
 uint64_t ms=now_ms();
 if(ms-last_log>=250){
  fprintf(stderr,"TOUCH MOVE id=%d x=%d y=%d raw_x=%d raw_y=%d\n",id,x,y,int(fx),int(fy));
  last_log=ms;
 }
}
static void touch_frame_event(void*,wl_touch*){}
static void touch_cancel_event(void* u,wl_touch*){
#ifdef SLDA_WITH_ILM
 static_cast<App*>(u)->navit.cancel();
#else
 (void)u;
#endif
 fuel_reset_down_ms=0;dash_reveal_id=-1;ui_nav_cancel(ui_nav);touch_cancel(touch_state);dash_overlay.reveal(now_ms());static_cast<App*>(u)->redraw_pending=true;fputs("TOUCH CANCEL\n",stderr);
}
static void touch_shape_event(void*,wl_touch*,int32_t,wl_fixed_t,wl_fixed_t){}
static void touch_orientation_event(void*,wl_touch*,int32_t,wl_fixed_t){}
static const wl_touch_listener touch_callbacks={
 touch_down_event,touch_up_event,touch_motion_event,touch_frame_event,
 touch_cancel_event,touch_shape_event,touch_orientation_event
};
// Passive Wayland keyboard trace; no grabs, injections or focus changes.
static void keyboard_keymap(void*,wl_keyboard*,uint32_t format,int32_t fd,uint32_t size){
 fprintf(stderr,"WAYLAND KEYBOARD keymap format=%u bytes=%u\n",format,size);
 if(fd>=0)close(fd);
}
static void keyboard_enter(void* u,wl_keyboard*,uint32_t serial,wl_surface* surface,wl_array*){
 auto& a=*static_cast<App*>(u);
 fprintf(stderr,"WAYLAND KEYBOARD ENTER serial=%u own_surface=%u\n",serial,unsigned(a.surface&&surface==a.surface));
}
static void keyboard_leave(void* u,wl_keyboard*,uint32_t serial,wl_surface* surface){
 auto& a=*static_cast<App*>(u);
 fprintf(stderr,"WAYLAND KEYBOARD LEAVE serial=%u own_surface=%u\n",serial,unsigned(a.surface&&surface==a.surface));
}
static void keyboard_key(void*,wl_keyboard*,uint32_t serial,uint32_t time,uint32_t key,uint32_t state){
 if(state&&dash_manual_key(key))dash_boot.cancel();
 fprintf(stderr,"WAYLAND KEYBOARD KEY serial=%u time=%u code=%u state=%u settings_500=%u\n",
  serial,time,key,state,unsigned(key==500));
}
static void keyboard_modifiers(void*,wl_keyboard*,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t){}
#ifdef WL_KEYBOARD_REPEAT_INFO_SINCE_VERSION
static void keyboard_repeat(void*,wl_keyboard*,int32_t rate,int32_t delay){
 fprintf(stderr,"WAYLAND KEYBOARD REPEAT rate=%d delay=%d\n",rate,delay);
}
static const wl_keyboard_listener keyboard_callbacks={
 keyboard_keymap,keyboard_enter,keyboard_leave,keyboard_key,keyboard_modifiers,keyboard_repeat
};
#else
static const wl_keyboard_listener keyboard_callbacks={
 keyboard_keymap,keyboard_enter,keyboard_leave,keyboard_key,keyboard_modifiers
};
#endif
static void seat_capabilities(void* u,wl_seat* seat,uint32_t caps){
 auto& a=*static_cast<App*>(u);
 bool has_touch=(caps&WL_SEAT_CAPABILITY_TOUCH)!=0;
 fprintf(stderr,"WAYLAND SEAT capabilities=0x%x touch=%u\n",caps,unsigned(has_touch));
 a.touch_capable=has_touch;
 const bool has_keyboard=(caps&WL_SEAT_CAPABILITY_KEYBOARD)!=0;
 fprintf(stderr,"WAYLAND SEAT keyboard=%u\n",unsigned(has_keyboard));
 if(has_keyboard&&!a.keyboard){
  a.keyboard=reinterpret_cast<wl_keyboard*>(wl_proxy_marshal_constructor(
   reinterpret_cast<wl_proxy*>(seat),1,&wl_keyboard_interface,nullptr));
  if(!a.keyboard)fputs("WAYLAND KEYBOARD get_keyboard failed\n",stderr);
  else {
   int rc=wl_proxy_add_listener(reinterpret_cast<wl_proxy*>(a.keyboard),
    reinterpret_cast<void (**)(void)>(const_cast<wl_keyboard_listener*>(&keyboard_callbacks)),&a);
   fprintf(stderr,"WAYLAND KEYBOARD listener rc=%d\n",rc);
  }
 }else if(!has_keyboard&&a.keyboard){
  if(a.seat_version>=3)wl_proxy_marshal(reinterpret_cast<wl_proxy*>(a.keyboard),0);
  wl_proxy_destroy(reinterpret_cast<wl_proxy*>(a.keyboard));a.keyboard=nullptr;
 }
 if(has_touch&&!a.touch){
  a.touch=reinterpret_cast<wl_touch*>(wl_proxy_marshal_constructor(
   reinterpret_cast<wl_proxy*>(seat),2,&wl_touch_interface,nullptr));
  if(!a.touch){fputs("WAYLAND TOUCH get_touch failed\n",stderr);return;}
  if(wl_proxy_add_listener(reinterpret_cast<wl_proxy*>(a.touch),
      reinterpret_cast<void (**)(void)>(const_cast<wl_touch_listener*>(&touch_callbacks)),&a)!=0)
   fputs("WAYLAND TOUCH listener registration failed\n",stderr);
  else fputs("WAYLAND TOUCH listener registered\n",stderr);
 }else if(!has_touch&&a.touch){
  fuel_reset_down_ms=0;dash_reveal_id=-1;ui_nav_cancel(ui_nav);touch_cancel(touch_state);
#ifdef SLDA_WITH_ILM
  a.navit.cancel();
#endif
  // wl_touch.release was added in Wayland v3; this seat is bound at <=3.
  if(a.seat_version>=3)
   wl_proxy_marshal(reinterpret_cast<wl_proxy*>(a.touch),0);
  wl_proxy_destroy(reinterpret_cast<wl_proxy*>(a.touch));a.touch=nullptr;
 }
}
static void seat_name(void*,wl_seat*,const char* name){
 fprintf(stderr,"WAYLAND SEAT name=%s\n",name?name:"(null)");
}
static const wl_seat_listener seat_callbacks={seat_capabilities,seat_name};
static void global(void* u,wl_registry* r,uint32_t n,const char* type,uint32_t v){
 fprintf(stderr,"WAYLAND GLOBAL name=%u type=%s version=%u\n",n,type,v);
 auto& a=*static_cast<App*>(u);
 if(!strcmp(type,"wl_compositor"))a.c=static_cast<wl_compositor*>(wl_registry_bind(r,n,&wl_compositor_interface,v<3?v:3));
 else if(!strcmp(type,"wl_shm"))a.shm=static_cast<wl_shm*>(wl_registry_bind(r,n,&wl_shm_interface,1));
 else if(!strcmp(type,"wl_shell"))a.shell=static_cast<wl_shell*>(wl_registry_bind(r,n,&wl_shell_interface,1));
 else if(!strcmp(type,"wl_seat")){
  a.seat_version=v<3?v:3;
  a.seat=static_cast<wl_seat*>(wl_registry_bind(r,n,&wl_seat_interface,a.seat_version));
  if(a.seat){
   int rc=wl_proxy_add_listener(reinterpret_cast<wl_proxy*>(a.seat),
    reinterpret_cast<void (**)(void)>(const_cast<wl_seat_listener*>(&seat_callbacks)),&a);
   fprintf(stderr,"WAYLAND SEAT listener rc=%d\n",rc);
  }
 }
 else if(!strcmp(type,"serverinfo")){
  a.serverinfo=reinterpret_cast<wl_proxy*>(wl_registry_bind(r,n,&serverinfo_interface,1));
  static void (*const callbacks[])(void)={reinterpret_cast<void (*)(void)>(&serverinfo_id)};
  if(a.serverinfo){
   int listener_rc=wl_proxy_add_listener(a.serverinfo,const_cast<void (**)(void)>(callbacks),&a);
   if(listener_rc==0){
    // Matches Candera WaylandGlobalListener 0x49833168..0x49833178:
    // wl_proxy_add_listener(serverinfo,...) followed by wl_proxy_marshal(serverinfo,0).
    wl_proxy_marshal(a.serverinfo,0);
    fputs("WAYLAND SERVERINFO requested connection ID (factory opcode 0)\n",stderr);
   }else fputs("WAYLAND SERVERINFO listener registration failed\n",stderr);
  }
 }
}
static void removed(void*,wl_registry*,uint32_t){}
static const wl_registry_listener registry_callbacks={global,removed};
static void ping(void*,wl_shell_surface* s,uint32_t serial){wl_shell_surface_pong(s,serial);}
static void configure(void*,wl_shell_surface*,uint32_t,int32_t,int32_t){}
static void popup_done(void*,wl_shell_surface*){}
static const wl_shell_surface_listener shell_callbacks={ping,configure,popup_done};
static bool setup(App& a,UiStage stage,uint32_t client_id,uint32_t format,uint32_t connection_id,bool use_egl){
 (void)connection_id; // Only used when SLDA_WITH_ILM is enabled.
 (void)use_egl;
 (void)shell_callbacks; // Retain legacy test hooks without compiler unused warnings.
 a.d=wl_display_connect(nullptr);if(!a.d){fputs("Wayland connection failed\n",stderr);return false;}
 wl_registry* reg=wl_display_get_registry(a.d);
 wl_registry_add_listener(reg,&registry_callbacks,&a);
 if(wl_display_roundtrip(a.d)<0)return false;
 wl_registry_destroy(reg);
 if(!a.c||!a.shm){fputs("Missing required Wayland globals\n",stderr);return false;}
 if(!use_egl){
 char path[]="/dev/shm/slda-mode-XXXXXX";a.fd=mkstemp(path);
 if(a.fd<0)return false;
 unlink(path);
 if(ftruncate(a.fd,SHM_FRAME_BYTES*SHM_SLOTS)!=0)return false;
 a.map=mmap(nullptr,SHM_FRAME_BYTES*SHM_SLOTS,PROT_READ|PROT_WRITE,MAP_SHARED,a.fd,0);
 if(a.map==MAP_FAILED){a.map=nullptr;return false;}
 wl_shm_pool* pool=wl_shm_create_pool(a.shm,a.fd,SHM_FRAME_BYTES*SHM_SLOTS);
 if(!pool)return false;
 for(int i=0;i<SHM_SLOTS;++i){
  auto& slot=a.slots[i];
  slot.buffer=wl_shm_pool_create_buffer(pool,i*SHM_FRAME_BYTES,W,H,W*4,WL_SHM_FORMAT_XRGB8888);
  if(!slot.buffer||wl_buffer_add_listener(slot.buffer,&shm_callbacks,&slot)!=0){
   fputs("SHM buffer creation/listener failed\n",stderr);
   wl_shm_pool_destroy(pool);return false;
  }
 }
 wl_shm_pool_destroy(pool);
 fprintf(stderr,"SHM BUFFER POOL count=%d bytes_per_frame=%d; release-tracked\n",SHM_SLOTS,SHM_FRAME_BYTES);
 }
 a.surface=wl_compositor_create_surface(a.c);
 if(!a.surface)return false;
 // Ensure compositor has processed wl_surface creation before ILM uses its native ID.
 if(wl_display_roundtrip(a.d)<0)return false;
 fprintf(stderr,"SERVERINFO STATUS id=%u (0xffffffff=unavailable)\n",a.server_connection_id);
 if(stage==STAGE_INSPECT||stage==STAGE_COMMIT){
  fprintf(stderr,"STAGE %s: Wayland SHM surface created; no ILM/ScreenBroker calls\n",stage==STAGE_INSPECT?"INSPECT":"COMMIT");
 }else{
#ifdef SLDA_WITH_ILM
  if(a.server_connection_id>0xffffu){fputs("Refusing ILM: compositor did not provide Wayland connection ID\n",stderr);return false;}
  if(connection_id!=0xffffffffu&&connection_id!=a.server_connection_id){fputs("Refusing ILM: supplied connection ID differs from serverinfo\n",stderr);return false;}
  if(!a.activation.init(client_id,format,a.server_connection_id))return false;
  // Surface registered before showing; no factory layer/surface IDs reused.
  if(!a.activation.create_surface(a.surface))return false;
  if(stage!=STAGE_CREATE&&!a.activation.register_surface())return false;
  a.egl_mode=use_egl;
  if(use_egl){
   if(!a.egl_renderer.setup(a.d,a.surface,W,H,true)||!a.gpu.setup(a.egl_renderer.gles)){
    a.gpu.cleanup();a.egl_renderer.cleanup();a.activation.cleanup();return false;
   }
   ui_nav.nav_enabled=a.navit.available();
   fprintf(stderr,"CANLY NAVIT package available=%u\n",unsigned(ui_nav.nav_enabled));
  }
  if(stage==STAGE_CREATE)fputs("STAGE CREATE: own ILM surface created, no ScreenBroker registration or activation\n",stderr);
#else
  (void)client_id;(void)format;fputs("Rebuild with SLDA_WITH_ILM\n",stderr);return false;
#endif
 }
 return true;
}
static bool present(App& a,const KeyState& s){
#ifdef SLDA_WITH_ILM
 if(a.egl_mode){
  bool navigation=ui_nav.page==UiPage::Navigation;
  bool map_ok=false;
  if(navigation&&a.navit.ready){
   a.egl_renderer.viewport(CanlyNavitSession::X,0,CanlyNavitSession::W,CanlyNavitSession::H);
   map_ok=a.navit.gpu.draw();
   a.egl_renderer.viewport(0,0,W,H);
   a.gpu.disableVertexAttribArray(2);a.gpu.disableVertexAttribArray(3);
   if(!map_ok){a.navit.failed=true;a.navit.stop_async(now_ms());}
  }
  if(!a.gpu.begin()){run=0;return false;}
  gpu_ui=&a.gpu;
  if(navigation){
   if(!map_ok)rect(0,0,W,H,0xff0a1018);
   if(dash_overlay.visible||!map_ok){
   rect(0,0,W,48,0xb315303a);
   rect(UI_NAV_BACK_X,4,UI_NAV_BACK_W,40,0xd928445a);
   label_centered(UI_NAV_BACK_X,4,UI_NAV_BACK_W,40,"CANLY",2,0xffffffff);
   rect(UI_NAV_MODE_X,4,UI_NAV_MODE_W,40,0xd928445a);
   label_centered(UI_NAV_MODE_X,4,UI_NAV_MODE_W,40,ui_nav.nav_3d?"3D > 2D":"2D > 3D",2,0xffffffff);
   label_centered(150,4,490,40,a.navit.position_label(),2,a.navit.gnss_active?0xff36e7ac:0xffffdd77);
   }
   if(!map_ok)label_centered(0,175,W,120,a.navit.failed?"NAVIT UNAVAILABLE - BACK TO CANLY":"LOADING MAP",3,0xffffffff);
  }else draw(s);
  gpu_ui=nullptr;
  if(!a.gpu.end()||!a.egl_renderer.swap(a.egl_renderer.display,a.egl_renderer.surface)){
   fputs("CANLY GPU frame failed; stopping own client\n",stderr);run=0;return false;
  }
  if(a.frame_count==0||a.frame_count%100==0)
   fprintf(stderr,"CANLY GPU frame=%u draws=%llu uploads=%llu cache_hits=%llu\n",a.frame_count+1,
    (unsigned long long)a.gpu.draws,(unsigned long long)a.gpu.uploads,(unsigned long long)a.gpu.hits);
  a.last_frame_ms=now_ms();++a.frame_count;
  return true;
 }
#endif
 if(!a.surface||!a.d||!a.map)return false;
 App::ShmSlot* slot=nullptr;
 int index=-1;
 for(int i=0;i<SHM_SLOTS;++i)if(a.slots[i].buffer&&!a.slots[i].busy){slot=&a.slots[i];index=i;break;}
 if(!slot){
  ++a.dropped_frames;
  if(a.dropped_frames==1||a.dropped_frames%100==0)
   fprintf(stderr,"SHM BACKPRESSURE all %d buffers busy; skipped=%u\n",SHM_SLOTS,a.dropped_frames);
  return false; // Never write into any buffer the compositor still owns.
 }
 px=static_cast<uint32_t*>(a.map)+index*(SHM_FRAME_BYTES/4);
 draw(s);
 slot->busy=true;
 wl_surface_attach(a.surface,slot->buffer,0,0);
 wl_surface_damage(a.surface,0,0,W,H);
 wl_surface_commit(a.surface);
 if(wl_display_flush(a.d)<0){fputs("SHM PRESENT: flush failed\n",stderr);return false;}
 a.last_frame_ms=now_ms();++a.frame_count;
 // Avoid per-frame journal I/O competing with touch responsiveness.
 if(a.frame_count==1||a.frame_count%100==0)
  fprintf(stderr,"SHM PRESENT frame=%u surface_id=%u buffer_id=%u\n",
    a.frame_count,wl_proxy_get_id(reinterpret_cast<wl_proxy*>(a.surface)),
    wl_proxy_get_id(reinterpret_cast<wl_proxy*>(slot->buffer)));
 return true;
}
static bool show(App& a,const KeyState& s,UiStage stage){
 bool configured=true;
 if(stage==STAGE_INSPECT||stage==STAGE_CREATE||stage==STAGE_REGISTER)return false;
 if(!present(a,s))return false;
 if(!a.visible&&stage==STAGE_ACTIVATE){
#ifdef SLDA_WITH_ILM
  // Ensure the first buffer is processed by the compositor before activation.
  if(wl_display_roundtrip(a.d)<0){fputs("PRE-ACTIVATE: Wayland roundtrip failed\n",stderr);return false;}
  fputs("PRE-ACTIVATE: SHM buffer roundtrip completed\n",stderr);
  if(!a.activation.activate())return false;
  if(a.set_destination_rectangle&&!a.activation.set_own_destination_rectangle(a.commit_destination_rectangle))
   {configured=false;fputs("DEST_RECT call failed; surface may remain black\n",stderr);}
  if(a.attach_empty_overlay_layer&&!a.activation.attach_to_empty_visible_layer())
   {configured=false;fputs("OVERLAY attachment failed; surface may remain black\n",stderr);}
  if(a.configure_own_surface&&!a.activation.configure_own_surface())
   {configured=false;fputs("OWN_SURFACE CONFIG failed; compositor may remain black\n",stderr);}
  // Some ILM compositors display only buffers committed after layer activation.
  if(!present(a,s))return false;
  if(wl_display_roundtrip(a.d)<0){fputs("POST-ACTIVATE: Wayland roundtrip failed\n",stderr);return false;}
  fputs("POST-ACTIVATE: SHM buffer roundtrip completed\n",stderr);
#endif
 }
 a.visible=true;
 dash_overlay.reveal(now_ms());a.redraw_pending=true;
 return configured;
}
int main(int argc,char**argv){
#ifdef SLDA_WITH_ILM
 if(argc==3&&!strcmp(argv[1],"--observe-dash")){
  uint32_t own=0;
  return parse_u32(argv[2],own)?DashObserver::observe(own):2;
 }
#endif
 autoload_setting.load();
 navit_source_setting.load();
 vitara_load(vitara_side,"/var/opt/bosch/dynamic/canly-public/images/vitara_sideview.argb",400);
 vitara_load(vitara_rear,"/var/opt/bosch/dynamic/canly-public/images/vitara_rearview.argb",195);
 native_font.open();
 UiStage stage=STAGE_INSPECT;uint32_t id=0,format=0,connection_id=0xffffffffu;
 bool id_set=false,format_set=false,ack_register=false,ack_activate=false,activate_now=false,use_egl=false,configure_own_surface=false,attach_empty_overlay_layer=false,set_destination_rectangle=false,commit_destination_rectangle=false,persistent=false,boot_hidden=false,evdev_coordinates=false,inc_gnss_enabled=false;
 for(int i=1;i<argc;++i){
  if(!strcmp(argv[i],"--hello")){hello_only=true;}
  else if(!strcmp(argv[i],"--stage")&&i+1<argc){
   const char* v=argv[++i];
   if(!strcmp(v,"inspect"))stage=STAGE_INSPECT;
   else if(!strcmp(v,"commit"))stage=STAGE_COMMIT;
   else if(!strcmp(v,"create"))stage=STAGE_CREATE;
   else if(!strcmp(v,"register"))stage=STAGE_REGISTER;
   else if(!strcmp(v,"activate"))stage=STAGE_ACTIVATE;
   else{fputs("Unknown stage\n",stderr);return 2;}
  }else if(!strcmp(argv[i],"--client-id")&&i+1<argc){id_set=parse_u32(argv[++i],id);if(!id_set)return 2;}
  else if(!strcmp(argv[i],"--ilm-format")&&i+1<argc){format_set=parse_u32(argv[++i],format);if(!format_set)return 2;}
  else if(!strcmp(argv[i],"--wayland-connection-id")&&i+1<argc){if(!parse_u32(argv[++i],connection_id))return 2;}
  else if(!strcmp(argv[i],"--ack-unstable-ilm"))ack_register=true;
  else if(!strcmp(argv[i],"--ack-activation-reboot-risk"))ack_activate=true;
  else if(!strcmp(argv[i],"--activate-now"))activate_now=true;
  else if(!strcmp(argv[i],"--persistent"))persistent=true;
  else if(!strcmp(argv[i],"--boot-hidden"))boot_hidden=true;
  else if(!strcmp(argv[i],"--evdev-coordinates"))evdev_coordinates=true;
  else if(!strcmp(argv[i],"--inc-gnss"))inc_gnss_enabled=true;
  else if(!strcmp(argv[i],"--configure-own-surface"))configure_own_surface=true;
  else if(!strcmp(argv[i],"--attach-empty-overlay-layer"))attach_empty_overlay_layer=true;
  else if(!strcmp(argv[i],"--set-destination-rectangle"))set_destination_rectangle=true;
  else if(!strcmp(argv[i],"--commit-destination-rectangle")){set_destination_rectangle=true;commit_destination_rectangle=true;}
  else if(!strcmp(argv[i],"--render")&&i+1<argc){const char* mode=argv[++i];if(!strcmp(mode,"egl"))use_egl=true;else if(strcmp(mode,"shm"))return 2;}
  else if(!strcmp(argv[i],"--legacy-wl-shell")||!strcmp(argv[i],"--ilm")){
   fputs("Legacy flags disabled: use explicit --stage\n",stderr);return 2;
  }else{fprintf(stderr,"Usage: %s [--hello] [--stage inspect|commit|create|register|activate] [--activate-now|--boot-hidden] [--client-id N --ilm-format N --ack-unstable-ilm [--ack-activation-reboot-risk]]\n",argv[0]);return 2;}
 }
 if((stage==STAGE_CREATE||stage==STAGE_REGISTER||stage==STAGE_ACTIVATE)&&(!id_set||!format_set||!ack_register||format!=2u)){
  fputs("Refusing ILM stage: requires verified --client-id, --ilm-format, and --ack-unstable-ilm\n",stderr);return 2;
 }
 // Parsed in both builds, but consumed by App only in SLDA_WITH_ILM builds.
 (void)commit_destination_rectangle;
 #ifndef SLDA_WITH_ILM
 if(use_egl){fputs("EGL requires ILM build\n",stderr);return 2;}
 #endif
 if(use_egl&&stage!=STAGE_ACTIVATE){fputs("EGL renderer requires --stage activate\n",stderr);return 2;}
 if(configure_own_surface){fputs("BLOCKED: --configure-own-surface caused grey screen/reboot on physical SLDA; requires offline ABI verification. No ILM setter calls made.\n",stderr);return 2;}
 if(attach_empty_overlay_layer&&(stage!=STAGE_ACTIVATE||!ack_activate)){
  fputs("Overlay attachment requires explicit activation acknowledgment and stage\n",stderr);return 2;
 }
 if(set_destination_rectangle&&(stage!=STAGE_ACTIVATE||!ack_activate)){
  fputs("Destination rectangle requires explicitly acknowledged activation\n",stderr);return 2;
 }
 if(activate_now&&stage!=STAGE_ACTIVATE){fputs("--activate-now requires --stage activate\n",stderr);return 2;}
 if(inc_gnss_enabled&&!persistent){fputs("INC GNSS requires persistent mode\n",stderr);return 2;}
 if(evdev_coordinates&&!persistent){fputs("EVDEV coordinate fallback requires persistent mode\n",stderr);return 2;}
 if(boot_hidden&&(stage!=STAGE_ACTIVATE||!persistent||activate_now)){
  fputs("Boot-hidden requires persistent activation stage without --activate-now\n",stderr);return 2;
 }
 if(persistent&&(stage!=STAGE_ACTIVATE||(!activate_now&&!boot_hidden)||!commit_destination_rectangle)){
  fputs("Persistent mode requires --activate-now or --boot-hidden and destination rectangle commit\n",stderr);return 2;
 }
 if(stage==STAGE_ACTIVATE&&!ack_activate){
  fputs("Refusing activation: add --ack-activation-reboot-risk after restoration plan verified\n",stderr);return 2;
 }
 signal(SIGINT,stop);signal(SIGTERM,stop);signal(SIGALRM,stop);signal(SIGPIPE,SIG_IGN);
 if(!persistent)alarm(12); // Preserve bounded behavior for existing experiments.
 int input=steering();if(input<0){fputs("Cannot read steering input; no permissions changed\n",stderr);return 2;}
 App a{};
 // Boot-hidden starts CANly's input/GNSS loop without claiming any OEM surface.
 // Defer all Wayland/ILM and ScreenBroker state until manual activation or verified autoload.
 if(!boot_hidden&&!setup(a,stage,id,format,connection_id,use_egl)){
  fputs("Display initialization failed; see previous logs (OEM state not assumed)\n",stderr);close(input);return 3;
 }
 KeyState state{};
 gnss_display_mode=inc_gnss_enabled;
 vehicle_tilt_init(inc_gnss.tilt);
 // The receiver owns the passive inc-scc socket. The Wayland/UI thread
 // receives synchronized snapshots through a nonblocking wake pipe.
 if(!hello_only&&(persistent||inc_gnss_enabled)&&!inc_sensor_start(sensor_worker))
  fputs("INC SENSOR unavailable: CANly UI will continue without INC telemetry\n",stderr);
 if(!boot_hidden&&evdev_coordinates&&!open_evdev_touch(a)){
  fputs("EVDEV_TOUCH fallback unavailable, continuing with Wayland-only input\n",stderr);
 }
#ifdef SLDA_WITH_ILM
 a.configure_own_surface=configure_own_surface;
 a.attach_empty_overlay_layer=attach_empty_overlay_layer;
 a.set_destination_rectangle=set_destination_rectangle;
 a.commit_destination_rectangle=commit_destination_rectangle;
#endif
 fprintf(stderr,"CANly UI stage=%d; %s; no EVIOCGRAB.\n",int(stage),persistent?"persistent until SIGINT/SIGTERM (Ctrl-C)":"auto-exit in 12 seconds");
 if(stage==STAGE_COMMIT){
  fputs("STAGE COMMIT: drawing and committing private SHM buffer; no presentation or focus request\n",stderr);
  show(a,state,stage);
  if(wl_display_roundtrip(a.d)<0){fputs("COMMIT: Wayland roundtrip failed\n",stderr);run=0;}
  else fputs("COMMIT: Wayland roundtrip succeeded; no visible surface expected\n",stderr);
 }
 if(stage==STAGE_ACTIVATE){
  if(activate_now){
   fputs("ACTIVATE-NOW: explicit CLI opt-in; preparing and activating CANly SHM immediately\n",stderr);
   show(a,state,stage);
  }else if(boot_hidden)fputs("BOOT-HIDDEN: CANly running; waiting for MUTE or verified autoload\n",stderr);
  else fputs("Hold MUTE in persistent mode to activate\n",stderr);
 }
#ifdef SLDA_WITH_ILM
 DashProbe probe;
 uint64_t next_navit_availability_check=0;
 if(boot_hidden){
  dash_boot.begin(!hello_only&&autoload_setting.enabled,now_ms());
  if(dash_boot.pending()&&!probe.launch(0))dash_boot.cancel();
 }
#endif
 while(run){
  int nav_fd=-1;
#ifdef SLDA_WITH_ILM
  nav_fd=a.navit.notify.fd;
#endif
  pollfd fds[5]={{input,POLLIN,0},{a.d?wl_display_get_fd(a.d):-1,POLLIN,0},
   {a.evdev_touch_fd,POLLIN,0},{sensor_worker.notify_read,POLLIN,0},{nav_fd,POLLIN,0}};
  // Block until input/Wayland activity unless a steering long-hold is due.
  // No periodic wakeups solely for drawing an unchanged UI.
  int timeout=-1;
  uint64_t clock=now_ms();
  uint64_t deadline=0;
  if(persistent&&state.mute_down&&!state.mute_fired)
   deadline=state.mute_down_ms+MUTE_HOLD_MS+1;
  else if(!persistent&&state.mode_down&&!state.mode_fired)
   deadline=state.mode_down_ms+MODE_HOLD_MS;
  if(deadline)timeout=deadline<=clock?0:int(deadline-clock);
  if(inc_recorder.active&& (timeout<0||timeout>1000))timeout=1000;
  if(a.visible&&dash_overlay.running&&dash_overlay.visible&&!toolbar_touch_active(a)){
   const int until=dash_overlay.until<=clock?0:int(dash_overlay.until-clock);
   if(timeout<0||until<timeout)timeout=until;
  }
  // Sleep until the key event expires; do not redraw every poll interval.
  if(a.visible&&key_footer_visible&&last_key_event_ms){
   const uint64_t expires=last_key_event_ms+KEY_FOOTER_DURATION_MS;
   const int key_timeout=expires<=clock?0:int(expires-clock);
   if(timeout<0||key_timeout<timeout)timeout=key_timeout;
  }
  if(a.visible&&telemetry_needs_redraw(clock)){
   int refresh=now_ms()-a.last_frame_ms>=100?0:int(100-(now_ms()-a.last_frame_ms));
   if(timeout<0||refresh<timeout)timeout=refresh;
  }
  // Wake once when odometer samples become stale, even if INC traffic
  // stops. The Main screen must not continue displaying a live speed.
  if(a.visible&&ui_nav.page==UiPage::Main&&inc_gnss.odometer.initialized){
   const uint64_t expires=inc_gnss.odometer.last_receive_ms+
                          IncOdometer::STALE_MS;
   if(last_odo_fresh&&clock<=expires){
    const int until=expires<=clock?0:int(expires-clock);
    if(timeout<0||until<timeout)timeout=until;
   }
  }
  // One scheduled frame when the last accelerometer sample becomes stale.
  // Avoid leaving a tilted drawing indefinitely if the INC link stops.
  if(a.visible&&ui_nav.page==UiPage::Main&&inc_gnss.tilt.has_accel){
   const uint64_t stale_at=inc_gnss.tilt.last_accel_ms+2000;
   if(a.last_frame_ms<stale_at){
    const int until=stale_at<=clock?0:int(stale_at-clock);
    if(timeout<0||until<timeout)timeout=until;
   }
  }
#ifdef SLDA_WITH_ILM
  if(probe.pid&&(timeout<0||timeout>100))timeout=100;
  if(a.navit.pid&&(timeout<0||timeout>250))timeout=250;
  // Navit staging is independent of the HUD. Wake only until it is ready.
  if(a.egl_mode&&!ui_nav.nav_enabled){
   const int until=next_navit_availability_check<=clock?0:int(next_navit_availability_check-clock);
   if(timeout<0||until<timeout)timeout=until;
  }
#endif
  if(usb_can.pid){int usb_period=usb_can.hud?50:250;if(timeout<0||timeout>usb_period)timeout=usb_period;}
  int count=2;
  if(a.evdev_touch_fd>=0)count=3;
  if(sensor_worker.notify_read>=0)count=4; // Sensor wake pipe; no UI socket reads.
  if(nav_fd>=0)count=5;
  int rc=poll(fds,count,timeout);
  if(rc<0&&errno!=EINTR)break;
  // Read hardware positions first, so matching Wayland DOWN can use fresh coordinates.
  if(a.evdev_touch_fd>=0&&(fds[2].revents&POLLIN))process_evdev_touch(a);
  // Give Wayland touch DOWN/UP events priority over busy INC-SCC traffic.
  // A fast tap must be processed before the next expensive image redraw.
  if(a.d){
   if(fds[1].revents&POLLIN){if(wl_display_dispatch(a.d)<0)break;}
   else wl_display_dispatch_pending(a.d);
   wl_display_flush(a.d);
  }
  // Snapshot acquisition never waits for socket parsing; only a brief
  // mutex copy. Producer decoding continues while drawing or waiting on
  // Wayland compositor buffers.
  if(sensor_worker.notify_read>=0&&(fds[3].revents&POLLIN))
   inc_sensor_consume(sensor_worker,inc_gnss);
  // Coalesce all input changes into one frame at the end of the loop.
  // If every SHM buffer is busy, keep the redraw pending; wl_buffer.release
  // wakes poll and the same latest state will be rendered without tearing.
  if(ui_nav.page==UiPage::Settings&&touch_state.taps!=handled_capture_taps){
   handled_capture_taps=touch_state.taps;
   if(inc_recorder.active)inc_rec_stop(inc_recorder);
   else inc_rec_start(inc_recorder);
   a.redraw_pending=true;
  }
  if(touch_state.dirty){
   a.redraw_pending=true;
   touch_state.dirty=false;
  }
  if(fds[0].revents&(POLLERR|POLLHUP|POLLNVAL))break;
  if(fds[0].revents&POLLIN){
   input_event e{};ssize_t n;
   while((n=read(input,&e,sizeof(e)))==(ssize_t)sizeof(e)){
    if(e.type!=EV_KEY)continue;
    const uint64_t key_now=now_ms();
    if(e.value&&dash_manual_key(e.code))dash_boot.cancel();
    on_key(state,e.code,e.value,key_now);
    last_key_event_ms=key_now;
    key_footer_visible=true;
    for(int j=8;j>0;--j)hist[j]=hist[j-1];
    hist[0]={e.code,e.value};if(hist_count<9)++hist_count;
    fprintf(stderr,"%s %u %s\n",key_name(e.code),e.code,value_name(e.value));
    if(a.visible)a.redraw_pending=true;
   }
   if(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK)break;
  }
  if(persistent){
   // Factory MODE long-hold opens navigation. Use MUTE instead, and
   // do not consume or grab the physical key from the OEM application.
   const bool manual=on_mute_hold_tick(state,now_ms());
   if(manual)dash_boot.cancel();
#ifdef SLDA_WITH_ILM
   bool automatic=false;
   if(probe.pid&&probe.ready(dash_boot,now_ms())&&run){
    if(dash_boot.phase==DashBoot::Confirming){
     dash_boot.confirmed(now_ms(),ui_nav.page,usb_can.pid!=0,dash_start);
     a.redraw_pending=true;
    }else if(!a.d&&!a.visible&&!usb_can.pid&&dash_boot.claim(now_ms())){
     automatic=true;
     ui_nav.page=UiPage::Dash;
    }
   }
   if((manual||automatic)&&run){
    if(stage==STAGE_ACTIVATE){
     if(boot_hidden&&!a.d){
      fprintf(stderr,"%s: initializing CANly display\n",automatic?"AUTOLOAD":"MUTE HOLD");
      if(!setup(a,stage,id,format,connection_id,use_egl)){
       fputs("CANly display setup failed; supervisor may restart us hidden\n",stderr);
       run=0;continue;
      }
      if(evdev_coordinates&&!open_evdev_touch(a))
       fputs("EVDEV_TOUCH fallback unavailable, continuing with Wayland-only input\n",stderr);
     }
     if(!a.visible){
      bool shown=show(a,state,stage);
      if(automatic){
       dash_boot.presented(shown&&a.visible&&a.activation.activated&&
                           a.activation.ilm_id!=0&&a.activation.ilm_id!=0xffffffffu,now_ms());
       if(dash_boot.pending()&&!probe.launch(a.activation.ilm_id))dash_boot.cancel();
       if(!shown&&!a.visible)ui_nav.page=UiPage::Main;
      }
     }else if(a.activation.activated){
      fputs("MUTE HOLD: requesting CANly reactivation via own ScreenBroker identity\n",stderr);
      if(a.activation.activate()){
       fputs("MUTE HOLD: CANly reactivation request completed\n",stderr);
       dash_overlay.reveal(now_ms());a.redraw_pending=true; // Restore full frame after OEM HOME.
      }else fputs("MUTE HOLD: CANly reactivation request failed\n",stderr);
     }
    }
   }
#endif
  }else if(on_tick(state,now_ms())){
   if(stage==STAGE_ACTIVATE)show(a,state,stage);
   else fputs("MODE hold observed: activation gated off\n",stderr);
  }
  if(key_footer_visible&&last_key_event_ms&&
     now_ms()-last_key_event_ms>=KEY_FOOTER_DURATION_MS){
   key_footer_visible=false;
   if(a.visible)a.redraw_pending=true;
  }
  if(a.visible&&telemetry_needs_redraw(now_ms())&&now_ms()-a.last_frame_ms>=100){
   a.redraw_pending=true;
  }
  if(a.visible&&ui_nav.page==UiPage::Main&&inc_gnss.tilt.has_accel){
   const uint64_t stale_at=inc_gnss.tilt.last_accel_ms+2000;
   if(a.last_frame_ms<stale_at&&now_ms()>=stale_at)
    a.redraw_pending=true;
  }
  if(inc_recorder.active){
   inc_rec_tick(inc_recorder);
   a.redraw_pending=true;
  }
#ifdef SLDA_WITH_ILM
  if(a.egl_mode){
   const uint64_t nav_check_now=now_ms();
   if(!ui_nav.nav_enabled&&nav_check_now>=next_navit_availability_check){
    next_navit_availability_check=nav_check_now+1000;
    if(a.navit.available()){
     ui_nav.nav_enabled=true;
     a.redraw_pending=true;
     fputs("CANLY NAVIT: private runtime became available\n",stderr);
    }
   }
   bool event=nav_fd>=0&&(fds[4].revents&(POLLIN|POLLERR|POLLHUP|POLLNVAL))&&a.navit.notify.drain();
   a.navit.request(ui_nav.page==UiPage::Navigation,ui_nav.nav_3d);
   if(a.navit.tick(now_ms(),a.egl_renderer.gles,event)&&ui_nav.page==UiPage::Navigation)a.redraw_pending=true;
   if(a.navit.position_selected(inc_gnss.epoch,now_ms(),navit_source_setting.enabled)&&ui_nav.page==UiPage::Navigation)a.redraw_pending=true;
  }
#endif
  if(usb_can.tick(now_ms())&&a.visible&&(ui_nav.page==UiPage::UsbCan||ui_nav.page==UiPage::Dash))a.redraw_pending=true;
  if(dash_overlay.sync(toolbar_can_hide(a),toolbar_touch_active(a),now_ms())&&a.visible)a.redraw_pending=true;
  if(a.visible&&a.redraw_pending){
   if(present(a,state)){
    a.redraw_pending=false;
    inc_gnss.dirty=false;
    inc_gnss.tilt.dirty=false;
    inc_gnss.odometer.dirty=false;
   }
  }
 }
 // Perform explicit own-client cleanup before destroying Wayland resources.
#ifdef SLDA_WITH_ILM
 a.navit.shutdown();
 a.gpu.cleanup();
 a.egl_renderer.cleanup();
 a.activation.cleanup();
#endif
 usb_can.stop();
 inc_rec_stop(inc_recorder);
 vitara_release(vitara_side);vitara_release(vitara_rear);
 vitara_cache_release(side_rotation);vitara_cache_release(rear_rotation);
 native_font.close();
 close(input);
 inc_sensor_stop(sensor_worker);
 if(a.evdev_touch_fd>=0)close(a.evdev_touch_fd);
 if(a.shell_surface)wl_shell_surface_destroy(a.shell_surface);
 if(a.surface)wl_surface_destroy(a.surface);
 for(int i=0;i<SHM_SLOTS;++i)if(a.slots[i].buffer)wl_buffer_destroy(a.slots[i].buffer);
 if(a.map)munmap(a.map,SHM_FRAME_BYTES*SHM_SLOTS);
 if(a.fd>=0)close(a.fd);
 if(a.touch){
  if(a.seat_version>=3)
   wl_proxy_marshal(reinterpret_cast<wl_proxy*>(a.touch),0);
  wl_proxy_destroy(reinterpret_cast<wl_proxy*>(a.touch));
 }
 if(a.seat)wl_proxy_destroy(reinterpret_cast<wl_proxy*>(a.seat));
 if(a.serverinfo)wl_proxy_destroy(a.serverinfo);
 if(a.shell)wl_shell_destroy(a.shell);
 if(a.shm)wl_shm_destroy(a.shm);
 if(a.c)wl_compositor_destroy(a.c);
 if(a.d)wl_display_disconnect(a.d);
 return 0;
}


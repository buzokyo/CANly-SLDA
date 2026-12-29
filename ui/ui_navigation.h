#pragma once
#include <cstdint>
enum class UiPage : uint8_t { Main, Settings, Navigation, UsbCan, Dash };
enum class UiTarget : uint8_t { None, Settings, Back, Navigation, Mode, UsbCan, UsbProbe, UsbReceive, UsbStop, Dash, DashStart, Autoload, NavSource, FuelReset };
struct UiNavigation {
 UiPage page=UiPage::Main;
 bool nav_enabled=false,nav_3d=false;
 bool down=false;
 int32_t id=-1;
 int x=0,y=0;
 bool armed=false;
 UiTarget target=UiTarget::None;
 uint32_t switches=0;
};
static constexpr int UI_SETTINGS_X=630,UI_SETTINGS_Y=8,UI_SETTINGS_W=156,UI_SETTINGS_H=50;
static constexpr int UI_FUEL_RESET_X=392,UI_FUEL_RESET_Y=8,UI_FUEL_RESET_W=184,UI_FUEL_RESET_H=50;
static constexpr int UI_BACK_X=12,UI_BACK_Y=8,UI_BACK_W=118,UI_BACK_H=50;
static constexpr int UI_NAV_X=448,UI_NAV_Y=8,UI_NAV_W=172,UI_NAV_H=50;
static constexpr int UI_DASH_X=210,UI_DASH_W=225;
static constexpr int UI_AUTO_X=26,UI_AUTO_Y=355,UI_AUTO_W=454,UI_AUTO_H=68;
static constexpr int UI_USB_X=450,UI_USB_Y=8,UI_USB_W=170,UI_USB_H=50;
static constexpr int UI_SOURCE_X=630,UI_SOURCE_Y=8,UI_SOURCE_W=156,UI_SOURCE_H=50;
static constexpr int UI_USB_BTN_Y=365,UI_USB_BTN_W=230,UI_USB_BTN_H=64;
static constexpr int UI_USB_PROBE_X=20,UI_USB_RX_X=285,UI_USB_STOP_X=550;
static constexpr int UI_NAV_BACK_X=12,UI_NAV_BACK_W=118,UI_NAV_MODE_X=658,UI_NAV_MODE_W=128;
inline bool ui_rect_hit(int x,int y,int l,int t,int w,int h){return x>=l&&x<l+w&&y>=t&&y<t+h;}
inline UiTarget ui_nav_target(const UiNavigation& n,int x,int y){
 if(n.page==UiPage::Main){
  if(ui_rect_hit(x,y,UI_SETTINGS_X,UI_SETTINGS_Y,UI_SETTINGS_W,UI_SETTINGS_H))return UiTarget::Settings;
  if(ui_rect_hit(x,y,UI_DASH_X,8,UI_DASH_W,50))return UiTarget::Dash;
  if(n.nav_enabled&&ui_rect_hit(x,y,UI_NAV_X,UI_NAV_Y,UI_NAV_W,UI_NAV_H))return UiTarget::Navigation;
 }else if(n.page==UiPage::Settings){
  if(ui_rect_hit(x,y,UI_BACK_X,UI_BACK_Y,UI_BACK_W,UI_BACK_H))return UiTarget::Back;
  if(ui_rect_hit(x,y,UI_USB_X,UI_USB_Y,UI_USB_W,UI_USB_H))return UiTarget::UsbCan;
  if(ui_rect_hit(x,y,UI_AUTO_X,UI_AUTO_Y,UI_AUTO_W,UI_AUTO_H))return UiTarget::Autoload;
  if(n.nav_enabled&&ui_rect_hit(x,y,UI_SOURCE_X,UI_SOURCE_Y,UI_SOURCE_W,UI_SOURCE_H))return UiTarget::NavSource;
 }else if(n.page==UiPage::Dash){
  if(ui_rect_hit(x,y,UI_BACK_X,UI_BACK_Y,UI_BACK_W,UI_BACK_H))return UiTarget::Back;
  if(ui_rect_hit(x,y,UI_FUEL_RESET_X,UI_FUEL_RESET_Y,UI_FUEL_RESET_W,UI_FUEL_RESET_H))return UiTarget::FuelReset;
  if(ui_rect_hit(x,y,590,8,196,50))return UiTarget::DashStart;
 }else if(n.page==UiPage::UsbCan){
  if(ui_rect_hit(x,y,UI_BACK_X,UI_BACK_Y,UI_BACK_W,UI_BACK_H))return UiTarget::Back;
  if(ui_rect_hit(x,y,UI_USB_PROBE_X,UI_USB_BTN_Y,UI_USB_BTN_W,UI_USB_BTN_H))return UiTarget::UsbProbe;
  if(ui_rect_hit(x,y,UI_USB_RX_X,UI_USB_BTN_Y,UI_USB_BTN_W,UI_USB_BTN_H))return UiTarget::UsbReceive;
  if(ui_rect_hit(x,y,UI_USB_STOP_X,UI_USB_BTN_Y,UI_USB_BTN_W,UI_USB_BTN_H))return UiTarget::UsbStop;
 }else{
  if(ui_rect_hit(x,y,UI_NAV_BACK_X,4,UI_NAV_BACK_W,40))return UiTarget::Back;
  if(ui_rect_hit(x,y,UI_NAV_MODE_X,4,UI_NAV_MODE_W,40))return UiTarget::Mode;
 }
 return UiTarget::None;
}
inline bool ui_nav_hit(const UiNavigation& n,int x,int y){return ui_nav_target(n,x,y)!=UiTarget::None;}
inline bool ui_nav_down(UiNavigation& n,int32_t id,int x,int y){
 if(n.down)return false;
 UiTarget target=ui_nav_target(n,x,y);if(target==UiTarget::None)return false;
 n.down=true;n.id=id;n.x=x;n.y=y;n.armed=true;n.target=target;return true;
}
inline void ui_nav_move(UiNavigation& n,int32_t id,int x,int y){
 if(!n.down||n.id!=id)return;
 n.x=x;n.y=y;
 if(ui_nav_target(n,x,y)!=n.target)n.armed=false;
}
inline bool ui_nav_up(UiNavigation& n,int32_t id){
 if(!n.down||n.id!=id)return false;
 bool activate=n.armed&&ui_nav_target(n,n.x,n.y)==n.target;
 UiTarget target=n.target;
 n.down=false;n.id=-1;n.armed=false;n.target=UiTarget::None;
 if(activate){
  if(target==UiTarget::Mode)n.nav_3d=!n.nav_3d;
  else if(target==UiTarget::Settings)n.page=UiPage::Settings;
  else if(target==UiTarget::Navigation)n.page=UiPage::Navigation;
  else if(target==UiTarget::UsbCan)n.page=UiPage::UsbCan;
  else if(target==UiTarget::Dash)n.page=UiPage::Dash;
  else if(target==UiTarget::Back)n.page=n.page==UiPage::UsbCan?UiPage::Settings:UiPage::Main;
  // USB action targets leave the diagnostics page unchanged.
  ++n.switches;
 }
 return activate;
}
inline void ui_nav_cancel(UiNavigation& n){n.down=false;n.id=-1;n.armed=false;n.target=UiTarget::None;}


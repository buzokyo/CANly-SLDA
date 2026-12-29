#include "key_logic.h"
#include "ui_navigation.h"
#include <cassert>
#include <cstring>
#include <cstdio>
int main(){
 KeyState k;
 on_key(k,373,1,1000);assert(!on_tick(k,2499));
 on_key(k,373,0,2499);assert(!on_tick(k,9999));assert(!k.active);
 on_key(k,373,1,10000);assert(!on_tick(k,11499));
 assert(on_tick(k,11500));assert(k.active&&!on_tick(k,12000));
 on_key(k,373,2,12050);assert(k.mode_down&&!on_tick(k,13000));
 on_key(k,373,0,13010);assert(!k.mode_down);
 on_key(k,115,1,14000);assert(k.last_code==115&&k.last_value==1);
 assert(std::strcmp(key_name(115),"VOL+")==0);
 // MUTE is the boot-hidden first-activation and later reactivation shortcut.
 KeyState mute{};
 on_key(mute,MUTE_KEY,1,20000);
 assert(!on_mute_hold_tick(mute,21499));
 assert(!on_mute_hold_tick(mute,21500));
 assert(on_mute_hold_tick(mute,21501));
 assert(!on_mute_hold_tick(mute,23000)); // no repeats while held
 on_key(mute,MUTE_KEY,2,23010);
 assert(!on_mute_hold_tick(mute,24000)); // EV_KEY autorepeat is ignored
 on_key(mute,MUTE_KEY,0,24010);
 assert(!mute.mute_down);
 on_key(mute,MUTE_KEY,1,30000);
 assert(!on_mute_hold_tick(mute,31500));
 assert(on_mute_hold_tick(mute,31501)); // second hold may reactivate
 on_key(mute,MUTE_KEY,0,32000);
 UiNavigation nav{};
 assert(nav.page==UiPage::Main);
 assert(!ui_nav_down(nav,1,400,200));
 assert(ui_nav_down(nav,1,UI_SETTINGS_X+10,UI_SETTINGS_Y+10));
 ui_nav_move(nav,1,UI_SETTINGS_X+13,UI_SETTINGS_Y+10);
 assert(ui_nav_up(nav,1)&&nav.page==UiPage::Settings&&nav.switches==1);
 assert(!ui_nav_down(nav,2,UI_SETTINGS_X+10,UI_SETTINGS_Y+10)); // old settings button is gone
 assert(ui_nav_down(nav,2,UI_BACK_X+5,UI_BACK_Y+5));
 ui_nav_move(nav,2,200,200); // moving outside must cancel activation
 ui_nav_move(nav,2,UI_BACK_X+5,UI_BACK_Y+5);
 assert(!ui_nav_up(nav,2)&&nav.page==UiPage::Settings);
 assert(ui_nav_down(nav,3,UI_BACK_X+5,UI_BACK_Y+5));
 ui_nav_cancel(nav);
 assert(!ui_nav_up(nav,3)&&nav.page==UiPage::Settings);
 assert(ui_nav_down(nav,4,UI_BACK_X+5,UI_BACK_Y+5));
 assert(ui_nav_up(nav,4)&&nav.page==UiPage::Main&&nav.switches==2);
 assert(ui_nav_down(nav,5,UI_SETTINGS_X+10,UI_SETTINGS_Y+10)&&ui_nav_up(nav,5));
 assert(ui_nav_down(nav,6,UI_USB_X+10,UI_USB_Y+10)&&ui_nav_up(nav,6)&&nav.page==UiPage::UsbCan);
 assert(ui_nav_down(nav,7,UI_USB_PROBE_X+5,UI_USB_BTN_Y+5)&&nav.target==UiTarget::UsbProbe&&ui_nav_up(nav,7)&&nav.page==UiPage::UsbCan);
 assert(ui_nav_down(nav,8,UI_USB_RX_X+5,UI_USB_BTN_Y+5)&&nav.target==UiTarget::UsbReceive&&ui_nav_up(nav,8)&&nav.page==UiPage::UsbCan);
 assert(ui_nav_down(nav,9,UI_USB_STOP_X+5,UI_USB_BTN_Y+5)&&nav.target==UiTarget::UsbStop&&ui_nav_up(nav,9)&&nav.page==UiPage::UsbCan);
 assert(ui_nav_down(nav,10,UI_BACK_X+5,UI_BACK_Y+5)&&ui_nav_up(nav,10)&&nav.page==UiPage::Settings);
 puts("PASS: MODE and MUTE long-hold state machines; Main/Settings/Back navigation");
}


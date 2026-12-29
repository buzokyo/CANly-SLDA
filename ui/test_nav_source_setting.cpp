#include "autoload.h"
#include <cassert>
int main(){
 char dir[]="/tmp/canly-nav-source-XXXXXX";assert(mkdtemp(dir));
 char file[128];snprintf(file,sizeof file,"%s/navit-oem-dr",dir);
 DashSetting source{file};source.load();assert(!source.enabled);
 UiNavigation nav{};
 assert(ui_nav_target(nav,UI_SOURCE_X+5,UI_SOURCE_Y+5)==UiTarget::Settings);
 nav.page=UiPage::Settings;
 assert(!ui_nav_hit(nav,UI_SOURCE_X+5,UI_SOURCE_Y+5));
 nav.nav_enabled=true;
 assert(ui_nav_target(nav,UI_USB_X+5,UI_USB_Y+5)==UiTarget::UsbCan);
 assert(ui_nav_target(nav,UI_AUTO_X+5,UI_AUTO_Y+5)==UiTarget::Autoload);
 assert(ui_nav_down(nav,1,UI_SOURCE_X+5,UI_SOURCE_Y+5)&&nav.target==UiTarget::NavSource);
 ui_nav_move(nav,1,500,200);ui_nav_move(nav,1,UI_SOURCE_X+5,UI_SOURCE_Y+5);
 assert(!ui_nav_up(nav,1)&&!source.enabled);
 assert(ui_nav_down(nav,1,UI_SOURCE_X+5,UI_SOURCE_Y+5)&&nav.target==UiTarget::NavSource);
 assert(ui_nav_up(nav,1)&&nav.page==UiPage::Settings&&source.toggle()&&source.enabled);
 DashSetting restarted{file};restarted.load();assert(restarted.enabled);
 assert(restarted.toggle()&&!restarted.enabled);source.load();assert(!source.enabled);
 assert(unlink(file)==0&&mkdir(file,0700)==0);
 assert(!source.toggle()&&source.failed&&!source.enabled);
 assert(rmdir(file)==0&&rmdir(dir)==0);
 puts("PASS persistent Navit source setting, restart reload, touch routing/cancellation, save failure");
}


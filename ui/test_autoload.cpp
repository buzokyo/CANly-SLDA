#include "dash_observer.h"
#include "usb_can_ui.h"
#include "key_logic.h"
#include <cassert>
#include <initializer_list>

static void settings(){
 char dir[]="/tmp/canly-test-XXXXXX";assert(mkdtemp(dir));
 char file[128];snprintf(file,sizeof file,"%s/setting",dir);
 DashSetting s{file};s.load();assert(!s.enabled);
 assert(s.toggle()&&s.enabled);
 DashSetting fresh{file};fresh.load();assert(fresh.enabled);
 int old=open(file,O_RDONLY);assert(old>=0);
 assert(fresh.toggle()&&!fresh.enabled);
 char bytes[4];assert(read(old,bytes,sizeof bytes)==3&&!memcmp(bytes,"ON\n",3));
 close(old);s.load();assert(!s.enabled);
 FILE* bad=fopen(file,"w");assert(bad);fputs("ON\nx",bad);fclose(bad);
 s.load();assert(!s.enabled);
 unlink(file);assert(mkdir(file,0700)==0);
 assert(!s.toggle()&&s.failed&&!s.enabled);
 rmdir(file);
 DashBoot off,restart;
 off.begin(false,0,file);restart.begin(true,5,file);
 assert(!off.pending()&&!restart.pending());
 rmdir(file);
 DashBoot first,second;
 first.begin(true,0,file);second.begin(true,10,file);
 assert(first.pending()&&!second.pending());
 rmdir(file);assert(!rmdir(dir));
}
static void touch(){
 UiNavigation nav{};
 assert(!ui_nav_hit(nav,40,370));
 nav.page=UiPage::Settings;
 assert(ui_nav_down(nav,1,40,370)&&nav.target==UiTarget::Autoload);
 assert(!ui_nav_up(nav,2)&&!ui_nav_down(nav,2,40,370));
 ui_nav_move(nav,1,500,370);ui_nav_move(nav,1,40,370);
 assert(!ui_nav_up(nav,1));
 assert(ui_nav_down(nav,1,40,370));ui_nav_cancel(nav);assert(!ui_nav_up(nav,1));
 assert(ui_nav_down(nav,1,40,370)&&ui_nav_up(nav,1)&&nav.page==UiPage::Settings);
 assert(!ui_nav_up(nav,1)&&!ui_nav_hit(nav,UI_AUTO_X+UI_AUTO_W,370));
 assert(!ui_nav_hit(nav,550,370));
 nav.page=UiPage::Dash;
 assert(ui_nav_down(nav,1,610,30)&&nav.target==UiTarget::DashStart&&ui_nav_up(nav,1));
 assert(ui_nav_down(nav,1,25,30)&&ui_nav_up(nav,1)&&nav.page==UiPage::Main);
}
static uint32_t ids[]={301,53};
static bool hidden=false,ambiguous=false;
static int layer(uint32_t id,uint32_t* v){assert(id==4000);*v=!hidden;return 0;}
static int surface(uint32_t id,uint32_t* v){*v=ambiguous||id==301;return 0;}
static int children(uint32_t id,uint32_t* n,uint32_t** out){assert(id==4000);*n=2;*out=ids;return 0;}
static void gating(){
 DashObserver api{layer,surface,children};
 StableHmi s{};
 hidden=true;assert(!s.sample(api.visible()));
 hidden=false;assert(!s.sample(api.visible()));
 ambiguous=true;assert(!s.sample(api.visible()));
 ambiguous=false;assert(!s.sample(api.visible())&&s.sample(api.visible()));
 assert(!s.sample(56)&&!s.sample(56)&&!s.sample(53)&&s.sample(53));
 int starts=0;
 auto start=[&]{++starts;};
 DashBoot b{DashBoot::Waiting,60000};
 assert(!b.claim(60000));
 b={DashBoot::Waiting,60000};assert(b.claim(2000));
 b.presented(false,2020);b.confirmed(2050,UiPage::Dash,false,start);
 assert(!b.pending()&&!starts);
 for(unsigned key:{102u,158u}){
  assert(dash_manual_key(key));
  b={DashBoot::Waiting,60000};b.cancel();assert(!b.claim(100));
  b={DashBoot::Confirming,3000};b.cancel();b.confirmed(200,UiPage::Dash,false,start);
 }
 b={DashBoot::Confirming,3000};b.confirmed(3000,UiPage::Dash,false,start);
 b={DashBoot::Confirming,3000};b.confirmed(100,UiPage::Main,false,start);
 b={DashBoot::Confirming,3000};b.confirmed(100,UiPage::Dash,true,start);
 assert(!starts);
 b={DashBoot::Waiting,60000};assert(b.claim(2000));b.presented(true,2100);
 assert(!starts&&b.pending());
 b.confirmed(2200,UiPage::Dash,false,start);
 b.confirmed(2300,UiPage::Dash,false,start);
 assert(starts==1&&!b.pending());
}
static void receiver_failure(int result,const char* expected){
 UsbCanUi usb{};int attempts=0;
 DashBoot b{DashBoot::Confirming,3000};
 auto start=[&]{
  attempts++;usb.rx=usb.hud=true;
  usb.pid=fork();assert(usb.pid>=0);
  if(!usb.pid)_exit(result);
 };
 b.confirmed(100,UiPage::Dash,false,start);
 for(unsigned i=1;i<=100&&usb.pid;i++){usleep(10000);usb.tick(i*100);}
 assert(!usb.pid&&strstr(usb.status,expected));
 b.confirmed(2000,UiPage::Dash,false,start);
 assert(attempts==1);
}
#if !defined(__arm__)
// Re-exec this test binary in place of the ILM observer. Exercise the same
// nonblocking child lifecycle as the GUI without opening any display.
static void probe_test(){
 for(unsigned own:{0u,123u,999u}){
  DashBoot boot{own?DashBoot::Confirming:DashBoot::Waiting,3000};
  DashProbe probe;
  assert(probe.launch(own));
  bool visible=false;
  for(unsigned t=0;t<3000&&probe.pid;t+=100){
   usleep(20000);visible=probe.ready(boot,t);
  }
  assert(!probe.pid&&visible==(own!=999)&&boot.pending()==visible);
 }
 DashBoot boot{DashBoot::Waiting,3000};
 DashProbe probe;assert(probe.launch(0));
 boot.cancel();assert(!probe.ready(boot,100)&&!probe.pid);
}
int main(int argc,char** argv){
 if(argc==3&&!strcmp(argv[1],"--observe-dash"))return !strcmp(argv[2],"999")?1:0;
 probe_test();
#else
int main(){
#endif
 settings();touch();gating();
 receiver_failure(3,"ADAPTER NOT FOUND");
 receiver_failure(8,"RESET NOT CONFIRMED");
 puts("PASS autoload settings, touch, visibility, timing, manual cancellation, one-shot and receiver failures");
}


#include "canly_navit_session.h"
#include "ui_navigation.h"
#include <cassert>
#include <ctime>
static uint64_t ms(){timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);return uint64_t(t.tv_sec)*1000+t.tv_nsec/1000000;}
static void wait_for_fifo(CanlyNavitSession& s){
 for(int i=0;i<100&&access(s.input,F_OK)!=0;++i)usleep(10000);
 assert(access(s.input,F_OK)==0);
}
static void wait_for_exit(CanlyNavitSession& s){
 for(int i=0;i<300&&s.pid;++i){s.tick(ms(),nullptr,false);usleep(10000);}
 assert(!s.pid);
}
int main(){
 signal(SIGPIPE,SIG_IGN);
 UiNavigation n{};assert(!ui_nav_down(n,1,UI_NAV_X+2,12));n.nav_enabled=true;
 assert(ui_nav_down(n,1,UI_NAV_X+2,12));ui_nav_move(n,1,UI_SETTINGS_X+2,12);assert(!ui_nav_up(n,1));
 assert(ui_nav_down(n,2,UI_NAV_X+2,12)&&ui_nav_up(n,2)&&n.page==UiPage::Navigation);
 assert(!ui_nav_down(n,3,400,240));
 assert(ui_nav_down(n,3,UI_NAV_MODE_X+2,12)&&ui_nav_up(n,3)&&n.nav_3d);
 assert(ui_nav_down(n,4,UI_NAV_BACK_X+2,12)&&ui_nav_up(n,4)&&n.page==UiPage::Main);
 assert(CanlyNavitSession::hit(0,48)&&CanlyNavitSession::hit(799,479)&&!CanlyNavitSession::hit(0,47));
 assert(CanlyNavitSession::mapx(0)==0&&CanlyNavitSession::mapx(799)==799);
 assert(CanlyNavitSession::mapy(48)==48&&CanlyNavitSession::mapy(479)==479);
 char root[]="/tmp/canly-navit-mock-XXXXXX";assert(mkdtemp(root));
 char script[256];snprintf(script,sizeof(script),"%s/canly-engine.sh",root);
 FILE* f=fopen(script,"w");assert(f);fputs("mkfifo \"$1/input\"\nexec sleep 60\n",f);fclose(f);
 CanlyNavitSession s;s.root=root;
 assert(s.available());s.request(true,false);assert(s.tick(ms(),nullptr,false)&&s.pid>0);
 wait_for_fifo(s);char olddir[64];strcpy(olddir,s.dir);
 int fd=open(s.input,O_RDONLY|O_NONBLOCK|O_CLOEXEC);assert(fd>=0);
 s.ready=true;assert(!s.down(1,12,12));assert(s.down(1,0,48));assert(!s.down(2,50,60));
 s.move(1,799,479);s.up(1);
 char b[256]{};ssize_t count=read(fd,b,sizeof(b)-1);assert(count>0);
 assert(!strcmp(b,"down 0 48\nmove 799 479\nup 799 479\n"));close(fd);
 pid_t first=s.pid;s.request(true,true);s.tick(ms(),nullptr,false);
 for(int i=0;i<300&&s.pid==first;++i){usleep(10000);s.tick(ms(),nullptr,false);}
 assert(s.pid>0&&s.pid!=first&&s.mode3d&&access(olddir,F_OK)!=0);
 wait_for_fifo(s);strcpy(olddir,s.dir);s.request(false,true);wait_for_exit(s);
 assert(access(olddir,F_OK)!=0);
 f=fopen(script,"w");assert(f);fputs("exit 7\n",f);fclose(f);
 s.request(true,false);s.tick(ms(),nullptr,false);wait_for_exit(s);
 assert(s.failed&&!s.pid);s.tick(ms(),nullptr,false);assert(!s.pid);
 s.shutdown();unlink(script);rmdir(root);
 puts("PASS Navigation page, cross-button drag cancellation, 2D/3D mode, map coordinates, FIFO down/move/up, child restart/exit, cleanup, no failed-engine respawn");
}


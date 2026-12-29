#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <assert.h>
#include "hud_model_ipc.h"
#include "hud_state.h"
int main(void){
 hud_model h,u;hud_init(&h);hud_init(&u);
 char dir[]="/tmp/canly-fuel-reset-XXXXXX";assert(mkdtemp(dir));
 char path[512];snprintf(path,sizeof path,"%s/fuel.bin",dir);
 uint64_t saved[STATE_WORDS]={0};
 h.D=8000000;h.F=5400000;h.avg=75;h.avg_valid=1;
 h.bi=1;h.bins[0]=250000;h.partialD=100;h.partialF=200;
 h.longD=90000000;h.longF=65000000;h.range_valid=1;h.range=500;
 h.have_speed=1;h.speed=0;h.have_fuel=1;h.fuel=85;h.winF=444;
 assert(state_save(&h,path,saved)==0);
 hud_reset_fuel(&h);
 assert(!h.D&&!h.F&&!h.avg_valid&&!h.bi&&!h.bins[0]&&!h.partialD&&!h.partialF&&!h.range_valid);
 assert(h.have_speed&&h.have_fuel&&h.fuel==85&&h.winF==444);
 assert(state_save(&h,path,saved)==0&&state_load(&u,path)==1);
 assert(!u.D&&!u.F&&!u.avg_valid&&!u.bi&&!u.ready&&!u.partialD&&!u.partialF&&!u.bins[0]);
 assert(u.longD==80000000&&u.longF==72000000);
 /* Exercise normal post-reset ingestion, also ensuring no dead test-only code. */
 uint8_t b[8]={0};hud_frame(&u,0x314,b,8,0);char out[160];assert(hud_format(&u,100,out,sizeof out)>0);
 assert(unlink(path)==0&&rmdir(dir)==0);
 puts("FUEL RESET PERSISTENCE PASS");
}


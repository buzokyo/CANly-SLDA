#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <assert.h>
#include "trip_c.h"
int main(void){
 assert(trip_selftest()==0);
 char dir[]="/tmp/canly-trip-test-XXXXXX";assert(mkdtemp(dir));
 char path[512];snprintf(path,sizeof path,"%s/trip.bin",dir);
 trip_c t,u;trip_init(&t);trip_init(&u);uint64_t prev[TRIP_WORDS]={0},saved[TRIP_WORDS]={0};
 t.counts=99200;t.moving_ms=5520000;t.ig=1;
 assert(trip_save(&t,path,prev)==0);assert(trip_load(&u,path,saved)==1);
 assert(u.counts==99200&&u.moving_ms==5520000&&!u.uncertain);
 uint8_t ig[8]={0};
 trip_frame(&u,0x3d1,ig,8,100);trip_frame(&u,0x3d1,ig,8,200);
 ig[5]=128;trip_frame(&u,0x3d1,ig,8,300);trip_frame(&u,0x3d1,ig,8,400);
 assert(u.counts==0&&u.moving_ms==0);
 assert(unlink(path)==0&&rmdir(dir)==0);
 puts("TRIP PERSISTENCE PASS: atomic save, same-boot resume, observed ignition reset");
}


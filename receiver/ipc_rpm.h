/* Comparative IPC 34110-54P02, 4CB14 -> 58444 -> 8360E.
 * Four raw unsigned samples, zero-initialized history, floor average.
 * One update per delivered CAN13F frame; exact IPC scheduler and installed
 * 53SA display mode are not verified. Host stale limit is CANly policy. */
#ifndef IPC_RPM_H
#define IPC_RPM_H
typedef struct {uint16_t hist[4];uint64_t stamp;int valid;unsigned filtered;} ipc_rpm;
static void rpm_clear(ipc_rpm *r){memset(r,0,sizeof *r);}
static void rpm_frame(ipc_rpm *r,uint32_t id,const uint8_t *b,unsigned dlc,uint64_t now){
 if(id!=0x13f||dlc<3)return;
 unsigned raw=((unsigned)b[1]<<8)|b[2];
 if((b[0]&0x80)||raw>=0xfffe){rpm_clear(r);return;}
 if(r->valid&&(now<r->stamp||now-r->stamp>1000))rpm_clear(r);
 unsigned sum=raw;
 for(unsigned i=3;i>0;i--){r->hist[i]=r->hist[i-1];sum+=r->hist[i];}
 r->hist[0]=raw;r->filtered=sum/4;r->stamp=now;r->valid=1;
}
static int rpm_display(const ipc_rpm *r,uint64_t now){
 if(!r->valid||now<r->stamp||now-r->stamp>1000)return -1;
 return r->filtered<800?0:(int)(r->filtered/4);
}
static int rpm_selftest(void){
 ipc_rpm r={0};uint8_t b[8]={0,0x0c,0x80};
 for(unsigned i=0;i<4;i++){rpm_frame(&r,0x13f,b,8,10*i);if(rpm_display(&r,10*i)!=(int)(200*(i+1)))return 1;}
 b[1]=0x0c;b[2]=0x83;rpm_frame(&r,0x13f,b,8,40);if(r.filtered!=3200)return 2;
 b[2]=0x84;rpm_frame(&r,0x13f,b,8,50);if(r.filtered!=3201)return 3;
 rpm_frame(&r,0x124,b,8,60);if(r.stamp!=50)return 4;
 b[0]=128;rpm_frame(&r,0x13f,b,8,70);if(rpm_display(&r,70)!=-1||r.hist[0])return 5;
 b[0]=0;b[1]=0x0c;b[2]=0x7c;rpm_frame(&r,0x13f,b,8,80);if(r.filtered!=799||rpm_display(&r,80)!=0)return 6;
 b[1]=0xff;b[2]=0xfe;rpm_frame(&r,0x13f,b,8,90);if(rpm_display(&r,90)!=-1)return 7;
 b[1]=0x0c;b[2]=0x80;rpm_frame(&r,0x13f,b,8,100);if(rpm_display(&r,1101)!=-1)return 8;
 rpm_frame(&r,0x13f,b,8,1200);if(rpm_display(&r,1200)!=200)return 9;
 b[1]=0xff;b[2]=0xff;rpm_frame(&r,0x13f,b,8,1210);if(rpm_display(&r,1210)!=-1)return 10;
 fprintf(stderr,"IPC RPM SELFTEST PASS: four samples, floor, dead zone, 124 isolation, invalid/special/stale recovery\n");return 0;
}
#endif


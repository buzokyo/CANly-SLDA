#include "oem_dr_v5.h"
#include <cassert>
using namespace oem_dr_v5;
struct Epoch{char bytes[384]{};unsigned len=0;uint64_t serial=0,observed_ms=0;bool active=false;};
static void put16(uint8_t*p,unsigned v){p[0]=v;p[1]=v>>8;}
static void put32(uint8_t*p,uint32_t v){for(int i=0;i<4;++i)p[i]=v>>(8*i);}
static void header(uint8_t*m){put16(m,1);put16(m+2,0x121);put32(m+4,93);put16(m+8,2);m[11]=0x45;put16(m+20,0x1e);put16(m+24,0x24);m[26]=6;}
static void checksum(const char*p){assert(*p=='$');unsigned s=0;for(++p;*p!='*';++p){assert(*p);s^=uint8_t(*p);}assert(strtoul(p+1,nullptr,16)==s);}
int main(int argc,char**argv){
 uint8_t m[93]{};header(m);auto*p=m+32;p[0]=1;put32(p+1,10000);put32(p+5,1700000000);put32(p+11,uint32_t(-int32_t(1<<29)));put32(p+15,1<<29);put32(p+19,32);put32(p+23,32);put16(p+29,23512);put16(p+31,829);put16(p+37,1000);put16(p+55,7);put16(p+57,7);put16(p+59,5);
 Fix f{};assert(decode(m,93,1700000000,f)&&f.qualified);f.observed=1000;
 Epoch e{};assert(encode(f,e));assert(strstr(e.bytes,"4500.00000,N,04500.00000,W,6,"));assert(strstr(e.bytes,",19.44,235.12,"));assert(strstr(e.bytes,",,,E*"));checksum(e.bytes);checksum(strchr(e.bytes,'\n')+1);
 Selector<Epoch> s;Epoch n{};n.serial=1;n.observed_ms=1000;n.active=true;n.len=4;memcpy(n.bytes,"test",4);
 assert(s.select(n,f,1000,1700000000,true).serial==1&&s.source==2);
 assert(s.select(n,f,1100,1700000000,true).serial==1);
 // A 1 Hz source can be one or two integer UTC seconds behind the UI.
 assert(s.select(n,f,2350,1700000002,true).serial==1&&s.source==2);

 assert(s.select(n,f,2501,1700000002,true).serial==1&&s.source==2);
 assert(s.select(n,f,3500,1700000003,true).serial==1&&s.source==2);
 assert(!fresh(f,3501,1700000003));assert(!fresh(f,2000,1700000004));
 assert(!fresh(f,999,1700000000));assert(!fresh(f,1000,1699999999));
 assert(s.current.observed_ms==1000); // duplicate did not refresh the clock
 assert(s.select(n,f,3501,1700000003,true).len==0&&s.source==0);
 assert(s.select(n,f,3501,1700000003,false).serial==2&&s.source==1&&!memcmp(s.current.bytes,"test",4));
 assert(s.select(n,f,3501,1700000003,true).len==0&&s.source==0);
 // A newly observed invalid record must stop DR publication immediately.
 Selector<Epoch> invalid;assert(invalid.select(n,f,1000,1700000000,true).serial==1);
 Fix bad=f;bad.qualified=false;bad.epoch++;bad.tick+=1000;bad.observed=2000;
 assert(invalid.select(n,bad,2000,1700000001,true).len==0&&invalid.source==0);
 assert(invalid.select(n,f,2000,1700000001,false).serial==2&&invalid.source==1);
 Epoch no_gnss{};assert(invalid.select(no_gnss,f,2000,1700000001,false).len==0&&invalid.source==0);
 // Simulate a minute of 1 Hz packets with alternating 0.55/1.45 s delivery intervals.
 Selector<Epoch> jitter;Fix j=f;Epoch gn=n;
 for(uint64_t ms=1000;ms<61000;ms+=50){
  unsigned sec=unsigned((ms-1000)/1000);unsigned delay=sec%2?450:0;
  if(ms==1000+sec*1000+delay){j.epoch=1700000000+sec;j.tick=10000+sec*1000;j.observed=ms;}
  gn.observed_ms=ms;gn.serial=ms;
  jitter.select(gn,j,ms,1700000001+int64_t(ms/1000),true);assert(jitter.source==2);
 }

 assert(s.select(n,f,4001,1700000003,true).len==0&&s.source==0);
 put16(p+37,65535);assert(decode(m,93,1700000000,f)&&!f.qualified);
 put16(p+37,0);p[0]=2;assert(decode(m,93,1700000000,f)&&!f.qualified);p[0]=1;
 put16(p+31,4501);assert(decode(m,93,1700000000,f)&&!f.qualified);put16(p+31,829);
 put32(p+19,201);assert(decode(m,93,1700000000,f)&&!f.qualified);put32(p+19,32);
 assert(decode(m,93,1700000003,f));assert(!decode(m,93,1700000004,f));assert(!decode(m,93,1699999999,f));assert(!decode(m,92,1700000000,f));
 put16(p+55,65535);assert(decode(m,93,1700000000,f)&&!f.qualified);
 put16(p+55,7);assert(decode(m,93,1700000000,f)&&f.qualified);
 char tmp[]="/tmp/dr-v5-test-XXXXXX";int fd=mkstemp(tmp);assert(fd>=0);unlink(tmp);assert(ftruncate(fd,pool_size)==0);assert(pwrite(fd,m,93,100)==93);put32(p+5,1700000001);put32(p+1,11000);p[0]=2;assert(pwrite(fd,m,93,200)==93);auto*buf=static_cast<uint8_t*>(malloc(pool_size));assert(buf);Fix best{};assert(scan(fd,buf,1700000001,best)&&!best.qualified&&best.epoch==1700000001);free(buf);close(fd);
 if(argc==2){FILE*fp=fopen(argv[1],"rb");assert(fp);unsigned count=0;while(fread(m,1,93,fp)==93){assert(decode(m,93,u32(m+37),f)&&f.qualified);f.observed=1000;assert(encode(f,e));checksum(e.bytes);checksum(strchr(e.bytes,'\n')+1);assert(f.speed==0&&f.heading==23512);++count;}assert(feof(fp)&&count==20);fclose(fp);printf("PASS %u physical stationary DR payloads\n",count);}
 puts("PASS jitter/freshness regression, encode/checksum, exclusive source selection, stale/duplicate/reverse/type/quality rejection, newest invalid supersedes old valid");
}


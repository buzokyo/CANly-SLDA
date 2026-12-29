#pragma once
// CANly SLDA passive INC-SCC receiving thread.
// The producer owns the packet socket, decoders and mutable sensor state.
// Wayland/UI stays on the calling thread and reads short mutex-protected
// snapshots. A nonblocking pipe wakes the UI's existing poll() loop.
// No OEM sensor readers or Wayland API calls from the producer thread.
#include "inc_gnss.h"
#include <pthread.h>
#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdio>

struct IncSensorWorker {
 pthread_t thread{};
 pthread_mutex_t lock{};
 std::atomic<bool> stop_requested{false};
 IncGnss initial{};  // socket is opened before thread creation
 IncGnss latest{};   // shared only while holding lock
 int notify_read=-1,notify_write=-1;
 uint64_t snapshot_serial=0;
 bool mutex_ready=false,initialized=false,started=false;
};
inline void inc_sensor_dispose(IncSensorWorker& w){
 // Must only be called after the thread has exited (or never started).
 if(w.notify_read>=0){close(w.notify_read);w.notify_read=-1;}
 if(w.notify_write>=0){close(w.notify_write);w.notify_write=-1;}
 if(w.mutex_ready){pthread_mutex_destroy(&w.lock);w.mutex_ready=false;}
 w.initial.fd=-1;
 w.latest.fd=-1;
 w.initialized=false;
}
inline bool inc_sensor_init(IncSensorWorker& w){
 if(w.initialized)return true;
 if(pthread_mutex_init(&w.lock,nullptr)!=0)return false;
 w.mutex_ready=true;
 int fds[2]={-1,-1};
 if(pipe(fds)!=0){inc_sensor_dispose(w);return false;}
 w.notify_read=fds[0];w.notify_write=fds[1];
 // Nonblocking writes coalesce when UI is busy; no worker can block on
 // the render thread. Close-on-exec prevents leaking into OEM helpers.
 for(int i=0;i<2;++i){
  int flags=fcntl(fds[i],F_GETFL,0);
  int fdflags=fcntl(fds[i],F_GETFD,0);
  if(flags<0||fdflags<0||
     fcntl(fds[i],F_SETFL,flags|O_NONBLOCK)<0||
     fcntl(fds[i],F_SETFD,fdflags|FD_CLOEXEC)<0){
   inc_sensor_dispose(w);return false;
  }
 }
 w.stop_requested.store(false);
 w.snapshot_serial=0;
 w.initialized=true;
 return true;
}
inline void inc_sensor_publish(IncSensorWorker& w,const IncGnss& src){
 if(!w.initialized)return;
 pthread_mutex_lock(&w.lock);
 w.latest=src;
 ++w.snapshot_serial;
 pthread_mutex_unlock(&w.lock);
 // Pipe may already contain a notification. EAGAIN is harmless.
 const uint8_t byte=1;
 ssize_t n=write(w.notify_write,&byte,1);
 (void)n;
}
inline bool inc_sensor_consume(IncSensorWorker& w,IncGnss& ui){
 if(!w.initialized)return false;
 uint8_t bytes[128];
 while(read(w.notify_read,bytes,sizeof(bytes))>0){}
 IncGnss next{};
 pthread_mutex_lock(&w.lock);
 next=w.latest;
 const bool available=w.snapshot_serial!=0;
 pthread_mutex_unlock(&w.lock);
 if(!available)return false;
 // Preserve unrendered events when several producer snapshots arrive
 // before the compositor releases a SHM buffer.
 const bool rmc_pending=ui.dirty;
 const bool tilt_pending=ui.tilt.dirty;
 const bool odo_pending=ui.odometer.dirty;
 ui=next;
 ui.dirty=ui.dirty||rmc_pending;
 ui.tilt.dirty=ui.tilt.dirty||tilt_pending;
 ui.odometer.dirty=ui.odometer.dirty||odo_pending;
 return true;
}
inline void* inc_sensor_thread(void* ptr){
 auto& w=*static_cast<IncSensorWorker*>(ptr);
 IncGnss live=w.initial;
 while(!w.stop_requested.load()){
  pollfd fd{live.fd,POLLIN,0};
  const int rc=poll(&fd,1,100);
  if(w.stop_requested.load())break;
  if(rc<0){
   if(errno==EINTR)continue;
   fprintf(stderr,"INC SENSOR poll errno=%d\n",errno);break;
  }
  if(rc==0)continue;
  if(fd.revents&(POLLERR|POLLHUP|POLLNVAL)){
   fprintf(stderr,"INC SENSOR socket events=0x%x\n",fd.revents);
   break;
  }
  if(fd.revents&POLLIN){
   // All parsing, timestamps and accumulators belong to this thread.
   // The existing 24-packet bound remains; never hold mutex while parsing.
   inc_gnss_capture(live);
   inc_sensor_publish(w,live);
   live.dirty=false;
   live.tilt.dirty=false;
   live.odometer.dirty=false;
  }
 }
 inc_gnss_close(live);
 return nullptr;
}
inline bool inc_sensor_start(IncSensorWorker& w){
 if(!inc_sensor_init(w))return false;
 vehicle_tilt_init(w.initial.tilt);
 if(!inc_gnss_open(w.initial)){
  inc_sensor_dispose(w);return false;
 }
 pthread_mutex_lock(&w.lock);
 w.latest=w.initial;
 pthread_mutex_unlock(&w.lock);
 const int rc=pthread_create(&w.thread,nullptr,inc_sensor_thread,&w);
 if(rc!=0){
  fprintf(stderr,"INC SENSOR pthread_create failed rc=%d\n",rc);
  inc_gnss_close(w.initial);
  inc_sensor_dispose(w);
  return false;
 }
 w.started=true;
 fprintf(stderr,"INC SENSOR dedicated receiver thread started; Wayland UI independent\n");
 return true;
}
inline void inc_sensor_stop(IncSensorWorker& w){
 if(w.started){
  w.stop_requested.store(true);
  pthread_join(w.thread,nullptr);
  w.started=false;
 }
 inc_sensor_dispose(w);
}


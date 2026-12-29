// Exercise the producer/UI boundary without opening a real SLDA socket.
// All shared state must move as a complete snapshot, never torn fields.
#include "inc_sensor_worker.h"
#include <cassert>
#include <cstdio>
#include <poll.h>
#include <atomic>

struct TestProducer {
 IncSensorWorker* worker;
 std::atomic<bool> done{false};
};
static void* produce(void* arg){
 auto& t=*static_cast<TestProducer*>(arg);
 IncGnss state{};
 for(unsigned i=1;i<=6000;++i){
  state.received=i;
  state.odometer.packets=i;
  state.odometer.total=i;
  state.odometer.last_counter=uint16_t(i%1024);
  state.odometer.dirty=i%2!=0;
  state.tilt.accel_samples=i;
  state.tilt.pitch=double(i)*0.01;
  state.tilt.dirty=i%2!=0;
  inc_sensor_publish(*t.worker,state);
 }
 t.done.store(true);
 return nullptr;
}
int main(){
 IncSensorWorker worker{};
 assert(inc_sensor_init(worker));
 assert(worker.notify_read>=0&&worker.notify_write>=0);
 IncGnss ui{};
 ui.dirty=true;ui.tilt.dirty=true;ui.odometer.dirty=true;
 TestProducer producer{&worker};
 pthread_t thread{};
 assert(pthread_create(&thread,nullptr,produce,&producer)==0);
 unsigned observed=0;
 while(!producer.done.load()){
  pollfd wake{worker.notify_read,POLLIN,0};
  assert(poll(&wake,1,1000)>=0);
  if(wake.revents&POLLIN){
   assert(inc_sensor_consume(worker,ui));
   assert(ui.received==ui.odometer.packets);
   assert(ui.received==ui.odometer.total);
   assert(ui.received==ui.tilt.accel_samples);
   assert(ui.tilt.pitch==double(ui.received)*0.01);
   assert(ui.tilt.dirty&&ui.odometer.dirty);
   ++observed;
  }
 }
 pthread_join(thread,nullptr);
 assert(inc_sensor_consume(worker,ui));
 assert(ui.received==6000&&ui.odometer.total==6000);
 assert(ui.tilt.accel_samples==6000);
 assert(ui.tilt.dirty&&ui.odometer.dirty);
 assert(observed>0);
 // Consumers may clear their per-frame dirty flags; later snapshots
 // carry new changes independently of the UI rendering frequency.
 ui.tilt.dirty=false;ui.odometer.dirty=false;
 IncGnss sample{};
 sample.received=6001;sample.odometer.total=6001;
 sample.tilt.accel_samples=6001;
 sample.odometer.dirty=true;
 inc_sensor_publish(worker,sample);
 assert(inc_sensor_consume(worker,ui));
 assert(ui.received==6001&&ui.odometer.dirty);
 inc_sensor_stop(worker);
 assert(worker.notify_read<0&&worker.notify_write<0);
 puts("PASS INC sensor worker: pthread producer, atomic UI snapshots, poll wake and clean shutdown");
}


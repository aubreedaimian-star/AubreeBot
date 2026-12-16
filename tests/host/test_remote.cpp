#include "motor.h"
#include "surface_guard.h"
#include "audio.h"
#include <cassert>
#include <cstdio>

void host_advance(uint32_t ms);
static bool playing=false, safe=true, verified=false;
namespace audio {bool isPlaying(){return playing;} bool streamActive(){return false;}}
static uint32_t sample=0;
static surface::Guard floorGuard;
static void tick(uint32_t ms) {
  host_advance(ms);
  sample=millis();
  motor::update(millis());
}

int main(){
  using namespace motor;
  begin();
  setMotionCheck([](){return safe;},[](){return sample;});
  setAutonomyCheck([](){return verified;});
  tick(1000);
  assert(!catchHop());
  assert(!prepare(1,1,1,true));
  assert(prepare(1,1,1,false));
  assert(!busy());
  assert(!pulse(2,1,true));
  assert(pulse(1,1,true) && busy());
  tick(80);
  assert(steer(1,-1,1));
  assert(pulse(1,2,true));
  tick(80);
  assert(!pulse(1,2,true) && !busy());
  assert(prepare(3,1,1,false) && pulse(3,1,true));
  tick(351);
  assert(!busy() && !remoteActive());
  assert(prepare(4,1,1,false) && pulse(4,1,true));
  release(4);
  assert(!busy() && !pulse(4,2,true));
  safe=false;
  assert(!prepare(5,1,1,false));
  safe=verified=true;
  setStay(true);
  assert(!prepare(5,1,1,false) && !catchHop());
  setStay(false);
  assert(prepare(6,1,1,true));
  for(int i=1;i<=4;i++) {tick(80);assert(pulse(6,i,true));}
  assert(busy());
  safe=false;
  tick(20);
  assert(!busy() && !remoteActive());
  safe=true;
  playing=true;
  tick(50);
  assert(!catchHop());
  playing=false;
  tick(50);
  assert(!catchHop());
  tick(200);
  assert(catchHop() && busy());
  tick(151);
  assert(!busy());
  assert(catchHop());
  host_advance(190);
  update(millis());
  assert(!busy());
  floorGuard.floorMode=true;
  setMotionCheck([](){
    return (remoteActive() && !exploring() ? floorGuard.manualRisk(millis()) :
            floorGuard.risk(millis()))==surface::CLEAR;
  },[](){return floorGuard.at;});
  floorGuard.feed(millis(),true,82);
  assert(!prepare(7,1,1,true) && !remoteActive());
  assert(prepare(8,1,1,false) && pulse(8,1,true));
  floorGuard.feed(millis(),true,1001);
  tick(1);
  assert(!busy() && !remoteActive());
  floorGuard.feed(millis(),true,1000);
  assert(!pulse(8,2,true));
  assert(prepare(9,-1,-1,false) && pulse(9,1,true));
  release(9);
  assert(!busy());
  floorGuard.floorMode=false;
  assert(!prepare(10,1,1,false) && !remoteActive());
  puts("Remote, interlock and Catch Me motor tests passed.");
}

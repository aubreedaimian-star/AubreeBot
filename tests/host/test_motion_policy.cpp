#include "proactive.h"
#include "surface_guard.h"
#include <cassert>
#include <initializer_list>
#include <cstdio>

int main(){
  using namespace proactive;
  Episode e;
  assert(!e.observe(1,0));
  assert(!e.observe(1,119999));
  assert(e.observe(1,120000));
  e.delivered=true;
  assert(!e.observe(1,15000000));
  assert(!e.observe(-1,16000000));
  assert(!e.observe(1,18000000));
  assert(!e.observe(1,19000000));
  assert(!e.observe(0,20000000));
  assert(!e.observe(0,20120000));
  assert(!e.observe(1,20200000));
  assert(e.observe(1,20320000));
  Speech<8> s;
  assert(!s.allow(0,GREETING,0,-1));
  assert(!s.allow(0,GREETING,0,22));
  assert(!s.allow(0,GREETING,0,6));
  assert(s.allow(0,GREETING,0,7));
  assert(!s.allow(1,GREETING,20*MINUTE,7));
  assert(!s.allow(2,ASK,10*MINUTE,7));
  assert(s.allow(2,ASK,15*MINUTE,7));
  assert(s.allow(1,GREETING,30*MINUTE,7));
  assert(!s.allow(3,TEMPERATURE,74*MINUTE,8));
  assert(!s.allow(4,ASK,104*MINUTE,8));
  assert(s.allow(4,ASK,105*MINUTE,8));
  assert(!s.allow(0,GREETING,179*MINUTE,10));
  assert(s.allow(0,GREETING,180*MINUTE,10));
  using namespace surface;
  Guard g;
  uint32_t t=0xffffff00;
  g.calibrate(t);
  for(int i=0;i<CAL_COUNT;i++) g.feed(t+=50,true,150);
  assert(g.risk(t)==CLEAR);
  g.feed(t+=50,true,190);
  assert(g.risk(t)==DROP);
  g.feed(t+=50,false,0);
  assert(g.risk(t)==LOST);
  for(int i=0;i<RECOVER_COUNT;i++) g.feed(t+=50,true,150);
  assert(g.risk(t)==LOCKED);
  assert(g.unlock(t));
  g.tick(t+=MAX_AGE_MS+1);
  assert(g.risk(t)==LOST);
  for(int i=0;i<RECOVER_COUNT;i++) g.feed(t+=50,true,150);
  assert(g.risk(t)==CLEAR);
  g.floorMode=true;
  g.feed(t+=50,true,190);
  assert(g.risk(t)==CLEAR);
  g.feed(t+=50,true,999);
  assert(g.risk(t)==DROP);
  g.calibrate(t);
  g.feed(t+=50,true,20);
  assert(g.risk(t)==UNSTABLE);
  g.calibrate(t);
  g.feed(t+=50,true,130);
  g.feed(t+=50,true,143);
  assert(g.risk(t)==UNSTABLE);
  assert(!complete(0,120,1200));
  assert(complete(11<<3,120,1200));
  Guard floor;
  floor.floorMode=true;
  for (int mm : {19,20,82,90,220,221,999,1000,1001}) {
    floor.feed(t+=20,true,mm);
    assert(floor.manualRisk(t)==(mm<20 ? CLOSE : mm>1000 ? DROP : CLEAR));
    assert(floor.risk(t)==UNSET);
  }
  floor.feed(t+=20,false,82);
  assert(floor.manualRisk(t)==LOST);
  floor.feed(t+=20,true,82);
  assert(floor.manualRisk(t)==CLEAR);
  assert(floor.manualRisk(t+181)==LOST);
  floor.floorMode=false;
  assert(floor.manualRisk(t)==UNSET);
  floor.calibrate(t);
  for(int i=0;i<CAL_COUNT;++i) floor.feed(t+=50,true,145);
  floor.feed(t+=50,true,680);
  assert(floor.manualRisk(t)==DROP);
  floor.floorMode=true;
  assert(floor.manualRisk(t)==CLEAR && floor.risk(t)==DROP);
  floor.floorMode=false;
  assert(floor.manualRisk(t)==DROP);
  puts("Speech and surface policy tests passed.");
}

#pragma once
#include <stdint.h>

namespace proactive {
constexpr uint32_t MINUTE = 60000UL;

// Invalid samples break persistence, but never count as a return to normal.
// One announcement per uninterrupted episode, including rejected offers.
struct Episode {
  int candidate=-1;
  uint32_t since=0;
  bool delivered=false;
  bool observe(int state,uint32_t now) {
    if(state!=candidate) { candidate=state; since=now; }
    if(state<0 || now-since<2*MINUTE) return false;
    if(!state) delivered=false;
    return state>0 && !delivered;
  }
};

struct Stamp {
  bool used=false;
  uint32_t at=0;
  bool ready(uint32_t now,uint32_t minutes) const {return !used || now-at>=minutes*MINUTE;}
  void mark(uint32_t now){used=true; at=now;}
};

enum Topic { GREETING, TEMPERATURE, ASK, HUMIDITY };
template<unsigned Count> struct Speech {
  Stamp phrase[Count], any, temperature, question, hello;
  bool allow(unsigned id,Topic topic,uint32_t now,int hour) {
    if(id>=Count || hour<7 || hour>=22 || !any.ready(now,15) || !phrase[id].ready(now,180)) return false;
    if(topic==GREETING && !hello.ready(now,30)) return false;
    if(topic==ASK && !question.ready(now,90)) return false;
    if(topic==TEMPERATURE || topic==ASK) {
      if(!temperature.ready(now,60)) return false;
      temperature.mark(now);
    }
    if(topic==ASK) question.mark(now);
    if(topic==GREETING) hello.mark(now);
    any.mark(now);
    phrase[id].mark(now);
    return true;
  }
};
}

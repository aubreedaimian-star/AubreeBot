#pragma once
#include "node_logic.h"
#include "node_config.h"

namespace thermal {
// One filtered sample per minute, independent of any connected client.
struct Monitor {
  struct Sample { uint32_t at; float c; };
  Sample history[180]{};
  unsigned head=0, size=0, contiguous=0;
  float window[5]{}, rate=NAN;
  unsigned count=0, next=0;
  uint32_t last=0;
  enum Trend { UNKNOWN, WARMING, STABLE, COOLING } trend=UNKNOWN;

  const Sample& ago(unsigned i) const { return history[(head+179-i)%180]; }
  const char* label() const {
    static const char* names[]={"unknown","rising","stable","cooling"};
    return names[trend];
  }
  bool sample(uint32_t now,float raw,float& result) {
    if(count && now-last>=TEMP_STALE_MS) {
      count=next=contiguous=0; rate=NAN; trend=UNKNOWN;
    }
    last=now;
    window[next]=raw; next=(next+1)%5;
    if(count<5) ++count;
    if(count<3) return false;
    float a[5];
    for(unsigned i=0;i<count;i++) {
      unsigned k=i;
      while(k && a[k-1]>window[i]) { a[k]=a[k-1]; --k; }
      a[k]=window[i];
    }
    result=(a[(count-1)/2]+a[count/2])*0.5f;
    if(size && now-ago(0).at<60000) return true;
    history[head]={now,result}; head=(head+1)%180;
    if(size<180) ++size;
    if(contiguous<4) ++contiguous;
    if(contiguous<4) return true;
    rate=(result-ago(3).c)*60000.0f/(now-ago(3).at);
    bool rising=true,falling=true,flat=true;
    for(unsigned i=0;i<3;i++) {
      float d=ago(i).c-ago(i+1).c;
      rising &= d>0.049f; falling &= d< -0.049f; flat &= fabsf(d)<0.16f;
    }
    trend=rising && rate>0.09f ? WARMING : falling && rate< -0.09f ? COOLING :
          flat && fabsf(rate)<0.05f ? STABLE : UNKNOWN;
    return true;
  }
};

// No timer telemetry: never translate a thermal trend into a servo command.
inline bool needsReview(nodelogic::Verdict v, Monitor::Trend t,float drop,uint32_t age) {
  return v==nodelogic::V_CONFIRMED && age>=VERIFY_WINDOW_MS &&
         t==Monitor::COOLING && drop>=1.0f;
}
inline bool permit(unsigned mode,bool automatic,bool confirmed,bool review) {
  if (review) return confirmed && !automatic;
  if (confirmed) return false;
  return mode==0 || (mode==1 && !automatic);
}
} 

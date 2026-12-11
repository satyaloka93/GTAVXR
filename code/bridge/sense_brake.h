#pragma once
#include "../shared/sense_channel.h"
#include <algorithm>
#include <cmath>

namespace gx_sense {
inline void applyBrake(Frame& frame,bool driver,unsigned held,unsigned available,float travel,float gain){
    frame.brakePull=0;
    if(!driver || !(held&available&1u) || !(gain>0))return;
    // The Sense motor applies this slope according to physical L2 displacement.
    // Changing the trigger command during the pull can be felt as a succession of taps.
    frame.brakePull=unsigned(std::clamp(std::lround(5.25f*gain),2L,6L));
    // Fade the separate grip motor from normal road texture to silence over the
    // first half of brake travel. The opposite grip still carries the road signal.
    const float t=std::clamp((travel-.05f)/.45f,0.f,1.f);
    frame.level[0]=unsigned(std::lround(frame.level[0]*(1.f-t*t*(3.f-2.f*t))));
}
}

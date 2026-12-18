#pragma once
#include "bike_audio_band.h"
#include "../shared/sense_channel.h"

namespace gx_haptic {
// Both transports consume the same final stereo envelope, including vehicle
// grip gating and landing. Only the Sense wire format needs quantization.
template<class Actions>
bool stereo(Actions& actions,gx_sense::Client& sense,const gx_bike::BassFrame& frame,unsigned mask){
    const auto signal=frame.forGrips(mask);
    if(!sense.active)return actions.audio_rumble(signal);
    auto& msg=sense.frame;
    for(unsigned h=0;h<2;++h){
        const auto& s=signal.side[h];
        msg.level[h]=unsigned(std::lround(std::clamp(s.amplitude,0.f,1.f)*1000.f));
        msg.hz[h]=unsigned(std::lround(std::clamp(s.hz,0.f,250.f)));
        if(msg.level[h])msg.gripMask|=1u<<h;
    }
    // Clear a previous continuous XR request on takeover. Actions protects
    // shorter grip, melee and recoil cues from this stop.
    return actions.audio_rumble({});
}
}

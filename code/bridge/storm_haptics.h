#pragma once
#include "bike_audio_band.h"
#include <atomic>

namespace gx_storm {
using gx_bike::BassFrame;
// The Trainer samples the active weather, including story and natural changes.
// Expire the signal if the script tick stops or the Trainer is unloaded.
enum Weather : unsigned { Thunder=1, MuteThunder=2, RainTaps=4 };
inline std::atomic<uint64_t> weather{0};
inline void publish(uint64_t now,unsigned flags){
    weather.store(flags ? ((now+900)<<3)|(flags&7u) : 0);
}
inline unsigned current(uint64_t now){
    const auto value=weather.load();
    return now<(value>>3) ? unsigned(value&7) : 0;
}

// Track the stereo mix, never the timing or amplitude of GTA gamepad
// packets. A slowly rising floor rejects persistent background hum.
struct Rumble {
    BassFrame output{};
    float floor[2]{};
    uint64_t last=0;
    bool driving=false,active=false;

    void reset(){*this={};}
    bool sample(uint64_t now,bool vehicle,const BassFrame& low,unsigned hands,float gain){
        if(!hands || !(gain>0)){reset();return false;}
        if(last && (vehicle!=driving || now<last || now-last>125))reset();
        const float dt=last ? float(now-last) : 12.f;
        last=now;driving=vehicle;active=false;
        for(unsigned h=0;h<2;++h){
            auto& s=output.side[h];
            if(!(hands&(1u<<h))){s={};floor[h]=0;continue;}
            const auto& src=low.side[h];
            const float level=std::max(0.f,src.amplitude);
            floor[h]+=(level-floor[h])*(1.f-std::exp(-dt/(level>floor[h]?2200.f:80.f)));
            const float signal=std::max(0.f,level-floor[h]-.004f);
            const float target=.09f*gain*signal/(signal+.12f);
            s.amplitude+=(target-s.amplitude)*(1.f-std::exp(-dt/(target>s.amplitude?16.f:72.f)));
            if(signal>0){
                const float hz=std::clamp(src.hz,36.f,96.f);
                s.hz=s.hz>0 ? s.hz+(hz-s.hz)*(1.f-std::exp(-dt/40.f)) : hz;
            }
            if(s.amplitude<.0015f && target<.0015f)s={};
            active|=s.amplitude>0;
        }
        return active;
    }

    // The engine and weather share a mix. Keep upper engine harmonics and
    // quiet road texture. Blend loud low peaks into the measured roll without
    // forcing the two grips to the same level or clipping the engine to zero.
    void mixRoad(BassFrame& road) const {
        for(unsigned h=0;h<2;++h){
            auto& r=road.side[h];
            const auto& roll=output.side[h];
            if(r.hz>0 && r.hz<=98 && r.amplitude>.08f){
                const float base=.08f;
                r.amplitude=std::min(r.amplitude,base+roll.amplitude);
                if(roll.amplitude>0)r.hz=roll.hz;
            }else if(roll.amplitude>r.amplitude)r=roll;
        }
    }
};
}

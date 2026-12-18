#pragma once
#include "bike_audio_band.h"

namespace gx_bike {
// Update from the vehicle script's timestamp, not the number of XR reads.
// A stale sample, a new driver, or letting go cancels the entire effect.
struct Landing {
    int vehicle=0;
    uint64_t last=0,takeoff=0,landed=0,lockout=0;
    unsigned samples=0,held=0;
    float drop=0,strength=0;
    void clear(){*this={};}
    bool airborne() const{return takeoff!=0;}
    bool update(int id,uint64_t stamp,int air,float velocityZ,unsigned grips,uint64_t now){
        if(!id || !stamp || stamp>now+16 || now>stamp+160 || !grips || air<0 || air>1){
            clear();return false;
        }
        if(vehicle!=id || stamp<last || stamp>last+160)clear();
        vehicle=id;
        held&=grips;
        if(landed && (now>=landed+210 || !held))landed=0;
        if(last==stamp)return false;
        last=stamp;
        if(air){
            if(!takeoff){takeoff=stamp;held=grips;samples=0;drop=0;}
            landed=0;
            ++samples;
            if(std::isfinite(velocityZ))drop=std::max(drop,-velocityZ);
            return false;
        }
        if(!takeoff)return false;
        const auto flight=stamp-takeoff;
        takeoff=0;
        // Ignore one-frame road seams and suspension chatter after touchdown.
        if(samples<2 || flight<110 || !held || now<lockout)return false;
        const float severity=std::max(std::min(drop/11.f,1.f),std::min(float(flight)/1500.f,.7f));
        strength=.30f+.64f*severity;
        landed=now;lockout=now+260;
        return true;
    }
    // A short thud, a gap, then the softer suspension return. Let the road
    // fade back in behind the rebound, even on a quiet or radio-only mix.
    void apply(BassFrame& road,uint64_t now,float gain) const {
        if(airborne()){road={};return;}
        if(!landed || now<landed || now>=landed+210 || !(gain>0))return;
        float t=float(now-landed);
        const float hit=t<65 ? std::clamp((65-t)/40.f,0.f,1.f) : 0.f;
        const float bounce=std::max(0.f,1.f-std::abs(t-110.f)/40.f);
        float level=std::min(1.f,strength*gain)*(hit+.42f*bounce);
        for(unsigned h=0;h<2;++h)if(held&(1u<<h)){
            auto& s=road.side[h];
            s.amplitude*=std::clamp((t-85.f)/125.f,0.f,1.f);
            if(level>s.amplitude)s={level,hit>0 ? 86.f : 48.f};
        }
    }
};
}

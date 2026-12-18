#pragma once
#include "../shared/sense_channel.h"
#include <algorithm>
#include <atomic>
#include <cmath>

namespace gx_storm {
// Only the active Sense client asks the script to sample precipitation and
// cover. Drop stale probes and samples when the driver or script goes away.
inline std::atomic<uint64_t> rainRequestedUntil{0}, rainSample{0};
inline void reportRain(uint64_t now,float depth,int bike){
    const auto amount=depth>0 ? unsigned(std::lround(std::min(depth,1.f)*1000)) : 0u;
    rainSample.store(amount ? (now<<11)|(amount<<1)|unsigned(bike!=0) : 0);
}
inline float rainLevel(uint64_t now,bool bike){
    const auto v=rainSample.load();
    return v && bool(v&1)==bike && now<=(v>>11)+450 ? float((v>>1)&1023)*.001f : 0.f;
}

struct Rain {
    struct Tap {uint64_t next=0,end=0;unsigned power=0,hz=0;};
    Tap hands[2]{};
    uint32_t seed=0xa17e51u;
    uint32_t random(){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
    // Use the existing per-hand PCM channels. With vehicle=0 the Sense
    // adapter generates no throttle or shift trigger from the hand mask.
    bool mix(gx_sense::Frame& f,uint64_t now,float depth,unsigned mask,float gain){
        bool applied=false;
        for(unsigned h=0;h<2;++h){
            auto& tap=hands[h];
            if(depth<.025f || !(mask&(1u<<h)) || !(gain>0) ||
               (f.shotId && uint32_t(now)-f.shotTick<125 && (h==f.hand || f.support))){
                tap={};continue;
            }
            if(!tap.next || now>=tap.next){
                const auto spacing=uint64_t((125+random()%240)/(.30f+.70f*depth));
                if(tap.next){
                    tap.end=now+25;
                    tap.hz=155+random()%56;
                    // Match the original 200% at 100%, then scale past the old cap.
                    const float base=std::min(85.f,(40+random()%28)*(.65f+.35f*depth)*(200.f/150.f));
                    tap.power=unsigned(std::lround(base*std::min(2.f,gain*1.5f)));
                }
                tap.next=now+spacing;
            }
            if(now>=tap.end || !tap.power)continue;
            // On a bike layer a small transient onto the gripped road channel.
            // Never replace a stronger cue or synthesize a vehicle grip.
            if(f.vehicle && (!(f.gripMask&(1u<<h)) || f.level[h]>120))continue;
            unsigned power=now+10<tap.end ? tap.power : tap.power/3;
            if(!f.level[h])f.hz[h]=tap.hz;
            f.level[h]+=power;
            if(!f.vehicle)f.gripMask|=1u<<h;
            applied=true;
        }
        return applied;
    }
};
}

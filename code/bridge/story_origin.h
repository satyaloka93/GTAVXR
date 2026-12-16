#pragma once
#include "input.h"
#include <cmath>
#include <atomic>
#include <mutex>

namespace gx_story {
// The host owns the gameplay origin, yaw, height and avatar. Its input arbiter
// accepts a neutral both-click release as Recenter with the non-menu mapping.
// Never change a real button, stick, pose or the permanent controller profile.
class Recenter {
    unsigned phase=0;
    uint64_t since=0,last=0;
public:
    void reset(){phase=0;since=last=0;}
    bool apply(GxInput& in,bool request,uint64_t now){
        const bool idle=in.head_valid && (in.active_hands&3)==3 &&
            (in.reserved&GX_INPUT_BOTH_CLICKS) && !in.buttons;
        if(!request || !idle){reset();return false;}
        for(unsigned h=0;h<2;++h){
            if(!(std::hypot(in.stick[h][0],in.stick[h][1])<.22f) ||
               !(in.trigger[h]<.2f) || !(in.grip[h]<.55f)){reset();return false;}
        }
        if(!phase || now<last || now-last>80){reset();phase=1;since=now;}
        last=now;
        // Require a continuous quiet interval before changing the chord mapping.
        if(phase==1 && now-since<95)return false;
        if(phase==1){phase=2;since=now;}
        else if(now-since>=26){++phase;since=now;}
        in.reserved&=~uint32_t(GX_INPUT_STEAMVR);
        if(phase==3)in.buttons|=GX_LCLICK|GX_RCLICK;
        if(phase>=5){reset();return true;}
        return false;
    }
};
// Poll the last composed eye midpoint and the unmodified tracking displacement.
// A persistent error is confirmed by the game script before it sets request.
class Origin {
    std::mutex lock;
    std::atomic<uint64_t> observing{0};
    Recenter gesture;
    uint64_t frameTick=0,trackingTick=0,request=0;
    float xyz[3]{},tracked=0;
    int completed=0;
    static bool fresh(uint64_t t,uint64_t now,uint64_t limit){
        return t && now>=t && now-t<=limit;
    }
public:
    void record(const GxViews& v,uint64_t now){
        if(!fresh(observing.load(std::memory_order_relaxed),now,200))return;
        std::lock_guard<std::mutex> guard(lock);
        for(unsigned i=0;i<3;++i)xyz[i]=float(.5*(v.camera[0][12+i]+v.camera[1][12+i]));
        frameTick=now;
    }
    // 0 clears, 1 samples, 2 renews a confirmed request, 3 cancels it.
    int poll(int mode,float* out,uint64_t now){
        std::lock_guard<std::mutex> guard(lock);
        if(!mode || !out){
            observing=0;frameTick=trackingTick=request=0;completed=0;gesture.reset();return 0;
        }
        observing=now;
        if(!fresh(frameTick,now,60) || !fresh(trackingTick,now,80)){
            request=0;gesture.reset();return 0;
        }
        for(unsigned i=0;i<3;++i)out[i]=xyz[i];
        out[3]=tracked;out[4]=float(now-frameTick);
        const int result=completed ? 2 : 1;
        completed=0;
        if(mode==2 && result==1)request=now;
        if(mode==3 || result==2){request=0;gesture.reset();}
        return result;
    }
    bool input(GxInput& in,bool live,uint64_t now){
        if(!observing.load(std::memory_order_relaxed))return false;
        std::lock_guard<std::mutex> guard(lock);
        if(!live || !in.head_valid || !fresh(observing.load(),now,200)){
            gesture.reset();request=trackingTick=0;return false;
        }
        tracked=float(std::hypot(in.head.x-in.reference.x,in.head.z-in.reference.z));
        trackingTick=now;
        if(gesture.apply(in,fresh(request,now,125) && fresh(frameTick,now,60),now)){
            request=0;completed=1;return true;
        }
        return false;
    }
};
}

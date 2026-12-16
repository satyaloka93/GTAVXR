#pragma once
#include "mg_reload_parts.h"

namespace gx_gesture {
// Off-hand controller adapter for the two matching GTA animation atlas rows.
// The game owns capture, animation, highlighting and all gameplay events.
struct Bolt {
    using Point=gx_mg::Point;
    uint64_t token=0;
    Point origin{};
    double peakZ=0;
    bool ready=false, startedUp=false, startedBack=false, returning=false, closed=false;
    static Point pad(bool up,bool back,double stroke){
        // Mesh centroid of the outside of Gun_Cock1, in Gun_Main_Bone space.
        // Its parent Gun_Cock2 carries the longitudinal animation.
        return { .0303-(back?stroke:0.),up?-.044:-.049,up?.074:.0165 };
    }
    void update(Point hand,bool held,bool up,bool back,bool reserved,gx_pistol::Input& in){
        if(token!=in.weapon){*this={};token=in.weapon;}
        if(!in.freeTracked || reserved || !std::isfinite(hand.x) ||
           !std::isfinite(hand.y) || !std::isfinite(hand.z)){
            in.nearSlide=false;
            if(!held)ready=false;
            return;
        }
        const Point handle=pad(up,back,in.stroke);
        in.nearSlide=in.nearSlide || (!in.atTorso && !in.canCatch &&
            gx_mg::distance2(hand,handle)<=gx_mg::square(.095));
        if(!held){
            ready=in.nearSlide;
            origin=hand;
            peakZ=hand.z;
            startedUp=up;
            startedBack=back;
            returning=up;closed=false;
            return;
        }
        if(!ready || !in.freeOwned)return;
        // Keep a signed, local displacement. A fresh grab at the far end
        // starts there, so its return has to produce a negative delta.
        const double base=startedBack?in.stroke:0.;
        // The host keeps the original lift base through the release edge.
        // Once down, a relaxed wrist must not reopen the part before release.
        if(closed){
            in.pull=-base;in.lift01=startedUp?-1.:0.;
            return;
        }
        double progress=std::clamp((base+origin.x-hand.x)/in.stroke,0.,1.);
        returning|=back;
        if(progress>=.82)progress=1.;
        else if(returning && progress<=.27)progress=0.;
        in.pull=progress*in.stroke-base;
        // Preserve the native angular gesture. Also accept the vertical arc
        // of the tracked palm, which can be offset from the visual pivot.
        const double liftBase=startedUp?1.:0.;
        double lift=std::clamp(liftBase+in.lift01,0.,1.);
        peakZ=std::max(peakZ,hand.z);
        if(!startedUp)lift=std::max(lift,std::clamp((hand.z-origin.z)/.050,0.,1.));
        if(up && progress<.10){
            const double drop=peakZ-hand.z;
            if(lift<=.30 || drop>=.036 || (!startedUp && returning && drop>=.025 && hand.z<=origin.z+.014))
                lift=0.;
            if(!back && lift==0.)closed=true;
        }
        in.lift01=lift-liftBase;
    }
};
}

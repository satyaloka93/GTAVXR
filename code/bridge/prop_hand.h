#pragma once
#include "weapon_support_105.h"
#include <algorithm>
#include <cmath>
#include <sstream>

// Visual steadiness and diagnostics for an existing native world-object hold.
// No grip latch, action, trajectory, or replacement for a missing tracked pose.
namespace gx_prop {
struct Owner {
    uint64_t id=0;
    unsigned epoch=0,revision=0;
};
inline Owner held(const gx_support105::Snapshot& s,uint64_t sequence,unsigned h){
    if(h>1 || sequence<s.sequence || sequence-s.sequence>2)return {};
    const auto& c=s.hands[h];
    if(s.owners[h]!=gx_hand_context::PHYSICS || c.action!=gx_hand_context::RELEASE ||
       c.input!=gx_hand_context::HAND_GRIP_RELEASE || s.tokens[h]!=c.targetId ||
       !gx_hand_context::ready(c,h,s.owners[h],s.sequence,s.epoch,s.generation,s.mask))return {};
    return {c.targetId,c.identityEpoch,c.targetRevision};
}
struct Track {
    Owner owner{};
    GxPose anchor{},shown{};
    int64_t last=0,first=0;
    unsigned count=0,gaps=0;
    bool moving=false,translated=false;
    struct Point { int ms,x,y,z; };
    Point points[40]{};
    unsigned head=0;
    void gap(){if(last){++gaps;last=0;moving=false;}}
    void sample(const GxPose& p,int64_t stamp,GxPose& visual){
        if(!owner.id || stamp<=0){gap();return;}
        if(stamp==last){visual=shown;return;}
        if(stamp<last || (last && stamp-last>45000000))gap();
        const double d=std::hypot(p.x-shown.x,p.y-shown.y,p.z-shown.z);
        if(last && d>.20)gap();
        if(!last){
            first=stamp;anchor=p;shown=p;count=head=0;
        }else{
            // Ignore pure wrist rotation in the translation detector. Ease tiny
            // positional jitter only. All rotations and larger motions pass through.
            const double dt=(stamp-last)*1e-9;
            double travel=std::hypot(p.x-anchor.x,p.y-anchor.y,p.z-anchor.z);
            if(travel>.045)translated=true;
            moving=d>=(moving?.0015:.0035) || d/dt>(moving?.12:.27);
            visual=p;
            if(!moving){
                const double weight=1-std::exp(-dt/.015);
                visual.x=shown.x+weight*(p.x-shown.x);
                visual.y=shown.y+weight*(p.y-shown.y);
                visual.z=shown.z+weight*(p.z-shown.z);
            }
            shown=visual;
        }
        last=stamp;
        const int ms=int((stamp-first)/1000000);
        if(!count || ms-points[(head+39)%40].ms>=20){
            points[head]={ms,int(std::lround((p.x-anchor.x)*1000)),int(std::lround((p.y-anchor.y)*1000)),
                             int(std::lround((p.z-anchor.z)*1000))};
            head=(head+1)%40;
            count=std::min(40u,count+1);
        }
    }
    std::string trace(unsigned h,bool quest) const {
        std::ostringstream msg;
        msg<<"PROP_HAND controller="<<(quest?"quest":"sense")<<" hand="<<h<<" gaps="<<gaps
           <<" translated="<<translated<<" path_ms_mm=";
        for(unsigned i=0;i<count;++i){
            const auto& p=points[(head+40-count+i)%40];
            if(i)msg<<' ';
            msg<<p.ms<<','<<p.x<<','<<p.y<<','<<p.z;
        }
        return msg.str();
    }
};
struct Hands {
    Track hand[2]{};
    unsigned receipts=0;
    uint64_t tick=0;
    template<class Log>
    void observe(const gx_support105::Snapshot* source,const GxInput& in,unsigned grips,bool quest,uint64_t now,Log&& log){
        unsigned mask=in.active_hands&grips&3;
        for(unsigned h=0;h<2;++h)if(!(in.grip[h]>.2f))mask&=~(1u<<h);
        if(!mask && !hand[0].owner.id && !hand[1].owner.id)return;
        gx_support105::Snapshot s{};SIZE_T bytes=0;
        if(!source || !mask || !ReadProcessMemory(GetCurrentProcess(),source,&s,sizeof(s),&bytes) || bytes!=sizeof(s))mask=0;
        tick=now;
        for(unsigned h=0;h<2;++h){
            const Owner next=(mask&(1u<<h)) ? held(s,in.sequence,h) : Owner{};
            auto& t=hand[h];
            if(t.owner.id==next.id && t.owner.epoch==next.epoch && t.owner.revision==next.revision)continue;
            if(t.count>=3 && receipts<12){log(t.trace(h,quest));++receipts;}
            t={};t.owner=next;
        }
    }
    void apply(unsigned valid,int64_t stamp,uint64_t now,GxPose* visual){
        for(unsigned h=0;h<2;++h){
            auto& t=hand[h];
            if(!t.owner.id)continue;
            if(now<tick || now-tick>60){t={};continue;}
            if(!(valid&(1u<<h))){t.gap();continue;}
            const GxPose p=visual[h];
            t.sample(p,stamp,visual[h]);
        }
    }
};
}

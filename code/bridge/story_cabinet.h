#pragma once
#include "bridge.h"
#include "frame.h"
#include <atomic>
#include <mutex>

namespace gx_story {
// During a stationary scripted task GTA can keep the actor still while room transport
// keeps integrating movement. Place the tracking origin at the moving actor
// and retain actual head travel. Use the same base for stereo and both hands.
class SceneAnchor {
    struct XY {
        double x=0,y=0;
        XY operator+(XY b)const{return {x+b.x,y+b.y};}
        XY operator-(XY b)const{return {x-b.x,y-b.y};}
        XY operator*(double k)const{return {x*k,y*k};}
        double norm()const{return std::hypot(x,y);}
    };
    std::atomic<bool> enabled{false};
    std::mutex lock;
    uint64_t tick=0,frame=0,stamp=0,settle=0;
    bool scene=false,following=false,adjusted=false;
    XY actor,base,initialHead,follow,previousEye;
    float raw=0,shown=0,offset=0,peakMs=0;
    void clear(){
        tick=frame=stamp=settle=0;
        scene=following=adjusted=false;
        raw=shown=offset=peakMs=0;
        enabled=false;
    }
public:
    // The old entry point is restricted to the showroom even for older companions.
    int publish(int mode,float x,float y,float* out,uint64_t now){
        if(x< -631 || x> -615 || y< -242 || y> -224)mode=0;
        return publishScene(mode,x,y,out,now);
    }
    // 1 observes approach/handback, 2 follows a confirmed stationary clip.
    // Return the last raw and presented distances, translation and peak frame interval.
    int publishScene(int mode,float x,float y,float* out,uint64_t now){
        std::lock_guard<std::mutex> guard(lock);
        if((mode!=1 && mode!=2) || !std::isfinite(x) || !std::isfinite(y) ||
           std::abs(x)>10000 || std::abs(y)>10000){clear();return 0;}
        XY p{x,y};
        if(now<tick || now-tick>150 || (p-actor).norm()>1.5)clear();
        if(out){
            out[0]=raw;out[1]=shown;out[2]=offset;out[3]=peakMs;
            if(mode==2 && !scene)peakMs=0;
        }
        actor=p;scene=mode==2;tick=now;enabled=true;
        return adjusted ? 2 : 1;
    }
    void apply(const GxFrame& f,const GxPose& ref,double* camera,uint64_t now){
        if(!enabled.load(std::memory_order_relaxed))return;
        std::lock_guard<std::mutex> guard(lock);
        if(!tick || now<tick || now-tick>150){clear();return;}
        if(!f.renderable || !f.id)return;
        if(frame==f.id){
            if(adjusted){camera[12]=base.x;camera[13]=base.y;}
            return;
        }
        const XY head{(f.eyes[0].x+f.eyes[1].x)*.5,(f.eyes[0].z+f.eyes[1].z)*.5};
        if(!std::isfinite(head.norm())){clear();return;}
        eye036::Matrix vi{};
        std::copy_n(camera,16,vi.begin());
        auto xr=reference084::xr_reference({ref.x,ref.y,ref.z,ref.qx,ref.qy,ref.qz,ref.qw});
        auto map=eye036::mul(eye036::inverse(xr),reference084::level(vi,{0,0,1}));
        auto world=[&](XY h){return XY{h.x*map[0]+h.y*map[8],h.x*map[1]+h.y*map[9]};};
        const XY physical=world(head-XY{ref.x,ref.z});
        const XY eye=XY{camera[12],camera[13]}+physical;
        const bool recent=stamp && now>=stamp && now-stamp<=150;
        const double dt=recent ? double(now-stamp) : 0;
        if(dt>peakMs)peakMs=float(dt);
        stamp=now;frame=f.id;
        raw=shown=float((eye-actor).norm());offset=0;adjusted=false;
        if(scene && !following){
            initialHead=head;
            follow=recent && (previousEye-actor).norm()<.85 ? previousEye : actor;
            following=true;
        }
        previousEye=eye;
        if(!following)return;
        const XY lean=world(head-initialHead);
        if(!std::isfinite(raw) || lean.norm()>1.5){clear();return;}
        // Ease GTA's initial snap over a few frames. Do not smooth HMD motion
        // or integrate an offset from one corrected frame into the next.
        follow=scene ? follow+(actor-follow)*(1-std::exp(-std::min(25.,dt)/75.)) : actor;
        XY target=follow+lean;
        const double error=(target-eye).norm();
        // Once the host has caught up to the actor, hand back even if the
        // user took a physical step since entering the synchronized task.
        if(scene || (error>.18 && raw>.14f))settle=0;
        else {
            if(!settle)settle=now;
            if(now-settle>=150){following=false;settle=0;return;}
            target=target+(eye-target)*(double(now-settle)/150.);
        }
        base=target-physical;
        camera[12]=base.x;camera[13]=base.y;adjusted=true;
        shown=float((target-actor).norm());offset=float((target-eye).norm());
        previousEye=target;
    }
};
using Cabinet=SceneAnchor;
}

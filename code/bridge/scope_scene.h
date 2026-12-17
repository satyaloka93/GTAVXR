#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <mutex>

namespace gx_scope_scene {
struct Axis { double x=0,y=0,z=0; };
inline double dot(Axis a,Axis b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline bool normalize(Axis& a){
    double length=std::sqrt(dot(a,a));
    if(!std::isfinite(length) || length<.000001)return false;
    a={a.x/length,a.y/length,a.z/length};return true;
}
// Rotate the two controller frames together about the rear grip. A camera-only
// correction would move the reticle away from the game's actual solved direction.
struct Turn {
    Axis v{};
    double w=1;
    static Axis cross(Axis a,Axis b){
        return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
    }
    static Turn between(Axis a,Axis b){
        const double d=dot(a,b);
        if(d<-.99)return {};
        const double r=std::sqrt(2*(1+d));
        Axis c=cross(a,b);
        return {{c.x/r,c.y/r,c.z/r},r*.5};
    }
    Axis apply(Axis a)const{
        const Axis t=cross(v,a),u=cross(v,t);
        return {a.x+2*(w*t.x+u.x),a.y+2*(w*t.y+u.y),a.z+2*(w*t.z+u.z)};
    }
};
class State {
    struct Sight {unsigned weapon{};Axis axis{};uint64_t time{};};
    std::mutex mutex;
    // A world update can stall as the scope swapchain first opens. Only
    // reuse the last visible sample for the same object type and world pass.
    static constexpr uint64_t entryLifetimeMs=160;
    Sight pending{},visible{};
    uint64_t token{},last{};
    unsigned current{};
    Axis filtered{},velocity{},displayAxis{};
    double extra=0.;
    bool scoped=false;
    double strength=0;
    uint64_t acquired=0;
    Axis entry{};
    Turn correction{};
    bool adjusted=false,applied=false;
    uint64_t lastPose=0;
    int rear=-1;
    void release(){
        velocity={};acquired=lastPose=0;rear=-1;adjusted=applied=false;correction={};
    }
    void clear(){
        release();pending={};visible={};last=token=0;current=0;scoped=false;entryDegrees=-1.;
    }
public:
    std::atomic<double> entryDegrees{-1.};
    void sample(unsigned weapon,double x,double y,double z,uint64_t time){
        Axis a{x,y,z};
        std::lock_guard<std::mutex> lock(mutex);
        pending=weapon && normalize(a) ? Sight{weapon,a,time} : Sight{};
    }
    void present(bool world,bool panel,uint64_t time,double zoom,double extraAtZoom=0.){
        std::lock_guard<std::mutex> lock(mutex);
        if(!world && !panel){clear();return;}
        if(world){
            release();
            visible=time-pending.time<=entryLifetimeMs ? pending : Sight{};
            last=token=0;current=0;entryDegrees=-1.;
        }
        scoped=panel;
        strength=std::clamp(zoom,0.,1.);
        extra=std::clamp(extraAtZoom,0.,1.);
    }
    Axis direction(unsigned weapon,uint64_t object,Axis raw,uint64_t time){
        if(!normalize(raw))return raw;
        std::lock_guard<std::mutex> lock(mutex);
        // The alignment belongs to this continuous panel and object, not
        // to a frame interval. Reset filter history independently on stalls.
        const bool start=!last || weapon!=current || object!=token || (!adjusted && time-last>100);
        const uint64_t elapsed=time-last;
        current=weapon;token=object;last=time;
        if(start){
            release();
            filtered=raw;
            if(!scoped && weapon && weapon==visible.weapon && time-visible.time<=entryLifetimeMs){
                double cosine=std::clamp(dot(visible.axis,raw),-1.,1.);
                entryDegrees=std::acos(cosine)*57.295779513;
                if(cosine>.78){
                    acquired=time;
                    filtered=entry=visible.axis;
                }
            }
        }else if(adjusted){
            if(!applied){displayAxis=entry;return entry;}
            // Game-world hand positions are quantized. A gain that snaps to
            // 1 at small angular errors turns those steps into image jumps.
            // Track the trend through steady pans and damp only the residual.
            const double zoom=std::clamp((strength-.60)/.40,0.,1.);
            Axis prediction{filtered.x+velocity.x,filtered.y+velocity.y,filtered.z+velocity.z};
            const Axis residual{raw.x-prediction.x,raw.y-prediction.y,raw.z-prediction.z};
            const double error=std::sqrt(dot(residual,residual));
            const double fast=std::clamp((error-.009)/.019,0.,1.);
            const double gain=1.-(.66+.13*zoom)*(1.-fast);
            const double rate=.045-.023*zoom;
            if(elapsed>300 || fast>=1.){
                velocity={};filtered=raw;
            }else{
                const double keep=(1.-fast)*.98;
                velocity={keep*(velocity.x+rate*residual.x),
                          keep*(velocity.y+rate*residual.y),
                          keep*(velocity.z+rate*residual.z)};
                filtered={prediction.x+gain*residual.x,prediction.y+gain*residual.y,
                          prediction.z+gain*residual.z};
                normalize(filtered);
            }
        }else if(acquired && time-acquired<80 && scoped && lastPose && time-lastPose<45){
            if(dot(raw,entry)>.70){
                correction=Turn::between(raw,entry);
                adjusted=true;
            }
            filtered=entry;
        }else{
            const double angle=std::acos(std::clamp(dot(filtered,raw),-1.,1.));
            // Pass deliberate pans directly. Limit reticle lag on smaller adjustments.
            if(angle>.012)filtered=raw;
            else{
                double gain=1.-std::exp(-double(elapsed)/(40.+55.*strength));
                if(angle>.00175)gain=std::max(gain,1.-.00175/angle);
                filtered={filtered.x+gain*(raw.x-filtered.x),filtered.y+gain*(raw.y-filtered.y),
                          filtered.z+gain*(raw.z-filtered.z)};
                normalize(filtered);
            }
        }
        // Smooth quantization introduced by the game after the controller solve.
        // Bound additional reticle displacement to 0.046 degrees at maximum.
        if(start || !scoped || !extra || elapsed>100 || dot(displayAxis,filtered)<.9998){
            displayAxis=filtered;
        }else{
            const Axis gap{displayAxis.x-filtered.x,displayAxis.y-filtered.y,displayAxis.z-filtered.z};
            const double distance=std::sqrt(dot(gap,gap));
            const double keep=std::min(std::exp(-double(elapsed)/(70.*extra)),.0008*extra/std::max(distance,1.e-12));
            displayAxis={filtered.x+keep*gap.x,filtered.y+keep*gap.y,filtered.z+keep*gap.z};
            normalize(displayAxis);
        }
        return displayAxis;
    }
    bool aligned(){
        std::lock_guard<std::mutex> lock(mutex);
        return scoped && adjusted;
    }
    void align(double (&world)[2][16],unsigned mask,uint64_t time){
        std::lock_guard<std::mutex> lock(mutex);
        if((mask&3)!=3){release();return;}
        lastPose=time;
        if(!scoped || !adjusted)return;
        applied=true;
        if(rear<0){
            Axis span{world[0][12]-world[1][12],world[0][13]-world[1][13],world[0][14]-world[1][14]};
            rear=dot(span,entry)>0?1:0;
        }
        const auto* pivot=world[rear]+12;
        const Axis origin{pivot[0],pivot[1],pivot[2]};
        for(auto& m:world){
            for(unsigned row:{0,4,8,12}){
                Axis a{m[row],m[row+1],m[row+2]};
                if(row==12)a={a.x-origin.x,a.y-origin.y,a.z-origin.z};
                a=correction.apply(a);
                if(row==12)a={a.x+origin.x,a.y+origin.y,a.z+origin.z};
                m[row]=a.x;m[row+1]=a.y;m[row+2]=a.z;
            }
        }
    }
    void reset(){std::lock_guard<std::mutex> lock(mutex);clear();}
};
inline State scene;
}

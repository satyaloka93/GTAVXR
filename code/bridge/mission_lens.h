#pragma once
#include "theatre.h"
#include <atomic>
#include <mutex>

namespace gx_camera {
// The ordinary headset view levels the camera and replaces the game lens.
// A video view instead films the scripted camera on the existing theatre screen.
struct Lens {
    eye036::Matrix vi{};
    double fov=0;
    uint32_t placement=0;
    GxTheatre request(double nearZ,double farZ) const {
        return {sizeof(GxTheatre),1,placement,0,fov,16./9.,nearZ,farZ};
    }
};
class VideoLens {
    std::atomic<bool> enabled{false};
    std::mutex mutex;
    Lens lens;
    uint64_t tick=0;
    uint32_t serial=0;
    bool fresh(uint64_t now) const {return tick && now>=tick && now-tick<=150;}
public:
    bool wanted()const {return enabled.load(std::memory_order_relaxed);}
    // xyz in metres, GTA rotation order 2 in degrees, vertical field in degrees.
    bool publish(const float* v,uint64_t now){
        std::lock_guard<std::mutex> guard(mutex);
        bool ok=v && now;
        for(int i=0;ok && i<7;++i)ok=std::isfinite(v[i]);
        if(!ok || v[6]<1 || v[6]>130){
            tick=0;enabled=false;return false;
        }
        if(!fresh(now))lens.placement=0x80000000u | ++serial;
        lens.vi=shared086::native_vi({v[3],v[4],v[5]},{v[0],v[1],v[2]});
        lens.fov=v[6];tick=now;enabled=true;
        return true;
    }
    bool read(uint64_t now,Lens& out){
        if(!wanted())return false;
        std::lock_guard<std::mutex> guard(mutex);
        if(!fresh(now)){if(now>=tick)enabled=false;return false;}
        out=lens;return true;
    }
};
}

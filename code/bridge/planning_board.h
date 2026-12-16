#pragma once
#include "bridge.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <iterator>

namespace gx_board {
// Board origins and headings from standard_global_init. Width and height are
// the pin coordinate extents in heist_ctrl_*, not the movie canvas scale.
struct Board { const char* name; double x,y,z,yaw,w,h; };
constexpr Board sites[]={
    {"factory",705.301,-963.586,30.562,45,2.10,1.47}, // Jewel and Bureau
    {"docks",-1156.341,-1525.126,11.275,215,1.41,.93},
    {"paleto",1399.308,3602.098,39.472,200.13,2.03,1.30},
    {"finale",99.083,-1290.025,29.829,300,3.45,1.34}
};
struct Plane {
    float clip[2][4][4]{};
    float depthAB[4]{},crop[4]{},jitter[4]{},options[4]{};
};
static_assert(sizeof(Plane)==192);
struct Frame {
    uint64_t id{},generation{};
    unsigned site{};
    bool closeView{};
    Plane plane{};
    float low[2]{1,1},high[2]{};
};
inline bool project(Frame& out,const GxViews& views,unsigned site) noexcept {
    if(site>=std::size(sites))return false;
    const auto& b=sites[site];
    const double a=b.yaw*3.141592653589793/180.,c=std::cos(a),s=std::sin(a);
    out={};out.site=site;out.closeView=true;
    for(unsigned e=0;e<2;++e){
        const auto* m=views.camera[e];
        const auto* p=views.projection[e];
        const double x=b.x-m[12],y=b.y-m[13],z=b.z-m[14],dist=y*c-x*s;
        if(!(dist>.25 && x*x+y*y+z*z<64 && p[0]>0 && p[5]>0 && p[14]>0))return false;
        out.closeView &= dist<3.4 && std::abs(x*c+y*s)<1.3 && std::abs(z)<1.1 &&
                         m[8]*s-m[9]*c>.78;
        out.plane.depthAB[e*2]=float(p[10]);out.plane.depthAB[e*2+1]=float(p[14]);
        float lo[2]{1,1},hi[2]{};
        for(unsigned i=0;i<4;++i){
            const double dx=x+((i&1)?.5:-.5)*b.w*c,dy=y+((i&1)?.5:-.5)*b.w*s;
            const double dz=z+((i&2)?-.5:.5)*b.h;
            // The eye camera is a rigid inverse view, with -Z pointing forward.
            const double u=dx*m[0]+dy*m[1]+dz*m[2],v=dx*m[4]+dy*m[5]+dz*m[6],
                         w=-(dx*m[8]+dy*m[9]+dz*m[10]);
            if(!(w>.05 && w<12))return false;
            auto& clip=out.plane.clip[e][i];
            clip[0]=float(u*p[0]-w*p[8]);clip[1]=float(v*p[5]-w*p[9]);
            clip[2]=float(p[14]-w*p[10]);clip[3]=float(w);
            for(float value:clip)if(!std::isfinite(value))return false;
            const float uv[2]={.5f+.5f*clip[0]/clip[3],.5f-.5f*clip[1]/clip[3]};
            for(int k=0;k<2;++k){lo[k]=std::min(lo[k],uv[k]);hi[k]=std::max(hi[k],uv[k]);}
        }
        for(int k=0;k<2;++k){
            if(hi[k]-lo[k]<.001f)return false;
            if(!e){out.low[k]=lo[k];out.high[k]=hi[k];}
        }
    }
    return true;
}
// compose has no bridge handle and can be on a different thread from capture.
struct Tracker {
    std::atomic<uint64_t> sample{};
    std::mutex mutex;
    Frame frame{};
    void report(unsigned mask,uint64_t now) noexcept {
        sample.store((mask&15)?(now<<4)|(mask&15):0);
    }
    unsigned active(uint64_t now)const noexcept {
        const auto v=sample.load();
        return now-(v>>4)<750 ? unsigned(v&15) : 0;
    }
    void record(const GxFrame& f,const GxViews& v,uint64_t now){
        unsigned mask=active(now);
        if(!mask)return;
        Frame next;
        for(unsigned i=0;i<std::size(sites);++i){
            if((mask&(1u<<i)) && project(next,v,i)){
                next.id=f.id;next.generation=f.generation;break;
            }
        }
        std::lock_guard<std::mutex> guard(mutex);
        frame=next;
    }
    bool read(uint64_t id,uint64_t gen,uint64_t now,Frame& result){
        const unsigned mask=active(now);
        if(!mask)return false;
        std::lock_guard<std::mutex> guard(mutex);
        if(!id || frame.id!=id || frame.generation!=gen || !(mask&(1u<<frame.site)))return false;
        result=frame;return true;
    }
};
inline Tracker tracker;
}

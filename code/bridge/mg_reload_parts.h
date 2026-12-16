#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "../vr/core/weapons/reload_pistol_parts.h"

namespace gx_mg {
struct Point { double x,y,z; };
struct Parts {
    uint32_t hash;
    Point handle,hinge;
    double opening,stroke;
};
// Positions are in Gun_Main_Bone space. The Mk II charging pad is skinned to
// Gun_Root; using the Gun_Cock1 bone origin misses the pad on this model.
inline constexpr Parts parts[] = {
    {0x9d07f764,{.080,.031,.038},{.1994,-.0039,.0790},1.916,.100},
    {0x7fd62962,{.149,-.037,.047},{.1592,0,.0786},1.798,.100},
    {0xdbbd7280,{.149,-.037,.047},{.1592,0,.0786},1.798,.100},
    {0x61012683,{.086,0,.045},{},0,.0733}
};
inline double square(double d){return d*d;}
inline double distance2(Point a,Point b){return square(a.x-b.x)+square(a.y-b.y)+square(a.z-b.z);}
struct Capture {
    uint64_t token=0;
    double startX=0,startAngle=0,startCover=0;
    bool openDetent=false;
    void update(const Parts& p, Point h, bool coverBone, bool holdingCover,
                bool holdingSlide, double cover, double slideBack, gx_pistol::Input& in) {
        if(token!=in.weapon){*this={}; token=in.weapon;}
        const bool hasCover=in.coverPresent && p.opening>0;
        in.coverPresent=hasCover;
        if(!in.freeTracked || !(std::isfinite(h.x)&&std::isfinite(h.y)&&std::isfinite(h.z))){
            in.nearCover=in.nearSlide=false;
            return;
        }
        const auto handle=Point{p.handle.x-slideBack,p.handle.y,p.handle.z};
        const double handleD=distance2(h,handle);
        const double theta=cover*p.opening;
        const double c=std::cos(theta),s=std::sin(theta);
        // The usable portion of the feed lid is aft of the fixed hinge.
        const double depth=std::clamp((p.hinge.x-h.x)*c+(h.z-p.hinge.z)*s,.055,.215);
        const auto lid=Point{p.hinge.x-depth*c,p.hinge.y,p.hinge.z+depth*s};
        const double lidD=distance2(h,lid);
        const bool combat=p.hash==0x7fd62962 || p.hash==0xdbbd7280;
        const bool lidNear=hasCover && coverBone && lidD<=square(combat ? .115 : .065);
        const bool handleNear=handleD<=square(combat ? .115 : .075);
        // A tracked palm is offset from its fingertips. Where the two volumes
        // overlap, match the highlighted step (empty box: lid; seated box: bolt).
        const bool wantLid=combat && (in.clip<=0 || cover>.05);
        in.nearSlide=(handleNear || (!hasCover && in.nearSlide)) &&
                     (!lidNear || (!wantLid && (combat || handleD<=lidD)));
        in.nearCover=lidNear && !in.nearSlide;
        if(!holdingSlide)startX=h.x;
        else in.pull=std::max(0.,startX-h.x);
        const double angle=std::atan2(h.z-p.hinge.z,p.hinge.x-h.x);
        if(!holdingCover){startAngle=angle;startCover=cover;openDetent=false;}
        else if(hasCover){
            const double travel=std::clamp(startCover+std::remainder(angle-startAngle,6.28318530718)/p.opening,0.,1.);
            // A completed lift stays open while the hand withdraws. A fresh
            // grab on the open lid starts a normal closing stroke.
            if(startCover<.5 && travel>=.90)openDetent=true;
            in.cover01=openDetent ? 1. : travel;
        }
    }
};
}

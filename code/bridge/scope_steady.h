#pragma once
#include "wrist_calibration.h"
#include <algorithm>
#include <cmath>

namespace gx_scope_steady {
using gx_wrist::Quaternion;
inline Quaternion rotation(const GxPose& p){return {p.qx,p.qy,p.qz,p.qw};}

inline Quaternion inverse(Quaternion q){return {-q.x,-q.y,-q.z,q.w};}
inline Quaternion unit(Quaternion q){
    const double length=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);
    return length>1e-9 ? Quaternion(q.x/length,q.y/length,q.z/length,q.w/length) : Quaternion();
}
inline Quaternion toward(Quaternion a,Quaternion b,double fraction){
    double dot=a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w;
    if(dot<0){b={-b.x,-b.y,-b.z,-b.w};dot=-dot;}
    double wa=1-fraction,wb=fraction;
    if(dot<.9995){
        const double theta=std::acos(std::clamp(dot,0.,1.));
        wa=std::sin(wa*theta)/std::sin(theta);wb=std::sin(wb*theta)/std::sin(theta);
    }
    return unit({wa*a.x+wb*b.x,wa*a.y+wb*b.y,wa*a.z+wb*b.z,wa*a.w+wb*b.w});
}
inline double angle(Quaternion delta){return 2*std::acos(std::clamp(std::abs(delta.w),0.,1.));}
// Scale angular travel. An exponential filter alone returns to full travel during a hold.
inline Quaternion scopedTurn(Quaternion previous,Quaternion current,Quaternion sight,double zoom){
    Quaternion delta=unit(gx_wrist::multiply(current,inverse(previous)));
    if(angle(delta)>.21)return current;
    Quaternion adjusted=unit(gx_wrist::multiply(toward({},delta,1-.58*zoom),sight));
    const double error=angle(unit(gx_wrist::multiply(current,inverse(adjusted))));
    return error>.21 ? toward(current,adjusted,.21/error) : adjusted;
}
struct SupportLine {
    int hand=-1;
    Quaternion direction{},physical{},sight{};
    void apply(int support,GxPose& primary,GxPose& fore,double zoom){
        Quaternion v(fore.x-primary.x,fore.y-primary.y,fore.z-primary.z,0);
        const double length=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);
        if(length<.10){hand=-1;return;}
        v={v.x/length,v.y/length,v.z/length,0};
        const double dot=direction.x*v.x+direction.y*v.y+direction.z*v.z;
        if(hand!=support || dot<-.99){hand=support;direction=v;physical=sight={};return;}
        Quaternion change=unit({direction.y*v.z-direction.z*v.y,direction.z*v.x-direction.x*v.z,
                                direction.x*v.y-direction.y*v.x,1+dot});
        Quaternion next=unit(gx_wrist::multiply(change,physical));
        sight=scopedTurn(physical,next,sight,zoom);
        physical=next;direction=v;
        Quaternion correction=gx_wrist::multiply(sight,inverse(physical));
        v=gx_wrist::multiply(gx_wrist::multiply(correction,v),inverse(correction));
        fore.x=primary.x+length*v.x;fore.y=primary.y+length*v.y;fore.z=primary.z+length*v.z;
    }
};

struct Hand {
    GxPose raw{},steady{};
    Quaternion filtered{};
    int64_t time=0;
    void sample(const GxPose& input,int64_t t,double zoom){
        if(time==t && t>0)return;
        const double dt=double(t-time)*1e-9;
        if(!time || dt<=0 || dt>.10){
            raw=steady=input;filtered=rotation(input);time=t;return;
        }
        raw=input;time=t;
        const Quaternion current=unit(rotation(raw));
        const double change=angle(unit(gx_wrist::multiply(current,inverse(filtered))));
        const double dx=raw.x-steady.x,dy=raw.y-steady.y,dz=raw.z-steady.z;
        const double rest=1-std::exp(-dt*(32.-20.*zoom));
        const auto gain=[rest](double ratio){
            double x=std::clamp(ratio,0.,1.);
            return rest+(1-rest)*x*x*(3-2*x);
        };
        const double b=gain((std::sqrt(dx*dx+dy*dy+dz*dz)-.003)/.037);
        steady.x+=b*dx;steady.y+=b*dy;steady.z+=b*dz;
        const Quaternion next=toward(filtered,current,gain((change-.006)/.064));
        const Quaternion result=scopedTurn(filtered,next,rotation(steady),zoom);
        filtered=next;
        steady.qx=result.x;steady.qy=result.y;steady.qz=result.z;steady.qw=result.w;
    }
    GxPose aim(const GxPose& p) const {
        // Apply the grip's rigid correction to the runtime's separate aim space.
        // This preserves the device-specific aim-to-grip offset and angle.
        Quaternion delta=gx_wrist::multiply(rotation(steady),{-raw.qx,-raw.qy,-raw.qz,raw.qw});
        Quaternion q=gx_wrist::multiply(delta,rotation(p));
        Quaternion offset=gx_wrist::multiply(gx_wrist::multiply(delta,{p.x-raw.x,p.y-raw.y,p.z-raw.z,0}),
                                               {-delta.x,-delta.y,-delta.z,delta.w});
        return {steady.x+offset.x,steady.y+offset.y,steady.z+offset.z,q.x,q.y,q.z,q.w};
    }
};

inline double fovStrength(double degrees){
    // Native FOV in degrees. 32 degrees is a wide scope, 4 degrees is a tight one.
    return std::clamp(std::log(32./std::max(1.,degrees))/std::log(8.),0.,1.);
}
}

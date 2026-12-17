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
inline Quaternion scopedTurn(Quaternion current,Quaternion entry,double zoom){
    // Compute from the rifle's entry orientation, so returning to the original
    // sight line returns the camera there after any sequence of pans.
    Quaternion adjusted=toward(entry,current,1-.58*zoom);
    const double error=angle(unit(gx_wrist::multiply(current,inverse(adjusted))));
    // Keep small precision corrections slow, but keep the sight within 1.25
    // degrees of the rifle on a longer pan. The old allowance was 12 degrees.
    constexpr double limit=1.25*3.141592653589793/180.;
    return error>limit ? toward(current,adjusted,limit/error) : adjusted;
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
        sight=scopedTurn(next,{},zoom);
        physical=next;direction=v;
        Quaternion correction=gx_wrist::multiply(sight,inverse(physical));
        v=gx_wrist::multiply(gx_wrist::multiply(correction,v),inverse(correction));
        fore.x=primary.x+length*v.x;fore.y=primary.y+length*v.y;fore.z=primary.z+length*v.z;
    }
};

inline double highZoomAmount(double zoom,double setting){
    // The native panel reports .60 at entry. In recorded long zoom holds
    // the estimate plateaued at .78-.81 even with the user zoomed in.
    const double t=std::clamp((zoom-.42)/.36,0.,1.);
    return setting*t*t*(3.-2.*t);
}
struct Hand {
    GxPose raw{},steady{},precision{};
    Quaternion filtered{},entry{};
    int64_t time=0;
    // Share the response between both hands. Unequal lag when translating
    // the controllers changes the apparent angle even if the wrists are steady.
    double nativeMotion(const GxPose& input)const{
        if(!time)return 0.;
        const double dx=input.x-steady.x,dy=input.y-steady.y,dz=input.z-steady.z;
        const double turn=angle(unit(gx_wrist::multiply(rotation(input),inverse(filtered))));
        const double fraction=std::clamp(std::max((std::sqrt(dx*dx+dy*dy+dz*dz)-.008)/.055,
                                                   (turn-.016)/.104),0.,1.);
        return fraction*fraction*(3-2*fraction);
    }
    void sample(const GxPose& input,int64_t t,double zoom,bool native=false,double pairMotion=-1.,double extraStabilization=0.){
        if(time==t && t>0)return;
        double dt=double(t-time)*1e-9;
        if(!time || dt<=0 || dt>(native?.30:.10)){
            raw=steady=precision=input;filtered=entry=rotation(input);time=t;return;
        }
        // One sample after a stall is still one observation. Do not
        // integrate a single noisy controller sample over all missed frames.
        if(native)dt=std::min(dt,.025);
        raw=input;time=t;
        const Quaternion current=unit(rotation(raw));
        // Two identical poles give a gradual start and stop. Use display
        // time for both stages so that 72, 90 and 120 Hz feel consistent.
        double positionMotion=0.,turnMotion=0.,precisionWeight,decay;
        // Ramp in only near peak magnification. Both hands use the same time scale.
        const double extra=highZoomAmount(zoom,extraStabilization);
        const double timeScale=1.+1.7*extra;
        if(native){
            const double tight=std::clamp((zoom-.60)/.40,0.,1.);
            const double movement=pairMotion>=0 ? pairMotion : nativeMotion(input);
            // Delay only the transition to fast following. Stationary noise,
            // the release tail and a large intentional sweep keep their timing.
            const double baseline=movement*(.66+.34*movement);
            const double sweep=std::clamp((movement-.84)/.16,0.,1.);
            const double travel=baseline+extra*(sweep-baseline);
            const double tau=(.060+.045*tight)*timeScale*(1-travel)+.010*travel;
            precisionWeight=decay=std::exp(-dt/tau)*(1-travel*travel);
        }else{
            const double change=angle(unit(gx_wrist::multiply(current,inverse(filtered))));
            const double dx=raw.x-steady.x,dy=raw.y-steady.y,dz=raw.z-steady.z;
            const auto motion=[](double ratio){
                double x=std::clamp(ratio,0.,1.);
                return x*x*(3-2*x);
            };
            positionMotion=motion((std::sqrt(dx*dx+dy*dy+dz*dz)-(.003+.004*zoom))/(.037+.009*zoom));
            turnMotion=motion((change-(.006+.009*zoom))/(.064+.036*zoom));
            precisionWeight=zoom>0 ? std::exp(-dt*8./(zoom*zoom*timeScale)) : 0.;
            decay=std::exp(-dt*(32.-27.*zoom)/timeScale);
        }
        const double positionGain=1-precisionWeight*(1-positionMotion);
        precision.x+=positionGain*(raw.x-precision.x);
        precision.y+=positionGain*(raw.y-precision.y);
        precision.z+=positionGain*(raw.z-precision.z);
        const Quaternion smooth=toward(rotation(precision),current,1-precisionWeight*(1-turnMotion));
        precision.qx=smooth.x;precision.qy=smooth.y;precision.qz=smooth.z;precision.qw=smooth.w;
        const double b=1-decay*(1-positionMotion);
        steady.x+=b*(precision.x-steady.x);
        steady.y+=b*(precision.y-steady.y);
        steady.z+=b*(precision.z-steady.z);
        const Quaternion next=toward(filtered,smooth,1-decay*(1-turnMotion));
        if(angle(unit(gx_wrist::multiply(next,inverse(filtered))))>.21)entry=next;
        const Quaternion result=native ? next : scopedTurn(next,entry,zoom);
        filtered=next;
        steady.qx=result.x;steady.qy=result.y;steady.qz=result.z;steady.qw=result.w;
    }
    GxPose aim(const GxPose& p,const GxPose& corrected) const {
        // Apply the grip's rigid correction to the runtime's separate aim space.
        // This preserves the device-specific aim-to-grip offset and angle.
        Quaternion delta=gx_wrist::multiply(rotation(corrected),{-raw.qx,-raw.qy,-raw.qz,raw.qw});
        Quaternion q=gx_wrist::multiply(delta,rotation(p));
        Quaternion offset=gx_wrist::multiply(gx_wrist::multiply(delta,{p.x-raw.x,p.y-raw.y,p.z-raw.z,0}),
                                               {-delta.x,-delta.y,-delta.z,delta.w});
        return {corrected.x+offset.x,corrected.y+offset.y,corrected.z+offset.z,q.x,q.y,q.z,q.w};
    }
};

inline double fovStrength(double degrees){
    // Native FOV in degrees. 32 degrees is a wide scope, 4 degrees is a tight one.
    return std::clamp(std::log(32./std::max(1.,degrees))/std::log(8.),0.,1.);
}
}

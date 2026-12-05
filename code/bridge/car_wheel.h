#pragma once
#include "grip_latch.h"
#include "../vr/core/vehicles/steering.h"
#include "panel_placement.h"
#include <cmath>
#include <limits>

namespace gx_car {
// The host's neutral car reach supplies an initial center on a moving entry.
// A parked steeringwheel bone measurement replaces it in the same seat frame.
struct PlanePoint { double x=0,y=0; };
struct Rim {
    GxPose center=gx_panel::identity();
    GxPose normal{0,.32,.9474,0,0,0,1};
    bool sidePocket(const GxPose& hand,unsigned h) const {
        double side=(hand.x-center.x)*(h ? 1 : -1);
        return side>=.065 && std::abs(hand.y-center.y)<=.12;
    }
    double measure(const GxPose& hand,double& angle,PlanePoint* point=nullptr) const {
        const double x=hand.x-center.x,y=hand.y-center.y,z=hand.z-center.z;
        const double depth=x*normal.x+y*normal.y+z*normal.z;
        const double px=x-depth*normal.x,py=y-depth*normal.y,pz=z-depth*normal.z;
        const double radius=std::hypot(px,py,pz);
        angle=std::numeric_limits<double>::quiet_NaN();
        if(!std::isfinite(radius) || !std::isfinite(depth))return angle;

        // Orient the shaft towards the driver so down on the right always
        // turns clockwise, independently of the model's bone-axis sign.
        const double sign=normal.z<0 ? -1. : 1.;
        const double nx=sign*normal.x,ny=sign*normal.y,nz=sign*normal.z;
        const double horizontal=std::hypot(nx,nz);
        if(horizontal>.1){
            const PlanePoint projected{(px*nz-pz*nx)/horizontal,
                py*horizontal-(px*nx+pz*nz)*ny/horizontal};
            if(point)*point=projected;
            if(radius>.035)angle=std::atan2(projected.y,projected.x);
        }else if(point)*point={NAN,NAN};
        if(radius<=.035)return std::max(.245,std::hypot(.18-radius,depth));
        return std::hypot(radius-.18,depth);
    }
};
// Keep an individual grab angle on the rim. Settle a near miss onto the
// common clock positions and leave deliberately different reaches continuous.
inline float gripAngle(double angle,unsigned hand,bool estimatedNeutral=false){
    const double pi=3.14159265358979323846;
    const double side=hand ? 0 : pi;
    const double upper=hand ? pi/6 : 5*pi/6;
    if(!std::isfinite(angle))return static_cast<float>(upper);
    if(estimatedNeutral)angle=std::atan2(std::sin(angle),(hand ? 1 : -1)*std::abs(std::cos(angle)));
    for(double anchor:{side,upper})
        if(std::abs(gx_loco::wrap(angle-anchor))<=pi/24)return static_cast<float>(anchor);
    return static_cast<float>(angle);
}

// Tracked controller origins can sit off the rim even when the virtual fingers touch it.
// Capture a wheel-radius lever at the chosen clock. Two held controllers measure
// rotation directly from the line between them, independent of the seat pivot.
struct TrackedWheel {
    PlanePoint point[2]{},pivot[2]{};
    bool paired=false;
    void anchor(unsigned h,double clock){
        pivot[h]={point[h].x-.18*std::cos(clock),point[h].y-.18*std::sin(clock)};
    }
    double capture(unsigned h,double measuredAngle,bool neutral){
        double clock=measuredAngle;
        if(neutral && std::isfinite(point[h].y)){
            const double y=point[h].y;
            // The same height on the neutral rim selects the same clock for
            // either hand even if its tracked origin lies near the hub.
            const double lever=std::sqrt(std::max(.065*.065,.18*.18-y*y));
            const double sideAngle=std::abs(y)<=.033 ? 0. : std::atan2(y,lever);
            clock=h ? sideAngle : 3.14159265358979323846-sideAngle;
        }
        clock=gripAngle(clock,h);
        anchor(h,clock);
        return clock;
    }
    bool angles(unsigned contacts,double (&out)[2]){
        const double dx=point[1].x-point[0].x,dy=point[1].y-point[0].y;
        const bool pair=contacts==3 && std::hypot(dx,dy)>.09;
        for(unsigned h=0;h<2;++h){
            const double x=point[h].x-pivot[h].x,y=point[h].y-pivot[h].y;
            out[h]=pair ? std::atan2(dy,dx) :
                (std::hypot(x,y)>.055 ? std::atan2(y,x) : NAN);
        }
        const bool changed=paired!=pair;
        paired=pair;
        return changed;
    }
};

struct PalmSample {
    bool observing=false;
    unsigned mask=0;
    uint64_t tick=0;
    float plane[6]{};
    bool fresh(unsigned h,uint64_t now,uint64_t released)const{
        return (mask&(1u<<h)) && tick>released && tick<=now && now-tick<=90;
    }
    double distance(unsigned h)const{
        const auto p=plane+3*h;
        return std::hypot(std::hypot(p[0],p[1])-.18,p[2]);
    }
    double angle(unsigned h)const{return std::atan2(plane[3*h+1],plane[3*h]);}
};
struct Command {
    int vehicle=0;
    unsigned held=0;
    uint64_t tick=0;
    float turn=0, clock[2]{};
    unsigned read(int car,uint64_t now,float* values)const{
        if(!values || !car || car!=vehicle || !held || now<tick || now-tick>120)return 0;
        values[0]=turn;values[1]=clock[0];values[2]=clock[1];
        return held;
    }
};
struct Controls {
    gx_grip::Latch latch;
    bool pressed[2]{},wheelPress[2]{},outsidePress[2]{};
    gx_grip::WeaponAim weapon;
    bool aiming()const{return weapon.equipped;}
    bool guarding()const{return weapon.guarding();}
    gx_wheel::Wheel wheel;
    double steering=0;
    void steer(int vehicle,unsigned tracked,const double* angles,float& stickX,double travelDegrees=90){
        if(!held){wheel.reset();steering=0;return;}
        float contact[]={float(held&1u),float((held>>1)&1u)};
        double turn=steering;
        const double radians=travelDegrees*0.017453292519943295;
        wheel.update(vehicle,tracked,angles,contact,steering,radians,turn);
        steering=turn;stickX=static_cast<float>(turn);
    }
    unsigned held=0;
    void update(float* grip,float& trigger,unsigned tracked,const double* distance,bool toggle,uint64_t now,const bool* sideGrip=nullptr,bool chord=true,const double* limit=nullptr){
        bool zone[2]{},approaching[2]{};
        float raw[]={grip[0],grip[1]};
        const bool rightValid=(tracked&2) && std::isfinite(distance[1]);
        for(unsigned h=0;h<2;++h){
            bool valid=(tracked&(1u<<h))!=0 && std::isfinite(distance[h]);
            bool down=raw[h]>=(pressed[h] ? .45f : .65f);
            zone[h]=valid && distance[h]<=(limit ? limit[h] : (sideGrip && sideGrip[h] ? .19 : .14));
            if(!valid)latch.releaseHand(h);
            if(!valid || !down){
                wheelPress[h]=false;
                outsidePress[h]=false;
            }else if(!pressed[h]){
                wheelPress[h]=zone[h] || distance[h]<.32;
                outsidePress[h]=!wheelPress[h];
                if(h==0 && outsidePress[h])latch.releaseHand(h);
            }
            approaching[h]=valid && distance[h]<=.24 && wheelPress[h];
            pressed[h]=down;
        }
        weapon.update(rightValid,!zone[1],chord,raw[1],trigger);
        if(weapon.equipped || weapon.draining || weapon.waitForGrip){
            if(weapon.equipped)latch.releaseHand(1);
            zone[1]=approaching[1]=false;
            grip[1]=0;
        }
        latch.apply(grip,true,true,zone,now,nullptr,toggle,approaching);
        held=0;
        for(unsigned h=0;h<2;++h){
            if(latch.latched(h))held|=1u<<h;
            if(h==1)grip[h]=weapon.equipped ? 1.f : 0.f;
            else if(!outsidePress[h] || latch.latched(h))grip[h]=0;
        }
    }
};
}

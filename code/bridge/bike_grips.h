#pragma once

#include "panel_placement.h"
#include "../shared/bike_rider_fit.h"
#include <array>
#include <cmath>
#include <cstdint>

namespace gx_bike
{
struct Report
{
    int vehicle = 0;
    uint64_t tick = 0;
    std::array<float, 6> points{}; // vehicle-local left and right XYZ (right, forward, up)
    uint64_t contactTick=0;
    unsigned contactMask=0;
    std::array<float,6> palmError{}; // GTA skeleton palm minus grip bone, in the same axes
    uint32_t model=0;
    std::array<float,8> arms{}; // per side: shoulder XYZ in vehicle space, anatomical arm length
    gx_bike_settings::RiderFit face{};
    uint64_t faceTick=0;
    bool facialEyes=false,worldSample=false,worldLandmarks=false;
    double worldEyeZ=0,worldShoulderZ=0;
    uint64_t mount=0;
};

inline GxPose point(double x, double y, double z) { return {x, y, z, 0, 0, 0, 1}; }

inline double distance(const GxPose& a, const GxPose& b)
{
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}

// Project only out-of-reach targets. Ease into the maximum over the last 4%
// of the measured arm length so a controller crossing the limit has no hard stop.
inline void limitFreeWrist(GxPose& wrist,const GxPose& shoulder,double length)
{
    if (!(length >= .27 && length <= .86)) return;
    const double d = distance(wrist,shoulder);
    const double start = .94 * length, width = .04 * length;
    if (!std::isfinite(d) || d <= start) return;
    const double k = (start + width * std::tanh((d-start)/width)) / d;
    wrist.x = shoulder.x + (wrist.x-shoulder.x)*k;
    wrist.y = shoulder.y + (wrist.y-shoulder.y)*k;
    wrist.z = shoulder.z + (wrist.z-shoulder.z)*k;
}

// vehicle_pose.h::controlSeatEye places the neutral seat eye at the grip midpoint plus
// CarReach. The game publishes that seat frame in OpenXR LOCAL, including its camera
// follow, per-model seat adjustment and the rendered eyes' stabilization.
class Grips
{
  public:
    bool locate(const Report& r, uint64_t now, const GxPose& seat, const GxPose& reach,
                GxPose (&targets)[2])
    {
        if (!r.vehicle || now - r.tick > 150)
        {
            *this = {};
            return false;
        }
        const auto& p = r.points;
        for (float v : p) if (!std::isfinite(v)) return false;
        const GxPose model[2] = {point(p[0],p[1],p[2]), point(p[3],p[4],p[5])};
        const double span = distance(model[0], model[1]);
        if (span < .20 || span > 1.8) return false;
        if (r.vehicle != vehicle_ || r.tick-lastTick_ > 150)
        {
            // Hold the reference fixed as the animated grips swing around the steering column.
            origin_ = point((p[0]+p[3])*.5, (p[1]+p[4])*.5, (p[2]+p[5])*.5);
            vehicle_ = r.vehicle;
        }
        lastTick_ = r.tick;
        for (unsigned h=0; h<2; ++h)
        {
            const auto& v=model[h];
            targets[h]=gx_panel::compose(seat, point(v.x-origin_.x-reach.x, v.z-origin_.z-reach.z, origin_.y+reach.y-v.y));
        }
        return true;
    }
    // Apply the same side's shoulder-to-bar displacement in the seat orientation.
    // The bar is already in current tracking space, including riding view trim.
    static void limitRider(const Report& r,const GxPose (&bars)[2],unsigned tracked,GxPose (&wrists)[2],
                           const gx_bike_settings::RiderFit& fit={})
    {
        for (unsigned h=0; h<2; ++h)
        {
            if (!(tracked & (1u<<h)) || !(r.arms[4*h+3] > 0)) continue;
            const auto* shoulder = &r.arms[4*h];
            const auto* bar = &r.points[3*h];
            const auto offset = point(shoulder[0]-bar[0],shoulder[2]-bar[2],bar[1]-shoulder[1]);
            if (!(std::hypot(offset.x,offset.y,offset.z) < 1.6)) continue;
            if (fit.valid() && fit.eyeCm>0 && shoulder[3]>=.27f && shoulder[3]<=.86f) {
                auto center=bars[0];
                center.x=(center.x+bars[1].x)*.5; center.y=(center.y+bars[1].y)*.5; center.z=(center.z+bars[1].z)*.5;
                const auto eye=gx_panel::compose(center,point(.001*fit.right,.001*fit.up,-.001*fit.forward));
                // Estimate the user's shoulder-to-wrist length from standing eye height.
                // Scale tracked displacement about the fitted eyes before solving at the real shoulder.
                const double scale=std::clamp(shoulder[3]/(.34*fit.eyeCm*.01),.75,1.25);
                auto& wrist=wrists[h];
                wrist.x=eye.x+(wrist.x-eye.x)*scale;
                wrist.y=eye.y+(wrist.y-eye.y)*scale;
                wrist.z=eye.z+(wrist.z-eye.z)*scale;
            }
            limitFreeWrist(wrists[h],gx_panel::compose(bars[h],offset),shoulder[3]);
        }
    }
  private:
    int vehicle_ = 0;
    uint64_t lastTick_ = 0;
    GxPose origin_{};
};

// A deliberate two-hand fit may translate the interaction targets together.
// Keep the game's bar span, orientation and animation. A pair that cannot be
// matched by a common translation is insufficient evidence for changing reach.
inline bool fitGripCenter(const GxPose (&hands)[2],const GxPose (&bars)[2],GxPose& center) {
    const auto left=gx_panel::relative(bars[0],hands[0]);
    const auto right=gx_panel::relative(bars[1],hands[1]);
    if (!(distance(left,right)<=.15)) return false;
    auto candidate=point((left.x+right.x)*.5,(left.y+right.y)*.5,(left.z+right.z)*.5);
    if (!(std::hypot(candidate.x,candidate.y,candidate.z)<=.45)) return false;
    center=candidate;
    return true;
}

// The host uses this bit per arm to select its tracked wrist override. The
// native riding animation already poses the wrist and fingers on that bike.
inline unsigned trackedMask(unsigned tracked,unsigned held,int vehicle,int latchedVehicle)
{
    return vehicle && vehicle==latchedVehicle ? tracked & ~held : tracked;
}

inline bool withinReach(const GxPose& hand, const GxPose& own, const GxPose& other)
{
    const double ownDistance=distance(hand,own);
    return ownDistance<=.15 && ownDistance<distance(hand,other);
}
// Free-arm retargeting can put the visible hand on the grip before its physical
// controller reaches it. Require a same-side controller within one grip radius
// of that hand as well, so a fully extended or crossed arm cannot grab remotely.
inline bool canGrab(const GxPose& controller,const GxPose& visual,const GxPose& own,const GxPose& other)
{
    if (withinReach(controller,own,other)) return true;
    // The XR grip origin sits behind the fingers on approach. Extend acquisition
    // along the bar frame toward the rider only, keeping a round end and a
    // narrower lateral/vertical tolerance. A saved grip center uses withinReach.
    const auto local=gx_panel::relative(own,controller);
    if (local.z>0 && distance(controller,own)<distance(controller,other) &&
        std::hypot(local.x,local.y,std::max(0.,local.z-.13))<=.105) return true;
    return distance(controller,own)<distance(controller,other) &&
           withinReach(visual,own,other) && distance(controller,visual)<=.15;
}
} // namespace gx_bike

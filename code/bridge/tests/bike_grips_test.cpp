// g++ -std=c++17 -I code/bridge code/bridge/tests/bike_grips_test.cpp
#include "bike_grips.h"
#include <cassert>
#include <limits>

using gx_bike::point;
static void near(const GxPose& actual, const GxPose& expected)
{
    assert(gx_bike::distance(actual, expected) < 1e-6);
}

int main()
{
    // The first rider tested with neither height setting filled. Use the seated
    // skeleton for eye placement without assigning the player a physical height.
    const auto rig=gx_bike_settings::fromBones(.094,-.150,.478,.017,.151,.090,.416,false,0,-6,8);
    assert(rig.valid() && rig.eyeCm==-1 && rig.up==553 && rig.forward==-33);
    const auto eyes=gx_bike_settings::fromBones(.094,-.150,.478,.017,.151,.090,.416,true,166,-6,8);
    assert(eyes.valid() && eyes.eyeCm==166 && eyes.up==478 && eyes.forward==-125);
    assert(!gx_bike_settings::fromBones(0,0,0,0,0,0,0,false,0,0,0).valid());
    gx_bike::Grips grips;
    gx_bike::Report report{123, 1000, {-.4f,.8f,1.f, .4f,.8f,1.f}};
    const auto reach = point(-.045,-.455,.315); // user's saved body/seat calibration
    GxPose seat = point(.1,1.45,-.2), targets[2]{};
    assert(grips.locate(report, 1000, seat, reach, targets));
    near(targets[0], point(-.255,1.135,-.655));
    near(targets[1], point(.545,1.135,-.655));

    // Starting with both real controllers, only return VR targets for free hands.
    assert(gx_bike::trackedMask(3,0,123,123)==3);
    assert(gx_bike::trackedMask(3,1,123,123)==2);
    assert(gx_bike::trackedMask(3,2,123,123)==1);
    assert(gx_bike::trackedMask(3,3,123,123)==0);
    assert(gx_bike::trackedMask(1,2,123,123)==1);
    assert(gx_bike::trackedMask(3,3,124,123)==3);
    assert(gx_bike::trackedMask(3,3,0,0)==3);
    assert(gx_bike::withinReach(point(-.15,1.135,-.655),targets[0],targets[1]));
    assert(!gx_bike::withinReach(point(-.08,1.135,-.655),targets[0],targets[1]));
    assert(!gx_bike::withinReach(targets[1],targets[0],targets[1]));
    assert(!gx_bike::withinReach(point(0,1,0),point(-.1,1,0),point(.1,1,0)));

    // Recorded Cliffhanger and Bati approaches. Reject a hand above the bar,
    // on the far side, or reaching across from the opposite grip.
    const GxPose own=point(-.25,0,0),other=point(.25,0,0);
    for(auto offset:{point(.02776,-.07893,.19144), point(-.02412,-.05735,.15673)}){
        auto hand=gx_panel::compose(own,offset);
        assert(!gx_bike::withinReach(hand,own,other) && gx_bike::canGrab(hand,hand,own,other));
    }
    for(auto offset:{point(.14,.237,.117),point(0,0,-.19),point(.49,0,.17),point(0,0,.30)}){
        auto hand=gx_panel::compose(own,offset);
        assert(!gx_bike::canGrab(hand,hand,own,other));
    }

    // An animated bar moves relative to the original seat reference. A 90-degree bank of
    // the rendered seat turns local lateral offsets into vertical offsets exactly once.
    seat.qz=seat.qw=std::sqrt(.5);
    report.tick+=16;
    report.points[1]+=.12f; report.points[4]-=.06f;
    assert(grips.locate(report, report.tick, seat, reach, targets));
    near(targets[0], point(.415,1.095,-.775));
    near(targets[1], point(.415,1.895,-.595));
    assert(!grips.locate(report,report.tick+151,seat,reach,targets));
    report.vehicle++;
    report.tick+=200;
    report.points={-1.f,2.f,3.f,-.5f,2.f,3.f};
    assert(grips.locate(report,report.tick,seat,reach,targets));
    near(targets[0],point(.415,1.245,-.655));

    // Shoulder-to-wrist directions from the rider trace must follow a banked
    // bike frame. Only the free wrist is eligible, even when both are far away.
    report.arms={-.84f,1.7f,3.43f,.5333f, -.5f,1.7f,3.34f,.5333f};
    const GxPose shoulder=gx_panel::compose(targets[0],point(.16,.43,.30));
    GxPose wrists[2]={gx_panel::compose(shoulder,point(.2,-.7,.55)),point(2,2,2)};
    const auto original=wrists[0];
    gx_bike::Grips::limitRider(report,targets,1,wrists);
    assert(std::abs(gx_bike::distance(wrists[0],shoulder)-.98*.5333)<1e-6);
    assert(wrists[0].qw==original.qw && wrists[0].qz==original.qz);
    near(wrists[1],point(2,2,2));
    wrists[0]=gx_panel::compose(shoulder,point(.11,.25,-.3));
    const auto inside=wrists[0];
    gx_bike::Grips::limitRider(report,targets,1,wrists,rig);
    near(wrists[0],inside);
    gx_bike::Grips::limitRider(report,targets,1,wrists);
    near(wrists[0],inside);
    // The same in-range hand travel retargets differently for two physical rider heights.
    gx_bike_settings::RiderFit fit{0,-250,410,150,0,0};
    wrists[0]=inside;
    gx_bike::Grips::limitRider(report,targets,1,wrists,fit);
    const auto shortRider=wrists[0];
    fit.eyeCm=190;
    wrists[0]=inside;
    gx_bike::Grips::limitRider(report,targets,1,wrists,fit);
    assert(gx_bike::distance(shortRider,wrists[0])>.02);
    near(wrists[1],point(2,2,2));
    wrists[0]=original;
    report.arms[3]=0;
    gx_bike::Grips::limitRider(report,targets,3,wrists);
    near(wrists[0],original);
    assert(gx_bike::distance(wrists[1],point(2,2,2))>.1);

    report.points[3]=std::numeric_limits<float>::quiet_NaN();
    assert(!grips.locate(report,report.tick,seat,reach,targets));
    report.vehicle=0;
    assert(!grips.locate(report,report.tick,seat,reach,targets));
}

#include "bike_grips.h"
#include "bike_view.h"
#include <cassert>

using gx_bike::point;
static void same(const GxPose& a,const GxPose& b)
{
    assert(gx_bike::distance(a,b)<1e-8);
    assert(a.qx==b.qx && a.qy==b.qy && a.qz==b.qz && a.qw==b.qw);
}

int main()
{
    gx_bike::RidingView view;
    gx_bike::Grips grips;
    const auto reach=point(-.045,-.455,.315);
    const auto reference=point(.07,1.43,-.12);
    GxPose seat=point(.11,1.48,.09);
    // Neutral marker geometry and first successful press distances from both bikes.
    for (unsigned model : {0x806b9cc3u,0xf9300cc5u}) {
        const bool first=model==0x806b9cc3u;
        gx_bike::Report r{};
        r.model=model; r.vehicle=first ? 11266 : 17666;
        r.points=first ? std::array<float,6>{-.3723f,.2788f,.5085f,.3720f,.2788f,.5085f} :
                         std::array<float,6>{-.2788f,.3991f,.5072f,.2790f,.3991f,.5072f};
        for (int mount=0; mount<2; ++mount) {
            view.leave(); seat.y+=.09; seat.z-=.13;
            if (mount) seat.qy=seat.qw=std::sqrt(.5);
            view.setTrim(-6,8); // the saved historical defaults for both machines
            GxPose bars[2];
            for (int frame=0; frame<160; ++frame) {
                r.tick+=40; view.useSeat(seat);
                assert(grips.locate(r,r.tick,seat,reach,bars));
                same(view.trackingSpace(reference),reference);
                for (const auto& bar:bars) same(view.trackingSpace(bar),bar);
            }
            GxPose hands[]={bars[0],bars[1]};
            hands[0].y+=first ? .074709 : .105199;
            hands[1].y+=first ? .0895894 : .0980222;
            for(int h=0;h<2;++h) assert(gx_bike::canGrab(hands[h],hands[h],bars[h],bars[1-h]));

            // A deliberately presented pair 31 cm from the nominal controls.
            // Test reach independently from any motion of the headset or rider.
            for(int h=0;h<2;++h) hands[h]=gx_panel::compose(bars[h],point(.02,.29,-.11));
            GxPose fit{};
            assert(!gx_bike::withinReach(hands[0],bars[0],bars[1]));
            assert(gx_bike::fitGripCenter(hands,bars,fit));
            assert(gx_bike::distance(fit,point(.02,.29,-.11))<1e-8);
            for(int h=0;h<2;++h) assert(gx_bike::withinReach(hands[h],gx_panel::compose(bars[h],fit),
                                                                    gx_panel::compose(bars[1-h],fit)));
            same(view.trackingSpace(reference),reference);
            std::swap(hands[0],hands[1]); assert(!gx_bike::fitGripCenter(hands,bars,fit));
            hands[0]=hands[1]; assert(!gx_bike::fitGripCenter(hands,bars,fit));
            for(int h=0;h<2;++h) hands[h]=gx_panel::compose(bars[h],point(0,.6,0));
            assert(!gx_bike::fitGripCenter(hands,bars,fit));
        }
    }
    seat=point(0,1.5,0); seat.qy=seat.qw=std::sqrt(.5);
    view.setTrim(-9,10); view.useSeat(seat);
    auto trimmed=reference; trimmed.x+=.02; trimmed.y+=.03;
    same(view.trackingSpace(reference),trimmed);
    view.leave(); same(view.trackingSpace(reference),reference);
    const auto left=point(-.25,1.,-.4),right=point(.25,1.,-.4);
    assert(gx_bike::canGrab(point(-.25,1.18,-.4),point(-.25,1.08,-.4),left,right));
    assert(!gx_bike::canGrab(point(-.25,1.38,-.4),left,left,right));
    assert(!gx_bike::canGrab(right,left,left,right));
}

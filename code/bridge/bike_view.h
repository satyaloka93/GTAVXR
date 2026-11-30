#pragma once
#include "panel_placement.h"
#include "../shared/bike_settings.h"

namespace gx_bike
{
// The host owns the vehicle camera. The only bridge translation is a user-entered
// trim in the published seat axes. The historical slider defaults mean zero trim.
class RidingView
{
  public:
    void leave() { shift_=gx_panel::identity(); }
    void setTrim(int heightSetting,int forwardSetting) {
        height_=.01*(heightSetting-gx_bike_settings::viewHeight.initial);
        forward_=.01*(forwardSetting-gx_bike_settings::viewForward.initial);
    }
    void useSeat(const GxPose& seat) {
        const double local[]={0.,height_,-forward_};
        double v[3];
        gx_panel::rotate(gx_panel::quat(seat),local,v);
        shift_={v[0],v[1],v[2],0,0,0,1};
    }
    GxPose trackingSpace(GxPose p) const {
        p.x-=shift_.x; p.y-=shift_.y; p.z-=shift_.z;
        return p;
    }
  private:
    GxPose shift_=gx_panel::identity();
    double height_=0,forward_=0;
};
}

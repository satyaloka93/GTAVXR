#pragma once
#include "pose.h"
#include <cstdint>
namespace ready078 {
// Local transport evidence: first pre-FOCUSED pose was valid/tracked yet jumped >1m.
// Never widen motion bounds. Establish the reference only from three stable focused poses.
struct Gate {
 unsigned stable=0;
 pose075::Pose previous{};
 bool accept(bool focused,bool tracked,const std::array<pose075::Pose,2>&eyes){
  if(!focused||!tracked){stable=0;return false;}
  for(const auto&p:eyes)(void)pose075::pose(p); // finite/unit quaternion, before arithmetic
  auto center=eyes[0];const auto&r=eyes[1];
  const double dx=center.x-r.x,dy=center.y-r.y,dz=center.z-r.z;
  const double ipd=std::sqrt(dx*dx+dy*dy+dz*dz);
  if(ipd<.045||ipd>.085){stable=0;return false;}
  const double parallel=std::abs(center.qx*r.qx+center.qy*r.qy+center.qz*r.qz+center.qw*r.qw);
  if(parallel<.99999){stable=0;return false;}
  center.x=(center.x+r.x)*.5;center.y=(center.y+r.y)*.5;center.z=(center.z+r.z)*.5;
  const double x=center.x-previous.x,y=center.y-previous.y,z=center.z-previous.z;
  const double dot=std::min(1.,std::abs(center.qx*previous.qx+center.qy*previous.qy+center.qz*previous.qz+center.qw*previous.qw));
  const bool close=x*x+y*y+z*z<=.02*.02&&dot>=std::cos(1.*3.141592653589793/180.); // quaternion half-angle: 2deg
  stable=stable&&close?stable+1:1;previous=center;return stable>=3;
 }
};

// A runtime can relocate LOCAL while still reporting fully tracked poses.
// Compare successive headset centres, never the game's moving camera. Freeze
// the previous good centre until a jump either vanishes or settles in stereo.
struct Continuity {
 enum Result { Normal, Wait, Rebase };
 pose075::Pose last{};
 int64_t stamp=0;
 bool pending=false;
 Gate settling;
 void lost(){settling.stable=0;}
 bool discontinuous(const pose075::Pose& head,int64_t time) const {
  if(!stamp)return false;
  const double x=head.x-last.x,y=head.y-last.y,z=head.z-last.z;
  // Allow a player to walk across the room while the dashboard has focus.
  // A multi-metre height step is implausible even across a tracking gap.
  const bool adjacent=time>=stamp && time-stamp<=100000000;
  return std::abs(y)>1.6 || ((adjacent||pending) && x*x+y*y+z*z>.75*.75);
 }
 Result observe(const std::array<pose075::Pose,2>& eyes,int64_t time,pose075::Pose& reference){
  auto head=eyes[0];
  head.x=(head.x+eyes[1].x)*.5; head.y=(head.y+eyes[1].y)*.5; head.z=(head.z+eyes[1].z)*.5;
  Result result=Normal;
  if(discontinuous(head,time)){
   pending=true;
   if(!settling.accept(true,true,eyes))return Wait;
   // Translate the reference by exactly the space discontinuity. Preserve
   // pre-jump room movement, height trim and orientation.
   reference.x+=head.x-last.x; reference.y+=head.y-last.y; reference.z+=head.z-last.z;
   result=Rebase;
  }
  settling.stable=0; pending=false; last=head; stamp=time;
  return result;
 }
};
}

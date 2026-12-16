#pragma once
#include "bridge.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace gx_body_heading {
constexpr double Pi=3.14159265358979323846;
inline double wrap(double a){return std::remainder(a,2*Pi);}
inline double yaw(const GxPose& p){
    const double forwardX=2*(p.qw*p.qy+p.qx*p.qz);
    const double forwardZ=1-2*(p.qy*p.qy+p.qx*p.qx);
    const double rightX=1-2*(p.qy*p.qy+p.qz*p.qz);
    const double rightZ=2*(p.qw*p.qy-p.qx*p.qz);
    const double forward=std::atan2(forwardX,forwardZ);
    const double lateral=std::atan2(rightZ,rightX);
    // The horizontal gaze becomes undefined near vertical. Transition to the
    // headset's lateral axis before that singularity rather than flipping 180°.
    const double blend=std::clamp((.45-std::hypot(forwardX,forwardZ))/.25,0.,1.);
    return wrap(forward+wrap(lateral-forward)*blend);
}
inline void rotateYaw(GxPose& p,double radians){
    const auto q=p; const double c=std::cos(radians*.5),s=std::sin(radians*.5);
    p.qw=c*q.qw-s*q.qy; p.qx=c*q.qx+s*q.qz;
    p.qy=c*q.qy+s*q.qw; p.qz=c*q.qz-s*q.qx;
}
// Angles in the horizontal OpenXR plane increase to the left, as headset yaw does.
struct HandLayout {
    double spanYaw=0, span=0;
    double bearing[2]{}, radius[2]{};
    static HandLayout measure(const GxPose& head,const GxPose* hand) {
        HandLayout layout;
        const double dx=hand[1].x-hand[0].x, dz=hand[1].z-hand[0].z;
        layout.span=std::hypot(dx,dz);
        layout.spanYaw=std::atan2(-dz,dx);
        for (int i=0;i<2;++i) {
            const double x=hand[i].x-head.x, z=hand[i].z-head.z;
            layout.radius[i]=std::hypot(x,z);
            layout.bearing[i]=std::atan2(-z,x);
        }
        return layout;
    }
};
// This cone only enables stance estimation. GTA still receives the raw stick.
inline bool forwardIntent(float x,float y){return y>.20f && std::abs(x)<.52f*y;}
class Heading {
    static constexpr double degree=Pi/180;
    double body=0, anchorYaw=0, anchorLook=0, pairedTime=0, neckTime=0;
    HandLayout anchor;
    double alignedTime=0, alignedLook=0, alignedHands=0, alignmentGap=0;
    double walkHandError=0;
    bool walkingCue=false;
    uint64_t last=0;
    bool anchored=false, catchingUp=false, aligning=false;
    const char* source="inactive";
    double lastLook=0;
    unsigned tracked=0;

    void anchorHands(const HandLayout& layout,double look) {
        anchor=layout;
        anchorYaw=body;
        anchorLook=look;
        anchored=true;
    }
public:
    const char* inputSource() const { return source; }
    double headDegrees() const { return lastLook/degree; }
    double torsoDegrees() const { return body/degree; }
    bool hasWalkCue()const{return walkingCue;}
    double handOffsetDegrees()const{return walkHandError/degree;}
    unsigned handMask() const { return tracked; }
    void reset(){source="inactive";tracked=0;alignmentGap=0;aligning=false;alignedTime=0;last=0;anchored=false;catchingUp=false;pairedTime=0;neckTime=0;}
    // GTA continues to apply virtual stick rotation in world space.
    double update(const GxPose& head,const GxPose* hands,unsigned mask,uint64_t now,bool moving=false,bool walkingForward=false){
        const double look=yaw(head);
        if(!last || now<last || now-last>250){reset();body=look;}
        const double dt=last ? double(now-last)/1000 : 0;
        last=now;
        lastLook=look;
        tracked=mask&3;
        source="hold";walkingCue=false;walkHandError=0;
        double target=body;
        bool matched=false, standingPivot=false;
        if((mask&3)==3){
            const auto layout=HandLayout::measure(head,hands);
            if(!anchored && (layout.span<=.18 || std::abs(wrap(look-layout.spanYaw))<75*degree))
                anchorHands(layout,look);
            const double sweep=wrap(layout.spanYaw-anchor.spanYaw);
            double evidence=0;
            const char* cue="hand_span";
            // Crossed hands or a sideways reach cannot define torso right.
            const bool plausibleSpan=std::abs(wrap(look-layout.spanYaw))<75*degree ||
                                     std::abs(wrap(body-layout.spanYaw))<60*degree;
            if(layout.span>.18 && anchor.span>.18 && plausibleSpan){
                // Separated hands define a lateral axis even with relaxed or tilted wrists.
                // Both hands must also move around the headset. One forward reach tilts
                // that axis but leaves the opposite hand at its original bearing.
                matched=true;
                for(int i=0;i<2;++i){
                    const double orbit=wrap(layout.bearing[i]-anchor.bearing[i]);
                    if(std::min(layout.radius[i],anchor.radius[i])<.09 ||
                       (std::abs(sweep)>6*degree && orbit*sweep<.22*sweep*sweep) ||
                       std::abs(wrap(orbit-sweep))>10*degree+.36*std::abs(sweep))
                        matched=false;
                }
                evidence=sweep;
            }else if(layout.span<=.18 || anchor.span<=.18){
                // Hands together out in front can still orbit the head as a pair.
                const double left=wrap(layout.bearing[0]-anchor.bearing[0]);
                const double right=wrap(layout.bearing[1]-anchor.bearing[1]);
                evidence=wrap(left+.5*wrap(right-left));
                matched=std::min({layout.radius[0],layout.radius[1],anchor.radius[0],anchor.radius[1]})>.15 &&
                    std::abs(wrap(left-right))<14*degree;
                cue="hand_orbit";
            }
            const double candidate=wrap(anchorYaw+evidence);
            const double gazeTurn=wrap(look-anchorLook);
            // Position supplies the size of the turn. Headset yaw corroborates
            // it without pulling the torso toward the current point of regard.
            const bool gazeAgrees=std::abs(evidence)<2*degree ||
                gazeTurn*evidence>=.35*evidence*evidence;
            // A standing player often looks into a turn before the shoulders
            // follow. Use the quicker response only once both arms orbit by
            // approximately the same angle and the gaze confirms the direction.
            const double leftOrbit=wrap(layout.bearing[0]-anchor.bearing[0]);
            const double rightOrbit=wrap(layout.bearing[1]-anchor.bearing[1]);
            standingPivot=!moving && anchored && matched && gazeAgrees &&
                std::abs(evidence)>=6*degree && std::abs(wrap(leftOrbit-rightOrbit))<=12*degree &&
                leftOrbit*evidence>0 && rightOrbit*evidence>0 &&
                std::abs(wrap(candidate-look))<=52*degree;
            matched=anchored && matched && gazeAgrees &&
                (standingPivot || std::abs(wrap(candidate-look))<=32*degree);
            if(matched)source=cue;
            pairedTime=matched ? pairedTime+dt : 0;
            if(matched && pairedTime>=(standingPivot?.045:.13) && std::abs(wrap(candidate-body))>1.5*degree)
                target=candidate;
            // Relearn a changed resting hand position (e.g. standing up from a chair)
            // when looking straight ahead. A tracking dropout alone preserves the anchor.
            if((plausibleSpan || layout.span<=.18) && std::abs(wrap(look-body))<4*degree){
                if(!matched || std::abs(wrap(candidate-look))>7*degree){
                    anchorHands(layout,look);
                    pairedTime=0;
                    target=body;
                }else if(pairedTime>=.13 && std::abs(wrap(candidate-anchorYaw))>45*degree &&
                         std::abs(wrap(candidate-body))<2*degree){
                    // Preserve the measured heading when refreshing the hand
                    // reference. Using the rate-limited torso here loses yaw.
                    anchorHands(layout,look);
                    anchorYaw=candidate;
                }
            }
            // A sideways glance during initialization can bias both relative
            // anchors. Recover from an absolute, symmetric walking stance.
            const double mx=(hands[0].x+hands[1].x)*.5-head.x;
            const double mz=(hands[0].z+hands[1].z)*.5-head.z;
            const double lateral=mx*std::cos(look)-mz*std::sin(look);
            const double ahead=-mx*std::sin(look)-mz*std::cos(look);
            // A staggered pair has a long cross-hand line, but it need not
            // point across the shoulders. Test both positions in head space.
            const double spanError=wrap(layout.spanYaw-look);
            const double depthGap=std::abs(layout.span*std::sin(spanError));
            const bool wide=layout.span>.20 && std::abs(spanError)<14*degree;
            const bool staggered=layout.span<=.20 || depthGap>.13;
            const bool inFront=ahead>.22 && ahead-.5*depthGap>.105 &&
                std::min(layout.radius[0],layout.radius[1])>.13;
            const bool useCenter=!wide && staggered && inFront;
            const double handHeading=useCenter ? std::atan2(-mx,-mz) : layout.spanYaw;
            const double handFromLook=wrap(handHeading-look);
            walkHandError=handFromLook;
            walkingCue=(wide || useCenter) && std::abs(lateral)<.105 &&
                std::abs(handFromLook)<14*degree;
            const bool straight=walkingForward && walkingCue;
            alignmentGap=0;
            if(!straight){alignedTime=0;aligning=false;}
            else{
                if(alignedTime==0 || std::abs(wrap(look-alignedLook))>6*degree ||
                   std::abs(wrap(handHeading-alignedHands))>6*degree){
                    alignedLook=look;alignedHands=handHeading;alignedTime=0;aligning=false;
                }
                alignedTime+=dt;
                // The hands must corroborate the correction's direction too.
                // A glance with stationary hands already aligned with the torso
                // must not slowly drag the player toward the point of regard.
                const double eyeError=wrap(look-body),handError=wrap(handHeading-body);
                const double agreed=eyeError*handError>0 ?
                    std::copysign(std::min(std::abs(eyeError),std::abs(handError)),eyeError) : 0.;
                if(std::abs(agreed)<.5*degree)aligning=false;
                if(alignedTime>=.48 && std::abs(agreed)>(aligning?.5:4.)*degree &&
                   wrap(target-body)*agreed<=0){
                    const double correction=std::clamp(agreed,-dt*36*degree,dt*36*degree);
                    target=wrap(body+correction);
                    aligning=true;source=useCenter ? "walking_center" : "walking_alignment";
                    // Update the relative anchor as well so it cannot reinstate
                    // its old offset on the first frame after convergence.
                    anchorHands(layout,look);
                    anchorYaw=target;
                    pairedTime=0;
                }
            }
        } else {
            // A missed controller sample must not continually restart the
            // stable-stance timer. Never steer on missing observations.
            pairedTime=0;
            alignmentGap+=dt;
            if(!walkingForward || alignmentGap>.08){alignedTime=0;aligning=false;}
        }

        const double neck=wrap(look-body);
        // A deliberate step keeps the last torso heading through head turns and
        // brief tracking loss. Only a matched physical turn can steer it here.
        const bool canRecover=!moving && tracked==0;
        neckTime=canRecover && std::abs(neck)>85*degree ? neckTime+dt : 0;
        if(!canRecover || std::abs(neck)<6*degree)catchingUp=false;
        else if(neckTime>=.40)catchingUp=true;
        if(catchingUp){target=look;source="large_head_turn_untracked";}
        const double speed=catchingUp ? 2.4 : standingPivot ? 7.4 : 3.8;
        body=wrap(body+std::clamp(wrap(target-body),-dt*speed,dt*speed));
        return wrap(body-look);
    }
};
}

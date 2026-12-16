#include "../body_heading.h"
#include <cassert>
#include <cmath>
using gx_body_heading::Pi;
GxPose turned(double deg,double arm){
    const double a=deg*Pi/180;
    return {arm*std::cos(a),1,-arm*std::sin(a),0,std::sin(a/2),0,std::cos(a/2)};
}
int main(){
    gx_body_heading::Heading body;uint64_t t=100;
    auto step=[&](double head,double left,double right,int mask,double seconds){
        double result=0;
        for(int i=0;i<seconds*100;i++){GxPose hands[]={turned(left,-.23),turned(right,.23)};
            result=head+180/Pi*body.update(turned(head,0),hands,mask,t+=10);}
        return result;};
    assert(std::abs(step(0,0,0,3,.3))<.1);
    assert(std::abs(step(40,0,0,3,.7))<.1);
    assert(std::abs(step(40,40,0,3,.5))<.1);
    assert(std::abs(step(40,40,40,3,.7)-40)<2);
    assert(std::abs(step(-32,40,40,3,.7)-40)<2);
    assert(std::abs(step(40,40,40,0,.2)-40)<2);
    body.reset(); assert(std::abs(step(100,0,0,0,.1)-100)<.1);

    // Rotate hand positions around the headset while independently twisting the wrists.
    auto poseStep=[&](double head,double left,double right,double lw,double rw,int mask,
                      double reach,double headX,double headZ) {
        GxPose h=turned(head,0);
        h.x=headX; h.z=headZ;
        GxPose hands[2];
        for(int i=0;i<2;++i){
            const double a=(i ? right : left)*Pi/180;
            const double side=i ? .23 : -.23;
            hands[i]=turned(i ? rw : lw,0);
            hands[i].x=headX+side*std::cos(a)-reach*std::sin(a);
            hands[i].z=headZ-side*std::sin(a)-reach*std::cos(a);
        }
        return gx_body_heading::wrap(head*Pi/180+body.update(h,hands,mask,t+=10))*180/Pi;
    };
    body.reset();
    double hip=0;
    for(int i=0;i<30;++i)poseStep(0,0,0,10,-20,3,.30,0,0);
    // Stand up and relax the arms, then turn slowly. Head leads for a moment.
    for(int i=0;i<=50;++i)poseStep(0,0,0,35,-25,3,.30-.005*i,0,0);
    for(int i=0;i<=180;++i) {
        const double a=i*.4;
        const double swing=5*std::sin(i*Pi/55);
        hip=poseStep(std::min(72.,a+12),a+swing,a-.7*swing,35-a*.2,-25+a*.4,3,.05,i*.001,0);
    }
    for(int i=0;i<40;++i)hip=poseStep(72,72,72,21,4,3,.05,.18,0);
    assert(std::abs(hip-72)<2);
    // Looking with stationary arms still leaves the torso alone after a pivot.
    for(int i=0;i<100;++i)hip=poseStep(30,72,72,21,4,3,.05,.18,0);
    assert(std::abs(hip-72)<2);

    body.reset();
    for(int i=0;i<30;++i)poseStep(0,0,0,0,0,3,.10,0,0);
    for(int i=0;i<=90;++i)hip=poseStep(-i*.6,-i*.6,-i*.6,25,-40,i>10 && i<85 ? 1 : 3,.10,0,0);
    for(int i=0;i<45;++i)hip=poseStep(-54,-54,-54,25,-40,3,.10,0,0);
    assert(std::abs(hip+54)<2);

    // An extended turn with both controllers missing should eventually bring the
    // body around, while an ordinary glance with missing hands stays independent.
    body.reset();
    for(int i=0;i<30;++i)poseStep(0,0,0,0,0,0,.10,0,0);
    for(int i=0;i<85;++i)hip=poseStep(42,0,0,0,0,0,.10,0,0);
    assert(std::abs(hip)<.1);
    for(int i=0;i<150;++i)hip=poseStep(105,0,0,0,0,0,.10,0,0);
    assert(std::abs(105-hip)<7);

    // Stationary pivots after looking over the shoulder. The headset leads,
    // the hands then turn together, and the stick stays neutral throughout.
    for(double sign:{-1.,1.}){
        body.reset();
        step(0,0,0,3,.4);
        assert(std::abs(step(sign*52,0,0,3,.5))<1);
        for(int i=1;i<=30;++i){
            const double turn=sign*3*i;
            hip=step(sign*std::min(90.,52.+i),turn,turn,3,.01);
            if(i==12)assert(std::abs(hip-turn)<14);
        }
        assert(std::abs(hip-sign*90)<5);
    }

    // The projected forward vector reverses after looking beyond vertical.
    for(double pitch:{75.,89.,90.,91.,100.}){
        auto h=turned(36,0);
        const double a=pitch*Pi/360;
        h.qx=std::sin(a)*h.qw;h.qz=-std::sin(a)*h.qy;
        h.qw*=std::cos(a);h.qy*=std::cos(a);
        assert(std::abs(gx_body_heading::yaw(h)*180/Pi-36)<.1);
    }
    body.reset();
    auto forward=[&](double degrees,double handsYaw,int mask,bool walking){
        GxPose h=turned(degrees,0),hands[]={turned(handsYaw,-.23),turned(handsYaw,.23)};
        gx_body_heading::rotateYaw(h,body.update(h,hands,mask,t+=10,walking,walking));
        return gx_body_heading::yaw(h)*180/Pi;
    };
    forward(0,0,3,false);
    // Reproduce walking with both hands fixed ahead during sustained glances,
    // including a tracking dropout and a return to neutral between glances.
    for(double gaze:{0.,45.,62.,90.,105.,0.,-62.,-95.,0.})
        for(int i=0;i<125;++i){
            hip=forward(gaze,0,i>30 && i<65 ? 0 : 3,true);
            assert(std::abs(hip)<1);
        }
    // A coherent room-space pivot still turns the body, including while walking.
    for(int i=0;i<=100;++i)hip=forward(i*.6,i*.6,3,true);
    for(int i=0;i<25;++i)hip=forward(60,60,3,true);
    assert(std::abs(hip-60)<2);
    for(int i=0;i<120;++i)hip=forward(1,60,3,true);
    assert(std::abs(hip-60)<2);

    body.reset();
    forward(0,0,3,false);
    for(int i=0;i<95;++i)hip=forward(0,24,3,true);
    assert(std::abs(hip)<1); // Moving both arms alone does not steer.
    for(int i=0;i<50;++i)hip=forward(-22,24,3,true);
    assert(std::abs(hip)<1); // Opposite gaze and hands do not confirm a turn.

    body.reset();
    auto compact=[&](double head,double handsYaw,double wristYaw){
        const double a=handsYaw*Pi/180;
        GxPose hands[2]={turned(wristYaw,0),turned(wristYaw,0)};
        for(int i=0;i<2;++i){
            const double side=i ? .06 : -.06;
            hands[i].x=side*std::cos(a)-.32*std::sin(a);
            hands[i].z=-side*std::sin(a)-.32*std::cos(a);
        }
        auto h=turned(head,0);
        gx_body_heading::rotateYaw(h,body.update(h,hands,3,t+=10,true));
        return gx_body_heading::yaw(h)*180/Pi;
    };
    // Starting locomotion while glancing sideways used to bake that glance into
    // the hand reference, even after gaze and a symmetric hand stance agreed.
    for(double offset:{-38.,38.}){
        body.reset();forward(offset,0,3,false);
        for(int i=0;i<300;++i){
            auto h=turned(0,0);GxPose pair[]={turned(0,-.23),turned(0,.23)};
            gx_body_heading::rotateYaw(h,body.update(h,pair,3,t+=10,true,true));
            hip=gx_body_heading::yaw(h)*180/Pi;
            if(i<40)assert(std::abs(hip-offset)<1);
        }
        assert(std::abs(hip)<1);
        for(int i=0;i<100;++i)hip=forward(35,0,3,true);
        assert(std::abs(hip)<1);
    }
    for(float sign:{-1.f,1.f}){
        assert(gx_body_heading::forwardIntent(sign*.25f,.97f));
        assert(gx_body_heading::forwardIntent(sign*.07f,.31f));
        assert(!gx_body_heading::forwardIntent(sign*.45f,.75f));
        assert(!gx_body_heading::forwardIntent(0,-.9f));
        for(double span:{.12,.42}){
            body.reset();
            for(int i=0;i<350;++i){
                auto h=turned(i<4?sign*30.:0,0);
                GxPose hands[2]={turned(0,0),turned(0,0)};
                hands[0].x=-span*.5;hands[1].x=span*.5;
                hands[0].z=hands[1].z=-.33;
                gx_body_heading::rotateYaw(h,body.update(h,hands,3,t+=10,true,
                    gx_body_heading::forwardIntent(sign*.25f,.97f)));
                hip=gx_body_heading::yaw(h)*180/Pi;
            }
            assert(std::abs(hip)<2);
        }
    }
    body.reset();
    compact(0,0,0);
    for(int i=0;i<90;++i)hip=compact(28,0,28);
    assert(std::abs(hip)<1); // Fixed hand positions even if both wrists twist.
    for(int i=0;i<90;++i)hip=compact(42,42,28);
    assert(std::abs(hip-42)<2); // Close hands can confirm a pivot by orbiting.

    // A staggered pose is not a lateral axis. In the recorded hold, torso
    // stayed at -45 degrees with gaze near -86 and stick (.434,.901).
    for(double sign:{-1.,1.}){
        body.reset();forward(sign*45,sign*45,3,false);
        auto stride=[&](double gaze,double facing,double stagger,float x,float y,unsigned mask=3){
            const double a=facing*Pi/180;
            GxPose h=turned(gaze,0),pair[]={turned(0,0),turned(0,0)};
            for(int j=0;j<2;j++){
                const double side=j?.083:-.083, depth=.32+(j?-stagger:stagger);
                pair[j].x=side*std::cos(a)-depth*std::sin(a);
                pair[j].z=-side*std::sin(a)-depth*std::cos(a);
            }
            gx_body_heading::rotateYaw(h,body.update(h,pair,mask,t+=10,true,gx_body_heading::forwardIntent(x,y)));
            return gx_body_heading::yaw(h)*180/Pi;
        };
        for(int i=0;i<220;++i){
            hip=stride(sign*86+1.2*std::sin(i*.08),sign*86,.121,.434f,.901f,i%39==25?1:3);
            if(i<35)assert(std::abs(hip-sign*45)<1);
        }
        assert(std::abs(hip-sign*86)<2.5);
        for(int i=0;i<220;++i){
            hip=stride(sign*55,sign*86,.121,0,1);
            assert(std::abs(hip-sign*86)<2.5);
        }
        body.reset();forward(sign*45,sign*45,3,false);
        for(int i=0;i<240;++i)hip=stride(sign*86,sign*86,.121,.68f,.6f);
        assert(std::abs(hip-sign*45)<1);
    }
}

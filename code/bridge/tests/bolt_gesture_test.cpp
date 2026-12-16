#include "../bolt_gesture.h"
#include <cassert>
#include <cstdio>
using namespace gx_pistol;

struct Trial {
    Machine machine;
    gx_gesture::Bolt capture;
    Input in;
    Output out;
    gx_mg::Point hand{.030,-.049,.017};
    bool assist=true;
    double dt;
    Trial(int hz):dt(1./hz){
        in.bolt=in.live=in.freeOwned=in.freeTracked=true;in.clip=3;in.weapon=123;in.stroke=.0834;
        tick();in.clip=2;tick();
        assert(!out.chambered && out.glowSlide);
    }
    void tick(double pull=0,double lift=0,bool busy=false){
        in.now+=dt;
        in.nearSlide=!assist;in.pull=pull;in.lift01=lift;
        if(assist)capture.update(hand,machine.slide()==SLIDE_HELD,machine.boltUp(),machine.boltBack(),busy,in);
        out=machine.update(in);
    }
    void grip(bool pressed){in.freeGrip=pressed?1:0;tick();}
    void run(bool regrab){
        hand.y-=.078;
        in.freeOwned=false;grip(true);assert(out.captureSlide);
        in.freeOwned=true;
        hand.z+=.045;tick(0,.84);assert(machine.boltUp());
        hand.x-=.073;tick(.073,.94);
        if(assist)assert(machine.boltBack());
        if(regrab){
            grip(false);assert(machine.boltBack() && out.glowSlide);
            hand={-.054,-.048,.090};grip(true);assert(out.captureSlide);
            hand.x+=.066;tick(-.066,0);assert(!machine.boltBack() && out.chambered);
            hand.z-=.040;tick(-.066,-.64);grip(false);
        }else{
            hand.x+=.057;tick(.016,.80);
            hand.z-=.035;tick(.016,.24);grip(false);
        }
        if(assist)assert(out.chambered && !out.glowSlide && !machine.boltUp() && !out.blockFire);
        else assert(!out.chambered && out.glowSlide && out.blockFire);
    }
};
int main(){
    for(int hz:{72,90,120}){
        Trial old(hz);old.assist=false;old.run(false);
        for(bool regrab:{false,true}){Trial t(hz);t.run(regrab);}
        Trial shortMove(hz);shortMove.grip(true);shortMove.hand.z+=.052;shortMove.tick();
        shortMove.hand.x-=.035;shortMove.tick();shortMove.hand.x+=.035;
        shortMove.hand.z-=.052;shortMove.tick();shortMove.grip(false);
        assert(!shortMove.out.chambered && shortMove.out.glowSlide);
        Trial far(hz);far.hand.x=.42;far.grip(true);assert(!far.out.captureSlide);
        Trial busy(hz);busy.in.freeGrip=1;busy.tick(0,0,true);assert(!busy.out.captureSlide);
        Trial untracked(hz);untracked.in.freeTracked=untracked.in.freeOwned=false;
        untracked.grip(true);assert(!untracked.out.captureSlide);
        Trial angular(hz);angular.grip(true);angular.tick(0,.85);
        angular.hand.x-=.082;angular.tick(.082,.95);
        angular.hand.x+=.080;angular.tick(.002,.95);angular.tick(.002,.95);
        assert(angular.machine.boltUp() && angular.out.chambered);
        angular.in.freeGrip=0;angular.tick(.002,.95);assert(angular.out.glowSlide);
        angular.hand={.03,-.05,.075};angular.grip(true);assert(angular.out.captureSlide);
        angular.hand.x-=.018;angular.hand.z-=.042;angular.tick();angular.grip(false);
        assert(!angular.out.glowSlide && !angular.machine.boltUp());
        Trial vertical(hz);vertical.grip(true);vertical.hand.z+=.055;vertical.tick();vertical.tick();
        assert(vertical.machine.boltUp());vertical.hand.x-=.080;vertical.tick();
        assert(vertical.machine.boltBack());vertical.hand.x+=.079;vertical.tick();
        assert(vertical.machine.boltUp());vertical.hand.z-=.045;vertical.tick();vertical.grip(false);
        assert(vertical.out.chambered && !vertical.out.glowSlide);
        std::printf("PASS %d Hz stale highlight reproduced, continuous return, regrab, palm offset, vertical and negative controls\n",hz);
    }
}

#include "../mg_reload_parts.h"
#include <cassert>
#include <cstdio>

using namespace gx_pistol;
using namespace gx_mg;
struct Replay {
    explicit Replay(const Parts& p):p(p){
        in.live=in.freeTracked=in.freeOwned=in.canReload=in.permit=true;
        in.coverPresent=p.opening>0;in.weapon=123;in.stroke=p.stroke;in.holdOpen=false;
    }
    const Parts& p;
    Capture capture; Machine machine; Input in; Output out;
    Point hand{.5,0,0};
    void tick(){
        in.now+=.015;
        capture.update(p,hand,p.opening>0,machine.coverHeld(),machine.slide()==SLIDE_HELD,machine.cover(),out.slideBack,in);
        out=machine.update(in);
    }
    Point lid(double t)const{
        return {p.hinge.x-.14*std::cos(t*p.opening),p.hinge.y,p.hinge.z+.14*std::sin(t*p.opening)};
    }
    void grip(bool down){in.freeGrip=down?1:0;tick();}
    void cover(double from,double to){
        hand=lid(from);
        const bool combat=p.hash==0x7fd62962 || p.hash==0xdbbd7280;
        if(combat)hand.y+=.09;
        grip(false);grip(true);
        assert(out.captureCover && !out.captureSlide);
        for(double f:{.20,.65,1.}){
            const double at=from+(to-from)*f;
            hand=lid(at);tick();
            assert(std::abs(out.cover-at)<.00001 && out.mag==MAG_IN && machine.coverHeld());
        }
        if(to==1){
            hand=lid(.20);for(int n=0;n<22;++n)tick();
            assert(out.cover==1 && machine.coverHeld());
        }
        grip(false);assert(out.cover==to);
    }
    void run(){
        tick();
        if(p.opening>0)cover(0,1);
        in.reloadInput=true;tick();in.reloadInput=false;tick();assert(out.mag==MAG_OUT);
        hand={0,0,-.5};in.atTorso=true;grip(true);assert(out.mag==MAG_HELD);
        in.atTorso=false;in.atMouth=true;in.depth=0;tick();assert(out.mag==MAG_ENTERING);
        in.onAxis=true;in.depth=1;tick();assert(out.mag==MAG_SEATING);
        in.clip=50;in.seatedDirect=true;tick();assert(out.mag==MAG_IN);
        in.seatedDirect=false;grip(false);
        if(p.opening>0)cover(1,0);
        hand=p.handle;
        if(p.hash==0x7fd62962 || p.hash==0xdbbd7280)hand.y-=.09;
        grip(false);
        // A tracked press may arrive one update before the grant.
        in.freeOwned=false;grip(true);assert(out.captureSlide && !out.captureCover);
        in.freeOwned=true;hand.x-=p.stroke*.4;tick();assert(std::abs(out.slideBack-p.stroke*.4)<.00001);
        hand.x-=p.stroke*.6;tick();assert(out.event==EV_SLIDE_BACK && !out.chambered);
        grip(false);assert(out.chambered && !out.blockFire && out.event2==EV_CHAMBER);
        std::printf("0x%08x cover=%d travel=%.4f chambered\n",p.hash,p.opening>0,p.stroke);
    }
};
int main(){for(const auto& p:parts){Replay t(p);t.run();}}

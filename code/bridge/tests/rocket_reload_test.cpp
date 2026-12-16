// cl /nologo /EHsc /std:c++20 /I.. rocket_reload_test.cpp && rocket_reload_test.exe
#include "rocket_reload_105.h"
#include <cstdio>
static int failures=0;
#define CHECK(c) do{ if(!(c)){ std::printf("FAIL %s:%d %s\n",__FILE__,__LINE__,#c); ++failures; } }while(0)
using namespace gx_rocket105;
static const double R=.0447;
static Gate gate(double depth,double lateral,double axis,bool at=false,bool on=false){return Gate{0,lateral,axis,0,depth,at,on};}
static Gate step(Gate g,uint64_t now){apply(g,R,0,now);return g;}
int main(){
    rocketRadius[0]=R;rocketRadius[1]=rocketRadius[2]=.0288;
    {   // recognised by the exact table radius only
        CHECK(rocketPort(R)==0);CHECK(rocketPort(.0288)==1);CHECK(rocketPort(.0068)==-1);CHECK(rocketPort(.0337)==-1);
    }
    {   // lined up at the mouth at 55 degrees: captured although the stock gate says no
        snap=Snap{};
        auto g=step(gate(.1,.05,.57),1000);
        CHECK(snap.captured);CHECK(g.at);CHECK(g.on);CHECK(std::fabs(g.depth-.1)<1e-9);
    }
    {   // a short push snaps it in, even while the wrist turn swings the measured point sideways
        auto g=step(gate(.2,.15,.3),1010);CHECK(g.on);CHECK(g.depth<1);
        g=step(gate(.26,.17,.2),1020);CHECK(g.on);CHECK(g.depth==1);CHECK(snap.seated);
        g=step(gate(.1,.1,.2),1030);CHECK(g.depth==1);   // stays seated while still held
    }
    {   // pulled clearly back out releases, and a fresh entry recaptures
        snap=Snap{};step(gate(.1,.02,.9),2000);
        auto g=step(gate(-.5,.02,.9),2010);CHECK(!g.on);CHECK(!snap.captured);
        g=step(gate(.05,.02,.9),2020);CHECK(snap.captured);
    }
    {   // moved far off to the side releases
        snap=Snap{};step(gate(.1,.02,.9),3000);
        auto g=step(gate(.2,R+.2,.9),3010);CHECK(!g.on);CHECK(!snap.captured);
    }
    {   // not aligned (beyond 60 degrees) or far from the mouth is left to the stock gate
        snap=Snap{};
        auto g=step(gate(.1,.02,.4,false,false),4000);CHECK(!snap.captured);CHECK(!g.at);
        g=step(gate(.9,.02,.9,false,true),4010);CHECK(!snap.captured);CHECK(g.on);
    }
    {   // no calls for 150 ms (round dropped or seated by the game) resets the capture
        snap=Snap{};step(gate(.1,.02,.9),5000);CHECK(snap.captured);
        step(gate(.9,.5,.9,false,false),5200);CHECK(!snap.captured);
    }
    if(!failures)std::printf("rocket_reload_test passed\n");
    return failures!=0;
}

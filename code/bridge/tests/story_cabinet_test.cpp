#ifndef _WIN32
#define _finite std::isfinite
#endif
#include "../story_cabinet.h"
#include <cassert>
#include <iostream>
#include <algorithm>

int main(){
    gx_story::Cabinet cabinet;
    float out[4]{};
    GxFrame f{}; f.renderable=1;f.reference.qw=1;
    const double x=-625,y=-235;
    f.eyes[0]={-.032,0,0,0,0,0,1}; f.eyes[1]={.032,0,0,0,0,0,1};
    auto view=[&](unsigned t,int mode,double dx,double dy,double head,double yaw=0.){
        cabinet.publish(mode,float(x),float(y),out,t);
        f.eyes[0].x=head-.032;f.eyes[1].x=head+.032;
        f.id=t;
        auto raw=shared086::native_vi({0,0,yaw},{x+dx,y+dy,38.7});
        auto camera=raw;
        cabinet.apply(f,f.reference,camera.data(),t);
        auto hand=raw;
        cabinet.apply(f,f.reference,hand.data(),t);
        assert(camera==hand && camera[14]==raw[14]);
        for(int i=0;i<12;++i)assert(camera[i]==raw[i]);
        cabinet.publish(mode,float(x),float(y),out,t);
        return camera;
    };
    assert(view(100,1,.3,0,0)[12]==x+.3);
    view(111,1,0,0,0);
    for(unsigned t=122;t<2600;t+=11){
        double head=t<220 ? 0 : .09;
        auto vi=view(t,2,1.62,.49,head);
        assert(std::abs(vi[12]-x)<.0001 && std::abs(vi[13]-y)<.0001);
        assert(std::abs(out[1]-head)<.0001);
    }
    auto vi=view(2611,2,1.62,.49,.09,90);
    assert(std::abs(out[1]-.09)<.0001);
    // Underlying room origin stayed 2.31 m away after the animation.
    vi=view(2622,1,2.21,.66,0);
    assert(out[0]>2.30 && out[1]<.001 && out[2]>2.30);
    for(unsigned t=2633;t<2900;t+=11)vi=view(t,1,.04,0,0);
    assert(out[2]==0 && vi[12]==x+.04);
    view(2911,2,.91,.3,0);
    f.id++;
    vi=shared086::native_vi({0,0,0},{x+1,y,38.7});
    cabinet.apply(f,f.reference,vi.data(),3100);
    assert(vi[12]==x+1);
    assert(!cabinet.publish(2,0,0,out,3100));
    assert(!cabinet.publish(2,NAN,float(y),out,3100));
    assert(view(3150,0,1,.1,0)[12]==x+1);
    view(3161,2,0,0,0);
    for(unsigned t=3172;t<3400;t+=11)vi=view(t,1,-.32,0,.32);
    assert(out[2]==0 && vi[12]==x-.32);
    view(3411,0,0,0,0);
    f.eyes[0].x=-.032;f.eyes[1].x=.032;

    // A different mission can only use the explicit scene entry point.
    gx_story::SceneAnchor script;
    assert(!script.publish(2,200,100,out,3500));
    assert(script.publishScene(2,200,100,out,3501)==1);
    auto sceneFrame=[&](unsigned time){
        f.id=time;
        auto v=shared086::native_vi({0,0,0},{203,101,42.});
        script.apply(f,f.reference,v.data(),time);
        return v;
    };
    assert(sceneFrame(3502)[12]==200);
    assert(script.publishScene(1,200,100,out,3510)==2);
    assert(sceneFrame(3512)[12]==200);
    assert(script.publishScene(1,250,100,out,3515)==1);
    assert(sceneFrame(3516)[12]==203); // teleport discards the prior reference
    script.publishScene(2,200,100,out,3520);
    assert(sceneFrame(3521)[12]==200);
    assert(sceneFrame(3671)[12]==203); // lost heartbeat
    assert(!script.publishScene(2,INFINITY,0,out,3800));
    assert(!script.publishScene(2,10001,0,out,3800));
    script.publishScene(2,200,100,out,3810);
    assert(sceneFrame(3811)[12]==200);
    script.publishScene(0,0,0,out,3812);
    assert(sceneFrame(3813)[12]==203);

    // Optional stdin contains time, mode, actor XY, and unadjusted stereo XY.
    // Replay dense samples with fixed tracking to isolate scripted translation.
    int t,m,n=0,scenes=0,lastMode=0; float ax,ay,ex,ey;
    float worst=0,corrected=0,settled=0;int start=0;
    while(std::cin>>t>>m>>ax>>ay>>ex>>ey){
        f.id=t;cabinet.publish(m,ax,ay,out,t);
        auto camera=shared086::native_vi({0,0,0},{ex,ey,38.7});
        cabinet.apply(f,f.reference,camera.data(),t);
        cabinet.publish(m,ax,ay,out,t);
        if(m==2){
            if(lastMode!=2){++scenes;start=t;}
            if(t-start>=250)settled=std::max(settled,out[1]);
            worst=std::max(worst,out[0]);
            corrected=std::max(corrected,out[1]);
            ++n;
        }
        lastMode=m;
    }
    if(n)std::cout<<scenes<<" scenes, "<<n<<" animation frames, max XY "<<worst<<" m, adjusted "<<corrected<<" m, after 250 ms "<<settled<<" m\n";
}

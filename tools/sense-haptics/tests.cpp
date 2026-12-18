#include "effects.h"
#include "../../code/bridge/stereo_haptics.h"
#include "../../code/bridge/storm_haptics.h"
#include "../../code/bridge/rain_haptics.h"
#include "../../code/bridge/sense_brake.h"
#include <iostream>
#include <stdexcept>
#include <string>
using namespace gx_sense;
static void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static int energy(unsigned char (&data)[32]){
    int sum=0;for(auto b:data)sum+=std::abs(static_cast<int>(static_cast<int8_t>(b)));return sum;
}
static void rainReplay(){
    gx_storm::reportRain(100,.75f,0);
    check(gx_storm::rainLevel(140,false)>.74f && !gx_storm::rainLevel(140,true) &&
          !gx_storm::rainLevel(560,false),"rain exposure expired or changed vehicle");
    gx_storm::reportRain(600,0,0);
    check(!gx_storm::rainLevel(601,false),"shelter left rain active");
    for(int hz:{72,90,120}){
        gx_storm::Rain rain,strong;
        Effects fx;
        unsigned wet[2]{},separate=0;
        for(int i=0;i<hz*15;++i){
            Frame f{};f.game=1;f.tick=1000+1000*i/hz;
            auto high=f;
            rain.mix(f,f.tick,.75f,3,100.f/150);
            strong.mix(high,f.tick,.75f,3,200.f/150);
            for(int iHand=0;iHand<2;++iHand)
                check(std::abs(int(high.level[iHand])-2*int(f.level[iHand]))<=2 &&
                    high.level[iHand]<=170 && f.level[iHand]<=85,"100/200 rain scaling");
            fx.update(f,f.tick);
            if(f.gripMask==1 || f.gripMask==2)++separate;
            for(unsigned h=0;h<2;++h){
                unsigned char data[32]{};
                bool pcm=fx.pcm(h,f,f.tick,data);
                if(pcm)++wet[h];
                check(!fx.trigger(h,f,f.tick).mode && pcm==bool(f.level[h]) &&
                    (!pcm || (energy(data)>0 && f.level[h]<=85)),"rain PCM/trigger separation");
            }
        }
        check(wet[0]>20 && wet[1]>20 && wet[0]<unsigned(hz*3) && wet[1]<unsigned(hz*3) && separate>25,"rain duty or stereo");
        Frame f{};f.vehicle=42;f.gripMask=1;f.hz[0]=72;f.level[0]=45;
        for(int i=0;i<100;++i){
            auto copy=f;rain.mix(copy,18000+i*10,1,3,1);
            check(copy.gripMask==1 && !copy.level[1] && copy.hz[0]==72,"rain changed grip or engine pitch");
        }
        check(!rain.mix(f,19000,0,3,1) && !rain.mix(f,19010,1,0,1) && !rain.mix(f,19020,1,3,0),"rain bypassed mute");
    }
    std::puts("PASS rain exposure, PCM cadence, trigger isolation and vehicle hands");
}
int main()try {
    rainReplay();
    auto name=L"Local\\GTAVXR.SenseTest."+std::to_wstring(GetCurrentProcessId());
    Client game(name.c_str());
    uint32_t now=1000;
    game.begin(now,true);check(!game.active,"absent bridge claimed haptics");
    HANDLE map=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Channel),name.c_str());
    auto* c=static_cast<Channel*>(MapViewOfFile(map,FILE_MAP_ALL_ACCESS,0,0,sizeof(Channel)));
    check(c!=nullptr,"test mapping");
    now+=550;put(c->epoch,323);put(c->heartbeat,now);put(c->ready,1);
    game.begin(now,true);check(!game.active,"foreign protocol accepted");
    put(c->signature,version);
    game.begin(now,false);check(!game.active,"Quest or unfocused session used bridge");
    game.begin(now,true);check(game.active,"live bridge not discovered");
    {
        struct Xr {
            gx_bike::BassFrame output{};
            bool audio_rumble(const gx_bike::BassFrame& f){output=f;return true;}
        } xr;
        Effects renderer;
        gx_storm::Rumble storm;
        const gx_bike::BassFrame mix{{{.22f,57},{.025f,74}}};
        for(unsigned i=0;i<10;++i){
            now+=10;
            game.begin(now,true);
            storm.sample(now,false,mix,3,100.f/150);
            gx_haptic::stereo(xr,game,storm.output,3);
            game.finish();
        }
        Frame received{};
        check(snapshot(*c,received) && !received.vehicle && received.gripMask==3 &&
            !xr.output.side[0].amplitude && !xr.output.side[1].amplitude,"storm packet duplicated on XR");
        renderer.update(received,now);
        unsigned char left[32]{},right[32]{};
        check(renderer.pcm(0,received,now,left) && renderer.pcm(1,received,now,right) &&
            energy(left)>2*energy(right) && energy(right)>0,"storm PCM lost stereo dynamics");
        check(!renderer.trigger(0,received,now).mode && !renderer.trigger(1,received,now).mode,
            "weather activated adaptive triggers");
        const gx_bike::BassFrame road{{{.491f,69},{.82f,118}}};
        game.begin(now,true);
        gx_haptic::stereo(xr,game,road,3);
        game.finish();
        check(snapshot(*c,received) && received.level[0]==491 && received.level[1]==820,"road quantization");
        now+=leaseMs+1;
        game.begin(now,true);
        gx_haptic::stereo(xr,game,road,3);
        check(!game.active && xr.output.side[0].amplitude==road.side[0].amplitude &&
            xr.output.side[1].amplitude==road.side[1].amplitude,"heartbeat loss reduced XR driving feedback");
        put(c->heartbeat,now);
        game.begin(now,true);
        check(game.active,"reconnect");
        std::puts("PASS stereo thunder to PCM, trigger isolation and unscaled road fallback on heartbeat loss");
    }
    auto& f=game.frame;f.vehicle=22;f.gripMask=2;f.gear=2;f.strength=6;f.hz[1]=82;f.level[1]=500;
    game.finish();Effects fx;Frame packet{};
    check(snapshot(*c,packet) && packet.server==323 && packet.vehicle==22,"vehicle transfer");
    unsigned char data[32]{};
    fx.update(packet,now);
    check(!fx.pcm(0,packet,now,data) && fx.pcm(1,packet,now,data) && energy(data)>0,"road grip isolation");
    check(fx.trigger(1,packet,now).mode==1 && !fx.trigger(0,packet,now).mode,"throttle baseline");
    // Replay travel through the old activation threshold, a long hold and full release.
    // There must be exactly one hardware profile for the entire driving grip.
    unsigned changes=0; Trigger previous{};
    for(float travel:{0.f,.029f,.031f,.02f,.06f,.2f,.4f,.5f,1.f,.6f,.12f,.03f,0.f}){
        packet.level[0]=packet.level[1]=500;
        applyBrake(packet,true,3,3,travel,1.f);
        const auto command=fx.trigger(0,packet,now);
        if(!(command==previous))++changes;
        previous=command;
        check(command==Trigger{5,1,5,0},"brake curve changed during pull");
        check(packet.level[1]==500 && (travel<.05f ? packet.level[0]==500 :
              travel>=.5f ? packet.level[0]==0 : packet.level[0]>0 && packet.level[0]<500),"brake road fade");
    }
    check(changes==1,"pulsing L2 command");
    applyBrake(packet,false,3,3,1,1);check(!packet.brakePull,"passenger brake");
    applyBrake(packet,true,3,2,1,1);check(!packet.brakePull,"lost left controller brake");
    applyBrake(packet,true,3,3,1,0);check(!packet.brakePull,"disabled brake");
    applyBrake(packet,true,1,1,0,1);check(packet.brakePull==5,"coasting bicycle brake");

    check(fx.trigger(0,packet,now)==Trigger{5,1,5,0} && fx.trigger(1,packet,now).mode==1,
          "progressive L2 brake interfered with throttle");
    packet.gear=3;fx.update(packet,++now);
    check(fx.trigger(1,packet,now).mode==3 && fx.trigger(0,packet,now).mode==5,"simultaneous R2 shift and L2 brake");
    check(fx.trigger(1,packet,now+75).mode==1,"shift stuck");
    packet.vehicle=33;packet.gear=1;fx.update(packet,++now);
    check(fx.trigger(1,packet,now).mode==1,"vehicle entry caused shift");
    applyBrake(packet,true,2,3,1,1);
    check(!fx.trigger(0,packet,now).mode,"ungrip retained brake force");
    packet.gripMask=0;fx.update(packet,++now);
    check(!fx.trigger(1,packet,now).mode && !fx.pcm(1,packet,now,data),"ungripped vehicle output");
    packet.vehicle=0;packet.gunMask=2;packet.gunPull=2;
    check(fx.trigger(1,packet,now)==Trigger{2,2,2,0} && !fx.trigger(0,packet,now).mode &&
          !fx.pcm(1,packet,now,data),"pre-shot resistance or dry-trigger pulse");
    packet.gunMask=1;
    check(fx.trigger(0,packet,now).mode==2 && !fx.trigger(1,packet,now).mode,"left-handed pull");
    packet.gunMask=2;packet.shotId=1;packet.shotTick=now;packet.shotLevel=850;
    packet.kind=Automatic;packet.hand=1;fx.update(packet,now);
    check(!fx.pcm(0,packet,now,data) && fx.pcm(1,packet,now,data) && energy(data)>0,"one-handed shot");
    check(!fx.pcm(1,packet,now+40,data) && fx.trigger(1,packet,now+40).mode==2,"gun pull missing after automatic pulse");
    packet.shotTick=now+=45;packet.shotId++;packet.kind=Shotgun;packet.support=1;
    fx.update(packet,now);
    check(fx.trigger(1,packet,now).mode==3 && !fx.trigger(0,packet,now).mode,"shotgun trigger hand");
    check(fx.pcm(0,packet,now,data) && fx.pcm(1,packet,now+80,data) && energy(data)>0,"shotgun support and tail");
    check(fx.trigger(1,packet,now+81).mode==2,"shotgun pull not restored");
    packet.gunMask=0;
    check(!fx.trigger(1,packet,now+81).mode,"holstered gun retained force");
    fx.update(packet,now+300);
    check(!fx.pcm(1,packet,now+300,data) && !fx.trigger(1,packet,now+300).mode,"stale game");
    game.begin(now+300,true);check(!game.active,"expired bridge did not restore OpenXR");
    put(c->heartbeat,now+300);put(c->epoch,324);
    game.begin(now+300,true);check(game.active && !game.frame.shotId,"late attach replayed shot");
    game.begin(now+301,false);check(!game.active && snapshot(*c,packet) && !packet.game,"menu did not clear");
    UnmapViewOfFile(c);CloseHandle(map);
    std::cout<<"PASS bridge discovery, fallback, restart, focus, gear, stereo grip routing and firearm envelopes\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}

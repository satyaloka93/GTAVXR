#include "effects.h"
#include "../../code/bridge/sense_brake.h"
#include <iostream>
#include <stdexcept>
#include <string>
using namespace gx_sense;
static void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static int energy(unsigned char (&data)[32]){
    int sum=0;for(auto b:data)sum+=std::abs(static_cast<int>(static_cast<int8_t>(b)));return sum;
}
int main()try {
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

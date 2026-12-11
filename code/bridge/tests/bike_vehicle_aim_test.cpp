// Runs the release bridge's input path without opening an XR session or launching GTA.
#include "../session.h"
#include <cstdio>
#include <cstdlib>

static void check(bool ok,const char* message) {
    if(!ok){std::fprintf(stderr,"%s\n",message);std::exit(1);}
}
namespace native_xr {
struct HapticTestRuntime {
    inline static int pulses[2]{}, stops[2]{};
    inline static XrHapticVibration last[2]{};
    static XrResult XRAPI_PTR apply(XrSession,const XrHapticActionInfo* info,const XrHapticBaseHeader* v){
        unsigned hand=unsigned(info->subactionPath-1);
        ::check(hand<2 && v->type==XR_TYPE_HAPTIC_VIBRATION,"invalid OpenXR haptic route");
        ++pulses[hand];last[hand]=*reinterpret_cast<const XrHapticVibration*>(v);
        return XR_SUCCESS;
    }
    static XrResult XRAPI_PTR stop(XrSession,const XrHapticActionInfo* info){
        ++stops[info->subactionPath-1];return XR_SUCCESS;
    }
    inline static double scopeYaw=0;
    inline static bool scopeDrop=false;
    static XrResult XRAPI_PTR trackedPose(XrSession,const XrActionStateGetInfo*,XrActionStatePose* state){
        state->isActive=XR_TRUE;return XR_SUCCESS;
    }
    static XrResult XRAPI_PTR scopeLocate(XrSpace space,XrSpace,XrTime,XrSpaceLocation* l){
        bool aim=uintptr_t(space)>2;
        const double degrees=scopeYaw+(aim ? 13. : 0.);
        double half=degrees*.008726646259971648;
        l->locationFlags=scopeDrop ? 0 : XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT|
                                         XR_SPACE_LOCATION_POSITION_TRACKED_BIT|XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
        l->pose.orientation={0,float(std::sin(half)),0,float(std::cos(half))};
        double angle=scopeYaw*.01745329252;
        l->pose.position={float(.1+(aim ? .04*std::cos(angle):0)),1.f,float(-.3-(aim ? .04*std::sin(angle):0))};
        return XR_SUCCESS;
    }
    static void scopeReplay(){
        for(int hz:{72,90,120}){
            double jitter[2]{};
            for(unsigned tight:{0u,1u}){
                gx_scope_steady::Hand hand;
                double inputEnergy=0,outputEnergy=0;
                for(int i=0;i<=2*hz;++i){
                    double angle=.0035*std::sin(2*3.141592653589793*8*i/hz);
                    GxPose raw{0,0,0,0,std::sin(angle*.5),0,std::cos(angle*.5)};
                    hand.sample(raw,int64_t(i+1)*1000000000/hz,tight);
                    if(i>hz){inputEnergy+=angle*angle;outputEnergy+=std::pow(2*std::atan2(hand.steady.qy,hand.steady.qw),2);}
                }
                jitter[tight]=std::sqrt(outputEnergy/inputEnergy);
            }
            for(double zoom:{0.,1.}){
                gx_scope_steady::Hand hand;
                gx_scope_steady::SupportLine line;
                GxPose main{};main.qw=1;
                double hold=0,supportHold=0;
                for(int i=0;i<=3*hz;++i){
                    double sweep=std::clamp(double(i)/hz,0.,1.)-std::clamp(double(i-2*hz)/hz,0.,1.);
                    double rad=sweep*.10471975512;
                    auto raw=main;raw.qy=std::sin(rad/2);raw.qw=std::cos(rad/2);
                    hand.sample(raw,1000000000LL*(i+1)/hz,zoom);
                    auto front=main;front.x=.5*std::sin(rad);front.z=-.5*std::cos(rad);
                    line.apply(0,main,front,zoom);
                    double yaw=2*std::atan2(hand.steady.qy,hand.steady.qw)*57.2957795;
                    double across=std::atan2(front.x,-front.z)*57.2957795;
                    if(i==2*hz){hold=yaw;supportHold=across;}
                    if(i==3*hz)::check(std::abs(yaw)<.6 && std::abs(across)<.01,"return sweep changed the scope origin");
                }
                double expected=6*(1-.58*zoom);
                ::check(std::abs(hold-expected)<.02 && std::abs(supportHold-expected)<.02,"scope returned to full travel while held");
                std::printf("SCOPE %d Hz %.0f%% zoom: 6 deg sweep and hold, grip %.2f deg, two-hand line %.2f deg\n",hz,zoom*100,hold,supportHold);
            }
            ::check(jitter[1]<.3 && jitter[1]<jitter[0],"scope tremor or zoom response");
            std::printf("SCOPE replay %d Hz, residual 8 Hz tremor wide %.1f%% tight %.1f%%\n",hz,100*jitter[0],100*jitter[1]);
        }
        Session s{L"Local\\GTAVXR.OfflineAimReplay"};s.begun=s.visible=s.anchored=true;s.state=XR_SESSION_STATE_FOCUSED;s.space=(XrSpace)10;
        auto& a=s.actions;a.synced=true;a.poseState=trackedPose;a.locateSpace=scopeLocate;
        for(unsigned h=0;h<2;++h){a.gripSpaces[h]=(XrSpace)(uintptr_t)(1+h);a.aimSpaces[h]=(XrSpace)(uintptr_t)(3+h);}
        const double camera[]={1.,0,0,0, 0,0,1.,0, 0,-1.,0,0, 0,0,0,1.};
        GxFrame f{};f.size=sizeof(f);f.reference.qw=f.eyes[0].qw=f.eyes[1].qw=1;
        GxHandTargets grip{},aim{};grip.size=aim.size=sizeof(grip);grip.version=aim.version=1;
        auto sample=[&](int id,double yaw,bool active,bool firstAim){
            f.id=s.frame=id;f.generation=s.generation=id+10;
            s.timing.predictedDisplayTime=f.display_time=id*11111111LL;
            scopeYaw=yaw;
            if(firstAim)s.locate_aim(f,camera,aim);
            s.locate_hands(f,camera,grip);
            if(!firstAim)s.locate_aim(f,camera,aim);
            s.note_scope_frame(true,active?3:0,32,f.display_time);
        };
        sample(1,0,true,false);sample(2,0,true,true);sample(3,.25,true,false);
        ::check(grip.local[1].qy>0 && grip.local[1].qy<.001,"native scope grip not filtered");
        for(bool firstAim:{true,false}){
            sample(int(f.id)+1,-.25,true,firstAim);
            const auto& g=grip.local[1];const auto& p=aim.local[1];
            double yaw=2*std::atan2(g.qy,g.qw),aimYaw=2*std::atan2(p.qy,p.qw);
            ::check(std::abs(aimYaw-yaw-13*.01745329252)<1e-6 &&
                    std::abs(p.z-g.z+.04*std::sin(yaw))<1e-6,"aim/grip calibration shifted");
        }
        sample(6,30,true,true);
        ::check(std::abs(grip.local[1].qy-std::sin(15*.01745329252))<1e-6,"scope delayed intentional sweep");
        scopeDrop=true;sample(7,30,true,true);scopeDrop=false;sample(8,30.3,true,false);
        ::check(std::abs(grip.local[1].qy-std::sin(15.15*.01745329252))<1e-6,"scope retained tracking loss");
        sample(9,30,false,false);sample(10,30.2,false,true);
        ::check(std::abs(grip.local[1].qy-std::sin(15.1*.01745329252))<1e-6,"scope remained active on exit");
    }
    static void run(){
        try{scopeReplay();}catch(const std::exception& e){::check(false,e.what());}
        Session xr{L"Local\\GTAVXR.OfflineAimReplay"};
        auto& a=xr.actions;
        a.synced=true;a.activeMask=a.triggerActive=3;
        a.hands[0]=1;a.hands[1]=2;a.session=(XrSession)1;a.rumble=(XrAction)1;
        a.applyHaptic=apply;a.stopHaptic=stop;
        const auto now=GetTickCount64();GxInput in{};in.trigger[1]=.9f;
        in.active_hands=3;
        xr.senseBridge.active=true;
        weaponFeedback(3,0,false,now,gx_sense::Shotgun,2);
        xr.update_weapon_haptics(in,true,false,now);
        ::check(xr.senseBridge.frame.gunMask==2 && xr.senseBridge.frame.gunPull>0 &&
                !xr.senseBridge.frame.shotId && !pulses[0] && !pulses[1],"draw did not prime just the gun trigger");
        weaponFeedback(3,2,false,now,gx_sense::Shotgun,2);
        xr.update_weapon_haptics(in,true,false,now);
        ::check(!pulses[0] && !pulses[1] && xr.senseBridge.frame.shotId==1 &&
                xr.senseBridge.frame.hand==1 && xr.senseBridge.frame.kind==gx_sense::Shotgun,
                "confirmed shotgun did not route exclusively to the adapter");
        xr.senseBridge.active=false;
        weaponFeedback(2,0,false,now);
        ::check(xr.update_weapon_haptics(in,true,false,now) && !pulses[0] && !pulses[1],"dry press issued recoil");
        weaponFeedback(2,2,false,now);xr.nextWeaponGain=now+2000;
        ::check(xr.update_weapon_haptics(in,true,false,now) && !pulses[0] && pulses[1]==1 &&
              last[1].duration==40000000 && last[1].amplitude==.85f,"one-handed right shot delivery");
        xr.update_weapon_haptics(in,true,false,now);
        a.native_rumble(0,0);a.spatial_rumble(0,.3f);
        ::check(pulses[1]==1 && !stops[1],"recoil repeated, shortened or overwritten");
        weaponFeedback(1,2,true,now);
        gx_bike::BassFrame engine{};engine.side[0].amplitude=.25f;engine.side[0].hz=60;
        xr.update_weapon_haptics(in,true,true,now);a.audio_rumble(engine);
        ::check(pulses[0]==1 && last[0].frequency==60 && pulses[1]==2 && last[1].duration==26000000,
              "left engine and right drive-by recoil collided");
        weaponFeedback(3,1,false,now);xr.update_weapon_haptics(in,true,false,now);
        ::check(pulses[0]==2 && last[0].duration==58000000 && last[0].amplitude==1,"left weapon recoil");
        weaponFeedback(2,2,false,now);xr.update_weapon_haptics(in,false,false,now);
        weaponFeedback(2,2,false,now);xr.update_weapon_haptics(in,true,false,now+250);
        ::check(pulses[1]==2 && pulses[0]==2,"lost focus or stale shot replayed");
        a.stop_rumble();::check(stops[0] && stops[1],"focus loss failed to stop recoil");
        weaponFeedback(0,0,false,now);
        a.synced=a.psvr2=xr.running=xr.anchored=true;
        a.activeMask=3;xr.state=XR_SESSION_STATE_FOCUSED;in.active_hands=3;
        GxRumble pad{};pad.size=sizeof(pad);pad.version=1;pad.heavy=.5f;pad.light=.25f;
        xr.set_native_rumble(pad);in.trigger[1]=0;
        xr.finish_input(in);
        ::check(pulses[0]==3 && pulses[1]==3,"ordinary on-foot gamepad feedback lost");
        weaponFeedback(2,2,false,GetTickCount64());xr.set_native_rumble(pad);in.trigger[1]=.9f;
        xr.finish_input(in);
        ::check(pulses[0]==3 && pulses[1]==4 && stops[0]>=2 && last[1].duration==40000000,
                "gamepad fire crossfeed leaked into the free hand");
        xr.set_native_rumble(pad);xr.finish_input(in);
        ::check(pulses[0]==3 && pulses[1]==4,"gamepad tail overwrote single shot");
        a.triggerActive=2;in.active_hands=2;xr.finish_input(in);
        ::check((fireInput(GetTickCount64())&70)==66,"right-only controller lost haptics or changed fire guard");
        weaponFeedback(0,0,false,GetTickCount64());
        gx_support105::Snapshot pub{};
        pub.sequence=73;pub.epoch=9;pub.generation=73;pub.mask=3;
        pub.owners[0]=gx_hand_context::SUPPORT;pub.owners[1]=gx_hand_context::WEAPON;
        auto& c=pub.hands[0];c.targetId=pub.tokens[0]=123;c.sequence=73;c.generation=73;c.identityEpoch=9;
        c.targetRevision=1;c.hand=0;c.owner=gx_hand_context::SUPPORT;c.action=gx_hand_context::RELEASE_SUPPORT;
        c.input=gx_hand_context::LEFT_TRIGGER_RELEASE;c.canExecute=c.availabilityKnown=true;
        strcpy_s(c.label,"Apoyo");strcpy_s(c.binding,"LT");
        xr.supportPublication=&pub;in.sequence=74;in.active_hands=a.activeMask=a.triggerActive=a.gripActive=3;
        in.trigger[0]=1.f;
        int left=pulses[0],right=pulses[1];
        weaponFeedback(2,0,false,now);
        xr.update_weapon_haptics(in,true,false,now);
        xr.update_weapon_haptics(in,true,false,now);
        ::check(pulses[0]==left+1 && pulses[1]==right,"support confirmation duplicated or missing");
        weaponFeedback(2,1,false,now);xr.update_weapon_haptics(in,true,false,now);
        ::check(pulses[0]==left+2 && pulses[1]==right+1 && last[0].amplitude<last[1].amplitude &&
                last[0].duration<last[1].duration,"accepted support did not override wrist ambiguity");
        in.trigger[0]=0;in.grip[0]=1;
        weaponFeedback(2,2,false,now);xr.update_weapon_haptics(in,true,false,now);
        ::check(pulses[0]==left+2 && pulses[1]==right+2,"released support hand buzzed on shot");
        c.input=gx_hand_context::HAND_GRIP_RELEASE;
        ::check(gx_support105::heldHand(pub,in,3,3)==0,"swapped support button lost");
        pub.owners[0]=gx_hand_context::WEAPON;
        ::check(gx_support105::heldHand(pub,in,3,3)<0,"dual wield counted as support");
        pub.owners[0]=gx_hand_context::SUPPORT;in.sequence=80;
        ::check(gx_support105::heldHand(pub,in,3,3)<0,"stale support replayed");
        weaponFeedback(0,0,false,now);

        for(bool quest:{false,true})for(bool gripSupport:{false,true})for(bool l3:{false,true}){
            Session m{L"Local\\GTAVXR.OfflineAimReplay"};m.running=m.anchored=true;m.state=XR_SESSION_STATE_FOCUSED;
            auto& a=m.actions;a.psvr2=!quest;a.questSystem=quest;a.stickActive=3;
            m.supportPublication=&pub;
            pub.owners[0]=gx_hand_context::SUPPORT;
            c.input=gripSupport?gx_hand_context::HAND_GRIP_RELEASE:gx_hand_context::LEFT_TRIGGER_RELEASE;
            a.gripActive=a.triggerActive=3;
            const uint64_t weapon=0x1D073A89ULL<<32;
            shotgunLightContext=weapon|GetTickCount();
            auto tilt=[&](float x,float y,bool shifted){
                GxInput g{};g.sequence=74;g.head_valid=1;g.active_hands=3;g.stick[1][0]=x;g.stick[1][1]=y;
                if(gripSupport)g.grip[0]=1;else g.trigger[0]=1;
                if(l3 && shifted)g.buttons|=GX_LCLICK;
                a.remap.apply(g,!quest,!l3 && shifted,l3 && shifted?1:0,quest);
                a.modifierActive=(!l3 && shifted)||a.remap.clickShift;
                m.finish_input(g);
                return g;
            };
            tilt(0,0,true);auto g=tilt(.8f,0,true);
            auto edge=shotgunLightRequest.exchange(0);
            ::check((edge>>32)==(weapon>>32) && (edge&1)==gripSupport &&
                (shotgunSupport.load()&6)==(gripSupport?2:4) && (g.stick[1][0]==0)==gripSupport &&
                bool(g.buttons&(GX_LCLICK|GX_RCLICK))!=gripSupport,"support binding did not select the correct accessory path");
            tilt(.8f,0,true);::check(!shotgunLightRequest.exchange(0),"lamp double toggled");
            tilt(.1f,0,true);tilt(.8f,0,true);
            a.stickActive=0;GxInput waiting{};m.finish_input(waiting);
            ::check(shotgunLightRequest.exchange(0)!=0,"missing stick poll erased a pending lamp edge");
            a.stickActive=3;tilt(.8f,0,true);
            ::check(!shotgunLightRequest.exchange(0),"missing stick sample rearmed a held gesture");
            g=tilt(0,-1,true);::check(!shotgunLightRequest.exchange(0) && g.stick[1][1]<-.9,"lamp stole down");
            tilt(0,0,false);g=tilt(.8f,0,false);
            ::check(g.stick[1][0]>.7 && !shotgunLightRequest.exchange(0),"lamp stole turn");
            pub.owners[0]=gx_hand_context::FREE;
            tilt(0,0,false);g=tilt(.9f,0,true);
            ::check((shotgunLightRequest.exchange(0)&1)==0 && !shotgunSupport.load() && g.stick[1][0]>.7,
                    "a squeezed controller was treated as resolved support");
            shotgunLightContext=0;g=tilt(.9f,0,true);
            ::check(g.stick[1][0]>.7 && !shotgunLightRequest.exchange(0),"lamp stole ordinary D-pad");
        }
        std::puts("PASS shotgun lamp, grip/trigger support, L3/touch shifts, repeat, release and other directions");
        for(bool quest:{false,true})for(unsigned side:{0u,1u}){
            Session m{L"Local\\GTAVXR.OfflineAimReplay"};auto& c=m.actions;
            c.synced=true;c.psvr2=!quest;c.questSystem=quest;c.activeMask=c.gripActive=c.triggerActive=3;
            c.hands[0]=1;c.hands[1]=2;c.session=(XrSession)1;c.rumble=(XrAction)1;
            c.applyHaptic=apply;c.stopHaptic=stop;
            m.running=m.anchored=true;m.state=XR_SESSION_STATE_FOCUSED;
            auto& swing=m.swings[side];auto at=GetTickCount64();
            m.nextWeaponGain=at+1000;m.weaponGain=1;
            GxPose pose{};pose.qw=1;swing.track(pose,100000000,at);pose.x=.05;
            swing.track(pose,120000000,at);
            GxInput hand{};hand.size=sizeof(hand);hand.version=1;hand.active_hands=3;
            hand.sequence=75;hand.head_valid=1;hand.grip[side]=hand.trigger[side]=1;
            GxRumble game{};game.size=sizeof(game);game.version=1;game.sequence=75;
            game.heavy=.4f;game.light=.3f;
            int initial[]={pulses[0],pulses[1]};
            m.set_native_rumble(game);m.finish_input(hand);
            ::check(pulses[side]==initial[side] && pulses[1-side]==initial[1-side],"air swing generated haptics");
            ::check(meleeAudio.read(GetTickCount64())==(5u<<(4*side)),"swing voice missing or crossed hands");
            ::check(meleeMotionQuery.exchange(0)==(1u<<(8+side)),"missing hand-local melee motion query");
            meleeSwingRequest[side]=(GetTickCount64()<<1)|1u;m.finish_input(hand);
            ::check(pulses[side]==initial[side]+1 && pulses[1-side]==initial[1-side] &&
                    last[side].duration==44000000 && last[side].amplitude>.2f && last[side].amplitude<.9f,
                    "air swing has no hand-local movement");
            ++initial[side];
            m.set_native_rumble(game);
            auto hit=game;hit.version=2;hit.spatial[side]=.12f;
            m.set_native_rumble(hit);
            ::check(pulses[side]==initial[side]+1 && pulses[1-side]==initial[1-side] &&
                    last[side].duration==30000000 && last[side].frequency==160.f && last[side].amplitude==1.f,"impact did not exclusively pulse striking hand");
            palmImpact[side]=at;m.finish_input(hand);
            ::check(pulses[side]==initial[side]+1 && pulses[1-side]==initial[1-side],"one hit replayed or crossed hands");
            ::check(meleeAudio.read(GetTickCount64())==(10u<<(4*side)) && !meleeAudio.read(GetTickCount64()),"duplicate or missing impact voice");
            m.swings[side].fastUntil=GetTickCount64()-45; // hand already stopped at the surface
            m.swings[side].nextImpact=0;palmImpact[side]=GetTickCount64();m.finish_input(hand);
            ::check(pulses[side]==initial[side]+2 && pulses[1-side]==initial[1-side],"rider contact did not reach hitting hand");
            meleeAudio.read(GetTickCount64());
            m.swings[side].fastUntil=0;m.swings[side].nextImpact=0;palmImpact[side]=GetTickCount64();m.finish_input(hand);
            ::check(pulses[side]==initial[side]+2,"idle contact became a punch");
            m.swings[side].fastUntil=GetTickCount64()+90;m.finish_input(hand);
            ::check(pulses[side]==initial[side]+3,"contact just before motion sampling got lost");
            ++initial[side];meleeAudio.read(GetTickCount64());
            m.weaponGain=0;m.swings[side].nextImpact=0;palmImpact[side]=GetTickCount64();m.finish_input(hand);
            ::check(meleeAudio.read(GetTickCount64())==(10u<<(4*side)),"audio depends on controller strength");
            // A game damage record can arrive after release and deceleration.
            m.swings[side].nextImpact=0;m.swings[side].fastUntil=0;m.weaponGain=1;
            hand.trigger[side]=hand.grip[side]=0;pedDamageImpact[side]=GetTickCount64();
            m.finish_input(hand);++initial[side];
            ::check(pulses[side]==initial[side]+2 && !meleeAudio.read(GetTickCount64()) &&
                    pulses[1-side]==initial[1-side],"damage missed its hand or duplicated the managed voice");
            pedDamageImpact[side]=GetTickCount64();m.finish_input(hand);
            ::check(pulses[side]==initial[side]+2,"damage repeated the same impact");
            m.state=XR_SESSION_STATE_VISIBLE;palmImpact[side]=at;m.finish_input(hand);
            ::check(pulses[side]==initial[side]+2,"contact replayed after focus loss");
        }
        for(unsigned side=0;side<2;++side){
            Session m{L"Local\\GTAVXR.OfflineAimReplay"};
            auto& c=m.actions;
            c.synced=c.psvr2=m.running=m.anchored=true;m.state=XR_SESSION_STATE_FOCUSED;
            c.activeMask=3;c.hands[0]=1;c.hands[1]=2;c.session=(XrSession)1;c.rumble=(XrAction)1;
            c.applyHaptic=apply;c.stopHaptic=stop;
            m.weaponGain=2.f/3;m.nextWeaponGain=GetTickCount64()+1000;
            auto now=GetTickCount64();
            unsigned family=side==0 ? 2 : 3;
            heldMeleeSample=(now<<3)|(side<<2)|family;
            m.swings[side].sampledAt=now;m.swings[side].speed=.75f;m.swings[side].linearSpeed=.65f;
            m.swings[1-side].sampledAt=now;m.swings[1-side].speed=2.2f;
            GxInput in{};in.head_valid=1;
            in.active_hands=3;
            const int before=pulses[side],other=pulses[1-side];
            m.finish_input(in);
            ::check(pulses[side]==before && !meleeAudio.read(GetTickCount64()),"small hand movement registered as swing");
            m.swings[side].speed=2.2f;
            m.finish_input(in);
            ::check(pulses[side]==before && !meleeAudio.read(GetTickCount64()),"wrist-only movement registered as swing");
            m.swings[side].linearSpeed=2.1f;m.swings[side].sampledAt=GetTickCount64();
            m.finish_input(in);
            ::check(pulses[side]==before+1 && pulses[1-side]==other &&
                last[side].duration==44000000 && last[side].frequency==(family==2?86.f:150.f),
                "equipped weapon swing required held grip or crossed hands");
            ::check(meleeAudio.read(GetTickCount64())==(1u<<(4*side)),"equipped swing lacked its own audio event");
            m.swings[side].speed=0;
            pedDamageImpact[side]=GetTickCount64();m.finish_input(in);
            ::check(pulses[side]==before+2 && pulses[1-side]==other && last[side].amplitude==1.f &&
                last[side].frequency==(family==2?105.f:195.f) && !meleeAudio.read(GetTickCount64()),
                "armed delayed damage lost impact or replayed a managed sound");
            pedDamageImpact[side]=GetTickCount64();m.finish_input(in);
            ::check(pulses[side]==before+2,"duplicate damage buzzed twice");
            heldMeleeSample=(uint64_t(GetTickCount64()-200)<<3)|(side<<2)|family;
            m.swings[side].sampledAt=GetTickCount64();m.swings[side].speed=3;
            m.finish_input(in);
            ::check(!m.meleeTool && !meleeAudio.read(GetTickCount64()),"stale equipped weapon survived");
        }
        heldMeleeSample=0;
        std::puts("PASS equipped heavy and blade swing, delayed confirmed impact, hand isolation and stale context");
        wchar_t dir[MAX_PATH],ini[MAX_PATH],previous[32768];
        const DWORD had=GetEnvironmentVariableW(L"GTAVXR_VR_SETTINGS",previous,32768);
        ::check(GetTempPathW(MAX_PATH,dir) && GetTempFileNameW(dir,L"gxh",0,ini) &&
                SetEnvironmentVariableW(L"GTAVXR_VR_SETTINGS",ini),"temporary strength settings");
        for(unsigned family=1;family<=3;++family){
            float oldAmplitude=0;XrDuration oldDuration=0;
            for(auto percent : {L"100",L"150",L"200"}){
                ::check(WritePrivateProfileStringW(L"VR",L"haptic_percent",percent,ini)!=0,"write strength setting");
                a.weapon_pulse(1,family,gx_bike::hapticGain(false),now);
                ::check(last[1].amplitude>=oldAmplitude && last[1].duration>oldDuration,"setting did not increase delivered recoil");
                oldAmplitude=last[1].amplitude;oldDuration=last[1].duration;
            }
            ::check(last[1].amplitude==1.f && (family!=2 || last[1].duration==76000000),"max strength");
        }
        for(auto percent : {L"0",L"100",L"150",L"200"}){
            ::check(WritePrivateProfileStringW(L"VR",L"haptic_percent",percent,ini)!=0,"write impact gain");
            const int level=_wtoi(percent),before=pulses[0],other=pulses[1];
            const bool sent=a.melee_impact(0,gx_bike::hapticGain(false),now);
            ::check(sent==(level>0) && pulses[0]==before+int(sent) && pulses[1]==other,"melee gain/hand isolation");
            if(sent)::check(last[0].duration==(level==100?26:level==150?30:34)*1000000LL && last[0].frequency==160.f &&
                           last[0].amplitude==1.f,"impact amplitude and duration");
            auto start=now+500;
            a.nextMotion[0]=a.recoilUntil[0]=0;
            const float gain=gx_bike::hapticGain(false);
            ::check(a.melee_motion(0,.9f,gain,start)==(level>0),"movement gain");
            if(!sent)continue;
            const float slow=last[0].amplitude;
            ::check(a.melee_motion(0,2.5f,gain,start+22) && last[0].amplitude>slow &&
                    a.melee_motion(0,1.f,gain,start+44) && !a.melee_motion(0,0,gain,start+66),"sustained speed response");
            a.melee_impact(0,gain,start+45);
            ::check(!a.melee_motion(0,2.f,gain,start+105),"swing overwrote contact");
            std::printf("MELEE %d%% slow %.2f, impact %.2f for %lld ms\n",level,slow,last[0].amplitude,last[0].duration/1000000);
        }
        SetEnvironmentVariableW(L"GTAVXR_VR_SETTINGS",had ? previous : nullptr);DeleteFileW(ini);
        std::puts("PASS real INI 100/150/200 across all weapon pulses, support confirm, swapped binding, release and dual-wield exclusion");
        std::puts("PASS OpenXR hand, amplitude, duration, focus, duplicate prevention and concurrent road feedback");
    }
};
}
int main(int argc,char** argv) {
    std::setvbuf(stdout,nullptr,_IONBF,0);
    const bool quest=argc==2 && std::string(argv[1])=="quest";
    native_xr::HapticTestRuntime::run();
    using namespace native_xr;
    using namespace gx_eye_chain;
    {
        FootWristTargets sample;
        GxHandTargets hands{};
        hands.valid_mask=3;hands.world[0][12]=-1.;hands.world[1][12]=2.;
        float output[32]{};
        check(sample.read(output,1000)==0,"first foot wrist request must wait for tracking");
        sample.capture(hands,true,1010);
        check(sample.read(output,1011)==3 && output[12]==-1.f && output[28]==2.f,"foot wrist mapping and hand mask");
        hands.valid_mask=2;sample.capture(hands,true,1012);
        check(sample.read(output,1013)==2,"foot wrist tracking loss");
        sample.capture(hands,false,1014);
        check(sample.read(output,1015)==0,"vehicle or menu must block foot wrist tracking");
        sample.capture(hands,true,1016);
        check(sample.read(output,1092)==0,"stale foot wrist tracking");
    }
    const char* levels[]={"off","quality","balanced","performance","ultra","off","quality"};
    const int ngxModes[]={-1,2,1,0,3,-1,2};
    const unsigned expectedWidths[]={3400,2264,1968,1696,1128,3400,2264};
    for(unsigned i=0;i<7;++i){
        const auto level=ParseUpscale(levels[i]);
        uint32_t width,height;
        check(RenderSize(3400,3464,level,width,height) && width==expectedWidths[i] &&
              NgxSrQuality(level)==ngxModes[i],"launcher mode, render size and NVIDIA SR quality disagree");
    }
    const auto replayChannel=L"Local\\GTAVXR.VehicleAimReplay."+std::to_wstring(GetCurrentProcessId());
    Session xr{replayChannel.c_str()};
    xr.running=xr.anchored=true; xr.state=XR_SESSION_STATE_FOCUSED;
    xr.actions.psvr2=!quest; xr.actions.questSystem=quest; xr.actions.stickActive=2; stealthOnFoot=true;
    auto gait=[&](float x,float y,unsigned buttons=0){
        crouchReportMs=GetTickCount64();
        GxInput in{};in.head_valid=1;in.active_hands=3;in.buttons=buttons;
        in.stick[0][0]=x;in.stick[0][1]=y;xr.finish_input(in);
        check(in.stick[0][1]==y && in.stick[0][0]==x && in.buttons==buttons,"gait altered analog movement or face binding");
        return takeStealthControls(16|64,GetTickCount64());
    };
    xr.actions.stickActive=3;
    check(gait(1,0)==0 && gait(0,-1)==0 && gait(0,.89f)==0 && gait(0,.91f)==4 &&
          gait(0,.88f,GX_A)==12 && gait(0,.84f,GX_A)==8 && gait(0,0)==0,"sprint direction, threshold or primary binding");
    check(gait(0,1)==4 && !readFootSprint(GetTickCount64()+125) && !takeStealthControls(16|32,GetTickCount64()),
          "stale or legacy sprint signal");
    seatSeated=true;check(gait(0,1,GX_A)==0,"seated throttle became sprint");seatSeated=false;
    xr.actions.modifierActive=true;check(gait(0,1)==0,"D-pad chord sprinted");xr.actions.modifierActive=false;
    xr.actions.stickActive=2;check(gait(0,1)==0,"missing left stick sprinted");
    auto foot=[&](float y,uint32_t buttons=0,float grip=0.f){
        crouchReportMs=GetTickCount64();
        GxInput in{};in.active_hands=3;in.head_valid=1;in.buttons=buttons;in.stick[1][1]=y;in.grip[0]=grip;in.grip[1]=grip;
        xr.finish_input(in);
        check(in.buttons==buttons,"crouch filter consumed an L3 action or chord");
        return takeStealthControls(16|32,GetTickCount64());
    };
    check(foot(0)==0,"keyboard duck suppressed without Sense L3 or menu");
    weaponFeedback(2,0,false,GetTickCount64()); // A drawn gun is not a menu or control owner.
    check(foot(0,0,1)==0 && foot(-.97f,0,1)==1 && foot(-.97f,0,1)==0,
          "a held grip stole the bare right-stick crouch");
    check(foot(0,GX_LCLICK)==2 && foot(0)==2 && foot(-.9f)==3 && foot(-.9f)==2,"on-foot right flick or native duck mask");
    check(foot(0,GX_LCLICK|GX_A)==2 && foot(0,GX_LCLICK|GX_RCLICK)==2,"context and menu chord");
    GxOverlay overlay{};overlay.size=sizeof(overlay);overlay.version=3;overlay.visible=1;
    stealthRequest=GetTickCount64();xr.set_overlay(overlay);
    check(takeStealthControls(16|32,GetTickCount64())==2 && foot(0)==2 && foot(-1)==2,"trainer gesture or queued request escaped");
    overlay.visible=0;xr.set_overlay(overlay);
    check(foot(-1)==2 && foot(0)==2 && foot(-1)==3,"trainer close requires a fresh gesture");
    check(takeStealthControls(16,GetTickCount64())==0 && takeStealthControls(32,GetTickCount64())==0 &&
          takeStealthControls(16|32,GetTickCount64()+550)==0,"duck mask outside eligible context");
    xr.actions.modifierActive=true;
    foot(0);check((foot(-1)&1)==0,"D-pad down triggered crouch");
    xr.actions.modifierActive=false;
    auto jump=[&](unsigned buttons,float grip=0.f){
        crouchReportMs=GetTickCount64();
        GxInput in{};in.head_valid=1;in.active_hands=2;in.buttons=buttons;in.grip[1]=grip;
        xr.finish_input(in);
        check(in.buttons==buttons,"jump rewrote a face button or menu chord");
        return (takeStealthControls(16|128,GetTickCount64())&16)!=0;
    };
    check(!jump(0) && jump(GX_A,1) && !jump(GX_A,1) && !jump(0) && !jump(GX_X),
          "fresh right jump under grip or left face button");
    xr.actions.modifierActive=true;
    check(!jump(0) && jump(GX_A),"resting thumb stole Cross before D-pad shift");
    xr.actions.remap.shiftLatch=true;
    check(!jump(0) && !jump(GX_A),"Cross jumped during a latched D-pad shift");
    xr.actions.modifierActive=xr.actions.remap.shiftLatch=false;
    GxOverlay trainer{};trainer.size=sizeof(trainer);trainer.version=3;trainer.visible=1;xr.set_overlay(trainer);
    check(!jump(0) && !jump(GX_A),"trainer select jumped");
    trainer.visible=0;xr.set_overlay(trainer);
    check(!jump(GX_A) && !jump(0) && jump(GX_A),"held trainer select escaped on close");
    xr.panel=true;check(!jump(0) && !jump(GX_A),"panel confirm jumped");xr.panel=false;
    xr.cheekyMenuOpen=true;check(!jump(0) && !jump(GX_A),"Cheeky confirm jumped");xr.cheekyMenuOpen=false;
    check(!jump(0) && !jump(GX_LCLICK|GX_A) && !jump(GX_A),"chord became jump on release");
    check(!jump(0) && jump(GX_A),"gameplay jump failed to rearm");
    std::puts("PASS native confirm preserved in VR menus, held confirm on return, fresh gameplay jump and right-only input");
    weaponFeedback(0,0,false,GetTickCount64());
    xr.actions.psvr2=xr.actions.questSystem=false;
    check(foot(0,GX_LCLICK)==0,"other controller duck disabled");
    stealthOnFoot=false;
    std::puts("PASS L3 duck suppression, trainer open/close and fresh right-stick gesture");
    seatSeated=true; scriptVehicle=3;
    xr.running=xr.anchored=true; xr.state=XR_SESSION_STATE_FOCUSED;
    xr.frame=xr.hudHandFrame=10; xr.hudHandMask=3; xr.markerVehicle=17;
    xr.barTargets[0]=gx_bike::point(-.28,.80,-.35);
    xr.barTargets[1]=gx_bike::point(.28,.80,-.35);
    float bikeTrigger=0;
    auto read=[&](double distance,float l,float r,float trigger,float throttle) {
        const auto now=GetTickCount64();crouchReportMs=xr.markerTick=xr.last_pose_tick=now;
        xr.hudGrip[0]=xr.bikeVisualGrip[0]=xr.barTargets[0];
        xr.hudGrip[1]=xr.barTargets[1];xr.hudGrip[1].x+=distance;
        xr.bikeVisualGrip[1]=xr.hudGrip[1];
        GxInput in{};in.active_hands=3;in.head_valid=1;in.head=gx_bike::point(0,1.4,0);
        in.grip[0]=l;in.grip[1]=r;in.trigger[1]=trigger;in.stick[0][1]=throttle;
        xr.vehicle_grip(in);
        bikeTrigger=in.trigger[1];
        check(in.stick[0][1]==throttle,"left stick throttle changed");
        return in.grip[1];
    };
    xr.actions.psvr2=!quest;xr.actions.questSystem=quest;
    xr.actions.triggerActive=xr.actions.gripActive=3;
    auto brakeSweep=[&](int vehicle){
        auto now=GetTickCount64();
        check(driverBrake.read(vehicle,now)==0,"unexpected brake before squeeze");
        HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(gx_sense::Channel),replayChannel.c_str());
        auto* ch=static_cast<gx_sense::Channel*>(MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(gx_sense::Channel)));
        check(ch!=nullptr,"test haptic channel");
        gx_sense::put(ch->signature,gx_sense::version);gx_sense::put(ch->epoch,1);
        gx_sense::put(ch->ready,1);gx_sense::put(ch->heartbeat,uint32_t(now));
        xr.senseBridge.close();xr.drivingGain=1;xr.nextHapticGain=now+1000;
        for(float value:{.05f,.35f,1.f,.4f,0.f}){
            now=GetTickCount64();
            crouchReportMs=xr.markerTick=xr.wheelTick=carReport.tick=now;
            GxInput in{};in.active_hands=3;in.head_valid=1;in.trigger[0]=value;
            const float throttle=vehicle==21 ? .8f : 0.f;
            in.trigger[1]=throttle;
            xr.finish_input(in);
            check(in.trigger[0]==0 && in.trigger[1]==throttle && driverBrake.read(vehicle,GetTickCount64())==value &&
                  in.grip[1]==0 && !xr.carControls.aiming() && !bikeAimVehicle,
                  "braking leaked host aim, equipped a weapon or lost analog travel");
        }
        check(xr.senseBridge.active==!quest,"unexpected haptic route on brake");
        if(!quest && vehicle==17){
            gx_sense::Frame f{};
            check(gx_sense::snapshot(*ch,f) && f.brakePull==5,"game brake lost progressive L2 resistance");
        }
        xr.senseBridge.close();UnmapViewOfFile(ch);CloseHandle(mapping);
        check(driverBrake.read(vehicle+1,now)==0,"brake crossed vehicles");
    };
    read(.07,1,1,0,0);check(xr.barHeld==3 && !bikeAimVehicle,"two-hand grip");
    brakeSweep(17);
    read(.07,0,0,0,0);
    check(read(.21,0,1,0,1)==0 && !bikeAimVehicle,"grip alone drew in bike toggle mode");
    check(read(.21,0,1,.8f,1)==1 && !bikeTrigger && xr.barHeld==1 && bikeAimVehicle==17,"bike draw chord");
    check(read(.07,0,0,.8f,1)==1 && !bikeTrigger,"bike chord fired before release");
    check(read(.07,0,0,0,0)==1 && bikeAimVehicle==17,"bike aim was not latched");
    xr.actions.psvr2=!quest;xr.actions.questSystem=quest;
    xr.actions.gripActive=xr.actions.triggerActive=3;
    GxInput heldAim{};heldAim.active_hands=3;
    xr.finish_input(heldAim);
    xr.driveStickSettingCheck=GetTickCount64()+10000;xr.actions.stickActive=1;
    heldAim.stick[0][1]=.8f;xr.finish_input(heldAim);
    check(drivebyTarget.readStick(17,GetTickCount64())==.8f && heldAim.stick[0][1]==.8f,"missing original stick before script claim");
    xr.finish_input(heldAim);check(heldAim.stick[0][1]==.8f && drivebyTarget.readStick(17,GetTickCount64())==.8f,
        "armed bike lost stock throttle after the script read");
    heldAim.stick[0][1]=-.7f;xr.finish_input(heldAim);
    check(heldAim.stick[0][1]==-.7f && drivebyTarget.readStick(17,GetTickCount64())==-.7f &&
          drivebyTarget.readStick(18,GetTickCount64())==2.f && drivebyTarget.readStick(17,GetTickCount64()+150)==2.f,"bike brake or ownership");
    xr.driveStickEnabled=false;heldAim.stick[0][1]=1;xr.finish_input(heldAim);
    check(heldAim.stick[0][1]==1 && drivebyTarget.readStick(17,GetTickCount64())==2.f,"disabled setting kept driving");
    xr.driveStickEnabled=true;
    check(xr.drivebyOwner==17,"latched bike weapon did not acquire right aim");
    GxFrame riderFrame{};riderFrame.reference=gx_panel::identity();
    const double bikeCamera[16]={1,0,0,0, 0,0,1,0, 0,-1,0,0, 10,20,30,1};
    GxHandTargets aimHands{};aimHands.valid_mask=2;aimHands.local[1].qy=-std::sqrt(.5);aimHands.local[1].qw=std::sqrt(.5);
    hand_world(riderFrame,bikeCamera,aimHands);
    float bikeRay[6]{};
    drivebyTarget.publish(17,aimHands.world[1],300);
    check(drivebyTarget.read(17,bikeRay,301) && std::abs(bikeRay[3]-bikeRay[0]-100)<.001 &&
          std::abs(bikeRay[4]-bikeRay[1])<.001 && std::abs(bikeRay[5]-bikeRay[2])<.001,"bike side aim in world space");
    check(!drivebyTarget.claimFire(17,bikeRay,301) && drivebyTarget.consumeTrigger(17,302) &&
          drivebyTarget.claimFire(17,bikeRay,303) && !drivebyTarget.consumeTrigger(17,450),"directed shot ownership handshake");
    const auto liveTime=GetTickCount64(); drivebyTarget.publish(17,aimHands.world[1],liveTime);
    drivebyTarget.claimFire(17,bikeRay,liveTime);
    GxInput fired{};fired.active_hands=3;fired.trigger[1]=.9f;
    xr.finish_input(fired);
    check(fired.trigger[1]==0 && (fireInput(GetTickCount64())&2) &&
          drivebyTarget.claimFire(17,bikeRay,GetTickCount64()),"bike shot leaked forward or lost controller trigger");
    xr.actions.psvr2=false;
    check(read(.07,0,0,.9f,1)==1 && bikeTrigger==.9f,"bike fresh trigger did not fire");
    read(.07,0,0,0,0);
    check(read(.07,0,1,.8f,1)==0 && !bikeAimVehicle && !bikeTrigger && xr.barHeld==1,"bike holster near bar");
    read(.07,0,0,0,0);
    check(read(.07,0,1,.9f,0)==0 && xr.barHeld==3 && bikeTrigger==.9f,"bike bar priority");
    read(.07,0,0,0,0);
    // Both hands latched. An answered call can arrive without a takeout button
    // or stick movement. Start with a right-hand squeeze still physically held.
    xr.actions.psvr2=!quest;xr.actions.questSystem=quest;
    reportBikePhone(17,GetTickCount());
    check(!gameBikePhone(18,GetTickCount()) && !gameBikePhone(17,GetTickCount()+200),"stale or unrelated phone owner");
    GxInput phoneInput{};phoneInput.sequence=77;phoneInput.active_hands=3;phoneInput.head_valid=1;
    phoneInput.grip[1]=1;phoneInput.trigger[1]=.9f;phoneInput.buttons=GX_B|GX_Y;
    phoneInput.stick[1][0]=.8f;
    xr.finish_input(phoneInput);
    check(bikePhoneVehicle==17 && xr.barHeld==1 && !phoneInput.grip[1] && !phoneInput.trigger[1] &&
          !xr.drivebyOwner && phoneInput.buttons==(GX_B|GX_Y) && phoneInput.stick[1][0]==.8f,
          "answered call lost left grip, navigation or exit, or retained virtual R1");
    GxHandTargets phoneHand{};phoneHand.local[1]=gx_bike::point(.32,1.11,-.4);
    GxPose visual[2]={gx_panel::identity(),xr.barTargets[1]};
    skinVehicle=17;skinLease=GetTickCount64();xr.hudHandMask=3;
    riderFrame.eyes[0]=riderFrame.eyes[1]=gx_panel::identity();
    xr.hudGrip[1]=phoneHand.local[1];
    xr.route_hand_targets(riderFrame,bikeCamera,phoneHand,visual);
    check(phoneHand.valid_mask==2 && !(skinHandMask&2) && visual[1].x==phoneHand.local[1].x &&
          visual[1].y==phoneHand.local[1].y && std::isfinite(phoneHand.world[1][12]),"fitted bike hid or pinned the phone wrist");
    skinVehicle=0;
    bikeReport.vehicle=17;bikeReport.tick=GetTickCount64();xr.markerVehicle=0;
    read(.07,0,1,.8f,0);
    check(bikePhoneVehicle==17 && !bikeTrigger,"missing grip geometry dropped the phone");
    xr.markerVehicle=17;bikeReport={};read(.07,0,0,0,0);
    read(.07,1,0,0,0);read(.07,0,0,0,0); // restore the left grip after marker loss
    reportBikePhone(0,GetTickCount());read(.07,0,1,.8f,0);
    check(!bikePhoneVehicle && xr.barHeld==1 && !bikeAimVehicle && !bikeTrigger,"held squeeze survived phone close");
    read(.07,0,0,0,0);read(.07,0,1,0,0);check(xr.barHeld==3,"fresh post-call regrip");
    read(.07,0,0,0,0);read(.575,0,1,.8f,0);check(bikeAimVehicle==17,"fresh post-call draw");
    gx_support105::Snapshot browsingPhone{};
    browsingPhone.sequence=77;browsingPhone.mask=3;browsingPhone.owners[1]=gx_hand_context::PHONE;
    xr.supportPublication=&browsingPhone;
    phoneInput.grip[1]=0;phoneInput.trigger[1]=0;phoneInput.buttons=GX_RCLICK;xr.finish_input(phoneInput);
    check(bikePhoneVehicle==17 && !bikeAimVehicle && !xr.drivebyOwner && !phoneInput.grip[1],"manual phone failed to release gun");
    check(recentPhoneReport(bikeHostHandset.load(),17,GetTickCount()) &&
          !recentPhoneReport(bikeHostHandset.load(),18,GetTickCount()) &&
          !recentPhoneReport(bikeHostHandset.load(),17,GetTickCount()+200),"host handset identity or expiry");
    browsingPhone.owners[1]=gx_hand_context::FREE;phoneInput.buttons=GX_Y;xr.finish_input(phoneInput);
    check(!bikePhoneVehicle && phoneInput.buttons==GX_Y && !xr.bikePhoneRelease,"stowed phone kept exit or right hand");
    check(!bikeHostHandset.load(),"closed app still requesting a task");
    xr.supportPublication=nullptr;
    std::puts("PASS bike incoming call and manual phone, fitted wrist, neutral release, re-grip, draw and exit input");
    xr.bikeChord=false;
    check(read(.591,0,1,.8f,1)==1 && !bikeTrigger && bikeAimVehicle==17 && xr.barHeld==1,"bike hold draw fired");
    check(read(.07,0,1,0,0)==1 && read(.07,0,1,.8f,1)==1 && bikeTrigger==.8f,"held bike aim and fresh trigger");
    check(read(.07,0,0,.8f,1)==0 && !bikeTrigger && !bikeAimVehicle,"bike hold release");
    read(.07,0,0,0,0);
    xr.gripLatchEnabled=false;
    check(read(.19,0,1,0,0)==0 && !bikeAimVehicle,"near miss equipped");
    read(.19,0,0,0,0);
    read(.07,0,1,0,0);check(xr.barHeld==3,"hold steering grip");
    read(.07,0,0,0,0);check(xr.barHeld==1,"hold-mode release");
    check(read(.575,0,1,0,1)==1 && bikeAimVehicle==17,"bike hold mode independent of steering");
    seatSeated=false;read(.575,0,1,1,0);
    check(!bikeAimVehicle && !xr.barHeld && !bikeTrigger,"clear and suppress on dismount");
    read(.575,0,0,0,0);
    seatSeated=true;scriptVehicle=0;
    gx_car::Rim rim;rim.center=gx_panel::identity();rim.normal=gx_bike::point(0,0,1);
    double angle=0;
    check(std::abs(rim.measure(gx_bike::point(.26,0,.08),angle)-std::hypot(.08,.08))<1e-6 && angle==0,
          "wheel-plane distance/angle");
    check(rim.measure(gx_bike::point(0,0,0),angle)>.19 && !std::isfinite(angle),"hub must not steer or capture");
    xr.reset_wheel(21);xr.gripLatchEnabled=true;
    float delivered=0;
    auto carRead=[&](float right,double miss,unsigned tracked=3u,float r2=0.f){
        auto now=GetTickCount64();carReport={21,true,false,now};carDriverTick=now;xr.wheelTick=now;
        for(unsigned h=0;h<2;++h)xr.trackedWheel.point[h]={.18*std::cos(xr.wheelAngle[h]),.18*std::sin(xr.wheelAngle[h])};
        xr.wheelTracked=tracked;xr.rimDistance[0]=.06;xr.rimDistance[1]=miss;
        GxInput in{};in.active_hands=tracked;in.grip[1]=right;
        in.trigger[1]=r2;in.stick[0][1]=.73f;xr.vehicle_grip(in);
        check(in.stick[0][1]==.73f,"car throttle stick changed");
        delivered=in.trigger[1];
        return in.grip[1];
    };
    check(carRead(1,.13,3,.8f)==0 && xr.carControls.held==2 && delivered==.8f,"grab while accelerating");
    check(carRead(0,.13,3,.8f)==0 && xr.carControls.held==2,"wheel toggled on");
    xr.actions.psvr2=!quest;xr.actions.questSystem=quest;
    brakeSweep(21);
    DriverBrake handoff;
    check(!handoff.route(21,3,.8f,1000),"missing script swallowed LT");
    handoff.read(21,1001);
    check(handoff.route(21,1,.8f,1002) && handoff.route(21,0,.5f,1003) &&
          handoff.read(21,1004)==.5f && !handoff.route(21,0,0,1005),"mid-brake steering release");
    check(!handoff.route(21,1,.5f,1150) && !handoff.read(21,1151),"expired brake consumer");
    std::puts("PASS bike and car analog L2 brake isolated from host LT and weapon equip");
    check(carRead(1,.20,3,.8f)==0 && !xr.carControls.aiming(),"pre-held accelerator equipped");
    carRead(1,.20,3,0);
    check(carRead(1,.20,3,.85f)==1 && !xr.carControls.held && !delivered,"draw just outside rim consumed R2");
    check(carRead(0,.13,3,.85f)==1 && !delivered,"releasing only grip fired");
    check(carRead(0,.13)==1 && !delivered,"draw did not stay equipped");
    check(carRead(0,.13,3,.85f)==1 && delivered==.85f,"deliberate shot blocked");
    check(carRead(0,.13,3,.8f)==1 && delivered==.8f,"sustained shot blocked");
    carRead(0,.10);
    check(carRead(1,.10,3,.9f)==0 && !delivered && !xr.carControls.held,"holster at rim fired or grabbed");
    check(carRead(1,.10)==0 && carRead(0,.10)==0 && !xr.carControls.held,"holster leaked to wheel");
    xr.carChord=false;
    check(carRead(1,.21,3,.85f)==1 && !delivered,"car hold drew and fired with pre-held throttle");
    carRead(1,.13);
    check(carRead(1,.13,3,.85f)==1 && delivered==.85f,"fresh pull while holding car aim");
    check(carRead(0,.13,3,.85f)==0 && !delivered && !xr.carControls.aiming(),"car hold holster");
    carRead(0,.13);xr.carChord=true;
    for(double miss:{.20,.34,.57}){
        check(carRead(1,miss)==0 && !xr.carControls.aiming(),"R1 alone drew weapon");
        carRead(0,miss);
    }
    xr.gripLatchEnabled=false;
    carRead(1,.10);
    check(carRead(1,.10)==0 && carRead(0,.10)==0 && !xr.carControls.held,"hold steering");
    check(carRead(1,.33,1,.9f)==0 && carRead(1,.33,3,.9f)==0,"tracking recovery drew from held buttons");
    carRead(0,.33);
    carRead(0,.33,1,0); // inactive actions really return zero
    check(carRead(1,.33,3,.9f)==0 && !xr.carControls.aiming(),"reconnected while physically holding chord");
    carRead(0,.30);
    check(carRead(1,NAN,3,.9f)==0 && !xr.carControls.aiming(),"unknown pose authorized aim");
    carRead(0,.30);
    check(carRead(0,.12,1,.8f)==0 && delivered==.8f,"unarmed tracking loss interrupted throttle");
    carRead(0,.22);
    check(carRead(1,.22,3,.8f)==1 && !delivered,"one-frame chord in hold mode");
    carDriverTick=0;seatSeated=false;
    auto footRead=[&](float grip,float trigger,unsigned active){
        GxInput in{};in.active_hands=3;in.grip[1]=grip;in.trigger[0]=in.trigger[1]=trigger;
        xr.vehicle_grip(in,active,active);return in;
    };
    auto heldExit=footRead(1,.8f,3);
    check(!heldExit.grip[1] && !heldExit.trigger[1] && !heldExit.trigger[0],"held input leaked out of car");
    footRead(0,0,0);
    heldExit=footRead(1,.9f,3);
    check(!heldExit.grip[1] && !heldExit.trigger[1] && !heldExit.trigger[0],"inactive actions falsely rearmed after exit");
    footRead(0,.1f,3);
    check(footRead(1,0,3).trigger[1]==0 && footRead(0,.9f,3).trigger[1]==.9f,"fresh on-foot input");
    seatSeated=true;xr.reset_wheel(21);carRead(0,.1);
    float gameTrigger=0,gameStick=0;
    auto frame=[&](float r1,float r2,float throttle=0.f){
        const auto now=GetTickCount64();carReport.tick=xr.wheelTick=now;
        GxInput in{};in.active_hands=3;in.grip[1]=r1;in.trigger[1]=r2;
        in.stick[0][1]=throttle;xr.finish_input(in);gameTrigger=in.trigger[1];gameStick=in.stick[0][1];
        return fireInput(GetTickCount64());
    };
    xr.actions.psvr2=!quest;xr.actions.questSystem=quest;
    xr.actions.gripActive=xr.actions.triggerActive=3;
    xr.rimDistance[1]=.21;
    check(frame(1,.8f)==(4|8|16|32),"rider did not receive consumed draw chord");
    float aimRay[6]{};
    const double sideAim[16]={0,1,0,0,0,0,1,0,-1,0,0,0,12,23,34,1};
    drivebyTarget.publish(21,sideAim,1234);
    check(drivebyTarget.read(21,aimRay,1240) && aimRay[0]==12 && aimRay[3]==112 && aimRay[4]==23 &&
          aimRay[5]==34 && !drivebyTarget.read(17,aimRay,1240) && !drivebyTarget.read(21,aimRay,1400),"side aim, owner or freshness");
    drivebyTarget.publish(21,nullptr,1240);
    check(!drivebyTarget.read(21,aimRay,1240),"lost right hand retained a target");
    drivebyTarget.publish(21,sideAim,1241);
    const auto carTime=GetTickCount64();
    drivebyTarget.publish(21,sideAim,carTime);
    check(!drivebyTarget.claimFire(21,aimRay,carTime),"car acknowledged a shot before taking over R2");
    check(frame(0,0,.8f)==(4|8|16),"rider did not receive persistent aim");
    check(gameStick==.8f && drivebyTarget.readStick(21,GetTickCount64())==.8f,"car accelerator before script claim");
    check(drivebyTarget.claimFire(21,aimRay,GetTickCount64()),"car did not acknowledge R2 ownership");
    check(frame(0,.8f,-.7f)==(2|4|8|16),"rider did not receive deliberate shot");
    check(gameStick==-.7f && drivebyTarget.readStick(21,GetTickCount64())==-.7f,"car brake while firing");
    check(gameTrigger==0,"car leaked a second camera-directed shot");
    frame(0,0);
    check(frame(1,.8f)==(4|8|32),"rider did not receive consumed holster chord");
    frame(0,0);
    check(!drivebyTarget.read(21,aimRay,1242) && drivebyTarget.readStick(21,GetTickCount64())==2.f,"holster retained aim or throttle");
    check(!fireInput(GetTickCount64()+130),"stale fire permission");
    gx_support105::Snapshot phone{};
    phone.sequence=50;phone.mask=3;phone.owners[1]=gx_hand_context::PHONE;
    xr.supportPublication=&phone;
    GxInput browsing{};browsing.sequence=51;browsing.active_hands=3;
    browsing.stick[0][1]=.8f;browsing.stick[1][0]=.75f;
    int hostPhone=0;
    auto phoneStick=[&](){xr.finish_input(browsing);return drivebyTarget.readPhoneStick(hostPhone,GetTickCount64());};
    check(phoneStick()==.8f && hostPhone && browsing.stick[1][0]==.75f && !xr.drivebyOwner,
          "phone throttle required a weapon or consumed navigation");
    browsing.stick[0][1]=-.7f;
    check(phoneStick()==-.7f && hostPhone && drivebyTarget.readStick(21,GetTickCount64())==2.f,"phone brake or weapon isolation");
    phone.owners[1]=gx_hand_context::FREE;
    check(phoneStick()==-.7f && !hostPhone,"closed phone retained ownership");
    phone.owners[1]=gx_hand_context::PHONE;browsing.sequence=54;
    check(phoneStick()==-.7f && !hostPhone,"stale hand ownership reused");
    check(drivebyTarget.readPhoneStick(hostPhone,GetTickCount64()+150)==2.f,"stale left stick reused");
    xr.driveStickEnabled=false;check(phoneStick()==2.f,"setting disabled");xr.driveStickEnabled=true;
    xr.actions.stickActive=2;check(phoneStick()==2.f,"inactive left stick");xr.actions.stickActive=3;
    xr.panel=true;check(phoneStick()==2.f,"UI consumed stick");xr.panel=false;
    xr.state=XR_SESSION_STATE_VISIBLE;check(phoneStick()==2.f,"lost focus kept throttle");xr.state=XR_SESSION_STATE_FOCUSED;
    xr.supportPublication=nullptr;
    std::puts("PASS phone throttle, brake, navigation, close, focus and settings");
    xr.actions.psvr2=!quest;
    float trigger=0;
    for(unsigned side=0;side<2;++side){
        gx_car::Controls controls;
        auto hand=gx_bike::point(side ? .18 : -.18,0,.22);
        bool pocket[2]{};pocket[side]=rim.sidePocket(hand,side);
        check(pocket[side] && !rim.sidePocket(hand,1-side),"incorrect nine/three pocket");
        double distances[2]{};distances[side]=rim.measure(hand,angle);
        float squeeze[2]{};squeeze[side]=1;
        controls.update(squeeze,trigger,1u<<side,distances,true,100,pocket);
        check(!controls.held && !squeeze[side],"approach leaked grip");
        hand.z=.18;distances[side]=rim.measure(hand,angle);squeeze[side]=1;
        controls.update(squeeze,trigger,1u<<side,distances,true,115,pocket);
        check(controls.held==(1u<<side) && !controls.aiming(),"side approach failed to grab");
    }
    carReport.tick=GetTickCount64()-500;
    GxInput stale{};stale.active_hands=3;stale.grip[1]=1;xr.vehicle_grip(stale);
    check(!stale.grip[1] && !xr.carControls.held && !current_car(GetTickCount64()).engine,"stale car fell through to aim/rumble");
    carRead(0,.1);
    // Match a real parked wheel in the same world-to-XR mapping the host uses.
    GxFrame handFrame{};handFrame.reference=gx_panel::identity();
    const double camera[16]={1,0,0,0, 0,0,1,0, 0,-1,0,0, 10,20,30,1};
    xr.panelPlacements.vehicleValid=1;xr.panelPlacements.vehicle=gx_panel::identity();
    xr.carEntered=GetTickCount64()-600;carReport.measured=true;
    float geom[]={10.02f,20.50f,29.75f,0,1,0};std::copy_n(geom,6,carReport.geometry);
    GxHandTargets targets{};targets.valid_mask=3;targets.reserved=3;
    xr.hudGrip[1]=gx_bike::point(.27,-.25,-.48);
    xr.gripClock[1]=.43f;xr.carControls.held=2;xr.locate_car_wheel(handFrame,camera,targets);
    check(xr.measuredRim && wheelPalmVehicle==21 && xr.gripClock[1]==0.f && targets.valid_mask==1 && targets.reserved==3 && std::abs(xr.wheelAngle[1])<1e-4,
          "tracked override still targets the attached wrist or affects the map");

    // Replay the failure: every close R1 squeeze was routed as a wheel grab
    // in the bridge, while GTA rendered a pistol. Inspect the actual host input.
    xr.reset_wheel(21);xr.gripLatchEnabled=true;
    for(double miss:{.122381,.136695,.123112,.100691,.102796,.0243744,.131343,.121026,.0769755,.139031}){
        check(carRead(1,miss)==0 && carRead(0,miss)==0 && xr.carControls.held==2,"toggle leaked native R1");
        check(carRead(0,.4)==0 && xr.carControls.held==2,"moving away pulled wrist off wheel");
        check(carRead(1,miss)==0 && carRead(0,miss)==0 && !xr.carControls.held,"release leaked native R1");
    }
    xr.wheelAngle[1]=3.14159265358979323846/6;
    carRead(1,.08);carRead(0,.08);
    const float initialClock=carCommand.clock[1];
    xr.wheelAngle[1]-=.4;carRead(0,.08);
    check(std::abs(carCommand.clock[1]-initialClock+.4)<.0001,"visible grasp did not rotate with steering");
    // The helper refreshes the car lease. Set the new model travel after that
    // refresh, then evaluate the next input with the same physical angle.
    carReport.travelDegrees=180;
    GxInput steady{};steady.active_hands=3;xr.vehicle_grip(steady);
    check(std::abs(carCommand.clock[1]-initialClock+.4)<.0001,"wheel travel refresh moved a stationary grip");
    carRead(1,.08);carRead(0,.08);
    // Feed the final game input through a real release, grip at the right ear,
    // stick selection away from the ear, and release. Repeat with drive-by latched.
    auto earRead=[&](bool bike,bool ear,float grip,float trigger,float choice){
        auto now=GetTickCount64();crouchReportMs=xr.markerTick=xr.wheelTick=xr.last_pose_tick=now;
        carReport=bike ? CarReport{} : CarReport{21,true,false,now};carDriverTick=bike ? 0 : now;
        scriptVehicle=bike ? 3 : 0;xr.markerVehicle=bike ? 17 : 0;
        xr.wheelTracked=xr.hudHandMask=3;xr.hudHandFrame=xr.frame;xr.rimDistance[1]=.48;
        xr.hudGrip[1]=ear ? gx_bike::point(.18,1.39,.09) : gx_bike::point(.5,1.08,-.48);
        xr.bikeVisualGrip[1]=xr.hudGrip[1];GxInput in{};in.size=sizeof(in);in.version=1;
        in.active_hands=3;in.head_valid=1;in.head=gx_bike::point(0,1.4,0);
        in.grip[1]=grip;in.trigger[1]=trigger;in.stick[1][0]=choice;
        xr.vehicle_grip(in);
        check(in.stick[1][0]==choice,"selection stick consumed by driving");
        return in;
    };
    for(bool bike:{false,true}){
        xr.carChord=xr.bikeChord=true;xr.gripLatchEnabled=true;
        earRead(bike,false,0,0,0);earRead(bike,true,0,0,0);
        check(earRead(bike,true,1,0,0).grip[1]==1 && xr.shoulderGrip,"native wheel never saw the shoulder press");
        overlay.version=2;overlay.row_count=8;overlay.visible=1;xr.set_overlay(overlay);
        auto selecting=earRead(bike,false,1,.9f,.8f);
        check(selecting.grip[1]==1 && selecting.trigger[1]==0 && !xr.carControls.aiming() && !bikeAimVehicle,
              "wheel selection drew or fired");
        check(earRead(bike,false,0,0,.8f).grip[1]==0 && !xr.shoulderGrip,"native wheel never saw release");
        overlay.visible=0;xr.set_overlay(overlay);
        earRead(bike,false,1,0,0);earRead(bike,false,1,.9f,0);earRead(bike,false,0,0,0);
        check(earRead(bike,true,0,0,0).grip[1]==0 && (bike ? bikeAimVehicle.load()==17 : xr.carControls.aiming()),
              "equipped virtual grip hid native release");
        check(earRead(bike,true,1,0,0).grip[1]==1 && xr.shoulderGrip,"armed weapon wheel failed");
        earRead(bike,false,1,0,.85f);check(earRead(bike,false,0,0,0).grip[1]==0,"armed wheel failed to confirm");
        check(earRead(bike,false,0,0,0).grip[1]==1,"selection discarded equipped state");
        earRead(bike,false,1,.9f,0);earRead(bike,false,0,0,0);
        check(!bikeAimVehicle && !xr.carControls.aiming(),"regular holster chord failed after right-ear selection");
        xr.carChord=xr.bikeChord=false;
        earRead(bike,true,0,0,0);
        check(earRead(bike,true,.55f,0,0).grip[1]==.55f && xr.shoulderGrip,"hold mode took the initial ear squeeze");
        check(earRead(bike,true,.9f,0,0).grip[1]==.9f && !bikeAimVehicle && !xr.carControls.aiming(),
              "hold mode aimed during wheel selection");
        earRead(bike,false,.9f,0,.85f);
        check(earRead(bike,false,0,0,0).grip[1]==0 && !xr.shoulderGrip,"hold mode missed wheel confirmation");
    }
    std::puts("PASS car and bike right-shoulder weapon wheel, selection, release and equipped chord");
    // A quarter turn clockwise, including fore/aft movement, yields right lock.
    gx_car::Controls turn; turn.held=3;
    double angles[2]{}; float axis=0;
    auto move=[&](double radians,double depth){
        for(unsigned h=0;h<2;++h){
            double side=h ? .18 : -.18;
            rim.measure(gx_bike::point(side*std::cos(radians),side*std::sin(radians),depth),angles[h]);
        }
        turn.steer(21,3,angles,axis);
    };
    move(0,0);check(axis==0,"initial grab steered");
    move(0,.25);check(axis==0,"depth steered");
    move(-.785398,0);check(axis>.49 && axis<.51,"clockwise steering reversed or doubled");
    turn.held=2;move(-1.570796,0);check(axis>.99,"one hand cannot steer");
    turn.held=0;axis=-.42f;move(0,0);check(axis==-.42f,"unheld wheel consumed thumbstick");
    constexpr double pi=3.14159265358979323846;
    for(double sign:{-1.,1.}){
        turn={};turn.held=3;move(0,0);
        move(sign*pi/2,0);move(sign*2*pi/3,0);
        check(std::abs(axis+sign)<1e-5,"overtravel failed to hold full lock");
        move(sign*(2*pi/3-.035),0);
        check(std::abs(axis)<.99 && std::abs(axis)>.96,"steering stuck on first return from lock");
        move(sign*pi/3,0);check(std::abs(std::abs(axis)-.5)<1e-5,"discontinuous return from lock");
        move(0,0);check(std::abs(axis)<1e-5,"overtravel shifted physical neutral");
        move(-sign*pi/4,0);check(std::abs(axis-sign*.5)<1e-5,"opposite turn retained overtravel");
    }
    auto angleMatches=[](float value,double expected){return std::abs(value-expected)<1e-5;};
    check(angleMatches(gx_car::gripAngle(-pi+.04,0),pi) && angleMatches(gx_car::gripAngle(-.04,1),0),"lost 9/3 targets");
    check(angleMatches(gx_car::gripAngle(5*pi/6+.06,0),5*pi/6) && angleMatches(gx_car::gripAngle(pi/6-.06,1),pi/6),
          "lost 10/2 targets");
    check(angleMatches(gx_car::gripAngle(pi/3,1),pi/3),"intentional intermediate grip changed");
    check(angleMatches(gx_car::gripAngle(pi/6,0,true),5*pi/6) &&
          angleMatches(gx_car::gripAngle(pi/6,0,false),pi/6),"estimated neutral left-hand grab crossed the shaft");
    // Re-enter a measured car with its projected centre to the left of both
    // controllers. Exercise the published game command, including pose occlusion.
    xr.actions.questSystem=quest;xr.actions.psvr2=!quest;
    xr.reset_wheel(21);xr.measuredRim=true;xr.gripLatchEnabled=true;
    auto drive=[&](double radians,double across,double up,float left,float right,unsigned poses=3){
        const auto now=GetTickCount64();carReport={21,true,true,now};carDriverTick=xr.wheelTick=now;
        xr.wheelTracked=poses;xr.carSteering=true;
        for(unsigned h=0;h<2;++h){
            const double x=h ? .18 : -.18;
            auto& p=xr.trackedWheel.point[h];
            if(poses&(1u<<h)){
                p={across+x*std::cos(radians),up+x*std::sin(radians)};
                xr.wheelAngle[h]=std::atan2(p.y,p.x);xr.rimDistance[h]=.09;xr.wheelHandTick[h]=now;
            }
        }
        GxInput in{};in.active_hands=3;in.grip[0]=left;in.grip[1]=right;xr.vehicle_grip(in);
        return carCommand;
    };
    drive(0,.20,.02,0,0);
    auto both=drive(0,.20,.02,1,1);
    // Reproduce an offset between the tracking origin and the visible rim.
    // Returning from either stop must reduce the game command on the first sample.
    for(double sign:{1.,-1.}){
        for(double degrees:{30.,60.,90.,120.}) drive(sign*degrees*pi/180,.20,.02,0,0);
        auto lock=carCommand;
        auto reverse=drive(sign*118*pi/180,.20,.02,0,0);
        for(double degrees:{90.,60.,30.,0.}) drive(sign*degrees*pi/180,.20,.02,0,0);
        std::printf("two-hand replay left/right clock=%.3f/%.3f lock=%.3f reverse=%.3f neutral=%.3f\n",
            both.clock[0],both.clock[1],lock.turn,reverse.turn,carCommand.turn);
        check(std::abs(lock.turn+sign)<1e-5 && std::abs(reverse.turn+sign*118./120)<1e-5 &&
              std::abs(carCommand.turn)<1e-5,"offset two-hand lock, reversal or neutral failed");
    }
    check(both.held==3 && angleMatches(both.clock[0],pi) && angleMatches(both.clock[1],0),
          "measured Quest re-entry crossed left grasp or missed three o'clock");
    drive(0,.20,.02,0,0);
    auto shifted=drive(0,.11,.09,0,0);
    check(std::abs(shifted.turn)<1e-5,"translating two Quest grips steered");
    for(double a:{-.35,-.70,-.45,-.1,0.}){
        auto c=drive(a,.11,.09,0,0);
        check(std::abs(c.turn+a/(pi/2))<1e-5 && std::abs(gx_loco::wrap(c.clock[1]-a))<1e-5,
              "physical Quest rim rotation diverged from direct steering or rendered clock");
    }
    auto lost=drive(0,.11,.09,0,0,1);
    check(lost.held==3 && std::abs(lost.turn)<1e-5,"brief Quest optical loss dropped grip or turned");
    auto recovered=drive(-.5,.11,.09,0,0);
    check(recovered.held==3 && std::abs(recovered.turn)<1e-5,"Quest reacquisition jumped");
    xr.wheelHandTick[1]=GetTickCount64()-200;
    check(drive(-.5,.11,.09,0,0,1).held==1,"expired Quest position retained grip");
    xr.reset_wheel(21);drive(0,.20,.09,0,0);
    auto high=drive(0,.20,.09,1,1);
    check(angleMatches(high.clock[0],5*pi/6) && angleMatches(high.clock[1],pi/6),"Quest lost ten/two grip on re-entry");
    xr.reset_wheel(21);xr.gripLatchEnabled=false;
    drive(0,.11,0,0,0);drive(0,.11,0,0,1);
    auto single=drive(-pi/4,.11,0,0,1);
    check(single.held==2 && std::abs(single.turn-.5)<1e-5,"one Quest hand using an offset centre failed to steer");
    check(std::abs(drive(0,.11,0,0,1).turn)<1e-5,"one-handed Quest wheel failed to centre");
    check(drive(0,.11,0,0,0,1).held==0,"optical grace overrode a physical hold-mode release");
    // Feed opposing render and XR distances into the real acquisition and weapon router.
    auto pickup=[&](float depth,double xrMiss,unsigned age,unsigned mask,double elevation=0.){
        xr.reset_wheel(21);xr.carSteering=true;xr.gripLatchEnabled=false;xr.carChord=true;
        GxInput in{};in.active_hands=3;
        auto now=GetTickCount64();carReport={21,true,true,now};carDriverTick=xr.wheelTick=now;
        xr.wheelTracked=3;xr.rimDistance[0]=xr.rimDistance[1]=xrMiss;
        xr.trackedWheel.point[0]={-.18,.12};xr.trackedWheel.point[1]={.18,.12};
        const float x=float(.18*std::cos(elevation)),y=float(.18*std::sin(elevation));
        float points[]={-x,y,depth,x,y,depth};
        float values[3]{};wheelPalmVehicle=21;
        check(carPalmCommand(21,values,true,90,mask,now-age,points,now)&4,"Quest rider never requested render contact");
        xr.vehicle_grip(in);
        in.grip[0]=in.grip[1]=1;xr.vehicle_grip(in);
        return carCommand;
    };
    auto onRim=pickup(.012f,.309,0,3);
    check(onRim.held==3 && angleMatches(onRim.clock[0],pi) && angleMatches(onRim.clock[1],0),
          "visible palms on rim rejected using stale XR centre or captured wrong clock");
    auto upper=pickup(.012f,.309,0,3,pi/6);
    check(upper.held==3 && angleMatches(upper.clock[0],5*pi/6) && angleMatches(upper.clock[1],pi/6),
          "upper palm contact lost its measured clock");
    check(pickup(.30f,.018,0,3).held==0,"hand behind rim captured from controller estimate");
    check(pickup(-.30f,.018,0,3).held==0,"hand beyond rim captured from controller estimate");
    check(pickup(.01f,.018,110,3).held==0 && pickup(.01f,.018,0,1).held==1,
          "expired draw or missing right palm authorized pickup");
    xr.gripLatchEnabled=true;
    xr.reset_wheel(0);xr.actions.questSystem=quest;xr.actions.psvr2=!quest;
    std::printf("PASS %s neutral re-entry, side and upper grips, translated hands, return to center and tracking dropout\n",quest ? "Quest" : "PSVR2");
    float wheelValues[3]{};
    carReport.vehicle=21;
    gx_car::Command request{21,2,1000,.25f,{3.14f,0.f}};
    check(!publishCarCommand(request) && !readCarCommand(22,wheelValues,true,1001),"wrong car claimed direct steering");
    check(readCarCommand(21,wheelValues,true,1002)==2 && wheelValues[0]==.25f && wheelValues[2]==0.f,
          "game driver cannot read right-hand wheel state");
    request.tick=1003;
    check(publishCarCommand(request),"fallback thumbstick and direct driver both active");
    check(readCarCommand(21,wheelValues,true,1124)==0 && !publishCarCommand(request),"stale driver retained steering");
    publishCarCommand({});
    check(!readCarCommand(21,wheelValues,true,1125),"released hand still drove car");
    turn={};turn.held=2;
    angles[1]=0;turn.steer(21,2,angles,axis,180);
    angles[1]=-pi/2;turn.steer(21,2,angles,axis,180);
    check(std::abs(axis-.5f)<1e-5,"per-model wheel travel ignored");
    readCarCommand(21,wheelValues,false,1126,180);
    readCarCommand(22,wheelValues,false,1127,50);
    check(carReport.travelDegrees==180,"other vehicle changed effective wheel travel");
    gx_car::Controls leftRadio;
    double distances[]={.08,.12};float grips[]={1,0};
    leftRadio.update(grips,trigger,3,distances,true,100);
    grips[0]=0;leftRadio.update(grips,trigger,3,distances,true,120);
    distances[0]=.50;grips[0]=1;leftRadio.update(grips,trigger,3,distances,true,160);
    check(!leftRadio.held && grips[0]==1,"far left radio reach trapped by toggle");
    xr.carControls.held=2;
    gx_bike::BassFrame bass{{{.25f,62},{.65f,130}}};
    auto sound=bass.forGrips(xr.carControls.held);
    check(sound.side[0].amplitude==0 && sound.side[1].hz==130,"released car hand received engine audio");
    xr.carControls.held=0;sound=bass.forGrips(xr.carControls.held);
    check(sound.side[0].amplitude==0 && sound.side[1].amplitude==0,"wheel release did not silence engine");
    std::puts("PASS both full-lock reversals and neutral return, model-specific travel, clock targets and direct steering handoff");
    std::puts("PASS car draw/holster chord, fresh R2 fire, stale input, exit neutral and rider guard bits");
    std::puts("PASS car wheel capture, native grab/aim handoff, hold and toggle, missed grips and tracking loss");
    std::puts("PASS bike and car weapon toggle and hold, fresh trigger, left stick throttle, re-grip and dismount");
}

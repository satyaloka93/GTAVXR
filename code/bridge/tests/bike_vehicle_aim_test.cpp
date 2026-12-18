// Runs the release bridge's input path without opening an XR session or launching GTA.
#include "../session.h"
#include "../locomotion.h"
#include "../scope_scene_105.h"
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
            gx_scope_scene::State scene;
            const double dt=1000./hz;
            const int64_t period=1000000000LL/hz;
            scene.sample(54,.1f,.9949874f,0,100);
            scene.present(true,false,102,1.);
            gx_scope_scene::Axis raw{0,1,0};
            auto start=scene.direction(54,9,raw,110);
            ::check(std::abs(start.x-.1)<1e-6,"entry did not use last world rifle direction");
            scene.present(false,true,112,1.);
            for(int n=1;n<=hz;n++){
                double a=.0009*std::sin(n*8*6.2831853/hz);
                auto view=scene.direction(54,9,{std::sin(a),std::cos(a),0},112+uint64_t(dt*n));
                if(n>hz/2)::check(std::abs(view.x)<.0004,"stationary camera tremor");
            }
            auto sweep=scene.direction(54,9,{.5,std::sqrt(.75),0},1200);
            ::check(std::abs(sweep.x-.5)<1e-7,"deliberate pan delayed");
            scene.reset();scene.sample(54,.1f,.9949874f,0,1300);
            scene.present(true,false,1302,1.);
            ::check(scene.direction(55,10,raw,1310).x==0,"scope reused another rifle's entry");
            scene.present(false,false,1312,1.);
            ::check(scene.direction(54,9,raw,1315).x==0,"scope remembered a menu frame");
            for(unsigned rear:{0u,1u}){
                // The supported solve replaces a level entry one frame later.
                const double a=19.6*.01745329252;
                gx_scope_scene::Axis solved{std::sin(a),std::cos(a),0};
                double pair[2][16]{};
                for(auto& m:pair){
                    m[0]=solved.y;m[1]=-solved.x;m[4]=solved.x;m[5]=solved.y;
                    m[10]=m[15]=1;m[12]=3;m[13]=5;
                }
                pair[1-rear][12]+=.35*solved.x;pair[1-rear][13]+=.35*solved.y;
                scene.reset();
                scene.sample(54,0,1,0,2000);
                scene.present(true,false,2000,1.);
                scene.direction(54,9,raw,2010);
                scene.present(false,true,2011,1.);
                scene.align(pair,3,2020);
                ::check(scene.direction(54,9,solved,2020).y>.99999,"support changed the entry view");
                scene.align(pair,3,2030);
                ::check(scene.aligned() && std::abs(pair[rear][4])<1e-7 &&
                        std::abs(pair[rear][12]-3)<1e-7 && std::abs(pair[rear][13]-5)<1e-7 &&
                        std::abs(pair[1-rear][12]-3)<1e-7 && std::abs(pair[1-rear][13]-5.35)<1e-7,
                        "entry correction moved the pivot or distorted the pair");
                ::check(std::abs(scene.direction(54,9,solved,2040).x-solved.x)<1e-7,"pan frozen after alignment");
                scene.align(pair,3,2200);
                scene.direction(54,9,raw,2200);
                ::check(scene.aligned() && std::abs(pair[rear][4]+solved.x)<1e-6,
                        "rendering hitch discarded alignment mid-panel");
                scene.align(pair,1,2210);
                ::check(!scene.aligned(),"scope kept stale correction after tracking loss");
                scene.present(true,false,2220,1.);
                ::check(!scene.aligned(),"scope correction survived release");
            }
            for(double zoom:{.6,1.}){
                // Replay opposed pans with a quantized game-world solve. Check
                // the change in frame step as well as position at the reversal.
                scene.reset();scene.sample(54,0,1,0,3000);
                scene.present(true,false,3000,zoom);
                scene.direction(54,9,raw,3010);
                scene.present(false,true,3011,zoom);
                double pair[2][16]{};
                scene.align(pair,3,3020);scene.direction(54,9,raw,3020);
                scene.align(pair,3,3021);
                double pos=0,prevStep=0,peakStepChange=0;
                for(int i=1;i<=hz*4;++i){
                    double yaw=i<3*hz ? .015*std::sin(i*6.283185307/(3*hz)) : 0;
                    double q=std::round(yaw/.0008)*.0008;
                    const auto v=scene.direction(54,9,{std::sin(q),std::cos(q),0},3020+uint64_t(i*dt));
                    double step=v.x-pos;
                    peakStepChange=std::max(peakStepChange,std::abs(step-prevStep));
                    prevStep=step;pos=v.x;
                    ::check(std::abs(pos-yaw)<.0015,"pan or reversal fell behind the scene");
                }
                ::check(peakStepChange<.00046 && std::abs(pos)<.00001,"full zoom pan stepped or drifted");
                gx_scope_steady::Hand hand;
                double peak=0;
                for(int i=1;i<=hz*2;++i){
                    double yaw=.0035*std::sin(i*8*6.2831853/hz);
                    hand.sample({.3*std::sin(yaw),0,0,0,std::sin(yaw/2),0,std::cos(yaw/2)},i*period,zoom,true);
                    if(i>hz)peak=std::max(peak,std::abs(2*hand.steady.qy));
                }
                ::check(peak<(zoom==1.?.00032:.0009),"native pose jitter under magnification");
                gx_scope_steady::Hand settle;
                settle.sample({0,0,0,0,0,0,1},period,zoom,true);
                double lastYaw=0;
                int response=0;
                for(int i=1;i<=2*hz;++i){
                    double desired=i<=hz ? .012 : 0.;
                    settle.sample({.30*desired,0,0,0,std::sin(desired/2),0,std::cos(desired/2)},(i+1)*period,zoom,true);
                    double yaw=2*std::atan2(settle.steady.qy,settle.steady.qw);
                    if(!response && yaw>=.012*.90)response=int(dt*i+.5);
                    ::check((i<=hz ? yaw>=lastYaw : yaw<=lastYaw) && yaw>=0 && yaw<=.0120001,
                            "settling overshoot or reversal");
                    ::check(std::abs(settle.steady.x-.30*yaw)<1e-7,"position and turn settled differently");
                    lastYaw=yaw;
                }
                ::check(lastYaw<.00001 && (zoom==1. ? response>=365 && response<=415 : response>=205 && response<=245),
                        "native settling time or recenter drift");
                std::printf("Native scope %d Hz strength %.2f, 90 percent in %d ms\n",hz,zoom,response);
                if(zoom==1. && hz==90){
                    gx_scope_steady::Hand moving;
                    const double speed=25.*3.141592653589793/180.;
                    for(int n=0;n<=hz;++n){
                        const double angle=speed*n/hz;
                        moving.sample({0,0,0,0,std::sin(angle*.5),0,std::cos(angle*.5)},(n+1)*period,zoom,true);
                    }
                    const double delay=1000*(1.-2*std::atan2(moving.steady.qy,moving.steady.qw)/speed);
                    ::check(delay>106 && delay<116,"medium pan delay outside response window");
                    std::printf("Native 25 deg/s 90 Hz pan delay %.2f ms\n",delay);
                }
                gx_scope_steady::Hand stalled;
                stalled.sample({0,0,0,0,0,0,1},period,zoom,true);
                stalled.sample({.001,0,0,0,.00175,0,.99999847},period+156000000,zoom,true);
                ::check(stalled.steady.qy<.0005,"hitch bypassed native smoothing");
                hand.sample({.10,0,0,0,std::sin(.15),0,std::cos(.15)},(2*hz+1)*period,zoom,true);
                ::check(std::abs(hand.steady.qy-std::sin(.15))<1e-6,"native sweep delayed");
            }
            // Compare the final displayed direction with the same game-world input,
            // independent of any smoothing already applied to the controllers.
            for(bool aligned:{false,true}){
                double baseline=0.;
                for(int percent:{0,100}){
                    scene.reset();
                    scene.sample(54,0,1,0,4000);scene.present(true,false,4000,1.);
                    scene.direction(54,9,raw,4010);
                    scene.present(false,true,4011,1.,percent*.01);
                    double pair[2][16]{};
                    if(aligned){
                        scene.align(pair,3,4020);scene.direction(54,9,raw,4020);
                        scene.align(pair,3,4021);
                    }
                    double peak=0.;
                    for(int i=1;i<=hz*2;++i){
                        const double yaw=.002*std::sin(i*8.*6.283185307/hz);
                        auto view=scene.direction(54,9,{std::sin(yaw),std::cos(yaw),0},4021+uint64_t(i*dt));
                        if(i>hz)peak=std::max(peak,std::abs(view.x));
                    }
                    if(!percent)baseline=peak;
                    else ::check(peak<baseline*.66,"slider did not steady displayed scope direction");
                    const auto sweep=scene.direction(54,9,{.5,std::sqrt(.75),0},6040);
                    ::check(std::abs(sweep.x-.5)<1e-7,"slider delayed a large displayed pan");
                    if(hz==90)std::printf("Scope display aligned=%u extra=%d peak_deg=%.6f\n",
                                           unsigned(aligned),percent,peak*57.2957795);
                }
            }
            for(bool native:{false,true}){
                for(double zoom:{.40,.783043,.796119,.812718,1.}){
                    double previousPeak=1.;
                    for(int percent:{0,50,100}){
                        gx_scope_steady::Hand hand;
                        double peak=0.;
                        for(int n=0;n<=3*hz;++n){
                            const double yaw=.0035*std::sin(n*8.*6.283185307/hz);
                            hand.sample({0,0,0,0,std::sin(yaw/2),0,std::cos(yaw/2)},
                                        (n+1)*period,zoom,native,-1.,percent*.01);
                            if(n>=2*hz)peak=std::max(peak,std::abs(2*hand.steady.qy));
                        }
                        if(percent){
                            if(zoom>.40)::check(peak<previousPeak*.8,"slider failed to reduce maximum zoom tremor");
                            else ::check(peak==previousPeak,"slider affected lower zoom");
                        }
                        if(native && hz==90 && zoom==1.)
                            std::printf("Full zoom: %d%% extra, tremor peak %.6f degrees\n",percent,peak*57.2957795);
                        previousPeak=peak;
                        if(native){
                            hand.sample({0,0,0,0,std::sin(.15),0,std::cos(.15)},(3*hz+2)*period,zoom,true,-1.,percent*.01);
                            ::check(std::abs(hand.steady.qy-std::sin(.15))<1e-6,"slider delayed a deliberate sweep");
                        }
                    }
                }
            }
            // A two-degree correction at the zoom seen in the user's A/B run.
            // Measure time to half travel as well as high-frequency tremor.
            {
                int baselineMs=0;
                for(int percent:{0,100}){
                    gx_scope_steady::Hand hand;
                    int halfMs=0;
                    constexpr double zoom=.796119;
                    scene.reset();
                    scene.sample(54,0,1,0,5000);scene.present(true,false,5000,zoom);
                    scene.direction(54,9,{0,1,0},5010);
                    scene.present(false,true,5011,zoom,gx_scope_steady::highZoomAmount(zoom,percent*.01));
                    double pair[2][16]{};
                    scene.align(pair,3,5020);scene.direction(54,9,{0,1,0},5020);scene.align(pair,3,5021);
                    for(int n=0;n<=hz*3;++n){
                        double yaw=n ? .034906585 : 0.;
                        hand.sample({.4*std::sin(yaw),0,0,0,std::sin(yaw/2),0,std::cos(yaw/2)},
                                    (n+1)*period,zoom,true,-1.,percent*.01);
                        double solved=2*std::atan2(hand.steady.qy,hand.steady.qw);
                        const auto view=scene.direction(54,9,{std::sin(solved),std::cos(solved),0},
                                                        5021+uint64_t(n*dt));
                        if(!halfMs && std::atan2(view.x,view.y)>=yaw*.5 && n)
                            halfMs=int(dt*n+.5);
                    }
                    ::check(halfMs>0,"scope failed to settle");
                    if(!percent)baselineMs=halfMs;
                    else ::check(halfMs>=baselineMs+100,"scope slider failed on a deliberate two-degree correction");
                    if(hz==90)std::printf("Recorded zoom, 2-degree correction, slider %d, half travel %d ms\n",percent,halfMs);
                }
            }
            double jitter[2]{},supportJitter[2]{};
            for(unsigned tight:{0u,1u}){
                gx_scope_steady::Hand hand;
                gx_scope_steady::Hand primary,fore;
                gx_scope_steady::SupportLine line;
                double inputEnergy=0,outputEnergy=0,lineEnergy=0;
                for(int i=0;i<=2*hz;++i){
                    double angle=.0035*std::sin(2*3.141592653589793*8*i/hz);
                    GxPose raw{0,0,0,0,std::sin(angle*.5),0,std::cos(angle*.5)};
                    hand.sample(raw,int64_t(i+1)*1000000000/hz,tight);
                    GxPose rear{};rear.qw=1;
                    GxPose front=rear;front.x=.5*std::sin(angle);front.z=-.5*std::cos(angle);
                    primary.sample(rear,hand.time,tight);fore.sample(front,hand.time,tight);
                    auto support=fore.steady;
                    line.apply(0,primary.steady,support,tight);
                    if(i>hz){
                        inputEnergy+=angle*angle;
                        outputEnergy+=std::pow(2*std::atan2(hand.steady.qy,hand.steady.qw),2);
                        lineEnergy+=std::pow(std::atan2(support.x,-support.z),2);
                    }
                }
                jitter[tight]=std::sqrt(outputEnergy/inputEnergy);
                supportJitter[tight]=std::sqrt(lineEnergy/inputEnergy);
            }
            // Slower wrist sway and two-hand positional tremor at native base and maximum zoom.
            for(double zoom:{.60,1.}){
                gx_scope_steady::Hand hand,fore;gx_scope_steady::SupportLine line;
                double rawEnergy=0,gripEnergy=0,supportEnergy=0;
                for(int i=0;i<4*hz;++i){
                    const double rad=.012*std::sin(2*3.141592653589793*2*i/hz);
                    GxPose p{};p.qy=std::sin(rad*.5);p.qw=std::cos(rad*.5);
                    hand.sample(p,(i+1)*period,zoom);
                    GxPose rear{};rear.qw=1;
                    auto front=rear;front.x=.4*std::sin(rad);front.z=-.4*std::cos(rad);
                    fore.sample(front,(i+1)*period,zoom);
                    front=fore.steady;line.apply(0,rear,front,zoom);
                    if(i>hz){
                        rawEnergy+=rad*rad;
                        gripEnergy+=std::pow(2*std::atan2(hand.steady.qy,hand.steady.qw),2);
                        supportEnergy+=std::pow(std::atan2(front.x,-front.z),2);
                    }
                }
                const double residual=std::sqrt(std::max(gripEnergy,supportEnergy)/rawEnergy);
                std::printf("SCOPE %d Hz at %.0f%% strength, worst two-Hz sway %.1f%%\n",hz,zoom*100,100*residual);
                ::check(residual<(zoom==1 ? .19 : .53),"scope retained excess slow sway");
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
                double expected=std::max(6*(1-.58*zoom),6.-1.25);
                ::check(std::abs(hold-expected)<.04 && std::abs(supportHold-expected)<.02,"scope returned to full travel while held");
                std::printf("SCOPE %d Hz %.0f%% zoom: 6 deg sweep and hold, grip %.2f deg, two-hand line %.2f deg\n",hz,zoom*100,hold,supportHold);
            }
            ::check(jitter[1]<.05 && supportJitter[1]<.05 && jitter[0]>.53 && jitter[0]<.56,"scope tremor or zoom response");
            std::printf("SCOPE two-hand residual at full zoom %.1f%%\n",100*supportJitter[1]);
            std::printf("SCOPE replay %d Hz, residual 8 Hz tremor wide %.1f%% tight %.1f%%\n",hz,100*jitter[0],100*jitter[1]);
        }
        Session s{L"Local\\GTAVXR.OfflineAimReplay"};s.begun=s.visible=s.anchored=true;s.state=XR_SESSION_STATE_FOCUSED;s.space=(XrSpace)10;
        s.head_space=(XrSpace)11;s.scopePanelEye.swap=(XrSwapchain)12;
        s.scopePanelWidth=1920;s.scopePanelHeight=1080;
        for(unsigned eyes:{1u,2u,3u}){
            for(double width:{60.,80.,110.}){
                GxScopePanel request{sizeof(request),1,eyes,0,width,1.};
                ::check(s.set_scope_panel(&request),"scope request rejected");
                XrCompositionLayerQuad quad{};
                s.scope_panel_layer(quad);
                ::check(quad.space==s.head_space && quad.pose.position.x==0 && quad.pose.position.y==0 &&
                    quad.pose.position.z==-1 && quad.pose.orientation.w==1 && quad.pose.orientation.x==0 &&
                    quad.pose.orientation.y==0 && quad.pose.orientation.z==0 &&
                    quad.eyeVisibility==gx_scope_panel::visibility(eyes) && quad.subImage.swapchain==s.scopePanelEye.swap,
                    "scope centre, orientation, eye or image changed");
                s.reset_frame_presentation();
            }
        }
        std::puts("PASS headset-centred scope quad for all three eye masks and three widths");
        {
            unsigned char object[0x48]{},info[0x60]{},snapshot[0x40]{};
            const unsigned weapon=0x05fc3c11;
            auto obj=reinterpret_cast<uintptr_t>(object),data=reinterpret_cast<uintptr_t>(info);
            const unsigned group=0xb7bbd827;
            std::memcpy(object+0x40,&data,sizeof(data));std::memcpy(info+0x10,&weapon,sizeof(weapon));
            std::memcpy(info+0x5c,&group,sizeof(group));
            std::memcpy(snapshot,&obj,sizeof(obj));
            double raw[]={0.,1.,0.},right[3]{},forward[3]{},up[3]{};
            std::memcpy(snapshot+0x28,raw,sizeof(raw));
            auto time=GetTickCount64();
            gx_scope_scene::scene.reset();gx_scope_scene::scene.sample(weapon,.1,std::sqrt(.99),0,time);
            gx_scope_scene::scene.present(true,false,time,1.);
            ::check(gx_scope_scene::snapshotBasis(snapshot,right,forward,up) && std::abs(forward[0]-.1)<1e-7 &&
                    up[2]>.999999 && std::abs(right[2])<1e-8,"native snapshot missed barrel or tilted horizon");
            gx_scope_scene::scene.reset();
            std::puts("PASS native snapshot camera reads matching world rifle and levels reticle");
        }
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
        ::check(std::abs(grip.local[1].qy-std::sin(.125*.01745329252))<1e-7,"native scope changed physical grip");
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
    static void landingReplay(){
        using namespace gx_bike;
        for(auto source:{DrivingSource::Stereo,DrivingSource::Revs,DrivingSource::Silent}){
            for(unsigned held:{1u,2u,3u}){
                Landing jump;
                const BassFrame stereo{{{.18f,62},{.24f,95}}};
                const auto road=drivingFrame(source,stereo,.6f,.4f,1,held);
                auto sample=[&](uint64_t t,float gain=1.f){
                    auto out=road;jump.apply(out,t,gain);return out;
                };
                jump.update(1,100,0,0,held,100);
                jump.update(1,140,1,1,held,140);
                ::check(!jump.update(1,180,0,0,held,180) && !jump.landed,"short bump produced a landing");
                for(uint64_t t=200;t<600;t+=40){
                    jump.update(1,t,1,t>400?-9.f:1.f,held,t);
                    auto muted=sample(t);
                    ::check(!muted.side[0].amplitude && !muted.side[1].amplitude,"airborne road noise");
                }
                ::check(jump.update(1,600,0,0,held,600),"missing touchdown");
                ::check(!jump.update(1,600,0,0,held,612),"repeated telemetry retriggered landing");
                auto hit=sample(615),gap=sample(668),rebound=sample(710),rest=sample(820),disabled=sample(615,0);
                for(unsigned h=0;h<2;++h){
                    ::check(rest.side[h].amplitude==road.side[h].amplitude &&
                            disabled.side[h].amplitude==road.side[h].amplitude,"road or mute lost after landing");
                    if(held&(1u<<h))
                        ::check(hit.side[h].amplitude>.7f && gap.side[h].amplitude==0 &&
                                rebound.side[h].amplitude>.2f && rebound.side[h].amplitude<hit.side[h].amplitude,
                                "missing suspension thud/gap/rebound");
                    else ::check(!hit.side[h].amplitude && !rebound.side[h].amplitude,"impact on released hand");
                }
                const auto hard=jump.strength;
                jump.update(1,640,1,-2,held,640);
                jump.update(1,720,1,-2,held,720);
                ::check(!jump.update(1,780,0,0,held,780),"landing chatter");
                jump.update(1,900,1,-2,held,900);jump.update(1,980,1,-2,held,980);
                ::check(jump.update(1,1040,0,0,held,1040) && jump.strength<hard,"soft drop strength");
                jump.update(1,1080,1,-4,held,1080);jump.update(1,1180,1,-4,held,1180);
                ::check(!jump.update(2,1260,0,0,held,1260) && !jump.airborne(),"vehicle change replayed impact");
                jump.update(2,1300,1,-8,held,1300);jump.update(2,1400,1,-8,held,1400);
                ::check(!jump.update(2,1400,1,-8,held,1570) && !jump.airborne(),"stale telemetry held air mute");
                jump.update(2,1600,1,-8,held,1600);jump.update(2,1680,1,-8,held,1680);
                ::check(!jump.update(2,1750,0,0,0,1750) && !jump.landed,"ungripped landing");
            }
        }
        std::puts("PASS vehicle airborne mute, grip ownership, speed-scaled rebound, stale input and chatter");
    }
    static void stormReplay(){
        using namespace gx_bike;
        gx_storm::publish(100,gx_storm::Thunder|gx_storm::RainTaps);
        ::check(gx_storm::current(999)==5 && !gx_storm::current(1000),"stale storm signal");
        gx_storm::publish(100,gx_storm::MuteThunder);
        ::check(gx_storm::current(120)==gx_storm::MuteThunder,"weather off did not mute thunder");
        gx_storm::publish(200,0);
        BassFrame mix{{{.36f,62},{.06f,80}}};
        for(int hz:{72,90,120}){
            gx_storm::Rumble storm;
            ::check(!storm.sample(90,false,{},3,1),"silent gamepad pulse produced thunder");
            for(int n=0;n<=hz/4;++n){
                ::check(storm.sample(100+1000*n/hz,false,mix,3,1),"missing stereo roll");
                auto& side=storm.output.side;
                ::check(side[0].amplitude>side[1].amplitude*2 && side[0].amplitude<=.080f &&
                    side[1].amplitude>0 && side[0].hz==62 && side[1].hz==80,"incorrect stereo envelope");
            }
            auto level=storm.output.side[0].amplitude;
            ::check(storm.sample(410,false,{},3,1) && storm.output.side[0].amplitude<level*.5f &&
                    storm.output.side[0].amplitude>0,"thunder did not roll off");
            for(int n=1;n<=hz/2;++n)storm.sample(410+1000*n/hz,false,{},3,1);
            ::check(!storm.active,"thunder failed to expire");
            std::swap(mix.side[0],mix.side[1]);
            ::check(storm.sample(950,false,mix,3,1) &&
                storm.output.side[0].amplitude<storm.output.side[1].amplitude,"right pan failed");
            std::swap(mix.side[0],mix.side[1]);
            ::check(!storm.sample(960,false,mix,3,0) && !storm.output.side[0].amplitude &&
                !storm.output.side[1].amplitude,"muted thunder still vibrated");
            ::check(storm.sample(970,true,mix,3,1),"vehicle roll missing");
            BassFrame road=mix;
            storm.mixRoad(road);
            ::check(road.side[0].amplitude<.36f && road.side[1].amplitude==.06f,
                "driving peak control changed quiet channel");
            ::check(storm.sample(980,true,mix,2,1) && !storm.output.side[0].amplitude,"released grip retained storm");
            ::check(!storm.sample(990,true,mix,0,1),"ungripped storm");
            road={{{.6f,116},{.4f,140}}};
            storm.sample(1000,true,mix,3,1);
            storm.mixRoad(road);
            ::check(road.side[0].amplitude==.6f && road.side[1].amplitude==.4f,"upper engine lost strength");
            ::check(!storm.sample(1200,true,{},3,1),"stale roll");
        }
        Session test{L"Local\\GTAVXR.OfflineStorm"};
        auto& a=test.actions;
        a.synced=true;a.activeMask=3;
        a.hands[0]=1;a.hands[1]=2;a.session=(XrSession)1;a.rumble=(XrAction)1;
        a.applyHaptic=apply;a.stopHaptic=stop;
        gx_storm::Rumble storm;
        storm.sample(100,false,mix,3,1);
        ::check(gx_haptic::stereo(a,test.senseBridge,storm.output,3) && pulses[0]==1 && pulses[1]==1 &&
            last[0].amplitude>last[1].amplitude && last[0].frequency==62 && last[1].frequency==80,
            "per-hand OpenXR thunder submission");
        a.recoilUntil[1]=GetTickCount64()+120;
        a.nextAudio[0]=a.nextAudio[1]=0;
        a.audio_rumble(storm.output);
        ::check(pulses[0]==2 && pulses[1]==1,"storm overrode recoil");
        a.recoilUntil[1]=0;
        for(auto signal : {storm.output,mix,engineRevs(.87f,.63f,1),BassFrame{{{.94f,86},{.94f,86}}},BassFrame{}}){
            for(unsigned held : {3u,1u,2u,0u}){
                auto& sense=test.senseBridge;
                auto expected=signal.forGrips(held);
                sense.active=true;sense.frame={};
                const auto before=a.continuousApplications;
                ::check(gx_haptic::stereo(a,sense,signal,held) && a.continuousApplications==before,
                        "Sense duplicated audio on XR");
                sense.active=false;
                a.nextAudio[0]=a.nextAudio[1]=0;
                ::check(gx_haptic::stereo(a,sense,signal,held),"OpenXR fallback rejected audio");
                for(unsigned h=0;h<2;++h){
                    const auto& side=expected.side[h];
                    ::check(std::abs(sense.frame.level[h]*.001f-side.amplitude)<.00051f &&
                        std::abs(float(sense.frame.hz[h])-side.hz)<=.5f,"Sense strength or pitch changed");
                    ::check(side.amplitude ? a.rumbling[h] && last[h].amplitude==side.amplitude &&
                        last[h].frequency==side.hz : !a.rumbling[h],"OpenXR fallback attenuated or leaked audio");
                }
            }
        }
        std::puts("PASS Sense to OpenXR handoff, stereo road, revs, landing, silence and grip isolation");
        a.stop_rumble();
        for(int i=0;i<2;++i){pulses[i]=stops[i]=0;last[i]={};}
        std::puts("PASS storm pan, decay, grip, OpenXR frequency and recoil priority at 72/90/120 Hz");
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
    native_xr::HapticTestRuntime::landingReplay();
    native_xr::HapticTestRuntime::stormReplay();
    native_xr::HapticTestRuntime::run();
    using namespace native_xr;
    using namespace gx_eye_chain;
    {
        Session session{L"Local\\GTAVXR.OfflineControlsReplay"};
        session.running=session.anchored=true;
        session.state=XR_SESSION_STATE_FOCUSED;
        auto& a=session.actions;
        a.psvr2=!quest;a.questSystem=quest;
        a.stickActive=a.triggerActive=a.gripActive=3;
        gx_loco::Mapping mapping;
        for(unsigned frame=0;frame<120;++frame){
            GxInput sample{};sample.size=sizeof(sample);sample.version=1;sample.head_valid=1;sample.active_hands=3;sample.sequence=frame+1;
            sample.stick[0][1]=.68f;
            sample.stick[0][0]=frame<60 ? .25f : -.25f;
            sample.trigger[1]=frame>=10 && frame<75 ? 1.f : 0.f;
            sample.buttons=(frame==35 || frame==75 || frame==90) ? GX_Y : 0;
            const auto before=sample;
            a.remap.apply(sample,!quest,false,0,quest);
            session.finish_input(sample);
            check(sample.stick[0][0]==before.stick[0][0] && sample.stick[0][1]==before.stick[0][1],
                  "on-foot movement changed during input routing");
            check(sample.trigger[1]==before.trigger[1] && (sample.buttons&GX_Y)==(before.buttons&GX_Y),
                  "on-foot trigger or Triangle/Y edge consumed");
            const auto pad=mapping.map(sample,frame/90.,false,false);
            check(pad.ly<0 && (frame<60 ? pad.lx>0 : pad.lx<0) &&
                  pad.y==(before.buttons ? 255 : 0) && pad.rt==(before.trigger[1] ? 255 : 0),
                  "on-foot virtual pad dropped movement or a button edge");
        }
        std::puts("PASS on-foot movement, Triangle/Y and trigger passthrough across 120 frames");
    }
    {
        using namespace gx_hand_context;
        gx_support105::Snapshot pub{};
        gx_prop::Hands props;
        GxInput in{};in.head_valid=1;in.active_hands=3;in.stick[0][1]=1;in.buttons=GX_Y;
        pub.epoch=9;pub.generation=10;pub.mask=3;
        int64_t time=1000000000;uint64_t tick=100;
        std::string trace;
        for(unsigned h=0;h<2;++h){
            pub.owners[h]=PHYSICS;pub.tokens[h]=709;
            auto& c=pub.hands[h];c.owner=PHYSICS;c.action=RELEASE;c.hand=h;
            c.input=HAND_GRIP_RELEASE;c.identityEpoch=pub.epoch;c.generation=pub.generation;
            c.targetId=709;c.targetRevision=1;c.canExecute=c.availabilityKnown=true;
            copyLabel(c.label,64,"Release object");copyLabel(c.binding,96,"Grip");
            in.grip[h]=1;
            auto frame=[&](double x,double y,unsigned valid=3,int ms=11){
                time+=ms*1000000LL;tick+=ms;
                pub.sequence=c.sequence=++in.sequence;
                const auto before=in;
                props.observe(&pub,in,3,quest,tick,[&](std::string line){trace=line;});
                GxPose visual[2]{};visual[h]={x,y,0,0,0,0,1};
                props.apply(valid,time,tick,visual);
                check(!std::memcmp(&in,&before,sizeof(in)),"prop tracking changed a button or axis");
                check(!props.hand[1-h].owner.id,"other hand acquired object");
                return visual[h];
            };
            frame(0,0);
            auto jitter=frame(.001,0);
            check(jitter.x>0 && jitter.x<.001 && !props.hand[h].moving,"stationary jitter");
            frame(0,0,0);
            check(!props.hand[h].last && frame(.01,0).x==.01,"missing hand inferred");
            check(frame(.011,0,3,90).x==.011 && props.hand[h].gaps==2,"stall blended across frames");
            check(frame(.40,0).x==.40 && props.hand[h].gaps==3,"tracking discontinuity");
            for(int k=1;k<=50;++k){
                double x=.4+.004*k,y=.09*std::sin(k*.06);
                auto v=frame(x,y);
                check(v.x==x && v.y==y,"deliberate hand movement delayed");
            }
            check(props.hand[h].translated,"translation missed");
            in.grip[h]=0;frame(.6,.1);
            check(!props.hand[h].owner.id && trace.find("gaps=3 translated=1")!=std::string::npos,"release retained stale motion");
            std::puts(trace.c_str());
            in.grip[h]=1;
            pub.owners[h]=MENU;frame(0,0);check(!props.hand[h].owner.id,"menu captured as a prop");
            pub.owners[h]=PHYSICS;frame(0,0);
            check(!gx_prop::held(pub,in.sequence+3,h).id,"stale hand claim");
            GxPose sample[2]{};props.apply(3,time+90000000,tick+90,sample);
            check(!props.hand[h].owner.id,"stale input lease survived");
            in.grip[h]=0;pub.owners[h]=FREE;
        }
        std::puts("PASS world-prop jitter, movement, gaps, control passthrough, ownership, release and timeout");
    }
    {
        auto& trace=gx_drive_trace::recorder;
        const uint64_t start=gx_drive_trace::clockUs();
        check(!trace.active() && trace.control(1,start)==30,"trace start");
        trace.device(quest?"Quest 3":"playstation_vr2","offline, test","left=test right=test");
        const wchar_t* folder=L".";
        const char* vehicle="42,DEMO,Bicycle,driver,5,.2,5,0,.7,2,.4,0,0";
        gx_drive_trace::Input in;in.controller=quest?2:1;in.vehicle=42;in.mode=2;in.held=3;
        in.sensitivity=100;in.target=.65;in.command=.3;in.settled=true;
        check(trace.poll(start,folder,vehicle,true)==1,"trace poll");
        uint64_t us=start;
        for(unsigned i=1;i<=180;++i){
            us+=i<=90?11111:22222;
            in.sequence=i;in.stamp=us-1500;in.tracked=i==42?1:3;
            if(i==98)check(trace.control(2,us)==29,"mark restarted trace");
            trace.frame(in,us,i,1000./90);
            if(i%4==0)check(trace.poll(us,folder,vehicle,true)==1,"early trace stop");
        }
        check(trace.control(1,start+29000000)==1,"repeated start extended trace");
        trace.frame(in,start+30000001,181,11);
        check(trace.poll(start+30000100,folder,vehicle,true)==-1 && !trace.active(),"trace expiry");
        const auto path=std::string("driving-")+std::to_string(start)+".csv";
        std::ifstream file(path);
        std::string line;std::getline(file,line);
        auto commas=std::count(line.begin(),line.end(),',');
        unsigned rows=0;
        while(std::getline(file,line) && line[0]!='#'){
            ++rows;
            check(std::count(line.begin(),line.end(),',')==commas,"malformed CSV");
            check(line.find(quest?"Quest 3,offline  test":"playstation_vr2,offline  test")!=std::string::npos,"missing headset");
            if(rows==42)check(line.find("lost_tracking")!=std::string::npos,"unflagged pose gap");
            if(rows==180)check(line.find("slow_pair")!=std::string::npos && line.find("45.000")!=std::string::npos,"missing FPS change");
        }
        check(rows==180 && line.find("marks=1")!=std::string::npos && line.find("queue_drops=0")!=std::string::npos,"missing trace or summary");
        file.close();std::remove(path.c_str());
        check(trace.control(1,start+31000000)==30 && trace.poll(start+31000000,nullptr,vehicle,false)==-2,"trace failure");
        std::puts("PASS driving trace timing, profiles, 90 to 45 pairs/s, grip loss, marker, CSV, expiry and save failure");
    }
    {
        using Guard=ready078::Continuity;
        Guard guard;
        pose075::Pose origin{.073,1.695,-.027,0,.6,0,.8};
        int64_t time=0;
        auto sample=[&](double x,double y,double z,double ipd=.064){
            time+=11111111;
            return guard.observe({pose075::Pose{x-ipd*.5,y,z},pose075::Pose{x+ipd*.5,y,z}},time,origin);
        };
        check(sample(.073,1.695,-.027)==Guard::Normal,"initial pose");
        check(guard.discontinuous({.34,-4.138,2.41},time+11111111),"predictive input jump");
        check(sample(.34,-4.138,2.41)==Guard::Wait && sample(.073,1.695,-.027)==Guard::Normal &&
            origin.y==1.695 && !guard.pending,"single bad pose must not recenter");
        check(sample(.34,-4.138,2.41)==Guard::Wait && sample(.44,-3.89,2.52)==Guard::Wait,"settle after jump");
        guard.lost();
        check(sample(.44,-3.89,2.52)==Guard::Wait && sample(.44,-3.89,2.52)==Guard::Wait &&
            sample(.44,-3.89,2.52,.2)==Guard::Wait,"lost or invalid stereo cannot confirm");
        check(sample(.44,-3.89,2.52)==Guard::Wait && sample(.44,-3.89,2.52)==Guard::Wait &&
            sample(.44,-3.89,2.52)==Guard::Rebase && std::abs(origin.y+3.89)<1e-6,"first LOCAL displacement");
        time+=5000000000LL;
        check(sample(0,0,0)==Guard::Wait && sample(0,0,0)==Guard::Wait && sample(0,0,0)==Guard::Rebase &&
            std::abs(origin.y)<1e-6 && std::abs(origin.x)<1e-6 && std::abs(origin.z)<1e-6 &&
            origin.qy==.6 && origin.qw==.8,"runtime return after loss of focus");
        for(int i=0;i<100;++i)check(sample(.025*i,-.01*i,0)==Guard::Normal,"walking and crouching");
        time+=3000000000LL;
        check(sample(0,0,0)==Guard::Normal && std::abs(origin.y)<1e-6,"walking during dashboard");
        std::puts("PASS XR origin jumps, transient outlier, stereo validation, focus, walking and crouching");
    }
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
    {
        using namespace gx_camera;
        float axes[3]{};
        const auto beforeMenu=nativeDuckBlockedUntil.load();
        const unsigned oldTriggers=xr.actions.triggerActive,oldSticks=xr.actions.stickActive;
        xr.actions.triggerActive=xr.actions.stickActive=3;
        auto sampleCamera=[&](float trigger,unsigned buttons=0,float pan=0,float tilt=0,float zoom=0){
            GxInput in{};in.active_hands=3;in.head_valid=1;in.trigger[1]=trigger;in.buttons=buttons;
            in.stick[1][0]=pan;in.stick[1][1]=tilt;in.stick[0][1]=zoom;
            crouchReportMs=GetTickCount64();xr.finish_input(in);
            return in;
        };
        auto readCamera=[&](int view){return missionCamera.poll(view,axes,GetTickCount64());};
        check(sampleCamera(.8f).trigger[1]==.8f && !readCamera(OpenGlasses),"idle camera captured gameplay");
        check(!sampleCamera(1).trigger[1] && readCamera(OpenGlasses)==Live,"held RT opened glasses");
        sampleCamera(0);
        check(!sampleCamera(1).trigger[1] && readCamera(OpenGlasses)==(Live|Press),"no open edge");
        check(!readCamera(Glasses),"open edge crossed view change");
        sampleCamera(1);sampleCamera(1);
        check(readCamera(Glasses)==Live,"opening also took a picture");
        sampleCamera(0);
        auto click=sampleCamera(0,GX_A,.8f,-.9f,1);
        check(!click.buttons && !click.stick[0][1] && !click.stick[1][0] && !click.stick[1][1],
              "camera axes escaped into movement");
        check(readCamera(Glasses)==(Live|Press) && axes[0]==.8f && axes[1]==.9f && axes[2]==-1,
              "missing shutter, pan, tilt or zoom");
        check(!(takeStealthControls(16|64|128|reportResults,GetTickCount64())&(1|4|8|16|32|64)),
              "shutter jumped, crouched, sprinted or confirmed results");
        sampleCamera(0,GX_A);check(readCamera(Glasses)==Live,"held A repeated");
        sampleCamera(0);sampleCamera(.9f);sampleCamera(0);
        check(readCamera(Glasses)==(Live|Press) && readCamera(Glasses)==Live,"short shutter lost or doubled");
        xr.panel=true;sampleCamera(1);check(!readCamera(Glasses),"panel leaked camera action");
        xr.panel=false;sampleCamera(1);check(readCamera(Glasses)==Live,"resume carried RT");
        readCamera(Phone);sampleCamera(0);
        check(sampleCamera(0,GX_A).buttons==GX_A && readCamera(Phone)==Live,"native phone A replaced");
        sampleCamera(0);
        check(sampleCamera(.9f,GX_A).buttons==GX_A && readCamera(Phone)==Live,"phone A and RT double press");
        sampleCamera(0);
        check(!sampleCamera(.9f).trigger[1] && readCamera(Phone)==(Live|Press),"phone RT shutter");
        readCamera(Off);
        check(!sampleCamera(.9f).trigger[1] && !sampleCamera(0).trigger[1] && sampleCamera(.9f).trigger[1]==.9f,
              "held trigger leaked on camera close or failed to re-arm");
        readCamera(Video);sampleCamera(0);
        sampleCamera(1,0,-.6f,.4f,-.3f);
        check(readCamera(Video)==Live && axes[0]==-.6f && axes[1]==-.4f && axes[2]==.3f,
              "video did not pan or sent a still shutter");
        xr.actions.remap.shiftLatch=true;
        sampleCamera(0,0,.5f);check(!readCamera(Video),"D-pad shift panned camera");
        xr.actions.remap.shiftLatch=false;readCamera(Off);
        missionCamera.reset();xr.actions.triggerActive=oldTriggers;xr.actions.stickActive=oldSticks;
        check(nativeDuckBlockedUntil.load()>beforeMenu,"VR menu did not start the normal duck guard");
        nativeDuckBlockedUntil=beforeMenu; // isolate the next no-menu locomotion replay
        Input timed;
        GxInput in{};in.active_hands=3;
        timed.poll(Glasses,axes,100);timed.route(in,true,2,3,101);
        in.trigger[1]=1;timed.route(in,true,2,3,102);
        in.trigger[1]=0;timed.route(in,true,0,3,103);
        check(timed.poll(Glasses,axes,104)==Live,"lost tracking retained a pending shutter");
        in.trigger[1]=1;timed.route(in,true,2,3,105);
        check(timed.poll(Glasses,axes,106)==Live,"held RT on reconnect");
        in.trigger[1]=0;timed.route(in,true,2,3,110);
        in.trigger[1]=1;timed.route(in,true,2,3,111);
        check(!timed.poll(Glasses,axes,260),"expired request replayed");
        in.trigger[1]=0;timed.route(in,true,2,3,261);
        in.trigger[1]=1;check(!timed.route(in,true,2,3,401) && in.trigger[1]==1,"stale camera consumed gameplay");
        std::puts("PASS mission camera open, release, shutter, phone, video, input isolation and expiry");
    }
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
    check(gait(0,.6f)==0 && takeStealthControls(16|64|reportApproach,GetTickCount64())==approachForward &&
          !takeStealthControls(16|64|reportApproach,GetTickCount64()+130),"walk report leaked into crouch or expired late");
    check(gait(0,1)==4 && takeStealthControls(16|64|reportApproach,GetTickCount64())==(approachForward|4),
          "forward sprint missing approach report");
    check(gait(.8f,.65f)==0 && !takeStealthControls(16|reportApproach,GetTickCount64()),"strafe started climb approach");
    xr.panel=true;
    check(!gait(0,1) && !takeStealthControls(16|reportApproach,GetTickCount64()),"panel started climb approach");
    xr.panel=false;
    std::puts("PASS forward report isolated from sprint, crouch, strafe, menu and stale inputs");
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
    auto results=[&](unsigned buttons,unsigned hands=3,int state=reportResults){
        GxInput in{};in.active_hands=hands;in.buttons=buttons;in.head_valid=1;
        xr.finish_input(in);
        check(in.buttons==buttons,"results changed ordinary menu input");
        return takeStealthControls(state,GetTickCount64())&(resultAccept|resultExpand);
    };
    check(!results(0) && results(GX_A,2,16|128|reportResults)==resultAccept &&
        !results(GX_A,2) && !results(GX_A,2),"continue repeated while held");
    seatSeated=true;
    check(!results(0) && results(GX_X,1)==resultExpand && !results(GX_X,1),"seated expand");
    check(!results(0) && results(GX_A)==resultAccept && !results(0) &&
        results(GX_X)==resultExpand && !results(0),"seated continue/expand");
    check(!results(GX_A|GX_X) && !results(GX_A) && !results(0),"chord leaked into continue");
    check(!results(GX_A,1) && !results(GX_A,3) && !results(0),"untracked hand accepted");
    check(!results(GX_X,3,16|128) && !results(0),"old companion received result input");
    trainer.visible=1;xr.set_overlay(trainer);
    check(!results(GX_A),"trainer confirmation reached results");
    trainer.visible=0;xr.set_overlay(trainer);
    check(!results(GX_A) && !results(0),"trainer close carried over");
    xr.cheekyMenuOpen=true;check(!results(GX_X),"Cheeky reached results");xr.cheekyMenuOpen=false;
    xr.panel=true;check(!results(0) && !results(GX_A),"panel reached results");xr.panel=false;
    xr.actions.remap.shiftLatch=true;check(!results(0) && !results(GX_X),"D-pad reached results");
    xr.actions.remap.shiftLatch=false;
    GxInput pulse{};pulse.active_hands=3;xr.sampleResultPress(pulse,true,1000);
    pulse.buttons=GX_X;xr.sampleResultPress(pulse,true,1001);
    pulse.buttons=0;xr.sampleResultPress(pulse,true,1002);
    check(takeStealthControls(reportResults,1041)==resultExpand && !takeStealthControls(reportResults,1042),
          "short tap lost or replayed across a vehicle tick");
    pulse.buttons=GX_A;xr.sampleResultPress(pulse,true,2000);
    check(!takeStealthControls(reportResults,2121),"stale result press");
    seatSeated=false;
    check(!jump(0) && jump(GX_A),"jump unavailable after results");
    std::puts("PASS endscreen A/X, seated and on foot, short tap, held release, tracking, overlays and legacy companion");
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
    float bikeTrigger=0, physicalLeftZ=0, stickSteer=0, observedSteer=0;
    auto read=[&](double distance,float l,float r,float trigger,float throttle) {
        const auto now=GetTickCount64();crouchReportMs=xr.markerTick=xr.last_pose_tick=now;
        xr.hudGrip[0]=xr.bikeVisualGrip[0]=xr.barTargets[0];
        xr.hudGrip[1]=xr.barTargets[1];xr.hudGrip[1].x+=distance;
        xr.bikeVisualGrip[1]=xr.hudGrip[1];
        xr.hudGrip[0].z+=physicalLeftZ;
        GxInput in{};in.stick[0][0]=stickSteer;in.active_hands=3;in.head_valid=1;in.head=gx_bike::point(0,1.4,0);
        in.grip[0]=l;in.grip[1]=r;in.trigger[1]=trigger;in.stick[0][1]=throttle;
        xr.vehicle_grip(in);
        observedSteer=in.stick[0][0];
        bikeTrigger=in.trigger[1];
        check(in.stick[0][1]==throttle,"left stick throttle changed");
        return in.grip[1];
    };
    xr.actions.psvr2=!quest;xr.actions.questSystem=quest;
    xr.actions.triggerActive=xr.actions.gripActive=3;
    auto brakeSweep=[&](int vehicle){
        auto& recording=gx_drive_trace::recorder;
        check(recording.control(1,gx_drive_trace::clockUs())==30,"vehicle trace did not arm");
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
            check(xr.traceInput.vehicle==vehicle && xr.traceInput.mode==(vehicle==17 ? 2u : 1u) &&
                  xr.traceInput.controller==(quest?2u:1u) && xr.traceInput.trigger[0]==value &&
                  xr.traceInput.held==(vehicle==17 ? 3u : 2u),"driving trace missed controller, brake, route or grips");
            check(in.trigger[0]==0 && in.trigger[1]==throttle && driverBrake.read(vehicle,GetTickCount64())==value &&
                  in.grip[1]==0 && !xr.carControls.aiming() && !bikeAimVehicle,
                  "braking leaked host aim, equipped a weapon or lost analog travel");
        }
        check(recording.poll(gx_drive_trace::clockUs(),nullptr,"",false)==-2,"vehicle trace did not reset");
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
    stickSteer=-.6f;
    for(int i=0;i<100;++i){
        xr.bikeInputMs=GetTickCount64()-11;
        if(i==32)physicalLeftZ=-.06f;
        read(.25,0,0,0,.8f);
    }
    check(xr.barHeld==1 && observedSteer>.84f && bikeAimVehicle==17,
          "left grip must steer while stick Y throttles and right hand aims");
    physicalLeftZ=stickSteer=0;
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
    {
        auto before=GetTickCount64()-285;
        carReport.tick=xr.wheelTick=before;
        GxInput stalled{};stalled.active_hands=3;stalled.trigger[1]=.85f;
        xr.vehicle_grip(stalled);
        check(xr.carControls.aiming() && stalled.grip[1]==1 && !stalled.trigger[1] && !xr.carControls.held,
              "stereo capture lost the driver weapon or delivered stale input");
        check(carRead(0,.13,3,.85f)==1 && !delivered,"held trigger fired across render stall");
        carRead(0,.13);
    }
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
    seatSeated=true;
    xr.carChord=false;
    xr.reset_wheel(21);passengerSeatTick=GetTickCount64();
    heldExit=footRead(1,.8f,3);
    check(!heldExit.grip[1] && !heldExit.trigger[1],"no neutral passenger sample");
    heldExit=footRead(1,.8f,3);
    check(heldExit.grip[1]==1 && !heldExit.trigger[1] && !heldExit.trigger[0],"passenger grip or trigger isolation");
    footRead(0,0,3);
    xr.reset_wheel(21);passengerSeatTick=GetTickCount64()-300;
    footRead(1,0,3);
    check(!footRead(1,0,3).grip[1],"stale passenger report bypassed exit guard");
    footRead(0,0,3);
    xr.reset_wheel(21);passengerSeatTick=GetTickCount64();
    footRead(1,0,0);
    check(!footRead(1,0,3).grip[1],"untracked passenger grip crossed handoff");
    footRead(0,0,3);
    check(footRead(1,0,3).grip[1]==1 && footRead(0,0,3).grip[1]==0,"passenger hold release");
    xr.carChord=true;xr.gripLatchEnabled=true;
    check(footRead(1,0,3).grip[1]==0 && footRead(0,0,3).grip[1]==0,"passenger RG alone equipped");
    auto draw=footRead(1,.8f,3);
    check(draw.grip[1]==1 && !draw.trigger[1],"passenger draw chord leaked");
    check(!footRead(0,.8f,3).trigger[1] && footRead(0,0,3).grip[1]==1,"passenger chord release");
    xr.gripLatchEnabled=false;
    check(footRead(1,0,3).grip[1]==1 && footRead(0,0,3).grip[1]==1,"passenger RG alone holstered");
    check(footRead(0,.8f,3).trigger[1]==.8f && footRead(0,0,3).grip[1]==1,"passenger fresh RT");
    auto putAway=footRead(1,.8f,3);
    check(!putAway.grip[1] && !putAway.trigger[1] && !footRead(0,0,3).grip[1],"passenger holster leaked");
    passengerSeatTick=0;footRead(0,0,3);
    std::puts("PASS passenger chord and hold modes independent of wheel latch");
    std::puts("PASS passenger grip handoff, stale reports, tracking loss and held trigger isolation");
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
    // Same car, different player. A passenger claim cannot use a driver's ray
    // or inherit a previous passenger's trigger ownership.
    carDriverTick=0;passengerSeatTick=GetTickCount64();
    frame(0,0);
    passengerRequest=(GetTickCount64()<<32)|451;
    check(frame(1,.8f)==4 && !gameTrigger,"passenger draw reached trigger consumer");
    check(frame(0,.8f)==4 && !gameTrigger,"passenger held draw became action");
    check(frame(0,0)==4 && xr.drivebyOwner==-451,"passenger did not own tracked input");
    drivebyTarget.publish(-451,sideAim,GetTickCount64());
    check(!drivebyTarget.claimFire(-451,aimRay,GetTickCount64()),"passenger accepted an unclaimed trigger");
    check(frame(0,.8f,-.7f)==6 && gameTrigger==0 && gameStick==-.7f &&
          drivebyTarget.claimFire(-451,aimRay,GetTickCount64()) && aimRay[3]==112 &&
          !drivebyTarget.claimFire(21,aimRay,GetTickCount64()),"passenger shot or driver isolation");
    drivebyTarget.publish(-451,nullptr,GetTickCount64());
    check(frame(0,.8f)==6 && gameTrigger>.7f && !drivebyTarget.claimFire(-451,aimRay,GetTickCount64()),
          "lost tracking swallowed passenger attack");
    passengerRequest=(GetTickCount64()<<32)|452;
    frame(0,.8f);
    check(!drivebyTarget.claimFire(-451,aimRay,GetTickCount64()) &&
          !drivebyTarget.claimFire(-452,aimRay,GetTickCount64()),"character inherited stale aim");
    frame(0,0);
    check(!(frame(1,.8f)&2) && !gameTrigger,"passenger holster reached trigger consumer");
    passengerRequest=0;passengerSeatTick=0;carDriverTick=GetTickCount64();
    frame(0,0);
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
        check(earRead(bike,false,0,0,-.8f).grip[1]==1 && xr.shoulderGrip,"release-frame sector missed");
        check(earRead(bike,false,0,0,-.8f).grip[1]==0 && !xr.shoulderGrip,"native wheel never saw release");
        overlay.visible=0;xr.set_overlay(overlay);
        earRead(bike,false,1,0,0);earRead(bike,false,1,.9f,0);earRead(bike,false,0,0,0);
        check(earRead(bike,true,0,0,0).grip[1]==0 && (bike ? bikeAimVehicle.load()==17 : xr.carControls.aiming()),
              "equipped virtual grip hid native release");
        check(earRead(bike,true,1,0,0).grip[1]==1 && xr.shoulderGrip,"armed weapon wheel failed");
        overlay.visible=1;xr.set_overlay(overlay);
        earRead(bike,false,1,0,.85f);check(earRead(bike,false,0,0,0).grip[1]==0,"armed wheel failed to confirm");
        for(int i=0;i<4;++i){
            auto out=earRead(bike,false,0,.8f,0);
            check(out.grip[1]==0 && out.trigger[1]==0 && xr.driverSelecting,"virtual draw or fire leaked into closing radial");
        }
        overlay.visible=0;xr.set_overlay(overlay);
        check(earRead(bike,false,0,0,0).grip[1]==0,"missing neutral gameplay sample after radial dismissal");
        check(earRead(bike,false,0,0,0).grip[1]==1 && !xr.driverSelecting,"selection discarded equipped state");
        earRead(bike,false,1,.9f,0);earRead(bike,false,0,0,0);
        check(!bikeAimVehicle && !xr.carControls.aiming(),"regular holster chord failed after right-ear selection");
        xr.carChord=xr.bikeChord=false;
        earRead(bike,true,0,0,0);
        check(earRead(bike,true,.55f,0,0).grip[1]==1 && xr.shoulderGrip,"hold mode took the initial ear squeeze");
        check(earRead(bike,true,.9f,0,0).grip[1]==1 && !bikeAimVehicle && !xr.carControls.aiming(),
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

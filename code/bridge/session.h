#pragma once
// Narrow descendant of Task075 session; incorporates078/080/123 proven corrections.
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_D3D11
#define XR_NO_PROTOTYPES
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <functional>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>
#include "graphics_sharpness.h"
#include "frame.h"
#include "native_frustum.h"
#include "readiness.h"
#include "xr_api004.h"
#include "xr_preopened.h"
#include "bridge.h"
#include "actions.h"
#include "mission_camera.h"
#include "story_cabinet.h"
#include "cheeky_host.h"
#include "hands.h"
#include "menu_bitmap.h"
#include "menu_style_bitmap.h"
#include "appearance_bridge.h"
#include "wrist.h"
#include "scope_source_cache.h"
#include "scope_source_api.h"
#include "scope_crop_gpu.h"
#include "scope_optic_math.h"
#include "scope_pupil.h"
#include "scope_crop_vs_bytes.h"
#include "scope_crop_ps_bytes.h"
#include "scope_reticle.h"
#include "scope_reticle_ps_bytes.h"
#include "native_ui.h"
#include "hand_display_policy.h"
#include "wrist_calibration.h"
#include "panel_placement.h" // build167 items 1/2
#include "seat_settings_watch.h"
#include "body_heading.h"
#include "prop_hand.h"
#include "driving_trace.h"
#include "sense_brake.h"
#include "seat_stabilizer.h" // PSVR2 build: vehicle seat position stabiliser
#include "grip_latch.h" // PSVR2 build: vehicle grip toggle
#include "bike_grips.h"
#include <mutex>
#include "../vr/platform/windows/hands/model_calibration_win.h"
#include "bike_view.h"
#include "bike_audio.h"
#include "storm_haptics.h"
#include "stereo_haptics.h"
#include "rain_haptics.h"
#include "vehicle_landing.h"
#include "car_wheel.h"
#include "bike_bars.h" // PSVR2 build: handlebar steering
#include "haptic_owner_gate.h"
#include "weapon_support_105.h"
#include "scope_steady.h"
#include "wanted_ui_policy.h"
#include "menu_panel_policy.h"
#include "ui_element_policy.h"
#include "ui_visibility.h"
#include "pause_anchor.h"
#include "../vr/core/hands/shoulder_zone.h"
#include "scope_panel_policy.h"
#include "throw_aim.h"
#include "rocket_reload_105.h"
#include "scope_panel_copy.h"
#include "scope_scene.h"

#include "perf147_bridge.h"
#include "startup_pacing.h"
#include "planning_board_gpu.h"
#include "eye_chain_gpu.h" // 167-neural A2/B2
#include "theatre_gpu.h"
#include "world_pixel_probe.h"

namespace native_xr {
using Microsoft::WRL::ComPtr;
using pose075::demand;
inline void check(XrResult r,const char* name) {
    if(XR_FAILED(r)) throw std::runtime_error(std::string(name)+":"+std::to_string(r));
}
inline pose075::Pose pose(const XrPosef&p) {
    return {p.position.x,p.position.y,p.position.z,p.orientation.x,p.orientation.y,p.orientation.z,p.orientation.w};
}
inline GxPose pod(const pose075::Pose&p) {return {p.x,p.y,p.z,p.qx,p.qy,p.qz,p.qw};}
inline pose075::Pose pose(const GxPose&p) {return {p.x,p.y,p.z,p.qx,p.qy,p.qz,p.qw};}
// Seat stabiliser state shared by compose() (no session handle) and the session's hand mapping.
inline std::mutex seatMutex;
inline gx_bike::RidingView ridingView;
inline gx_seat::Stabilizer seatStabilizer;
inline gx_seat::Settings seatSettings;
inline std::atomic<bool> seatSeated{false};
// Also recognize a leaning seat when the optional script is unavailable.
inline std::atomic<bool> seatLeaning{false};
// PSVR2 build: crouch view. The PSVR2 crouch script (ScriptHookVDotNet) reports GTA's own stealth / low-cover state every
// game tick through GtavxrPsvr2SetCrouch1, and the view drops smoothly while it is set (never while seated). A report older
// than 0.5 s (script stopped or not loaded) counts as standing, so the view can never stay down on its own.
inline std::atomic<bool> stealthOnFoot{false};
// Reported before the steering-wheel lease ends. Passenger input must work
// before a held model exists, so the aim owner cannot serve as the seat test.
inline std::atomic<uint64_t> passengerSeatTick{0};
inline bool freshPassengerSeat(uint64_t now){
    const auto stamp=passengerSeatTick.load();
    return stamp && now>=stamp && now-stamp<=150;
}
inline std::atomic<uint64_t> stealthRequest{0}, nativeDuckBlockedUntil{0};
// Timestamp and flags share one publication between the XR and game threads.
inline std::atomic<uint64_t> footSprintSample{0};
inline std::atomic<uint64_t> footJumpRequest{0};
inline gx_camera::Input missionCamera;
inline gx_story::Cabinet cabinet;
// The results script reads a dedicated pair of actions in input group 2.
// Preserve raw A/X for the ordinary virtual pad. Only a new companion that
// requests bit 9 may consume these edges, including when riding in a car.
constexpr int reportResults=512, resultAccept=32, resultExpand=64;
inline std::atomic<uint64_t> resultPress{0};
inline int takeResultPress(int state,uint64_t now){
    const auto press=resultPress.exchange(0);
    const auto tick=press>>8;
    return (state&reportResults) && press && now>=tick && now-tick<=120
        ? int(press&(resultAccept|resultExpand)) : 0;
}
inline bool defaultFootPrimary(){
    wchar_t path[MAX_PATH];
    const auto len=GetEnvironmentVariableW(L"GTAVXR_VR_SETTINGS",path,MAX_PATH);
    return !len || len>=MAX_PATH || (GetPrivateProfileIntW(L"VR",L"button_map_foot165",0,path)&15)==0;
}
// Low bit in the private sample. Never expose it as a stealth toggle.
constexpr int walkForward=1, footSprintForward=4, footPrimaryPressed=8;
constexpr int reportApproach=1024, nativeTravel=2048, approachForward=128;
inline std::atomic<bool> nativeFootHeading{false};
inline int readFootSprint(uint64_t now){
    const auto sample=footSprintSample.load();
    const auto tick=sample>>4;
    return sample && now>=tick && now-tick<=120 ? int(sample&15) : 0;
}
// Bit 5 opts the companion into the control mask. Older scripts expect only 0 or 1.
inline int takeStealthControls(int state,uint64_t now){
    const auto request=stealthRequest.exchange(0);
    const auto jump=footJumpRequest.exchange(0);
    const int result=takeResultPress(state,now);
    if(!(state&16))return result;
    const auto until=nativeDuckBlockedUntil.load();
    const int blockDuck=(state&32) && until && now<=until ? 2 : 0;
    const int sample=readFootSprint(now);
    const int sprint=(state&64) ? sample&(footSprintForward|footPrimaryPressed) : 0;
    const int walk=(state&reportApproach) && (sample&walkForward) ? approachForward : 0;
    const int jumpBit=(state&128) && jump && now>=jump && now-jump<=120 ? 16 : 0;
    return result | walk | jumpBit | sprint | blockDuck | (request && now>=request && now-request<=150 ? 1 : 0);
}
inline std::atomic<int> crouchState{0};
inline std::atomic<int> scriptVehicle{0}; // from the same script report: 1 = on a bike (motorcycle or bicycle), 2 = its driver
inline std::atomic<unsigned long long> crouchReportMs{0};
inline double crouchDrop=0,crouchStealthMetres=.40,crouchCoverMetres=.40;
inline int64_t crouchLastNs=0;
inline int crouch_current(){return GetTickCount64()-crouchReportMs.load()<500?crouchState.load():0;}
inline int script_vehicle(){return GetTickCount64()-crouchReportMs.load()<500?scriptVehicle.load():0;}
inline void crouch_update(int64_t ns,bool seated){
    if(ns==crouchLastNs)return; // same frame asked again
    const int state=crouch_current();
    const double target=seated?0:state==1?crouchStealthMetres:state==2?crouchCoverMetres:0;
    const double dt=crouchLastNs&&ns>crouchLastNs?(ns-crouchLastNs)*1e-9:0;crouchLastNs=ns;
    crouchDrop+=(target-crouchDrop)*(dt>0&&dt<.1?1-std::exp(-dt/.08):1); // ~0.25 s to settle
}
// The script writes on the game tick and the bridge reads on the XR thread.
inline std::atomic<int> bikeAimVehicle{0},bikePhoneVehicle{0};
// One timestamped game-thread observation. A stopped script or a new mount cannot retain the phone.
inline std::atomic<uint64_t> bikePhoneReport{0},bikeHostHandset{0};
inline bool recentPhoneReport(uint64_t report,int vehicle,uint32_t now){
    return vehicle && uint32_t(vehicle)==uint32_t(report) && now-uint32_t(report>>32)<=150;
}
inline void reportBikePhone(int vehicle,uint32_t now){
    bikePhoneReport=vehicle ? (uint64_t(now)<<32)|uint32_t(vehicle) : 0;
}
inline bool gameBikePhone(int vehicle,uint32_t now){
    return recentPhoneReport(bikePhoneReport.load(),vehicle,now);
}
inline std::atomic<int> requestBikeFace{0},refitBike{0},fitGripVehicle{0};
inline std::atomic<int> requestBikeContact{0};
inline std::atomic<uint64_t> bikeContactAfter{0};
inline std::mutex bikeReportMutex;
inline gx_bike::Report bikeReport;
inline std::atomic<int> skinVehicle{0};
inline std::mutex skinHandMutex;
inline uint64_t skinLease=0,skinHandTick=0;
inline unsigned skinHandMask=0;
inline float skinHands[32]{};
struct BarApproach {
    int vehicle=0;
    unsigned mask=0;
    uint64_t tick=0;
    float delta[6]{};
};
inline std::mutex approachMutex;
inline BarApproach barApproach;
inline std::atomic<int> approachReaderVehicle{0};
inline std::atomic<uint64_t> approachReadTick{0};
inline bool usesTrackedPalm(int vehicle,uint64_t now){
    return vehicle && approachReaderVehicle.load()==vehicle && approachReadTick.load()+110>=now;
}
inline std::atomic<uint64_t> engineRunningTick{0};
// PSVR2 build: Trainer gamepad throw (throw_aim.h). The Trainer asks on the game tick; input and hands run on the XR side.
inline std::atomic<unsigned> throwWant{0},throwOwned{0};
inline std::atomic<uint64_t> throwWantTick{0};
inline std::atomic<float> throwTrigger[2]{};
// Each Trainer throw is counted here; the companion script consumes the ammo (the Trainer host has no ammo getter).
inline std::atomic<unsigned> throwShotSerial{0},throwShotWeapon{0};
// The aim arc the Trainer computes each tick; the companion script draws it (Trainer draw calls are not shown in VR).
struct ThrowArc {
    enum { MAX_POINTS=96 };
    float points[3*MAX_POINTS]{};
    int count=0, landed=0;
    uint64_t tick=0;
};
inline std::mutex throwArcMutex;
inline ThrowArc throwArc;
inline std::mutex throwRayMutex;
inline gx_throw_aim::Rays throwAimRays,throwGripRays;
inline void store_throw_rays(gx_throw_aim::Rays& rays,const GxHandTargets& hands){
    std::lock_guard<std::mutex> lock(throwRayMutex);rays.store(hands.world,hands.valid_mask,GetTickCount64());
}
// Diagnostics: Trainer notes (game thread) are written to xr.log by finish_input.
inline std::mutex throwNoteMutex;
inline std::vector<std::string> throwNotes;
inline void throw_note(const char* text){
    if(!text)return;
    std::lock_guard<std::mutex> lock(throwNoteMutex);
    if(throwNotes.size()<64)throwNotes.emplace_back(text,strnlen(text,240));
}
struct CarReport {
    int vehicle=0;
    bool engine=false,measured=false;
    uint64_t tick=0;
    float geometry[6]{};
    float travelDegrees=90;
    gx_car::PalmSample palms;
};
inline std::mutex carMutex;
inline CarReport carReport;
inline std::atomic<int> wheelPalmVehicle{0};
inline gx_car::Command carCommand;
inline int directCar=0;
inline uint64_t directCarTick=0;
inline bool publishCarCommand(const gx_car::Command& command){
    std::lock_guard<std::mutex> lock(carMutex);
    carCommand=command;
    return command.vehicle && directCar==command.vehicle && command.tick>=directCarTick && command.tick-directCarTick<=120;
}
inline unsigned readCarCommandLocked(int car,float* values,bool direct,uint64_t now,float travelDegrees){
    if(car && carReport.vehicle==car && travelDegrees>=6 && travelDegrees<=1080)
        carReport.travelDegrees=travelDegrees;
    const unsigned held=carReport.vehicle==car ? carCommand.read(car,now,values) : 0;
    if(direct && held){directCar=car;directCarTick=now;}
    else if(directCar==car){directCar=0;directCarTick=0;}
    return held;
}
inline unsigned readCarCommand(int car,float* values,bool direct,uint64_t now,float travelDegrees=0){
    std::lock_guard<std::mutex> lock(carMutex);
    return readCarCommandLocked(car,values,direct,now,travelDegrees);
}
inline int carPalmCommand(int car,float* values,bool direct,float travel,int mask,uint64_t tick,const float* points,uint64_t now){
    std::lock_guard<std::mutex> lock(carMutex);
    const unsigned held=readCarCommandLocked(car,values,direct,now,travel);
    if(!car || carReport.vehicle!=car || wheelPalmVehicle.load()!=car)return int(held);
    auto& s=carReport.palms;
    s.observing=mask>=0 && mask<=3 && points;
    s.mask=s.observing ? unsigned(mask) : 0;
    s.tick=tick;
    if(s.mask)std::copy_n(points,6,s.plane);
    return int(held)|4;
}
inline std::atomic<uint64_t> carDriverTick{0},fireSample{0};
// Script publishes confirmed GTA shots; only the OpenXR input thread touches the controllers.
// ScriptHook drains the two event kinds independently. A contact can arrive
// between two script ticks, including the tick in which the swing began.
struct MeleeAudioEvents {
    std::atomic<uint64_t> events[2][2]{};
    void publish(unsigned hand,unsigned kind,uint64_t now,bool fist){
        events[hand][kind].store(now*2+unsigned(fist));
    }
    void clear(unsigned hand){for(auto& e:events[hand])e.store(0);}
    unsigned read(uint64_t now){
        unsigned flags=0;
        for(unsigned hand=0;hand<2;++hand)for(unsigned kind=0;kind<2;++kind){
            const auto event=events[hand][kind].exchange(0);
            if(event && (now<=(event>>1) || now-(event>>1)<=150)){
                const unsigned bit=1u<<(4*hand+kind);
                flags|=bit;
                if(event&1)flags|=bit<<2;
            }
        }
        return flags;
    }
};
inline MeleeAudioEvents meleeAudio;
inline std::atomic<uint64_t> weaponFitWanted{0},weaponFitHand{0};
inline std::atomic<uint64_t> shotgunLightContext{0},shotgunLightRequest{0},shotgunSupport{0};
inline std::atomic<unsigned> meleeMotionQuery{0};
inline std::atomic<uint64_t> heldMeleeSample{0};
inline unsigned heldMelee(uint64_t now){
    const auto sample=heldMeleeSample.load();
    const auto tick=sample>>3;
    return now>=tick && now-tick<=150 ? unsigned(sample&7) : 0;
}
inline std::atomic<uint64_t> reloadClick{0};
inline std::atomic<uint64_t> weaponWheelInput{0};
inline std::atomic<uint64_t> characterWheelSample{0},characterWheelOpened{0},palmImpact[2]{},pedDamageImpact[2]{},meleeSwingRequest[2]{};
inline std::atomic<bool> senseGearRequested{false}, senseGunRequested{false};
inline std::atomic<uint64_t> armedFeedback{0}, pendingShot{0};
inline void weaponFeedback(unsigned family,unsigned mask,bool driver,uint64_t now,unsigned kind=0,unsigned gunMask=0){
    if(family==0 || family>3){armedFeedback=0;pendingShot=0;return;}
    const uint64_t context=(now<<8)|(driver ? 16u : 0u)|family;
    armedFeedback=context|((gunMask&3u)<<5);
    if(mask==1 || mask==2)pendingShot=context|(mask<<2)|(std::clamp(kind,0u,4u)<<5);
}
// The OpenXR thread publishes one world-space right aim ray for the equipped driver.
struct DrivebyTarget {
    std::mutex mutex;
    int vehicle=0;
    uint64_t tick=0, fireClaim=0;
    bool consumingTrigger=false;
    // Raw left Y is shared by phone and armed driving. Only weapon reads require
    // the equipped vehicle. The phone reader verifies the driver's seat in GTA.
    uint64_t stickSequence=0;
    const gx_support105::Snapshot* handOwners=nullptr;
    float stickY=0;
    uint64_t stickTick=0;
    // GTA reads left Y itself for armed driver throttle. Publish a copy for
    // the rider's pedal controls without consuming the host's input.
    void publishStick(bool eligible,float value,uint64_t now,uint64_t sequence,const gx_support105::Snapshot* owners){
        std::lock_guard<std::mutex> lock(mutex);
        if(!eligible || !std::isfinite(value)){stickTick=0;return;}
        stickSequence=sequence;handOwners=owners;
        stickTick=now;stickY=std::clamp(value,-1.f,1.f);
    }
    float readStick(int id,uint64_t now){
        std::lock_guard<std::mutex> lock(mutex);
        if(!id || id!=vehicle || !stickTick || now<stickTick || now-stickTick>100)return 2.f;
        return stickY;
    }
    float readPhoneStick(int& hostPhone,uint64_t now){
        std::lock_guard<std::mutex> lock(mutex);
        hostPhone=0;
        if(!stickTick || now<stickTick || now-stickTick>100 || std::abs(stickY)<=.12f)return 2.f;
        // The VR host can own the phone even when GTA suppresses its ped animation.
        hostPhone=gx_support105::phoneOwnsRight(handOwners,stickSequence);
        return stickY;
    }
    std::array<float,6> ray{};
    void select(int id){
        std::lock_guard<std::mutex> lock(mutex);
        vehicle=id;
        tick=fireClaim=stickTick=0;
        consumingTrigger=false;
    }
    void publish(int id,const double* world,uint64_t now){
        std::lock_guard<std::mutex> lock(mutex);
        if(!id || vehicle!=id)return;
        tick=0;
        if(!world)return;
        const double length=std::hypot(world[8],world[9],world[10]);
        if(!std::isfinite(length) || length<.001)return;
        for(int axis=0;axis<3;++axis){
            // OpenXR aim points along local -Z, including after the world transform.
            ray[axis]=float(world[12+axis]);
            ray[3+axis]=float(world[12+axis]-100.0*world[8+axis]/length);
            if(!std::isfinite(ray[axis]) || !std::isfinite(ray[3+axis]))return;
        }
        tick=now;
    }
    // The game script claims R2 only for a drawn handheld firearm. Acknowledge
    // after a bridge input read actually withheld it from the stock driving path.
    int claimFire(int id,float* output,uint64_t now){
        std::lock_guard<std::mutex> lock(mutex);
        if(!id || vehicle!=id || !output)return 0;
        fireClaim=now;
        if(!consumingTrigger || !tick || now<tick || now-tick>100)return 0;
        std::copy(ray.begin(),ray.end(),output);
        return 1;
    }
    bool consumeTrigger(int id,uint64_t now){
        std::lock_guard<std::mutex> lock(mutex);
        const bool passengerTracked=id>=0 || (tick && now>=tick && now-tick<=100);
        consumingTrigger=id && id==vehicle && passengerTracked && fireClaim && now>=fireClaim && now-fireClaim<=120;
        return consumingTrigger;
    }
    bool read(int id,float* output,uint64_t now){
        std::lock_guard<std::mutex> lock(mutex);
        if(!output || id!=vehicle || !tick || now<tick || now-tick>100)return false;
        std::copy(ray.begin(),ray.end(),output);
        return true;
    }
};
inline DrivebyTarget drivebyTarget;
// A negative target key identifies the controlled passenger, even if the vehicle
// stays the same through a story-character switch. The script renews it while aiming.
inline std::atomic<uint64_t> passengerRequest{0};
inline int passengerOwner(uint64_t now){
    const auto request=passengerRequest.load();
    const int ped=int(uint32_t(request));
    return ped>0 && uint32_t(now)-uint32_t(request>>32)<=120 ? -ped : 0;
}

// L2 normally reaches the host as gamepad LT. While steering, give the GTA
// driver script its analog value and remove it from that shared aim input.
struct DriverBrake {
    std::mutex mutex;
    int consumer=0, owner=0;
    uint64_t polled=0, sampled=0;
    float pressure=0;
    float read(int vehicle,uint64_t now){
        std::lock_guard<std::mutex> lock(mutex);
        consumer=vehicle;polled=now;
        return vehicle && vehicle==owner && now-sampled<=120 ? pressure : 0.f;
    }
    bool route(int vehicle,unsigned hands,float travel,uint64_t now){
        std::lock_guard<std::mutex> lock(mutex);
        const bool continuing=owner==vehicle && pressure>0 && travel>0 && now-sampled<=120;
        if(!vehicle || vehicle!=consumer || now-polled>120 || (!hands && !continuing) || !std::isfinite(travel)){
            owner=0;pressure=0;return false;
        }
        owner=vehicle;sampled=now;pressure=std::clamp(travel,0.f,1.f);
        return true;
    }
};
inline DriverBrake driverBrake;
inline std::atomic<uint64_t> scopeFovSample{0};
inline unsigned fireInput(uint64_t now){
    const auto sample=fireSample.load();
    const auto tick=sample>>8;
    return now>=tick && now-tick<=120 ? unsigned(sample&255) : 0;
}
inline std::atomic<int> measuredWheelVehicle{0};
struct DrivingMotor {
    int vehicle=0;
    uint64_t tick=0,lastRadio=0;
    bool radio=false;
    float rpm=0,throttle=0,velocityZ=0;
    int inAir=-1;
    unsigned gear=0;
};
inline std::mutex motorMutex;
inline DrivingMotor motor;
inline DrivingMotor current_motor(){
    std::lock_guard<std::mutex> lock(motorMutex);
    return motor;
}
inline CarReport current_car(uint64_t now){
    if(!carDriverTick.load())return {};
    std::lock_guard<std::mutex> lock(carMutex);
    auto report=carReport;
    if(now>report.tick+150){report.engine=false;report.measured=false;}
    return report;
}
inline gx_bike::Report current_bike_report(){
    std::lock_guard<std::mutex> lock(bikeReportMutex);
    return bikeReport;
}
// Hand/aim lookup can precede eye composition. The first caller for this display time
// advances the filter; all three then use the same world-space position correction.
inline GxPose adjust_camera(const GxFrame& f, double* camera) {
    std::lock_guard<std::mutex> lock(seatMutex);
    const bool seated=seatSeated.load();
    seatStabilizer.update(camera,seated && (seatLeaning.load() || (script_vehicle()&1)),f.display_time,seatSettings);
    seatStabilizer.apply(camera);
    crouch_update(f.display_time,seated);
    camera[14]-=crouchDrop;
    const bool freshVehicle=GetTickCount64()-crouchReportMs.load()<500;
    if (!seated || (freshVehicle && scriptVehicle.load()!=3)) ridingView.leave();
    auto view=ridingView.trackingSpace(f.reference);
    if(!seated)cabinet.apply(f,view,camera,GetTickCount64());
    return view;
}
inline void compose(const GxFrame&f,const double* camera,double near_z,double far_z,GxViews&out) {
    double seatCamera[16];GxPose viewReference=f.reference;
    if(camera){std::copy_n(camera,16,seatCamera);viewReference=adjust_camera(f,seatCamera);camera=seatCamera;}
    demand(f.size==sizeof(f)&&f.renderable&&f.id&&f.generation&&camera&&out.size==sizeof(out),"COMPOSE_IDENTITY");
    eye036::Matrix base{}; std::copy_n(camera,16,base.begin());
    std::array<pose075::Pose,2> eyes{pose(f.eyes[0]),pose(f.eyes[1])};
    auto reference=pose(viewReference);
    for(unsigned e=0;e<2;++e)demand(gx_pose::validate(eyes[e])!=gx_pose::Rejected,"XR_POSE_REJECTED");
    demand(gx_pose::validate(reference)!=gx_pose::Rejected,"XR_POSE_REJECTED");
    std::array<pose075::Fov,2> fov;
    for(unsigned e=0;e<2;++e) fov[e]={f.fov[e].left,f.fov[e].right,f.fov[e].up,f.fov[e].down};
    const shared086::Clip clip{near_z,far_z};
    auto v=shared086::make({base,reference},{eye036::inverse(base),shared086::clip_projection(clip)},eyes,fov,clip,16./9.);
    v.source_frustum=native_envelope(v.center_vi,v.eyes,clip,16./9.);
    demand(v.source_frustum.representable,"CENTER_FRUSTUM_UNREPRESENTABLE");
    std::copy(v.center_vi.begin(),v.center_vi.end(),out.center);
    for(unsigned e=0;e<2;++e) {
        std::copy(v.eyes[e].vi.begin(),v.eyes[e].vi.end(),out.camera[e]);
        std::copy(v.eyes[e].projection.begin(),v.eyes[e].projection.end(),out.projection[e]);
    }
    out.center_fov_degrees=v.source_frustum.vertical_degrees;
    out.center_aspect=v.source_frustum.aspect;out.center_near=v.source_frustum.near_z;out.center_far=v.source_frustum.far_z;
}
inline eye036::Matrix hand_mapping(const GxFrame&f,const double*camera){
    double seatCamera[16];std::copy_n(camera,16,seatCamera);const auto viewReference=adjust_camera(f,seatCamera);camera=seatCamera;
    eye036::Matrix base{};std::copy_n(camera,16,base.begin());reference084::rigid(base);
    return eye036::mul(eye036::inverse(reference084::xr_reference(pose(viewReference))),reference084::level(base,{0,0,1}));
}
inline void hand_world(const GxFrame&f,const double*camera,GxHandTargets&out,const GxPose* visual=nullptr){
    if (!(out.valid_mask&3)) return;
    const auto mapping=hand_mapping(f,camera);
    for(unsigned h=0;h<2;++h)if(out.valid_mask&(1u<<h)){
        const auto world=eye036::mul(pose075::pose(pose(visual ? visual[h] : out.local[h])),mapping);
        std::copy(world.begin(),world.end(),out.world[h]);
    }
}
#include "ped_contact.inl"
struct Eye {XrSwapchain swap{};std::vector<XrSwapchainImageD3D11KHR> images;bool acquired=false,waited=false;};
struct Session {
    OpenXrApi api;
    XrInstance instance{};XrSystemId system{};XrSession session{};XrSpace space{};
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    Perf147 perf147;
    StartupPacing pacing;
    std::array<Eye,2> eyes;
    std::array<XrView,2> rendered{{{XR_TYPE_VIEW},{XR_TYPE_VIEW}}};
    XrFrameState timing{XR_TYPE_FRAME_STATE};XrSessionState state=XR_SESSION_STATE_UNKNOWN;
    ready078::Gate startup;ready078::Continuity continuity;pose075::Pose reference;Actions actions;
    GxRumble nativeRumble{};uint64_t rumbleTick=0;
    gx_drive_trace::Input traceInput;
    std::string traceSystem,traceRuntime;
    gx_prop::Hands props;
    gx_bike::BikeAudio bikeAudio;
    gx_storm::Rumble thunder;
    gx_storm::Rain rain;
    uint64_t rainReport=0;
    gx_bike::Landing landing;
    uint64_t thunderReport=0;
    gx_sense::Client senseBridge;
    explicit Session(const wchar_t* senseChannel=gx_sense::mappingName):senseBridge(senseChannel) {}
    bool bikeHapticActive=false;
    uint64_t muteShotMotorsUntil=0, nextWeaponGain=0;
    unsigned previousWeaponTriggers=0, loggedShots=0;
    float weaponGain=1.f;
    const gx_support105::Snapshot* supportPublication=gx_support105::locate();
    int lastSupportHand=-1;
    uint64_t supportSeen=0;

    bool update_weapon_haptics(const GxInput& out,bool sense,bool driving,uint64_t now){
        const auto shot=pendingShot.exchange(0);
        const auto armed=armedFeedback.load();
        const bool eligible=sense && !panel && !overlayState.visible && !cheekyMenuOpen &&
            armed && now<=(armed>>8)+160 && bool(armed&16)==driving;
        if(!eligible){previousWeaponTriggers=0;muteShotMotorsUntil=0;lastSupportHand=-1;return false;}
        const int support=driving ? -1 : gx_support105::sample(supportPublication,out,actions.triggerActive,actions.gripActive);
        bool acquired=support>=0 && support!=lastSupportHand;
        if(support>=0){lastSupportHand=support;supportSeen=now;}
        else if(driving || now-supportSeen>70)lastSupportHand=-1;
        if((shot || acquired || senseBridge.active) && now>=nextWeaponGain){weaponGain=gx_bike::hapticGain(false);nextWeaponGain=now+1000;}
        if(senseBridge.active && weaponGain>0){
            const unsigned gun=support>=0 ? (1u<<(1-support)) : unsigned((armed>>5)&3);
            senseBridge.frame.gunMask=gun&out.active_hands&actions.triggerActive;
            senseBridge.frame.gunPull=unsigned(std::clamp(std::lround(2.3f*weaponGain),1L,3L));
        }
        unsigned triggers=0;
        for(unsigned h=0;h<2;++h){
            if((actions.triggerActive&(1u<<h)) && out.trigger[h]>=.3f)triggers|=1u<<h;
        }
        // The game's unlabelled pad motors may arrive a tick before the confirmed shot.
        if(triggers & ~previousWeaponTriggers)muteShotMotorsUntil=now+50;
        previousWeaponTriggers=triggers;
        if(shot && now<=(shot>>8)+100 && (shot&19)==(armed&19)){
            muteShotMotorsUntil=now+125;
            // A pistol wrap puts both wrists next to the primary grip. Ownership
            // is more reliable than the script's nearest-wrist tie break.
            unsigned hand=support>=0 ? 1u-unsigned(support) : ((shot&8) ? 1u : 0u);
            bool applied=false;
            if(senseBridge.active && (out.active_hands&(1u<<hand)) && weaponGain>0){
                auto& msg=senseBridge.frame;
                ++msg.shotId; if(!msg.shotId)++msg.shotId;
                msg.shotTick=uint32_t(now);msg.hand=hand;
                msg.support=support>=0 && (out.active_hands&(1u<<unsigned(support)));
                msg.kind=(shot>>5)&7;
                if(!msg.kind)msg.kind=(shot&3)==3 ? gx_sense::Heavy : gx_sense::Single;
                msg.shotLevel=unsigned(std::lround(std::clamp(weaponGain*.75f,0.f,1.f)*1000));
                applied=true;
            }else{
                applied=actions.weapon_pulse(hand,shot&3,weaponGain,now);
                if(applied && support>=0)actions.weapon_pulse(unsigned(support),shot&3,weaponGain,now,true);
            }
            if(applied && loggedShots<12){
                ++loggedShots;
                log(std::string("WEAPON haptic hand=")+(hand ? "right" : "left")+
                    " family="+std::to_string(shot&3)+" driving="+std::to_string(driving)+
                    " strength_percent="+std::to_string(std::lround(weaponGain*150.f))+" support_hand="+std::to_string(support));
            }
        }else if(acquired){
            // A short tactile click confirms that the host accepted the support grip.
            actions.weapon_pulse(unsigned(support),1,weaponGain*.48f,now,true);
        }
        return now<muteShotMotorsUntil;
    }
    struct Swing {
        bool audible=false;uint64_t pendingContact=0;
        float speed=0, linearSpeed=0;
        uint64_t sampledAt=0,nextQuery=0,toolContactUntil=0;
        bool deliberateToolStroke(bool inStroke) const {
            return inStroke ? linearSpeed>=.82f && speed>=1.f : linearSpeed>=1.30f && speed>=1.72f;
        }
        GxPose last{};int64_t time=0;uint64_t fastUntil=0,nextImpact=0;
        void track(const GxPose& p,int64_t t,uint64_t now){
            if(t==time)return;
            sampledAt=now;
            if(time && t>time && t-time<=80000000){
                double dt=double(t-time)*1e-9;
                double dx=p.x-last.x,dy=p.y-last.y,dz=p.z-last.z;
                double speed2=(dx*dx+dy*dy+dz*dz)/(dt*dt);
                const double dot=p.qx*last.qx+p.qy*last.qy+p.qz*last.qz+p.qw*last.qw;
                const double wristSpeed=.20*2*std::acos(std::clamp(std::abs(dot),0.,1.))/dt;
                const double linear=std::sqrt(speed2);
                const double moving=std::max(linear,wristSpeed);
                const double blend=1-std::exp(-dt/.022);
                speed=moving<15 ? float(speed+(moving-speed)*blend) : 0.f;
                linearSpeed=linear<15 ? float(linearSpeed+(linear-linearSpeed)*blend) : 0.f;
                if(speed2>=1.5*1.5 && speed2<15*15)fastUntil=now+95;
                else if(!(speed2<15*15))fastUntil=0;
            }else{fastUntil=toolContactUntil=0;speed=linearSpeed=0;}
            last=p;time=t;
        }
    } swings[2];
    gx_psvr2::WeaponLight weaponLight;
    gx_psvr2::CharacterWheel characterWheel;
    unsigned striking=0, closedFists=0,meleeHitLogs=0,meleeTool=0,meleeToolHand=0;
    uint64_t impactMuteUntil=0;
    bool strikePulse(unsigned h,uint64_t now,bool engineContact=false,bool damageReported=false){
        if(now<swings[h].nextImpact)return false;
        if(now>=nextWeaponGain){weaponGain=gx_bike::hapticGain(false);nextWeaponGain=now+1000;}
        // An engine-confirmed melee contact already requires rapid motion and a closed grip.
        // Releasing the analog trigger on impact must not silence that contact.
        if(!damageReported)meleeAudio.publish(h,1,now,engineContact || (closedFists&(1u<<h))!=0);
        bool delivered=actions.melee_impact(h,weaponGain,now,h==meleeToolHand ? meleeTool : 0);
        if(meleeHitLogs<240){
            ++meleeHitLogs;
            log("MELEE contact tick="+std::to_string(now)+" hand="+std::to_string(h)+
                " source="+(damageReported?"damage":engineContact?"spatial":"palm")+" delivered="+std::to_string(delivered)+
                " strength_percent="+std::to_string(std::lround(weaponGain*150.f)));
        }
        swings[h].nextImpact=now+185;impactMuteUntil=now+200;rumbleTick=0;return true;
    }
    uint64_t bikeHapticCheck=0,bikeContinuousStart=0,bikePulseStart=0;
    gx_haptic::ImmediateOwnerGate spatialOwnerGate; // bridge-private, never crosses ABI
    XrSpace head_space{};bool panel=false;uint64_t menu_frames=0;
    gx_throw_aim::Gate throwGate; // PSVR2 build: Trainer gamepad throw
    unsigned throwLoggedOwned=0;uint64_t throwLogAt=0;
    XrSpace stage_space{};PFN_xrLocateSpace locate_floor{}; // build165 item 18: optional runtime floor (STAGE)
    gx_pause_anchor::Anchor pauseAnchor;
    XrTime pauseSpaceChange=0;
    bool running=false,anchored=false,begun=false,visible=false,terminal=false,fault=false;
    bool poseRenormalizedLogged=false;uint64_t poseRejected=0;
    uint32_t width=0,height=0,copied=0;uint64_t frame=0,generation=0,submitted=0,last_pose_tick=0;
    // build133: eye swapchains follow the runtime-driven scene size (GxConfig width/height); the pause panel
    // keeps the window-sized UI image in its own lazily created swapchain. Receipts are sparse.
    Eye panelEye;uint32_t panelWidth=0,panelHeight=0;bool fovLogged=false;
    LONGLONG timingLast=0,timingFrequency=0;uint64_t timingFrames=0,timingLate=0;double timingSumMs=0,timingMaxMs=0;
    int64_t selected_format=0;std::string last_error;
    // 167-neural A2/B2: RGBA swapchain fallback (copies become draws) and the per-eye NR/SR chain
    bool swapRgba=false;gx_chain::Blitter swapBlit;gx_chain::Chain eyeChain;std::wstring chainDataDir,chainBridgeDir;
    std::array<WorldPixelProbe,2> worldProbe;
    unsigned worldProbePairs=0;
    std::function<void(const std::string&)> log=[](const std::string&){};
    std::function<void(ID3D11Texture2D*,unsigned)> first_image;
    std::function<void(ID3D11Texture2D*,unsigned)> rider_image;
    std::function<void(ID3D11Texture2D*,unsigned)> finalWorldImage;
    bool rawMapMask=false;
    bool compact_logging=false; // user play: sparse receipts, no automatic readback images.
    GxWristProfiles wristProfiles=gx_wrist::defaults();
    void set_wrist_profiles(const GxWristProfiles&p){demand(gx_wrist::valid(p),"WRIST_PROFILE_ABI");wristProfiles=p;}
    GxUiElementProfiles uiElementProfiles=gx_ui_element::defaults();
    // build167 items 1/2: where each HUD panel is drawn (all DEFAULT = source-v14), the last head pose for "face the head"
    GxPanelPlacements panelPlacements=gx_panel::defaults();GxPose panelHead{};bool panelHeadValid=false;
    void set_panel_placements(const GxPanelPlacements&p){demand(gx_panel::valid(p),"PANEL_PLACEMENT_ABI");panelPlacements=p;
        const bool seated=p.vehicleValid==1;if(seated!=seatSeated.exchange(seated)){log(std::string("SEAT vehicle=")+(seated?"1":"0"));seatLeaning=false;seatMaxRoll=0;clear_vehicle_grip();
            { std::lock_guard<std::mutex> lock(seatMutex); ridingView.leave(); }
            haveViewModel=false; viewModel=0; riderFit={};
            if(seated)read_bike_reach();}
        if(seated){ // seat roll in LOCAL (+Y up): asin of the seat's right axis height
            const double x=p.vehicle.qx,y=p.vehicle.qy,z=p.vehicle.qz,w=p.vehicle.qw,n=x*x+y*y+z*z+w*w;
            if(n>.5&&n<1.5){const double rightUp=2*(x*y+z*w)/n;const double roll=std::asin(rightUp>1?1:rightUp<-1?-1:rightUp)*57.29577951;
                if(std::abs(roll)>seatMaxRoll)seatMaxRoll=std::abs(roll);
                if(!seatLeaning&&std::abs(roll)>15){seatLeaning=true;std::ostringstream o;o<<"SEAT leaning vehicle detected roll_deg="<<std::fixed<<std::setprecision(1)<<roll<<" (stabiliser on)";log(o.str());}}}}
    double seatMaxRoll=0;
    // %LOCALAPPDATA%\GTAVXR-PSVR2\gtavxr_seat_stabilizer.txt: "<hz> <lateral m> <vertical m>" (default 1.0 0.04 0.06), "0" = off.
    gx_seat::SettingsWatch seatSettingsWatch;
    int crouchLogged=0;
    gx_psvr2::StealthFlick stealthFlick;
    bool sprintForward=false, jumpReady=false;
    unsigned resultReady=0;
    void sampleResultPress(const GxInput& in,bool available,uint64_t now){
        const unsigned tracked=((in.active_hands&2)?GX_A:0u) | ((in.active_hands&1)?GX_X:0u);
        if(!available || !tracked || (in.buttons && in.buttons!=GX_A && in.buttons!=GX_X)){
            resultReady=0;resultPress=0;return;
        }
        const unsigned edge=resultReady & tracked & in.buttons;
        // A held button cannot repeat or leak out of a menu or tracking loss.
        resultReady=tracked & ~in.buttons;
        if(edge)resultPress=(now<<8) | (edge==GX_A ? resultAccept : resultExpand);
    }
    bool lastStealthL3=false;
    // PSVR2 build: vehicle grip toggle (grip_latch.h). %LOCALAPPDATA%\GTAVXR-PSVR2\gtavxr_grip_latch.txt "0" = off.
    gx_grip::Latch gripLatch;
    gx_grip::BikeRightGrip rightBikeGrip;
    gx_grip::WeaponAim bikeWeapon;
    gx_grip::WeaponAim passengerWeapon;
    bool passengerControls=false;
    int shoulderVehicle=0;
    bool shoulderGrip=false,shoulderPressed=false,hostRightGrip=false;
    // Hold the host's aim grip low until GTA has consumed the radial release.
    int wheelResumeVehicle=0;
    bool driverSelecting=false;
    bool selectionReleaseSample=false;
    bool bikeChord=true,carChord=true;
    gx_car::Controls carControls;
    gx_car::Rim rim;
    gx_car::TrackedWheel trackedWheel;
    unsigned refineWheelHands=0;
    uint64_t wheelHandTick[2]{},wheelReleased[2]{};
    int carIdentity=0;
    unsigned exitTriggers=0,fireTriggers=0;
    bool exitGrip=false,bikePhoneRelease=false;
    bool transferGrip=false;
    void requireCarRelease(){exitTriggers=3;exitGrip=true;transferGrip=false;}
    void filterCarRelease(GxInput& in,unsigned triggers,unsigned grips){
        for(unsigned h=0;h<2;++h)if(exitTriggers&(1u<<h)){
            if((triggers&(1u<<h)) && in.trigger[h]<.20f)exitTriggers&=~(1u<<h);
            in.trigger[h]=0;
        }
        if(exitGrip){
            if((grips&2) && in.grip[1]<.45f)exitGrip=false;
            in.grip[1]=0;
        }
    }
    bool measuredRim=false,carSteering=true;
    double rimDistance[2]{},wheelAngle[2]{};
    double gripClock[2]{};
    bool sideGrip[2]{};
    uint64_t nextHapticGain=0;float drivingGain=1;
    unsigned wheelTracked=0;
    uint64_t wheelTick=0,carEntered=0,carSettingsCheck=0,nextWheelTrace=0;
    gx_bars::Bars bikeBars;
    gx_bike::Grips bikeGrips;
    gx_body_heading::Heading footHeading;
    uint64_t nextFootHeadingLog=0;
    bool bodyRelativeOnFoot=false;
    bool gripLatchEnabled=true, bikeBarsEnabled=true, bikeAlignView=true, bikeBodyFit=false;
    int bikeDeadzoneCompensation=gx_bike_settings::deadzoneCompensation.initial;
    int bikeSensitivity=gx_bike_settings::sensitivity.initial;
    GxPose barTargets[2]{},bikeVisualGrip[2]{},gripCenter=gx_panel::identity();
    bool useGripCenter=false,gripFitArmed=false,finishGripPress=false;
    GxPose gripFitSample{};
    uint64_t gripFitSince=0,gripFitStart=0;
    int markerVehicle=0, gripVehicle=0;
    unsigned barHeld=0, gripPressCount=0;
    uint64_t barChangedTick=0, lastContactLogged=0;
    bool pressDown[2]{};
    GxPose bikeReach=gx_bike::point(0,-.421,.204); // gx_vehicle::carReachBootstrap(), GTA axes
    void read_bike_reach() {
        char path[MAX_PATH];
        const DWORD n=GetEnvironmentVariableA("GTAVXR_VR_SETTINGS",path,sizeof(path));
        gx_profile::Pose p;
        bikeReach=gx_bike::point(0,-.421,.204);
        if (n && n<sizeof(path) && gx_profile::IniBackend(path).load({gx_profile::CAR_REACH,1,0},p)==gx_profile::PRESENT) {
            const auto v=gx_bike::point(p.mm[0]*.001,p.mm[1]*.001,p.mm[2]*.001);
            if (std::abs(v.x)<=.45 && v.y>=-1 && v.y<=-.15 && v.z>=.08 && v.z<=.85)
                bikeReach=v; // same range as the host's validCarReach
        }
    }
    uint64_t markerTick=0, bikeInputMs=0;

    void set_bar_held(unsigned mask,uint64_t now) {
        if (mask==barHeld) return;
        const auto previous=barHeld;
        const auto qpc=Perf147::now();
        barHeld=mask;
        barChangedTick=now;
        bikeContactAfter=now+220;
        requestBikeContact=mask ? gripVehicle : 0;
        std::ostringstream msg;
        msg<<"BIKE grip transition vehicle="<<gripVehicle<<" from="<<previous<<" to="<<mask
           <<" qpc="<<qpc<<" frame="<<frame;
        log(msg.str());
    }

    void reset_wheel(int car){
        publishCarCommand({});
        if(carIdentity && carIdentity!=car){
            requireCarRelease();
            transferGrip=!car && freshPassengerSeat(GetTickCount64());
        }
        carControls={};carIdentity=car;measuredWheelVehicle=0;carEntered=GetTickCount64();measuredRim=false;wheelTracked=0;wheelTick=0;
        wheelPalmVehicle=0;wheelReleased[0]=wheelReleased[1]=0;
        trackedWheel={};refineWheelHands=0;wheelHandTick[0]=wheelHandTick[1]=0;
        rim={};rim.center=gx_bike::point(-bikeReach.x,-bikeReach.z,bikeReach.y);
    }
    bool driveStickEnabled=true;
    uint64_t driveStickSettingCheck=0;
    int drivebyOwner=0;
    void select_driveby(int vehicle){
        if(drivebyOwner!=vehicle){
            drivebyOwner=vehicle;
            drivebyTarget.select(vehicle);
        }
    }
    void clear_vehicle_grip() {
        if(shoulderGrip)requireCarRelease();
        shoulderVehicle=wheelResumeVehicle=0;selectionReleaseSample=driverSelecting=shoulderGrip=shoulderPressed=hostRightGrip=false;
        select_driveby(0);
        reset_wheel(0);
        if(gripVehicle && (bikeWeapon.equipped || bikeWeapon.guarding()))requireCarRelease();
        bikeWeapon={};
        bikeAimVehicle=0;bikePhoneVehicle=0;bikeHostHandset=0;bikePhoneRelease=false;
        requestBikeFace=0;
        measuringVehicle=0; previousFaceTick=0; forcedFit=false;
        set_bar_held(0,GetTickCount64());
        gripLatch.release(); bikeBars={}; bikeGrips={};
        markerVehicle=gripVehicle=0;
        markerTick=bikeInputMs=0;
    }

    bool haveViewModel=false;
    unsigned viewModel=0;
    gx_bike_settings::RiderFit riderFit{},previousFace{};
    bool forcedFit=false,previousFacial=false,measuredMount=false;
    int measuringVehicle=0;
    uint64_t previousFaceTick=0,saveRetry=0;
    void load_bike_trim(unsigned model,bool initialize) {
        bool haveHeight=false,haveForward=false;
        const int heightCm=gx_bike_settings::read(gx_bike_settings::viewHeight,model,&haveHeight);
        const int forward=gx_bike_settings::read(gx_bike_settings::viewForward,model,&haveForward);
        if (model && initialize) {
            bool saved=true;
            if (!haveHeight) saved=gx_bike_settings::write(gx_bike_settings::viewHeight,heightCm,model);
            if (!haveForward) saved=gx_bike_settings::write(gx_bike_settings::viewForward,forward,model) && saved;
            if (!saved) log("BIKE seat preferences write failed model="+std::to_string(model));
        }
        gx_bike_settings::GripCenter center;
        useGripCenter=gx_bike_settings::readGripCenter(model,center);
        gripCenter=gx_bike::point(.001*center.x,.001*center.y,.001*center.z);
        riderFit=gx_bike_settings::readFit(model);
        if (riderFit.eyeCm==-1) {
            const int cm=gx_bike_settings::standingEyeCm();
            if (cm) riderFit.eyeCm=cm;
        }
        std::lock_guard<std::mutex> lock(seatMutex);
        // Apply the per-model slider settings to the current mount.
        ridingView.setTrim(heightCm,forward);
    }

    void capture_bike_face(const gx_bike::Report& r,uint64_t now) {
        const bool requested=refitBike.exchange(0)==r.vehicle;
        if (requested || measuringVehicle!=r.vehicle) {
            if (measuringVehicle!=r.vehicle) forcedFit=false;
            forcedFit=forcedFit || requested;
            measuringVehicle=r.vehicle; measuredMount=false; previousFaceTick=0; saveRetry=0;
            // Discard a sample that predates this mount or Trainer request.
            firstFitTick=now;
        }
        if ((!forcedFit && (!bikeAlignView || riderFit.valid())) || measuredMount || now<saveRetry) { requestBikeFace=0; return; }
        requestBikeFace=r.vehicle;
        if (r.faceTick<=firstFitTick || now-r.faceTick>200 || r.faceTick==previousFaceTick) return;
        if (r.worldSample && !r.worldLandmarks) { previousFaceTick=0; return; }
        const auto& face=r.face;
        const bool settled=face.valid() && previousFaceTick && r.faceTick-previousFaceTick<=450 &&
            r.facialEyes==previousFacial && std::hypot(face.right-previousFace.right,face.forward-previousFace.forward,
                                                       face.up-previousFace.up)<25;
        previousFace=face; previousFacial=r.facialEyes; previousFaceTick=face.valid() ? r.faceTick : 0;
        if (!settled) return;
        auto fit=face;
        const int cm=gx_bike_settings::standingEyeCm();
        fit.eyeCm=cm ? cm : -1;
        fit.heightTrim=gx_bike_settings::read(gx_bike_settings::viewHeight,r.model);
        fit.forwardTrim=gx_bike_settings::read(gx_bike_settings::viewForward,r.model);
        if (!gx_bike_settings::saveFit(r.model,&fit)) {
            log("BIKE rider fit write failed model="+std::to_string(r.model));
            saveRetry=now+5000; return;
        }
        riderFit=fit;
        std::ostringstream msg;
        msg<<"BIKE arm fit saved model="<<std::hex<<r.model<<std::dec<<" world="<<r.worldSample
           <<" eye_above_shoulder_m="<<r.worldEyeZ-r.worldShoulderZ;
        log(msg.str());
        measuredMount=true; forcedFit=false; requestBikeFace=0;
    }
    uint64_t firstFitTick=0;
    void locate_bike_grips(GxHandTargets& out,GxPose (&visual)[2]) {
        int vehicle=0;
        const auto& seat=panelPlacements.vehicle;
        const bool placeholder=seat.x==0 && seat.y==0 && seat.z==0 && seat.qw==1 &&
                               gx_bike::distance(seat,pod(reference))>1.0;
        if (panelPlacements.vehicleValid && !placeholder && script_vehicle()==3) {
            const auto report=current_bike_report();
            const auto now=GetTickCount64();
            if (report.vehicle && now-report.tick<=150) {
                if (!haveViewModel || viewModel!=report.model) {
                    haveViewModel=true;
                    viewModel=report.model;
                    load_bike_trim(viewModel,true);
                }
                std::lock_guard<std::mutex> lock(seatMutex);
                ridingView.useSeat(seat);
            }
            if (bikeGrips.locate(report,now,seat,bikeReach,barTargets)) {
                if (barHeld && report.vehicle==gripVehicle && report.contactTick>barChangedTick+200 &&
                    report.contactTick!=lastContactLogged) {
                    lastContactLogged=report.contactTick;
                    std::ostringstream msg;
                    msg<<"BARS native contact vehicle="<<report.vehicle<<" held="<<barHeld<<" measured="<<report.contactMask
                       <<" palm_minus_bar_m L/R (right,forward,up)="<<std::fixed<<std::setprecision(3);
                    for (auto error:report.palmError) msg<<" "<<error;
                    log(msg.str());
                }
                if (report.model) capture_bike_face(report,now);
                std::lock_guard<std::mutex> lock(seatMutex);
                for (auto& bar : barTargets) bar=ridingView.trackingSpace(bar);
                if (bikeBarsEnabled) {
                    vehicle=report.vehicle;
                    markerTick=report.tick;
                }
                const auto freeMask=gx_bike::trackedMask(out.valid_mask,barHeld,vehicle,gripVehicle);
                if(!usesTrackedPalm(vehicle,now) || skinVehicle.load()==vehicle)
                    gx_bike::Grips::limitRider(report,barTargets,freeMask,visual,riderFit);
                BarApproach sample{vehicle,freeMask,now};
                for(unsigned h=0;h<2;++h)if(freeMask & (1u<<h)){
                    auto hit=useGripCenter ? gx_panel::compose(barTargets[h],gripCenter) : barTargets[h];
                    auto p=gx_panel::relative(hit,hudGrip[h]);
                    sample.delta[h*3]=float(p.x);
                    sample.delta[h*3+1]=float(-p.z);
                    sample.delta[h*3+2]=float(p.y);
                }
                {std::lock_guard<std::mutex> sampleLock(approachMutex);barApproach=sample;}
                std::copy_n(visual,2,bikeVisualGrip);
            }
        }
        if (vehicle!=markerVehicle) {
            log("BARS grip markers vehicle="+std::to_string(vehicle));
            markerVehicle=vehicle;
        }
        out.valid_mask=gx_bike::trackedMask(out.valid_mask,barHeld,vehicle,gripVehicle);
    }

    bool calibrate_grip_center(GxInput& in,int vehicle,uint64_t now) {
        if (finishGripPress && vehicle && (in.grip[0]>=.45f || in.grip[1]>=.45f)) {
            in.grip[0]=in.grip[1]=0;
            return true;
        }
        finishGripPress=false;
        if (!vehicle || fitGripVehicle.load()!=vehicle) {
            gripFitArmed=false; gripFitSince=gripFitStart=0;
            return false;
        }
        if (!gripFitStart) gripFitStart=now;
        if (now-gripFitStart>30000) {
            fitGripVehicle=0;
            log("BARS grip calibration timed out");
        }
        if (in.grip[0]<.45f && in.grip[1]<.45f) gripFitArmed=true;
        const bool tracked=(in.active_hands & hudHandMask & 3)==3 && frame-hudHandFrame<=2 && now-last_pose_tick<=250;
        GxPose candidate{};
        const bool pair=gripFitArmed && tracked && in.grip[0]>=.65f && in.grip[1]>=.65f &&
                        gx_bike::fitGripCenter(hudGrip,barTargets,candidate);
        if (!pair || !fitGripVehicle.load()) gripFitSince=0;
        else if (!gripFitSince || gx_bike::distance(candidate,gripFitSample)>.025) {
            gripFitSince=now; gripFitSample=candidate;
        } else if (now-gripFitSince>=350) {
            const gx_bike_settings::GripCenter center{int(std::lround(candidate.x*1000)),int(std::lround(candidate.y*1000)),
                                                    int(std::lround(candidate.z*1000))};
            if (gx_bike_settings::saveGripCenter(viewModel,&center)) {
                gripCenter=candidate; useGripCenter=true;
                for (unsigned h=0;h<2;++h) actions.pulse(h,.6f,60000000);
                log("BARS grip center saved model="+std::to_string(viewModel)+" mm="+std::to_string(center.x)+","+
                    std::to_string(center.y)+","+std::to_string(center.z));
            } else log("BARS grip center write failed model="+std::to_string(viewModel));
            fitGripVehicle=0; finishGripPress=true;
        }
        // Process these presses only as a measurement. Releasing both prepares a normal grab.
        const bool noZone[2]{};
        gripLatch.apply(in.grip,false,false,noZone,now);
        in.grip[0]=in.grip[1]=0; set_bar_held(0,now); bikeBars={};
        return true;
    }
    bool usesTrackedWheel() const { return actions.psvr2 || actions.questTouch(); }
    void locate_car_wheel(const GxFrame& f,const double* camera,GxHandTargets& out){
        const auto now=GetTickCount64();
        const auto report=current_car(now);
        if(carIdentity!=report.vehicle){reset_wheel(report.vehicle);gripLatch.release();}
        wheelTracked=0;
        if(carIdentity && now>=carSettingsCheck){
            char ini[MAX_PATH];const DWORD len=GetEnvironmentVariableA("GTAVXR_VR_SETTINGS",ini,MAX_PATH);
            if(len && len<MAX_PATH)
                carSteering=GetPrivateProfileIntA("VR","tracked_steering",1,ini)!=0 &&
                    GetPrivateProfileIntA("VR","body_view167_car_driver",0,ini)!=2;
            carSettingsCheck=now+2000;
        }
        wheelPalmVehicle=carSteering && usesTrackedWheel() ? carIdentity : 0;
        if(!carIdentity || now>report.tick+150 || !carSteering || !panelPlacements.vehicleValid)return;
        const auto seat=panelPlacements.vehicle;
        const bool trackedWheelInput=usesTrackedWheel();
        if(!measuredRim && report.measured && now-carEntered>=500){
            const auto map=hand_mapping(f,camera);
            double pos[3]{},axis[3]{};
            for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j){
                pos[i]+=(report.geometry[j]-map[12+j])*map[4*i+j];
                axis[i]+=report.geometry[3+j]*map[4*i+j];
            }
            const auto center=gx_panel::relative(seat,gx_bike::point(pos[0],pos[1],pos[2]));
            const auto tip=gx_panel::relative(seat,gx_bike::point(pos[0]+axis[0],pos[1]+axis[1],pos[2]+axis[2]));
            if(center.z<-.08 && center.z>-.95 && std::abs(center.x)<.50 && center.y<.12 && center.y>-.85){
                rim.center=center;rim.normal=gx_bike::point(tip.x-center.x,tip.y-center.y,tip.z-center.z);
                // The improved rim applies to new reaches. Existing grips keep their contact.
                carControls.wheel.suspendSamples();
                refineWheelHands=trackedWheelInput ? carControls.held : 0;measuredRim=true;measuredWheelVehicle=carIdentity;
            }
        }
        wheelTracked=out.valid_mask&3;wheelTick=now;
        for(unsigned h=0;h<2;++h)if(wheelTracked&(1u<<h)){
            auto local=gx_panel::relative(seat,hudGrip[h]);
            rimDistance[h]=rim.measure(local,wheelAngle[h],trackedWheelInput ? &trackedWheel.point[h] : nullptr);
            wheelHandTick[h]=now;
            if(refineWheelHands&(1u<<h)){
                refineWheelHands&=~(1u<<h);
                if(carControls.held&(1u<<h)){
                    if(!report.palms.observing && std::abs(carControls.steering)<.05)gripClock[h]=trackedWheel.capture(h,wheelAngle[h],true);
                    else trackedWheel.anchor(h,gripClock[h]);
                }
            }
            sideGrip[h]=rim.sidePocket(local,h);
        }
        out.valid_mask&=~carControls.held; // GTA animates that hand on its own wheel.
    }
    void vehicle_grip(GxInput& in,unsigned triggers=3,unsigned grips=3) {
        const uint64_t now=GetTickCount64();
        const bool seated=seatSeated.load() && running && anchored && state==XR_SESSION_STATE_FOCUSED && !cheekyMenuOpen && !panel;
        const auto car=current_car(now);
        if(car.vehicle!=carIdentity){
            reset_wheel(car.vehicle);
            gripLatch.release();
        }
        const bool live=running && anchored && state==XR_SESSION_STATE_FOCUSED && !panel && !cheekyMenuOpen;
        if(car.vehicle && !live && carSteering)requireCarRelease();
        const bool bikeDriver=seated && script_vehicle()==3 && bikeBarsEnabled && !car.vehicle;
        const int currentBike=bikeDriver && now-markerTick<=150 ? markerVehicle : 0;
        if(currentBike!=gripVehicle){
            if(gripVehicle && (bikeWeapon.equipped || bikeWeapon.guarding()))requireCarRelease();
            bikeWeapon={};
        }
        // GTA also opens the phone for incoming calls. Track ownership even with
        // the stick centered and before any grip or weapon gesture is evaluated.
        int phoneBike=currentBike;
        if(!phoneBike && seated && !car.vehicle && script_vehicle()==3){
            const auto report=current_bike_report(); // Some bikes have no handlebar markers.
            if(now-report.tick<=150)phoneBike=report.vehicle;
        }
        const bool gamePhone=gameBikePhone(phoneBike,uint32_t(now));
        const bool hostPhone=phoneBike && gx_support105::phoneOwnsRight(supportPublication,in.sequence);
        bikeHostHandset=hostPhone ? (uint64_t(uint32_t(now))<<32)|uint32_t(phoneBike) : 0;
        const int phone=(gamePhone || hostPhone) ? phoneBike : 0;
        const int previousPhone=bikePhoneVehicle.exchange(phone);
        if(phone!=previousPhone){
            if(phone){
                gripLatch.releaseHand(1);shoulderGrip=false;bikeWeapon={};bikeAimVehicle=0;
                set_bar_held(barHeld&1,now);
            }
            bikePhoneRelease=true;
            log("BIKE phone hand from="+std::to_string(previousPhone)+" to="+std::to_string(phone)+
                " game="+std::to_string(gamePhone)+" host="+std::to_string(hostPhone));
        }
        if(bikePhoneRelease){
            // The host drains the phone on neutral analog input. Keep navigation,
            // throttle and the exit button live. Re-arm on a physical release.
            if(!phone && (in.active_hands&grips&triggers&2) && in.grip[1]<.15f && in.trigger[1]<.15f)
                bikePhoneRelease=false;
            in.grip[1]=in.trigger[1]=0;
        }
        const bool radial=overlayState.visible && overlayState.version==2;
        const bool wheelInput=!overlayState.visible || ((shoulderGrip || wheelResumeVehicle) && radial);
        // A passenger has no steering lease. Recognize the seat before GTA
        // creates the held model, and never use the proximity latch here.
        const bool passenger=seated && !car.vehicle && !bikeDriver && !phone && freshPassengerSeat(now);
        if(passenger!=passengerControls){
            if(passengerControls && (passengerWeapon.equipped || passengerWeapon.guarding()))
                requireCarRelease();
            passengerWeapon={};
            passengerControls=passenger;
            gripLatch.release();
        }
        const int driver=seated && wheelInput && !exitGrip ?
            (car.vehicle && carSteering && now<=car.tick+150 ? car.vehicle : passenger ? -1 : currentBike) : 0;
        const bool tracked=(in.active_hands & grips & hudHandMask & 2) && in.head_valid &&
            frame-hudHandFrame<=2 && now-last_pose_tick<=250;
        const bool atEar=!phone && driver && tracked && gx_holster::nearShoulder(in.head,hudGrip[1],1);
        double pickup[2]={rimDistance[0],rimDistance[1]};
        double limit[2]={sideGrip[0] ? .19 : .14,sideGrip[1] ? .19 : .14};
        const bool renderPickup=car.vehicle && usesTrackedWheel() && car.palms.observing;
        if(renderPickup)for(unsigned h=0;h<2;++h){
            if(carControls.held&(1u<<h))continue; // pinned palms cannot measure release or a new reach
            if(car.palms.fresh(h,now,wheelReleased[h])){
                pickup[h]=car.palms.distance(h);limit[h]=.07;
            }else if(h!=1 || !carControls.aiming())pickup[h]=std::numeric_limits<double>::infinity();
        }
        const bool changed=driver!=shoulderVehicle;
        if(shoulderGrip && (changed || !tracked)){shoulderGrip=false;requireCarRelease();}
        filterCarRelease(in,live ? triggers&in.active_hands : 0,live ? grips&in.active_hands : 0);
        // The transition sample above is neutral. Let the next real grip
        // reach GTA, even when held through a driver-to-passenger switch.
        // Never synthesize a press or clear either trigger's release gate.
        if(transferGrip){
            transferGrip=false;
            if(seated && wheelInput && !car.vehicle && !bikeDriver &&
               (grips&in.active_hands&2) && freshPassengerSeat(now))
                exitGrip=false;
        }
        const float raw=in.grip[1],trigger=in.trigger[1];
        shoulderVehicle=driver;
        // Only a new squeeze at the right ear belongs to the native wheel.
        // A grab begun at the rim remains a steering grab as the hand moves.
        const bool high=raw>=.45f || (shoulderPressed && raw>=.25f);
        const bool start=atEar && high && !shoulderPressed && !changed &&
            (passenger || (car.vehicle ? pickup[1]>limit[1] :
             !gx_bike::canGrab(hudGrip[1],bikeVisualGrip[1],
                 useGripCenter ? gx_panel::compose(barTargets[1],gripCenter) : barTargets[1],
                 useGripCenter ? gx_panel::compose(barTargets[0],gripCenter) : barTargets[0])));
        if(start){
            shoulderGrip=true;
            selectionReleaseSample=false;
            if(car.vehicle)carControls.latch.releaseHand(1);else gripLatch.releaseHand(1);
        }
        if(wheelResumeVehicle && (wheelResumeVehicle!=driver || phone || !tracked || start))
            wheelResumeVehicle=0;
        const bool resuming=wheelResumeVehicle!=0;
        const bool selecting=shoulderGrip;
        driverSelecting=driver>0 && (selecting || resuming);
        const bool prime=atEar && !high && raw<.25f;
        shoulderPressed=high || !tracked;
        if(selecting || resuming){in.grip[1]=0;in.trigger[1]=0;}
        if(passenger){
            if(gripVehicle){gripVehicle=0;set_bar_held(0,now);bikeBars={};bikeAimVehicle=0;}
            const bool was=passengerWeapon.equipped;
            const bool valid=(in.active_hands & triggers & grips & 2)!=0;
            passengerWeapon.update(valid,true,carChord,in.grip[1],in.trigger[1]);
            if(was!=passengerWeapon.equipped)
                log(std::string("PASSENGER equipped=")+(passengerWeapon.equipped?"1":"0")+
                    " mode="+(carChord?"chord":"hold")+" tracked="+(valid?"1":"0"));
            in.grip[1]=passengerWeapon.equipped ? 1.f : 0.f;
            if(!passengerWeapon.equipped || !wheelInput)in.trigger[1]=0;
        }else route_driving_grips(in,triggers,grips,seated,car,bikeDriver,currentBike,now,pickup,limit);
        if(selecting){
            // A toggled drive-by supplies a continuous virtual R1. GTA needs a
            // low sample before the shoulder press and on the selection release.
            const bool released=raw<.25f;
            const float x=in.stick[1][0],y=in.stick[1][1];
            // GTA commits the previous stick sample on release. If the player
            // deflects and releases together, let the radial see that final sector.
            const bool deliverChoice=released && radial && !selectionReleaseSample && x*x+y*y>=.55f*.55f;
            selectionReleaseSample=deliverChoice;
            in.grip[1]=start && hostRightGrip ? 0.f : (!released || deliverChoice) ? 1.f : 0.f;
            in.trigger[1]=0;
            if(released && !deliverChoice){
                shoulderGrip=false;
                if(driver>0 && (bikeDriver ? bikeWeapon.equipped : carControls.aiming()))
                    wheelResumeVehicle=driver;
                if(trigger>=.20f)exitTriggers|=2;
            }
        }else if(resuming){
            in.grip[1]=in.trigger[1]=0;
            // Give GTA one neutral sample in gameplay after the wheel disappears.
            if(!overlayState.visible && !atEar && raw<.25f && trigger<.20f)wheelResumeVehicle=0;
        }else if(prime && !passenger)in.grip[1]=0;
        hostRightGrip=in.grip[1]>=.7f || (hostRightGrip && in.grip[1]>=.25f);
    }
    void route_driving_grips(GxInput& in,unsigned triggers,unsigned grips,bool seated,const CarReport& car,
                             bool bikeDriver,int currentBike,uint64_t now,const double* pickup,const double* limit){
        if(car.vehicle){
            if(gripVehicle){set_bar_held(0,now);gripVehicle=0;bikeBars={};gripLatch.release();}
            bikeAimVehicle=0;
            if(!carSteering || panel || cheekyMenuOpen){carControls={};publishCarCommand({});return;}
            if(!seated || now>car.tick+150 || !wheelTick || now-wheelTick>150){
                publishCarCommand({});
                carControls.wheel.reset();carControls.steering=0;
                // A stereo capture can stall the wheel reports for several frames.
                // Keep a previously drawn weapon through a brief gap in the same
                // driver's geometry. Steering and firing still need fresh samples.
                const bool keepDrawn=carControls.aiming() && seated && car.vehicle==carIdentity &&
                    state==XR_SESSION_STATE_FOCUSED && (in.active_hands & triggers & grips & 2) &&
                    now<=car.tick+500 && wheelTick && now<=wheelTick+500 &&
                    (carChord || in.grip[1]>=.45f);
                carControls.update(in.grip,in.trigger[1],0,rimDistance,gripLatchEnabled,now,sideGrip,carChord);
                if(keepDrawn){
                    carControls.weapon.equipped=true;
                    carControls.weapon.waitForTrigger=true;
                    in.grip[1]=1.f;
                    in.trigger[1]=0.f;
                }
                return;
            }
            unsigned before=carControls.held;
            const bool pressLeft=usesTrackedWheel() && !carControls.pressed[0] && in.grip[0]>=.65f;
            bool pressRight=!carControls.pressed[1] && in.grip[1]>=.65f;
            const bool wasEquipped=carControls.aiming();
            const float rawTrigger=in.trigger[1],rawGrip=in.grip[1];
            unsigned tracked=in.active_hands & wheelTracked & grips;
            if(!(triggers&2))tracked&=~2u;
            const bool trackedWheelInput=usesTrackedWheel();
            unsigned contact=tracked;
            if(trackedWheelInput)for(unsigned h=0;h<2;++h){
                // A short optical dropout can keep an existing latch. Buttons must
                // still be live and only genuinely tracked poses can move the wheel.
                unsigned bit=1u<<h;
                if((before & in.active_hands & grips & bit) && (h==0 || (triggers&2)) &&
                   wheelHandTick[h] && now-wheelHandTick[h]<=120)contact|=bit;
            }
            carControls.update(in.grip,in.trigger[1],contact,pickup,gripLatchEnabled,now,sideGrip,carChord,limit);
            for(unsigned h=0;h<2;++h)if((before & ~carControls.held)&(1u<<h))wheelReleased[h]=now;
            if(wasEquipped!=carControls.aiming()){
                std::ostringstream msg;
                msg<<"CAR weapon vehicle="<<carIdentity<<" equipped="<<carControls.aiming()
                   <<" rim_m="<<rimDistance[1]<<" raw_L2="<<in.trigger[0]<<" raw_R1="<<rawGrip<<" raw_R2="<<rawTrigger
                   <<" delivered_R2="<<in.trigger[1];
                log(msg.str());
            }
            if(pressLeft || (pressRight && trackedWheelInput)){
                std::ostringstream msg;
                msg<<"CAR wheel pickup vehicle="<<carIdentity<<" pressed="<<(unsigned(pressLeft)|unsigned(pressRight)<<1)
                   <<" render="<<car.palms.observing<<" mask="<<car.palms.mask
                   <<" left_right_m="<<pickup[0]<<","<<pickup[1]<<" xr_m="<<rimDistance[0]<<","<<rimDistance[1]
                   <<" held="<<carControls.held;
                log(msg.str());
            }
            if(pressRight){
                std::ostringstream msg;
                msg<<"CAR R1 vehicle="<<carIdentity<<" rim_m="<<rimDistance[1]
                   <<" pickup_m="<<pickup[1]<<" palm_mask="<<car.palms.mask<<" draw_age_ms="<<(car.palms.tick ? now-car.palms.tick : 0)
                   <<" geometry="<<(measuredRim ? "bone" : "seat")
                   <<" route="<<(carControls.aiming() ? "aim" : carControls.held&2 ? "wheel" : "guarded");
                log(msg.str());
            }
            const unsigned grabbed=carControls.held & ~before;
            const double previousSteering=carControls.steering;
            double handAngles[2]{};
            if(trackedWheelInput){
                for(unsigned h=0;h<2;++h)if(grabbed&(1u<<h)){
                    if(car.palms.observing && car.palms.fresh(h,now,wheelReleased[h])){
                        gripClock[h]=gx_car::gripAngle(car.palms.angle(h),h,std::abs(previousSteering)<.05);
                        trackedWheel.anchor(h,gripClock[h]);
                    }else gripClock[h]=trackedWheel.capture(h,wheelAngle[h],std::abs(previousSteering)<.05);
                }
                const unsigned available=tracked & carControls.held;
                if(trackedWheel.paired && (available==1 || available==2)){
                    unsigned hand=available==2 ? 1 : 0;
                    trackedWheel.anchor(hand,gripClock[hand]);
                }
                if(trackedWheel.angles(available,handAngles))
                    carControls.wheel.suspendSamples();
            }
            carControls.steer(car.vehicle,wheelTracked & in.active_hands,trackedWheelInput ? handAngles : wheelAngle,
                              in.stick[0][0],car.travelDegrees);
            gx_car::Command command{car.vehicle,carControls.held,now,static_cast<float>(carControls.steering)};
            const double rotation=(previousSteering-carControls.steering)*car.travelDegrees*.017453292519943295;
            for(unsigned h=0;h<2;++h){
                if(grabbed&(1u<<h)){
                    if(!trackedWheelInput)gripClock[h]=gx_car::gripAngle(wheelAngle[h],h,!measuredRim && std::abs(carControls.steering)<.05);
                    actions.pulse(h,.40f,30000000);
                }else if(command.held&(1u<<h)){
                    gripClock[h]=gx_loco::wrap(gripClock[h]+rotation);
                }
                command.clock[h]=static_cast<float>(gripClock[h]);
            }
            if(trackedWheelInput && grabbed){
                std::ostringstream msg;
                msg<<"CAR wheel grab vehicle="<<car.vehicle<<" new="<<grabbed<<" held="<<command.held
                   <<" measured="<<measuredRim<<" turn="<<command.turn<<" travel_deg="<<car.travelDegrees
                   <<" left_xy="<<trackedWheel.point[0].x<<","<<trackedWheel.point[0].y
                   <<" right_xy="<<trackedWheel.point[1].x<<","<<trackedWheel.point[1].y
                   <<" clock_rad="<<command.clock[0]<<","<<command.clock[1];
                log(msg.str());
            }
            const bool direct=publishCarCommand(command);
            if(gx_drive_trace::recorder.active()){
                auto& d=traceInput;
                d.mode=1;d.vehicle=car.vehicle;d.direct=direct;d.paired=trackedWheelInput && trackedWheel.paired;
                d.held=command.held;d.tracked=tracked;d.travel=car.travelDegrees;d.command=command.turn;
                d.markerAge=wheelTick && now>=wheelTick ? int(now-wheelTick) : -1;
                for(unsigned h=0;h<2;++h){
                    d.angle[h]=trackedWheelInput ? handAngles[h] : wheelAngle[h];
                    d.clock[h]=command.clock[h];d.distance[h]=pickup[h];
                }
            }
            if(direct && command.held)in.stick[0][0]=0;
            if(trackedWheelInput && command.held && now>=nextWheelTrace){
                nextWheelTrace=now+1000;
                std::ostringstream msg;
                msg<<"CAR steering vehicle="<<car.vehicle<<" held="<<command.held<<" tracked="<<tracked
                   <<" paired="<<trackedWheel.paired<<" direct="<<direct<<" turn="<<command.turn
                   <<" input_rad="<<handAngles[0]<<","<<handAngles[1]
                   <<" clock_rad="<<command.clock[0]<<","<<command.clock[1];
                log(msg.str());
            }
            return;
        }
        const bool driver=bikeDriver;
        const int vehicle=currentBike;
        if (vehicle!=gripVehicle) {
            gripLatch.release(); bikeBars={}; set_bar_held(0,now);
            gripVehicle=vehicle;
        }
        if (calibrate_grip_center(in,vehicle,now)) {
            if(bikeWeapon.equipped || bikeWeapon.guarding()){
                requireCarRelease();
                filterCarRelease(in,0,0);
            }
            bikeWeapon={};bikeWeapon.waitForGrip=true;
            rightBikeGrip.update(0,false,false,0,in.grip[1]);
            bikeAimVehicle=0;
            return;
        }
        GxPose hit[2]={barTargets[0],barTargets[1]};
        if (vehicle && useGripCenter)
            for (auto& bar:hit) bar=gx_panel::compose(bar,gripCenter);
        bool approaching[2]{};
        const bool fittedHands=usesTrackedPalm(vehicle,now);
        bool zone[2]{}, keep[2]{true,true}, tracked[2]{};
        const auto& head=in.head;
        const double fx=-2*(head.qx*head.qz+head.qw*head.qy), fz=-(1-2*(head.qx*head.qx+head.qy*head.qy));
        const double length=std::hypot(fx,fz);
        for (unsigned h=0;h<2;++h) {
            const bool down=in.grip[h]>=.65f;
            if (driver && down && !pressDown[h] && gripPressCount++<60) {
                std::ostringstream msg;
                msg<<"BARS press "<<(h?"R":"L")<<" vehicle="<<vehicle<<" distance_m="
                   <<(vehicle ? gx_bike::distance(hudGrip[h],hit[h]) : -1);
                if (vehicle) {
                    const auto d=gx_panel::relative(hit[h],hudGrip[h]);
                    msg<<" model="<<std::hex<<viewModel<<std::dec<<" hand_minus_bar_m(right,up,back)="
                       <<d.x<<","<<d.y<<","<<d.z<<" host_wrist_target_distance_m="<<gx_bike::distance(bikeVisualGrip[h],barTargets[h]);
                }
                log(msg.str());
            }
            pressDown[h]=down;
            tracked[h]=(in.active_hands & hudHandMask & (1u<<h)) && frame-hudHandFrame<=2 && now-last_pose_tick<=250;
            if (!tracked[h] || !seated) continue;
            const double dx=hudGrip[h].x-head.x, up=hudGrip[h].y-head.y, dz=hudGrip[h].z-head.z;
            keep[h]=!in.head_valid || gx_grip::Zone::keeps(up);
            if (vehicle) {
                zone[h]=useGripCenter ? gx_bike::withinReach(hudGrip[h],hit[h],hit[1-h]) :
                                        gx_bike::canGrab(hudGrip[h],bikeVisualGrip[h],hit[h],hit[1-h]);
                approaching[h]=zone[h];
                if(fittedHands)zone[h]=zone[h] && gx_bike::distance(hudGrip[h],hit[h])<=.105;
                // Tall handlebars can be near shoulder height. Let go on a shoulder reach away from the grip.
                keep[h]=keep[h] || zone[h];
            } else if (in.head_valid && length>.2) {
                zone[h]=gx_grip::Zone::contains((dx*fx+dz*fz)/length,up,(-dx*fz+dz*fx)/length);
            }
        }
        // A bike without a fresh marker pair uses ordinary game input. One captured hand may
        // rest on its grip independently. Two captured physical hands drive only left stick X.
        const unsigned before=unsigned(gripLatch.latched(0)) | (unsigned(gripLatch.latched(1))<<1);
        const double rightDistance=vehicle ? gx_bike::distance(hudGrip[1],hit[1]) : 0;
        const auto rightRoute=rightBikeGrip.update(vehicle,tracked[1],approaching[1],rightDistance,in.grip[1]);
        const bool offBar=!approaching[1] && (bikeChord || rightRoute==gx_grip::BikeRightGrip::VehicleAim);
        if(vehicle)bikeWeapon.update(tracked[1] && std::isfinite(rightDistance) && (grips&triggers&2),offBar,bikeChord,in.grip[1],in.trigger[1]);
        const bool aiming=vehicle && bikeWeapon.equipped;
        const int aimVehicle=aiming ? vehicle : 0;
        if(bikeAimVehicle.exchange(aimVehicle)!=aimVehicle)
            log(aiming ? "BIKE R1 routed to native vehicle aim" : "BIKE R1 vehicle aim released");
        if(vehicle && (aiming || bikeWeapon.draining || bikeWeapon.waitForGrip)) {
            if(aiming)gripLatch.releaseHand(1);
            in.grip[1]=0;
            zone[1]=approaching[1]=false;
        }
        gripLatch.apply(in.grip,seated,vehicle || (!driver && gripLatchEnabled),zone,now,keep,gripLatchEnabled,fittedHands ? approaching : nullptr);
        bool held[2]{};
        unsigned heldMask=0;
        for (unsigned h=0;h<2;++h) {
            const bool grabbed=gripLatch.latched(h);
            if (grabbed!=(bool(before & (1u<<h)))) {
                actions.pulse(h,grabbed?.6f:.3f,grabbed?60000000:30000000);
                log(std::string("GRIP_LATCH hand=")+(h?"R":"L")+(grabbed?" on":" off"));
            }
            held[h]=vehicle && grabbed;
            if (held[h]) {
                in.grip[h]=0; // prevent the native tracked steering path from steering a second time
                heldMask|=1u<<h;
            }
        }
        if(vehicle)in.grip[1]=aiming ? 1.f : 0.f;
        set_bar_held(heldMask,now);
        const double left[]={hudGrip[0].x,hudGrip[0].y,hudGrip[0].z}, right[]={hudGrip[1].x,hudGrip[1].y,hudGrip[1].z};
        const double dt=bikeInputMs ? (now-bikeInputMs)*.001 : 0;
        bikeInputMs=now;
        float steer;
        if (bikeBars.update(vehicle!=0,bikeBarsEnabled,held,tracked,left,right,steer,dt,bikeSensitivity,
                            hit[1].x-hit[0].x, hit[1].z-hit[0].z, bikeDeadzoneCompensation)) {
            in.stick[0][0]=steer;
        }
        if(driver && gx_drive_trace::recorder.active()){
            auto& d=traceInput;
            d.bikeAim=aiming;
            d.compensation=bikeDeadzoneCompensation;
            d.retainMask=unsigned(keep[0]) | (unsigned(keep[1])<<1);
            for(unsigned h=0;h<2;++h)d.heightFromHead[h]=hudGrip[h].y-head.y;
            d.mode=2;d.vehicle=vehicle;d.held=heldMask;d.tracked=unsigned(tracked[0])|(unsigned(tracked[1])<<1);
            d.fit=riderFit.valid();d.markerAge=markerTick && now>=markerTick ? int(now-markerTick) : -1;
            if(d.tracked==3){d.spanX=right[0]-left[0];d.spanZ=right[2]-left[2];}
            d.difference=bikeBars.differenceMetres();d.target=bikeBars.target();d.command=bikeBars.output();
            d.settled=bikeBars.settled();
            for(unsigned h=0;h<2;++h)if(vehicle && tracked[h])d.distance[h]=gx_bike::distance(hudGrip[h],hit[h]);
        }
    }
    unsigned seatLogCount=0;double seatMaxCorrection=0;
    void seat_refresh(){
        if(seatSeated.load()){std::lock_guard<std::mutex> lock(seatMutex);const double m=seatStabilizer.magnitude();if(m>seatMaxCorrection)seatMaxCorrection=m;
            if(++seatLogCount>=900){std::ostringstream o;o<<"SEAT stabiliser max_correction_m="<<std::fixed<<std::setprecision(3)<<seatMaxCorrection
                <<" hz="<<seatSettings.hz<<" enabled="<<seatSettings.enabled<<" leaning="<<seatLeaning.load()<<" max_roll_deg="<<std::setprecision(1)<<seatMaxRoll;log(o.str());seatLogCount=0;seatMaxCorrection=0;seatMaxRoll=0;}}
        const int crouch=crouch_current();
        if(crouch!=crouchLogged){crouchLogged=crouch;log("CROUCH state="+std::to_string(crouch)+" (0 standing, 1 stealth, 2 low cover)");}
        if (!seatSettingsWatch.changed(GetTickCount64())) return;
        const bool nextBike=gx_bike_settings::read(gx_bike_settings::bikeWeaponChord)!=0;
        const bool nextCar=gx_bike_settings::read(gx_bike_settings::carWeaponChord)!=0;
        if(nextCar!=carChord){
            carControls.weapon={};carControls.weapon.waitForGrip=true;
            passengerWeapon={};passengerWeapon.waitForGrip=true;
            if(carIdentity || passengerControls)requireCarRelease();
        }
        if(nextBike!=bikeChord){bikeWeapon={};bikeWeapon.waitForGrip=true;if(gripVehicle)requireCarRelease();}
        bikeChord=nextBike;carChord=nextCar;
        extraScopeStabilization=.01*gx_bike_settings::read(gx_bike_settings::scopeStabilization);
        bikeDeadzoneCompensation=gx_bike_settings::read(gx_bike_settings::deadzoneCompensation);
        bikeSensitivity=gx_bike_settings::read(gx_bike_settings::sensitivity);
        bikeAlignView=gx_bike_settings::read(gx_bike_settings::alignView)!=0;
        bikeBodyFit=gx_bike_settings::riderPoseMode()!=0;
        bodyRelativeOnFoot=gx_bike_settings::read(gx_bike_settings::bodyHeading)!=0;
        load_bike_trim(viewModel,false);
        {bool on=true;wchar_t lg[MAX_PATH];const DWORD gn=GetEnvironmentVariableW(L"LOCALAPPDATA",lg,MAX_PATH);FILE*gf=nullptr;
            if(gn&&gn<MAX_PATH&&!_wfopen_s(&gf,(std::wstring(lg)+L"\\GTAVXR-PSVR2\\gtavxr_grip_latch.txt").c_str(),L"r")&&gf){int v=1;if(fscanf_s(gf,"%d",&v)==1)on=v!=0;fclose(gf);}
            if(on!=gripLatchEnabled){gripLatchEnabled=on;clear_vehicle_grip();log(std::string("GRIP_LATCH settings enabled=")+(on?"1":"0"));}}
        {bool on=true;wchar_t lb[MAX_PATH];const DWORD bn=GetEnvironmentVariableW(L"LOCALAPPDATA",lb,MAX_PATH);FILE*bf=nullptr;
            if(bn&&bn<MAX_PATH&&!_wfopen_s(&bf,(std::wstring(lb)+L"\\GTAVXR-PSVR2\\gtavxr_bike_steer.txt").c_str(),L"r")&&bf){int v=1;if(fscanf_s(bf,"%d",&v)==1)on=v!=0;fclose(bf);}
            if(on!=bikeBarsEnabled){bikeBarsEnabled=on;clear_vehicle_grip();log(std::string("BARS settings enabled=")+(on?"1":"0"));}}
        // %LOCALAPPDATA%\GTAVXR-PSVR2\gtavxr_crouch.txt: "<stealth m> <cover m>" (default 0.40 0.40), "0" = off.
        {double stealth=.40,cover=.40;wchar_t lc[MAX_PATH];const DWORD cn=GetEnvironmentVariableW(L"LOCALAPPDATA",lc,MAX_PATH);FILE*cf=nullptr;
            if(cn&&cn<MAX_PATH&&!_wfopen_s(&cf,(std::wstring(lc)+L"\\GTAVXR-PSVR2\\gtavxr_crouch.txt").c_str(),L"r")&&cf){
                const int got=fscanf_s(cf,"%lf %lf",&stealth,&cover);fclose(cf);
                if(got<1||!(stealth>0)){stealth=cover=0;}else if(got<2)cover=stealth;}
            stealth=stealth<0?0:stealth>.8?.8:stealth;cover=cover<0?0:cover>.8?.8:cover;
            std::lock_guard<std::mutex> lock(seatMutex);
            if(stealth!=crouchStealthMetres||cover!=crouchCoverMetres){crouchStealthMetres=stealth;crouchCoverMetres=cover;
                std::ostringstream o;o<<"CROUCH settings stealth_m="<<stealth<<" cover_m="<<cover;log(o.str());}}
        gx_seat::Settings next;wchar_t la[MAX_PATH];const DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",la,MAX_PATH);
        if(n&&n<MAX_PATH){FILE*file=nullptr;
            if(!_wfopen_s(&file,(std::wstring(la)+L"\\GTAVXR-PSVR2\\gtavxr_seat_stabilizer.txt").c_str(),L"r")&&file){
                double hz=0,lat=next.lateralMetres,up=next.verticalMetres;const int got=fscanf_s(file,"%lf %lf %lf",&hz,&lat,&up);fclose(file);
                if(got<1||!(hz>0))next.enabled=false;else{next.hz=hz<.05?.05:hz>5?5:hz;
                    if(got>1&&lat>=0)next.lateralMetres=lat>.15?.15:lat;if(got>2&&up>=0)next.verticalMetres=up>.15?.15:up;}}}
        std::lock_guard<std::mutex> lock(seatMutex);
        if(next.enabled!=seatSettings.enabled||next.hz!=seatSettings.hz||next.lateralMetres!=seatSettings.lateralMetres||next.verticalMetres!=seatSettings.verticalMetres){
            seatSettings=next;std::ostringstream o;o<<"SEAT settings enabled="<<next.enabled<<" hz="<<next.hz<<" lateral_m="<<next.lateralMetres<<" vertical_m="<<next.verticalMetres;log(o.str());}
    }
    bool panel_free(unsigned k)const{if(k>=gx_panel::COUNT)return false;const unsigned a=panelPlacements.panel[k].anchor;
        return a==gx_panel::HEAD||a==gx_panel::ROOM||a==gx_panel::VEHICLE;}
    // the placed pose of panel k (DEFAULT: unchanged); false = not shown this frame (its anchor is not tracked)
    bool place_panel(XrCompositionLayerQuad&q,unsigned k){
        if(k>=gx_panel::COUNT)return true;const GxPanelPlace&e=panelPlacements.panel[k];if(e.anchor==gx_panel::DEFAULT)return true;
        GxPose p=e.offset;
        if(e.anchor==gx_panel::HEAD){if(!head_space)return false;q.space=head_space;}
        else{GxPose base=gx_panel::identity();
            if(e.anchor==gx_panel::LEFT_HAND||e.anchor==gx_panel::RIGHT_HAND){const unsigned h=e.anchor==gx_panel::RIGHT_HAND?1u:0u;
                if(hudHandFrame!=frame||!(hudHandMask&(1u<<h)))return false;base=hudGrip[h];}
            else if(e.anchor==gx_panel::VEHICLE){if(!panelPlacements.vehicleValid)return false;
                std::lock_guard<std::mutex> lock(seatMutex);
                base=ridingView.trackingSpace(panelPlacements.vehicle);}
            p=gx_panel::compose(base,e.offset);if(e.face&&panelHeadValid)p=gx_panel::faceHead(p,panelHead);q.space=space;}
        q.pose.orientation={float(p.qx),float(p.qy),float(p.qz),float(p.qw)};q.pose.position={float(p.x),float(p.y),float(p.z)};
        q.size.width*=e.scale;q.size.height*=e.scale;return true;
    }
    GxUiVisibility uiVisibility=gx_ui_visibility::defaults();
    void set_ui_visibility(const GxUiVisibility&p){demand(gx_ui_visibility::valid(p),"UI_VISIBILITY_ABI");
        if(memcmp(&p,&uiVisibility,sizeof(p))){uiVisibility=p;rightPlanFrame=rightUiFrame=elementUiFrame=0;}}
    void set_ui_element_profiles(const GxUiElementProfiles&p){demand(gx_ui_element::valid(p),"UI_ELEMENT_PROFILE_ABI");
        if(!gx_ui_element::same(p,uiElementProfiles)){uiElementProfiles=p;rightPlanFrame=rightUiFrame=elementUiFrame=0;}}
#include "menu_layer.inl"
#include "performance_layer.inl"
#include "wrist_layer.inl"
#include "weapon_hud_layer.inl"
#include "native_ui_layer.inl"
#include "hand_context_layer.inl"
#include "buttons_layer.inl" // build167 item 3
#include "fade_layer.inl" // build167 item 4
#include "scope_optic_layer.inl"
    gx_scope_panel::PanelCopy steamScopeCopy;
#include "scope_panel_layer.inl"
#include "eye_chain_session.inl" // 167-neural A2/B2
#include "cheeky_menu_layer.inl" // CheekyFoveatedDLSS F11 menu in the headset
#include "cheeky_gaze_publish.inl" // CheekyFoveatedDLSS per-eye FOV/forward/gaze snapshot
#include "theatre_layer.inl"

    void health(const char*boundary) {
        demand(device.Get()!=nullptr,"XR_NO_DEVICE");
        const HRESULT reason=device->GetDeviceRemovedReason();
        if(frame<8||FAILED(reason)){
            std::ostringstream s;s<<"DEVICE boundary="<<boundary<<" frame="<<frame
                <<" thread="<<GetCurrentThreadId()<<" flags=0x"<<std::hex<<device->GetCreationFlags()
                <<" reason=0x"<<uint32_t(reason);log(s.str());
        }
        if(FAILED(reason)){
            std::ostringstream s;s<<"XR_DEVICE_REMOVED boundary="<<boundary<<" reason=0x"<<std::hex<<uint32_t(reason);
            throw std::runtime_error(s.str());
        }
    }

    gx_quest::TrainerTap questMenu;
    bool steamVrInput=false,psvr2MenuLogged=false,psvr2ShiftLogged=false,l3ShiftLogged=false;

    void initialize(ID3D11Device*d,uint32_t w,uint32_t h,const wchar_t*loader,PreopenedXr* ready=nullptr) {
        demand(d&&w&&h&&w<=4096&&h<=4096&&!instance,"XR_INITIALIZE_INPUT");
        device=d;d->GetImmediateContext(&context);width=w;height=h;
        demand(!(d->GetCreationFlags()&D3D11_CREATE_DEVICE_SINGLETHREADED),"XR_SINGLETHREADED_DEVICE_UNSUPPORTED");
        health("initialize_before");
        if(ready&&ready->take(loader,api,instance,system)){
            log("XR_INSTANCE api=1.0 result=0 reused=1");
        }else{
            const auto started=GetTickCount64();
            demand(loader&&*loader&&api.Load(loader),"XR_LOADER");
            const auto extensions=gx_cheeky::instance_extensions(api);
            XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
            strcpy_s(ci.applicationInfo.applicationName,"GTAVXR Native");
            strcpy_s(ci.applicationInfo.engineName,"GTAVXR");
            ci.applicationInfo.apiVersion=steamvr_bootstrap_requested()?XR_API_VERSION_1_0:XR_CURRENT_API_VERSION;
            ci.enabledExtensionCount=uint32_t(extensions.size());ci.enabledExtensionNames=extensions.data();
            const XrResult created=api.CreateCompatibleInstance(ci,instance);
            log("XR_INSTANCE api="+std::to_string(XR_VERSION_MAJOR(ci.applicationInfo.apiVersion))+
                "."+std::to_string(XR_VERSION_MINOR(ci.applicationInfo.apiVersion))+
                " result="+std::to_string(static_cast<int>(created))+
                " reused=0 elapsed_ms="+std::to_string(GetTickCount64()-started));
            check(created,"CreateInstance");demand(api.LoadForInstance(instance),"XR_ENTRYPOINTS");
            XrSystemGetInfo si{XR_TYPE_SYSTEM_GET_INFO};si.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
            check(api.GetSystem(instance,&si,&system),"GetSystem");
        }
        XrSystemProperties uiProperties{XR_TYPE_SYSTEM_PROPERTIES};
        XrSystemEyeGazeInteractionPropertiesEXT eyeGazeProperties{XR_TYPE_SYSTEM_EYE_GAZE_INTERACTION_PROPERTIES_EXT};
        if(gx_cheeky::gaze_extension_enabled())uiProperties.next=&eyeGazeProperties; // chained only when the instance enabled it
        check(api.GetSystemProperties(instance,system,&uiProperties),"UiSystemProperties");
        actions.eyeGazeRequested=gx_cheeky::gaze_extension_enabled()&&eyeGazeProperties.supportsEyeGazeInteraction;
        if(gx_cheeky::gaze_extension_enabled())log(std::string("XR_EYE_GAZE extension=1 system_supported=")+(actions.eyeGazeRequested?"1":"0"));
        // SteamVR reports "SteamVR/OpenXR : playstation_vr2" for PSVR2 through the PC adapter.
        actions.psvr2=strstr(uiProperties.systemName,"playstation_vr2")!=nullptr;
        std::string systemName=uiProperties.systemName;
        for(char& c:systemName)if(c>='A' && c<='Z')c=char(c-'A'+'a');
        actions.questSystem=systemName.find("quest")!=std::string::npos;
        traceSystem=uiProperties.systemName;
        log(std::string("XR_SYSTEM name=")+uiProperties.systemName+" psvr2="+(actions.psvr2?"1":"0"));
        uiMaxLayers=(std::min)(uiProperties.graphicsProperties.maxLayerCount,16u);
        uiMaxWidth=uiProperties.graphicsProperties.maxSwapchainImageWidth;uiMaxHeight=uiProperties.graphicsProperties.maxSwapchainImageHeight;
        demand(uiMaxLayers&&uiMaxWidth&&uiMaxHeight,"XR_UI_CAPABILITIES");
        XrGraphicsRequirementsD3D11KHR requirements{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D11_KHR};
        check(api.GetD3D11GraphicsRequirementsKHR(instance,system,&requirements),"GraphicsRequirements");
        ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;DXGI_ADAPTER_DESC desc{};
        demand(SUCCEEDED(d->QueryInterface(IID_PPV_ARGS(&dx)))&&SUCCEEDED(dx->GetAdapter(&adapter))&&SUCCEEDED(adapter->GetDesc(&desc)),"XR_D3D_ADAPTER");
        demand(desc.AdapterLuid.HighPart==requirements.adapterLuid.HighPart&&desc.AdapterLuid.LowPart==requirements.adapterLuid.LowPart&&d->GetFeatureLevel()>=requirements.minFeatureLevel,"XR_ADAPTER_OR_FEATURE");
        uint32_t n=0;check(api.EnumerateViewConfigurationViews(instance,system,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,0,&n,nullptr),"ViewCount");
        demand(n==2,"XR_STEREO_COUNT");std::array<XrViewConfigurationView,2> configs{{{XR_TYPE_VIEW_CONFIGURATION_VIEW},{XR_TYPE_VIEW_CONFIGURATION_VIEW}}};
        check(api.EnumerateViewConfigurationViews(instance,system,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,2,&n,configs.data()),"ViewConfigs");
        check(api.EnumerateEnvironmentBlendModes(instance,system,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,0,&n,nullptr),"BlendCount");
        demand(n&&n<=16,"XR_BLEND_COUNT");std::vector<XrEnvironmentBlendMode> blends(n);
        check(api.EnumerateEnvironmentBlendModes(instance,system,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,n,&n,blends.data()),"BlendModes");
        demand(std::find(blends.begin(),blends.end(),XR_ENVIRONMENT_BLEND_MODE_OPAQUE)!=blends.end(),"XR_OPAQUE");
        XrGraphicsBindingD3D11KHR graphics{XR_TYPE_GRAPHICS_BINDING_D3D11_KHR};graphics.device=d;
        XrSessionCreateInfo sc{XR_TYPE_SESSION_CREATE_INFO};sc.systemId=system;sc.next=&graphics;check(api.CreateSession(instance,&sc,&session),"CreateSession");
        actions.initialize(api.GetInstanceProcAddr,instance,session);
        for(unsigned i=0;i<gx_profiles::kProfileCount;++i){
            if(actions.unsupportedProfiles&(1u<<i))
                log(std::string("XR_BINDING_UNSUPPORTED profile=")+gx_profiles::kProfiles[i].path);
        }
        XrReferenceSpaceCreateInfo rc{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};rc.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_LOCAL;rc.poseInReferenceSpace.orientation.w=1;
        check(api.CreateReferenceSpace(session,&rc,&space),"CreateLocalSpace");
        rc.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_VIEW;
        check(api.CreateReferenceSpace(session,&rc,&head_space),"CreateHeadSpace");
        // build165 item 18: optional STAGE space = the runtime floor. Failure is not a fault: the EXE falls back to the countdown.
        rc.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_STAGE;
        if(XR_FAILED(api.GetInstanceProcAddr(instance,"xrLocateSpace",reinterpret_cast<PFN_xrVoidFunction*>(&locate_floor)))||!locate_floor||
           XR_FAILED(api.CreateReferenceSpace(session,&rc,&stage_space))){stage_space={};locate_floor=nullptr;log("STAGE_SPACE_UNAVAILABLE");}
        else log("STAGE_SPACE_READY");
        check(api.EnumerateSwapchainFormats(session,0,&n,nullptr),"FormatCount");demand(n&&n<=256,"XR_FORMAT_COUNT");
        std::vector<int64_t> formats(n);check(api.EnumerateSwapchainFormats(session,n,&n,formats.data()),"Formats");
        // Task123: display-encoded BGRA bytes, not HDR, go into the matching sRGB swapchain.
        for(auto f:{DXGI_FORMAT_B8G8R8A8_UNORM_SRGB,DXGI_FORMAT_B8G8R8A8_UNORM})
            if(!selected_format&&std::find(formats.begin(),formats.end(),f)!=formats.end()) selected_format=f;
        // 167-neural A2: a runtime without BGRA swapchains gets RGBA ones; every copy into them becomes a draw (swap_copy)
        for(auto f:{DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,DXGI_FORMAT_R8G8B8A8_UNORM})
            if(!selected_format&&std::find(formats.begin(),formats.end(),f)!=formats.end()){selected_format=f;swapRgba=true;}
        demand(selected_format,"XR_SWAPCHAIN_FORMAT");
        for(unsigned e=0;e<2;++e) {
            demand(configs[e].maxImageRectWidth>=w&&configs[e].maxImageRectHeight>=h,"XR_IMAGE_SIZE");
            XrSwapchainCreateInfo sw{XR_TYPE_SWAPCHAIN_CREATE_INFO};sw.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT|XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT|XR_SWAPCHAIN_USAGE_TRANSFER_SRC_BIT;
            sw.format=selected_format;sw.sampleCount=1;sw.width=w;sw.height=h;sw.faceCount=sw.arraySize=sw.mipCount=1;
            check(api.CreateSwapchain(session,&sw,&eyes[e].swap),"CreateSwapchain");
            check(api.EnumerateSwapchainImages(eyes[e].swap,0,&n,nullptr),"ImageCount");demand(n&&n<=16,"XR_IMAGE_COUNT");
            eyes[e].images.assign(n,{XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
            check(api.EnumerateSwapchainImages(eyes[e].swap,n,&n,reinterpret_cast<XrSwapchainImageBaseHeader*>(eyes[e].images.data())),"Images");
        }
        // Avoid creating a new swapchain in the middle of an active VR session.
        prepare_timing_panel();
        log("EYE_VIEWS recommended="+std::to_string(configs[0].recommendedImageRectWidth)+"x"+std::to_string(configs[0].recommendedImageRectHeight)+","+
            std::to_string(configs[1].recommendedImageRectWidth)+"x"+std::to_string(configs[1].recommendedImageRectHeight)+" max="+
            std::to_string(configs[0].maxImageRectWidth)+"x"+std::to_string(configs[0].maxImageRectHeight)+" chosen="+std::to_string(w)+"x"+std::to_string(h));
        LARGE_INTEGER frequency;QueryPerformanceFrequency(&frequency);timingFrequency=frequency.QuadPart;
        XrInstanceProperties properties{XR_TYPE_INSTANCE_PROPERTIES};check(api.GetInstanceProperties(instance,&properties),"InstanceProperties");
        steamVrInput=steamvr_runtime(properties.runtimeName);
        traceRuntime=properties.runtimeName;
        gx_drive_trace::recorder.device(traceSystem,traceRuntime,"left=unknown right=unknown");
        log("INITIALIZED width="+std::to_string(w)+" height="+std::to_string(h)+" format="+std::to_string(selected_format)+(swapRgba?" swap=rgba":"")+" qpc_frequency="+std::to_string(frequency.QuadPart)+" runtime="+properties.runtimeName+" runtime_version="+std::to_string(properties.runtimeVersion));
        health("initialize_after");
    }
    void poll() {
        for(unsigned i=0;i<64;++i) {
            XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};auto r=api.PollEvent(instance,&event);
            if(r==XR_EVENT_UNAVAILABLE)return;check(r,"PollEvent");
            if(event.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING){terminal=true;return;}
            if(event.type==XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING){
                const auto&change=*reinterpret_cast<const XrEventDataReferenceSpaceChangePending*>(&event);
                if(change.session==session&&change.referenceSpaceType==XR_REFERENCE_SPACE_TYPE_LOCAL)pauseSpaceChange=change.changeTime;
                continue;
            }
            if(event.type==XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED){
                const auto profiles=actions.current_profiles();
                gx_drive_trace::recorder.device(traceSystem,traceRuntime,profiles);
                log("XR_INPUT_PROFILE "+profiles);
                log("XR_INPUT_BOUND "+actions.bound_sources());continue;}
            if(event.type!=XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED)continue;
            auto&s=*reinterpret_cast<XrEventDataSessionStateChanged*>(&event);demand(s.session==session,"XR_EVENT_SESSION");state=s.state;
            log("STATE value="+std::to_string(state));
            if(state!=XR_SESSION_STATE_FOCUSED){clear_scope_tracking();gx_scope_scene::scene.reset();}
            if(state==XR_SESSION_STATE_READY||state==XR_SESSION_STATE_STOPPING){pauseAnchor.reset();theatreAnchor.reset();}
            if(state==XR_SESSION_STATE_READY&&!running){XrSessionBeginInfo b{XR_TYPE_SESSION_BEGIN_INFO};b.primaryViewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;check(api.BeginSession(session,&b),"BeginSession");running=true;}
            if(state==XR_SESSION_STATE_STOPPING&&running){demand(!begun,"XR_STOP_WITH_OPEN_FRAME");check(api.EndSession(session),"EndSession");running=false;}
            if(state==XR_SESSION_STATE_EXITING||state==XR_SESSION_STATE_LOSS_PENDING)terminal=true;
        }
        throw std::runtime_error("XR_EVENT_BOUND");
    }
    bool restartable_terminal(const char*reason)const {
        for(const auto&p:uiPanels)if(p.eye.acquired)return false;
        for(const auto&hand:scopeEye)for(const auto&eye:hand)if(eye.acquired)return false;
        return reason&&!strcmp(reason,"XR_TERMINAL")&&terminal&&!fault&&!begun&&
            !eyes[0].acquired&&!eyes[1].acquired&&!scopePanelEye.acquired&&!overlayEye.acquired&&
            !nativeMenuPanel.eye.acquired&&!wristEye.acquired&&!weaponHudEye.acquired&&!rightUiEye.acquired&&!elementUiEye.acquired&&!wantedUiPanel.eye.acquired;
    }
    void pose_receipt(bool rejected,bool renormalized) {
        if(renormalized&&!poseRenormalizedLogged){poseRenormalizedLogged=true;log("XR_POSE_RENORMALIZED");}
        if(rejected&&(++poseRejected==1||poseRejected%120==0))log("XR_POSE_REJECTED");
    }
    GxFrame begin(uint64_t gen) {
        const long long perfStart147=Perf147::now();perf147.steps.reset(perfStart147);
        demand(!fault&&!begun&&gen,"XR_BEGIN_STATE");health("begin_before");perf147.cpu("poll_events",[&](){poll();});demand(!terminal,"XR_TERMINAL");
        GxFrame out{};out.size=sizeof(out);out.generation=gen;copied=0;visible=false;reset_frame_presentation();
        if(steamVrInput)for(unsigned eye=0;eye<worldProbe.size();++eye){
            std::string detail;
            if(worldProbe[eye].Read(context.Get(),detail))
                log("WORLD_PIXELS eye="+std::to_string(eye)+detail);
        }
        if(!running)return out;
        if(pacing.enabled)pacing.beginWait(Perf147::now(),perfStart147);
        XrFrameWaitInfo wi{XR_TYPE_FRAME_WAIT_INFO};check(perf147.cpu("xrWaitFrame",[&](){return api.WaitFrame(session,&wi,&timing);}),"WaitFrame");
        {   // build133 FRAME_TIMING: delivered cadence between successive WaitFrame returns, every 600 frames.
            LARGE_INTEGER now;QueryPerformanceCounter(&now);
            if(pacing.enabled)pacing.t[StartupPacing::Setup]=now.QuadPart;
            if(timingLast&&timingFrequency>0){const double ms=double(now.QuadPart-timingLast)*1000.0/double(timingFrequency);
                const double period=double(timing.predictedDisplayPeriod)/1e6;++timingFrames;timingSumMs+=ms;if(ms>timingMaxMs)timingMaxMs=ms;
                if(period>0&&ms>period*1.5)++timingLate;
                if(timingFrames>=600){std::ostringstream s;s<<std::fixed<<std::setprecision(2)<<"FRAME_TIMING frames="<<timingFrames<<" avg_ms="<<timingSumMs/double(timingFrames)
                    <<" max_ms="<<timingMaxMs<<" period_ms="<<period<<" late="<<timingLate<<" width="<<width<<" height="<<height
                    <<" batched_pairs="<<eyeChain.batchedPairs<<" single_eyes="<<eyeChain.singleEyes;log(s.str());
                    eyeChain.batchedPairs=eyeChain.singleEyes=0;
                    timingFrames=timingLate=0;timingSumMs=timingMaxMs=0;}}
            timingLast=now.QuadPart;
        }
        if(pauseSpaceChange&&timing.predictedDisplayTime>=pauseSpaceChange){std::lock_guard<std::mutex> lock(seatMutex);ridingView.leave();pauseAnchor.reset();theatreAnchor.reset();clear_scope_tracking();gx_scope_scene::scene.reset();pauseSpaceChange=0;}
        XrFrameBeginInfo bi{XR_TYPE_FRAME_BEGIN_INFO};check(perf147.cpu("xrBeginFrame",[&](){return api.BeginFrame(session,&bi);}),"BeginFrame");begun=true;++frame;generation=gen;
        perf147.open(device.Get(),context.Get(),frame,generation);
        health("begin_after");
        XrViewLocateInfo li{XR_TYPE_VIEW_LOCATE_INFO};li.viewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;li.displayTime=timing.predictedDisplayTime;li.space=space;
        XrViewState vs{XR_TYPE_VIEW_STATE};uint32_t count=0;check(perf147.cpu("xrLocateViews",[&](){return api.LocateViews(session,&li,&vs,2,&count,rendered.data());}),"LocateViews");
        last_pose_tick=GetTickCount64();
        constexpr XrViewStateFlags valid=XR_VIEW_STATE_POSITION_VALID_BIT|XR_VIEW_STATE_ORIENTATION_VALID_BIT|XR_VIEW_STATE_POSITION_TRACKED_BIT|XR_VIEW_STATE_ORIENTATION_TRACKED_BIT;
        visible=timing.shouldRender&&count==2&&(vs.viewStateFlags&valid)==valid&&state==XR_SESSION_STATE_FOCUSED;
        std::array<pose075::Pose,2> ps{pose(rendered[0].pose),pose(rendered[1].pose)};
        bool rejected=false,renormalized=false;
        for(unsigned e=0;e<count&&e<2;++e){
            const auto result=gx_pose::validate(ps[e]);
            rejected|=result==gx_pose::Rejected;renormalized|=result==gx_pose::Renormalized;
            if(result==gx_pose::Renormalized)rendered[e].pose.orientation={float(ps[e].qx),float(ps[e].qy),float(ps[e].qz),float(ps[e].qw)};
        }
        visible=visible&&!rejected;
        if(!anchored) {
            if(visible&&startup.accept(true,true,ps)){
                auto midpoint=shared086::midpoint(ps[0],ps[1]);const auto result=gx_pose::validate(midpoint);
                rejected|=result==gx_pose::Rejected;renormalized|=result==gx_pose::Renormalized;
                if(!rejected){
                    {std::lock_guard<std::mutex> lock(seatMutex);ridingView.leave();}
                    reference=midpoint;anchored=true;log("REFERENCE_READY");
                }
                else{startup.stable=0;visible=false;}
            }
            else{if(!visible)startup.stable=0;visible=false;}
        }
        if(!visible)continuity.lost();
        else{
            const bool pending=continuity.pending;
            const auto result=continuity.observe(ps,timing.predictedDisplayTime,reference);
            if(result==ready078::Continuity::Wait){
                visible=false;
                if(!pending)log("REFERENCE_HOLD frame="+std::to_string(frame));
            }else if(result==ready078::Continuity::Rebase){
                {std::lock_guard<std::mutex> lock(seatMutex);ridingView.leave();}
                pauseAnchor.reset();theatreAnchor.reset();panelHeadValid=false;
                clear_scope_tracking();gx_scope_scene::scene.reset();
                log("REFERENCE_REBASE frame="+std::to_string(frame)+" y="+std::to_string(reference.y));
            }else if(pending)log("REFERENCE_RESTORED frame="+std::to_string(frame));
        }
        pose_receipt(rejected,renormalized);
        out.id=frame;out.display_time=timing.predictedDisplayTime;out.renderable=visible;out.reference=pod(reference);
        for(unsigned e=0;e<2;++e){out.eyes[e]=pod(ps[e]);auto&f=rendered[e].fov;out.fov[e]={f.angleLeft,f.angleRight,f.angleUp,f.angleDown};}
        if(visible&&!fovLogged){fovLogged=true;std::ostringstream s;s<<std::setprecision(6)<<"EYE_FOV left="<<rendered[0].fov.angleLeft<<','<<rendered[0].fov.angleRight<<','
            <<rendered[0].fov.angleUp<<','<<rendered[0].fov.angleDown<<" right="<<rendered[1].fov.angleLeft<<','<<rendered[1].fov.angleRight<<','<<rendered[1].fov.angleUp<<','
            <<rendered[1].fov.angleDown<<" width="<<width<<" height="<<height;log(s.str());}
        if(visible&&(submitted==0||frame%120==0)){
            std::ostringstream s;s<<std::setprecision(10)<<"POSE frame="<<frame<<" generation="<<generation<<" reference="<<reference.x<<','<<reference.y<<','<<reference.z<<','<<reference.qx<<','<<reference.qy<<','<<reference.qz<<','<<reference.qw;
            for(unsigned e=0;e<2;++e){auto&p=ps[e];auto&f=out.fov[e];s<<" eye"<<e<<'='<<p.x<<','<<p.y<<','<<p.z<<','<<p.qx<<','<<p.qy<<','<<p.qz<<','<<p.qw<<" fov"<<e<<'='<<f.left<<','<<f.right<<','<<f.up<<','<<f.down;}
            log(s.str());
        }
        perf147.cpuRecord(frame,generation,"begin",timing.predictedDisplayTime,timing.predictedDisplayPeriod,timing.shouldRender!=0,perfStart147,Perf147::now());
        pacing.open(context.Get(),frame,visible);
        return out;
    }
#include "frame_capture.inl"
    void finish_input(GxInput& out){
        const uint64_t hapticNow=GetTickCount64();
        const bool focused=running && anchored && state==XR_SESSION_STATE_FOCUSED;
        pedContact.buttons(out,focused && !panel && !overlayState.visible && !cheekyMenuOpen && !seatSeated.load(),hapticNow);
        const bool motionControls=focused && (actions.psvr2 || actions.questTouch());
        const bool validWheelInput=motionControls && out.head_valid && (out.active_hands & actions.gripActive & 2) &&
            !panel && !cheekyMenuOpen && !(overlayState.visible && overlayState.version!=2);
        weaponWheelInput.store(validWheelInput ? (hapticNow<<4) | 1u | (out.grip[1]>=.25f ? 2u : 0u) |
            ((out.buttons & (GX_B|GX_Y|GX_MENU)) ? 4u : 0u) | ((carControls.aiming() || bikeWeapon.equipped) ? 8u : 0u) : 0);
        const bool cameraInput=missionCamera.route(out,motionControls && !panel && !overlayState.visible &&
            !cheekyMenuOpen && !actions.remap.shiftLatch,actions.triggerActive,actions.stickActive,hapticNow);
        auto wheelOpen=characterWheelOpened.load();
        const auto lamp=shotgunLightContext.load();
        const bool gameplay=motionControls && !seatSeated.load() &&
            !panel && !overlayState.visible && !cheekyMenuOpen;
        const bool worldHold=gameplay && !cameraInput && !nativeScope && out.head_valid &&
            !actions.remap.shiftLatch && !actions.modifierActive && !(wheelOpen && hapticNow-wheelOpen<100);
        props.observe(supportPublication,out,worldHold ? actions.gripActive : 0,actions.questTouch(),hapticNow,log);
        const bool lampEligible=gameplay && lamp && uint32_t(hapticNow)-uint32_t(lamp)<=180 &&
            !(wheelOpen && hapticNow-wheelOpen<100);
        bool gripBinding=false;
        const int lampSupport=lampEligible ? gx_support105::sample(supportPublication,out,actions.triggerActive,actions.gripActive,&gripBinding) : -1;
        const unsigned binding=lampSupport==0 ? (gripBinding ? 2u : 4u) : 0u;
        shotgunSupport.store(binding ? (lamp&0xffffffff00000000ULL)|(uint32_t(hapticNow)&~7u)|binding : 0);
        if(!lampEligible || (actions.stickActive&2)){
            const bool edge=weaponLight.route(out,lampEligible,actions.remap.shiftLatch && actions.modifierActive,binding==2);
            if(edge)shotgunLightRequest=(lamp&0xffffffff00000000ULL)|(uint32_t(hapticNow)&~1u)|unsigned(weaponLight.captured);
        }
        if(!lampEligible)shotgunLightRequest=0;
        unsigned axes=characterWheel.route(out,motionControls && out.head_valid && actions.stickActive==3 &&
            !panel && !overlayState.visible && !cheekyMenuOpen,wheelOpen && hapticNow-wheelOpen<100);
        characterWheelSample.store(axes ? (hapticNow<<17)|axes : 0);
        if(!axes)characterWheelOpened=0;
        const bool footGameplay=motionControls && !cameraInput && out.head_valid &&
            !seatSeated.load() && !panel && !overlayState.visible && !cheekyMenuOpen &&
            !(out.buttons&(GX_MENU|GX_LCLICK|GX_RCLICK)) &&
            stealthOnFoot.load() && hapticNow-crouchReportMs.load()<200;
        const bool footInput=footGameplay && !actions.modifierActive;
        // Sample the press independently of the virtual pad so A remains UI confirm.
        // A held confirm must see a fresh release in gameplay before it can jump.
        const bool jumpInput=footGameplay && !actions.remap.shiftLatch && (out.active_hands&2) && !(out.buttons&(GX_B|GX_X|GX_Y));
        if(!jumpInput)footJumpRequest=0;
        else if(jumpReady && (out.buttons&GX_A) && defaultFootPrimary())footJumpRequest=hapticNow;
        jumpReady=jumpInput && !(out.buttons&GX_A);
        sampleResultPress(out,motionControls && !cameraInput && !panel && !overlayState.visible &&
                          !cheekyMenuOpen && !actions.remap.shiftLatch,hapticNow);
        sprintForward=footInput && (actions.stickActive&1) && out.stick[0][1]>(sprintForward ? .85f : .90f);
        const bool walking=footInput && (actions.stickActive&1) && out.stick[0][1]>.4f &&
            gx_body_heading::forwardIntent(out.stick[0][0],out.stick[0][1]);
        const int sprintBits=(walking ? walkForward : 0) | (sprintForward ? footSprintForward : 0) |
            (jumpInput && (out.buttons&GX_A) ? footPrimaryPressed : 0);
        footSprintSample=sprintBits ? (hapticNow<<4)|sprintBits : 0;
        const bool leftClick=(out.buttons&GX_LCLICK)!=0;
        if(!motionControls || seatSeated.load())nativeDuckBlockedUntil=0;
        else if(leftClick || lastStealthL3 || panel || overlayState.visible || cheekyMenuOpen)
            // The host waits up to 300 ms to distinguish a tap from a double click.
            // Cover the release and its delayed pulse, then restore keyboard duck.
            nativeDuckBlockedUntil=hapticNow+500;
        lastStealthL3=motionControls && leftClick;
        const bool stealthEligible=footInput && (actions.stickActive&2) && !(out.buttons&(GX_A|GX_B|GX_X|GX_Y));
        if(!stealthEligible)stealthRequest=0;
        if(stealthFlick.update(stealthEligible,out.stick[1][0],out.stick[1][1]))stealthRequest=hapticNow;
        const auto car=current_car(hapticNow);
        const bool bikeHaptics=(script_vehicle()&1)!=0 || car.vehicle!=0;
        if(bikeHaptics!=bikeHapticActive){
            bikeHapticActive=bikeHaptics;rumbleTick=0;nativeRumble={};
            if(bikeHaptics){
                bikeContinuousStart=actions.continuousApplications;bikePulseStart=actions.gripApplications;
                bikeHapticCheck=hapticNow;
            }
        }
        const auto engine=engineRunningTick.load();
        const bool engineOn=car.vehicle ? car.engine : bikeHaptics && engine && engine+200>hapticNow;
        const bool previousSense=senseBridge.active;
        senseBridge.begin(hapticNow,focused && actions.psvr2 && !panel && !overlayState.visible && !cheekyMenuOpen);
        senseGunRequested.store(senseBridge.active,std::memory_order_relaxed);
        senseGearRequested.store(senseBridge.active && bikeHaptics,std::memory_order_relaxed);
        if(previousSense!=senseBridge.active)log(senseBridge.active ? "SENSE_HAPTICS route=toolkit" : "SENSE_HAPTICS route=openxr");
        if(update_weapon_haptics(out,focused && actions.psvr2,bikeHaptics,hapticNow))rumbleTick=0;
        const auto wanted=weaponFitWanted.load(std::memory_order_relaxed);
        if(wanted && hapticNow-wanted<125 && motionControls && !bikeHaptics && !panel &&
           !overlayState.visible && !cheekyMenuOpen){
            int support=gx_support105::sample(supportPublication,out,actions.triggerActive,actions.gripActive);
            weaponFitHand=support>=0 ? (hapticNow<<2)|unsigned(support+1) : 0;
        }else weaponFitHand=0;
        const auto click=reloadClick.exchange(0);
        if(click && focused && motionControls && !panel && !overlayState.visible && !cheekyMenuOpen &&
           !bikeHaptics && hapticNow-click<120 && supportPublication){
            gx_support105::Snapshot ownership{};SIZE_T bytes=0;
            if(ReadProcessMemory(GetCurrentProcess(),supportPublication,&ownership,sizeof(ownership),&bytes) &&
               bytes==sizeof(ownership) && ownership.mask==3 && ownership.sequence<=out.sequence &&
               out.sequence-ownership.sequence<=2){
                for(unsigned h=0;h<2;++h){
                    if(ownership.owners[1-h]!=gx_hand_context::WEAPON || ownership.owners[h]==gx_hand_context::WEAPON)continue;
                    if(hapticNow>=nextWeaponGain){weaponGain=gx_bike::hapticGain(false);nextWeaponGain=hapticNow+1000;}
                    if(weaponGain>0)actions.pulse(h,std::min(1.f,.66f*weaponGain),32000000);
                }
            }
        }
        striking=0;closedFists=0;
        const unsigned heldTool=heldMelee(hapticNow);
        const bool impactEligible=motionControls && out.head_valid && !seatSeated.load() && !bikeHaptics &&
            !panel && !overlayState.visible && !cheekyMenuOpen && !armedFeedback.load();
        const unsigned tool=impactEligible ? heldTool&3u : 0;
        const unsigned toolHand=heldTool>>2;
        if(tool!=meleeTool || (tool && toolHand!=meleeToolHand)){
            for(unsigned h=0;h<2;++h){
                swings[h].audible=false;swings[h].pendingContact=swings[h].toolContactUntil=0;meleeAudio.clear(h);
            }
        }
        meleeTool=tool;meleeToolHand=toolHand;
        for(unsigned h=0;h<2;++h){
            auto contact=palmImpact[h].exchange(0);
            auto damage=pedDamageImpact[h].exchange(0);
            // GTA's damage record can arrive after the controller stops.
            const bool active=impactEligible && (out.active_hands&(1u<<h));
            if(damage && active && (!heldTool || (tool && toolHand==h)) && hapticNow-damage<=120)
                strikePulse(h,hapticNow,true,true);
            auto& motion=swings[h];
            const unsigned bit=1u<<(8+h);
            if(heldTool){
                meleeSwingRequest[h]=0;meleeMotionQuery.fetch_and(~bit);motion.pendingContact=0;
                const bool sampled=active && tool && toolHand==h && hapticNow-motion.sampledAt<=65;
                const bool swinging=sampled && motion.deliberateToolStroke(motion.audible);
                if(swinging){
                    striking|=1u<<h;
                    motion.toolContactUntil=hapticNow+95;
                    if(!motion.audible)meleeAudio.publish(h,0,hapticNow,false);
                    if(hapticNow>=motion.nextImpact){
                        if(hapticNow>=nextWeaponGain){weaponGain=gx_bike::hapticGain(false);nextWeaponGain=hapticNow+1000;}
                        actions.melee_motion(h,motion.speed,weaponGain,hapticNow,tool);
                    }
                }
                motion.audible=swinging;
                if(!active)meleeAudio.clear(h);
                continue;
            }
            if(impactEligible && (out.active_hands & actions.gripActive & (1u<<h)) && out.grip[h]>=.65f &&
               hapticNow-motion.sampledAt<=50 && motion.speed>.35f){
                if(hapticNow>=motion.nextQuery){
                    meleeMotionQuery.fetch_or(bit);
                    motion.nextQuery=hapticNow+50;
                }
                const auto permit=meleeSwingRequest[h].load();
                if(permit && hapticNow-(permit>>1)<=110 && (!(permit&1) || out.trigger[h]>=.5f) &&
                   hapticNow>=motion.nextImpact){
                    if(hapticNow>=nextWeaponGain){weaponGain=gx_bike::hapticGain(false);nextWeaponGain=hapticNow+1000;}
                    actions.melee_motion(h,motion.speed,weaponGain,hapticNow);
                }
            }else{
                meleeSwingRequest[h]=0;meleeMotionQuery.fetch_and(~bit);motion.nextQuery=0;
            }
            if(impactEligible && (out.active_hands & actions.gripActive & (1u<<h)) &&
               out.grip[h]>=.65f && swings[h].fastUntil && hapticNow<=swings[h].fastUntil){
                striking|=1u<<h;
                const bool fist=out.trigger[h]>=.5f;
                if(fist)closedFists|=1u<<h;
                if(!swings[h].audible)meleeAudio.publish(h,0,hapticNow,fist);
                swings[h].audible=true;

            }else{
                swings[h].audible=false;
                if(!impactEligible)meleeAudio.clear(h);
            }
            // Palm traces and controller velocity are sampled on different clocks. Match
            // their edges even if the hand stopped at the surface or the trace arrived first.
            const bool fist=impactEligible && (out.active_hands & actions.gripActive & (1u<<h)) &&
                out.grip[h]>=.65f && out.trigger[h]>=.5f;
            if(!fist){motion.pendingContact=0;continue;}
            if(contact && hapticNow-contact<=100)motion.pendingContact=contact;
            if(motion.pendingContact && hapticNow-motion.pendingContact<=70 && motion.fastUntil &&
               hapticNow<=motion.fastUntil+85){
                closedFists|=1u<<h;strikePulse(h,hapticNow);motion.pendingContact=0;
            }
        }
        if(!impactEligible)impactMuteUntil=0;
        const bool freshRumble=!bikeHaptics && rumbleTick && hapticNow-rumbleTick<=200;
        spatialOwnerGate.input(hapticNow,freshRumble?nativeRumble.heavy:0,freshRumble?nativeRumble.light:0);
        bool accepted=true;
        const unsigned weather=gx_storm::current(hapticNow);
        const bool quietStorm=(weather&gx_storm::MuteThunder)!=0;
        const bool stormWeather=(weather&(gx_storm::Thunder|gx_storm::MuteThunder))!=0;
        const bool storm=stormWeather && !quietStorm && focused && out.head_valid && out.active_hands &&
            !panel && !overlayState.visible && !cheekyMenuOpen;
        const bool footStorm=storm && !bikeHaptics && !seatSeated.load();
        auto shapeThunder=[&](const gx_bike::AudioReading& mix,unsigned hands,float gain){
            if(mix.status!=S_OK || !mix.tick || hapticNow>mix.tick+125){thunder.reset();return;}
            if(thunder.sample(hapticNow,bikeHaptics,mix.lowBand,hands,gain) && hapticNow>=thunderReport){
                thunderReport=hapticNow+1500;
                log(std::string("STEREO_THUNDER route=")+(bikeHaptics ? "vehicle_" : "foot_")+(senseBridge.active ? "sense" : "xr")+
                    " hands="+std::to_string(hands)+" bass="+std::to_string(mix.lowBand.side[0].amplitude)+","+std::to_string(mix.lowBand.side[1].amplitude)+
                    " left="+std::to_string(thunder.output.side[0].amplitude)+" right="+std::to_string(thunder.output.side[1].amplitude));
            }
        };
        if(!bikeHaptics){
            const bool mute=striking!=0 || hapticNow<impactMuteUntil;
            if(weather && hapticNow>=nextWeaponGain){weaponGain=gx_bike::hapticGain(false);nextWeaponGain=hapticNow+1000;}
            if(footStorm && !mute && hapticNow>=muteShotMotorsUntil)
                shapeThunder(bikeAudio.read(),out.active_hands,weaponGain);
            else thunder.reset();
            // Unlabelled gamepad packets include repeated storm pulses even
            // between rolls. Never replay those in an audio gap or while muted.
            if(stormWeather)accepted=gx_haptic::stereo(actions,senseBridge,thunder.output,out.active_hands);
            else accepted=actions.native_rumble(mute?0.f:spatialOwnerGate.issuedHeavy,mute?0.f:spatialOwnerGate.issuedLight);
        }
        const bool tracing=gx_drive_trace::recorder.active();
        if(tracing){
            traceInput={};
            auto& d=traceInput;
            d.stamp=gx_drive_trace::clockUs();d.sequence=out.sequence;
            d.menu=panel || overlayState.visible || cheekyMenuOpen || !focused;
            d.controller=actions.psvr2 ? 1 : actions.questTouch() ? 2 : 0;
            d.toggle=gripLatchEnabled;d.enabled=bikeBarsEnabled;d.sensitivity=bikeSensitivity;
            d.x=out.stick[0][0];d.y=out.stick[0][1];
            d.width=width;d.height=height;
            for(unsigned h=0;h<2;++h){d.grip[h]=out.grip[h];d.trigger[h]=out.trigger[h];}
        }
        vehicle_grip(out,actions.triggerActive,actions.gripActive);
        if(tracing){
            traceInput.pad=out.stick[0][0];
            traceInput.phone=bikePhoneVehicle.load()!=0;
        }
        unsigned fire=0;
        if(motionControls && !panel && !cheekyMenuOpen){
            const bool bikeDriver=gripVehicle && !car.vehicle && script_vehicle()==3;
            const bool driver=bikeDriver || (car.vehicle && carSteering && hapticNow<=car.tick+150);
            const auto& weapon=bikeDriver ? bikeWeapon : carControls.weapon;
            const bool foot=actions.psvr2 && !seatSeated.load() && !script_vehicle() && !car.vehicle;
            if((driver && (actions.triggerActive&2)) || (foot && actions.triggerActive)){
                // 64 is haptics-only when just one on-foot trigger is tracked.
                // The firing guard still needs its original two-controller sample.
                fire=(foot && actions.triggerActive!=3 ? 64u : 4u) | (driver ? 8 : 0) | (driver && weapon.equipped && !driverSelecting ? 16 : 0)
                     | (driver && (weapon.guarding() || (exitTriggers&2)) ? 32 : 0);
                for(unsigned h=0;h<2;++h){
                    const float threshold=(fireTriggers&(1u<<h)) ? .20f : .55f;
                    if((actions.triggerActive&(1u<<h)) && out.trigger[h]>=threshold)fire|=1u<<h;
                }
            }
        }
        const int passenger=passengerControls && passengerWeapon.equipped && motionControls && !panel && !overlayState.visible && !cheekyMenuOpen &&
            (actions.triggerActive&out.active_hands&2) ? passengerOwner(hapticNow) : 0;
        if(passenger){
            const float threshold=(fireTriggers&2) ? .20f : .55f;
            fire=4u | (!(exitTriggers&2) && out.trigger[1]>=threshold ? 2u : 0u);
        }
        select_driveby(passenger ? passenger : (fire&16) ? (car.vehicle ? car.vehicle : gripVehicle) : 0);
        const bool stickInput=focused && !panel && !cheekyMenuOpen && !overlayState.visible && (actions.stickActive&1);
        if(stickInput && hapticNow>=driveStickSettingCheck && (drivebyOwner || std::abs(out.stick[0][1])>.12f)){
            wchar_t ini[MAX_PATH];const DWORD len=GetEnvironmentVariableW(L"GTAVXR_VR_SETTINGS",ini,MAX_PATH);
            driveStickEnabled=!len || len>=MAX_PATH || GetPrivateProfileIntW(L"VR",L"vehicle_stick_drive165",1,ini)!=0;
            driveStickSettingCheck=hapticNow+1000;
        }
        drivebyTarget.publishStick(stickInput && driveStickEnabled,out.stick[0][1],hapticNow,out.sequence,supportPublication);
        // Preserve the physical trigger sample for the rider script before
        // removing it from the camera-directed vehicle attack in the game host.
        if(drivebyOwner && drivebyTarget.consumeTrigger(drivebyOwner,hapticNow))
            out.trigger[1]=0;
        fireTriggers=fire&3;
        scopeSupport=focused && scopeHandMask && !nativeScope ? gx_support105::sample(supportPublication,out,actions.triggerActive,actions.gripActive) : -1;
        scopeStickY=focused && (actions.stickActive&2) ? out.stick[1][1] : 0;
        if(nativeScope && focused && !panel && !overlayState.visible && !cheekyMenuOpen)fire|=128;
        fireSample.store((hapticNow<<8)|fire);
        const unsigned drivingGrips=car.vehicle ? carControls.held : barHeld;
        DrivingMotor source;
        if(bikeHaptics)source=current_motor();
        const bool fresh=source.vehicle && source.vehicle==(car.vehicle ? car.vehicle : gripVehicle) && hapticNow<=source.tick+160;
        const bool feedback=engineOn && drivingGrips && running && state==XR_SESSION_STATE_FOCUSED && !panel && !cheekyMenuOpen;
        const unsigned contact=bikeHaptics && focused && fresh && !panel && !cheekyMenuOpen ?
            drivingGrips&out.active_hands : 0;
        const bool touchdown=landing.update(source.vehicle,source.tick,source.inAir,source.velocityZ,contact,hapticNow);
        if(touchdown){
            log("VEHICLE_LANDING vehicle="+std::to_string(source.vehicle)+" drop_mps="+std::to_string(landing.drop)+
                " hands="+std::to_string(landing.held)+" intensity="+std::to_string(landing.strength));
        }
        const auto mode=gx_bike::drivingSource(feedback && fresh,source.radio || quietStorm,hapticNow>source.lastRadio+500);
        bikeAudio.enable(footStorm || mode==gx_bike::DrivingSource::Stereo,footStorm);
        if(bikeHaptics){
            auto audio=bikeAudio.read();
            if(hapticNow>=nextHapticGain){
                drivingGain=gx_bike::hapticGain();nextHapticGain=hapticNow+1000;
            }
            if(storm && !landing.airborne() && mode==gx_bike::DrivingSource::Stereo){
                shapeThunder(audio,contact,drivingGain);
                thunder.mixRoad(audio.frame);
            }else thunder.reset();
            const unsigned motorHands=drivingGain>0 && (feedback || landing.landed) ? contact : 0u;
            audio.frame=gx_bike::drivingFrame(mode,audio.frame,source.rpm,source.throttle,drivingGain,motorHands);
            landing.apply(audio.frame,hapticNow,drivingGain);
            accepted=gx_haptic::stereo(actions,senseBridge,audio.frame,motorHands);
            if(senseBridge.active){
                auto& msg=senseBridge.frame;
                if(motorHands){
                    msg.vehicle=unsigned(source.vehicle);msg.gear=landing.airborne() ? 0 : source.gear;
                    msg.gripMask=motorHands;
                    msg.strength=unsigned(std::clamp(std::lround(drivingGain*6),1L,8L));
                }
                gx_sense::applyBrake(msg,car.vehicle || (gripVehicle && script_vehicle()==3),
                    drivingGrips,out.active_hands&actions.triggerActive,out.trigger[0],drivingGain);
                // Braking damps engine texture, but keep the touchdown through the left grip.
                if(landing.landed && (landing.held&1u) && hapticNow<landing.landed+85 && drivingGain>0)
                    msg.level[0]=unsigned(std::lround(gx_haptic::bound(audio.frame.side[0].amplitude)*1000));
            }
            if(hapticNow-bikeHapticCheck>=5000){
                bikeHapticCheck=hapticNow;
                log(std::string(car.vehicle ? "CAR haptics held=" : "BIKE haptics held=")+std::to_string(drivingGrips)+" route="+(senseBridge.active ? "sense" : "xr")+" continuous_xr_calls="+
                    std::to_string(actions.continuousApplications-bikeContinuousStart)+" grip_pulses="+
                    std::to_string(actions.gripApplications-bikePulseStart)+" engine="+std::to_string(engineOn)+
                    " source="+(mode==gx_bike::DrivingSource::Stereo ? "stereo" : mode==gx_bike::DrivingSource::Revs ? "rpm" : "silent")+" audio_hr="+std::to_string(audio.status)+" left_hz/amp="+std::to_string(audio.frame.side[0].hz)+"/"+
                    std::to_string(audio.frame.side[0].amplitude)+" right_hz/amp="+std::to_string(audio.frame.side[1].hz)+"/"+
                    std::to_string(audio.frame.side[1].amplitude));
            }
        }
        // Haptics and the rider firing guard above need the original trigger sample.
        const bool brakeInput=motionControls && seatSeated.load() && !panel && !overlayState.visible &&
            !cheekyMenuOpen && (out.active_hands&actions.triggerActive&1);
        const int brakeVehicle=car.vehicle ? (carSteering && hapticNow<=car.tick+150 ? car.vehicle : 0)
                                           : (script_vehicle()==3 ? gripVehicle : 0);
        if(driverBrake.route(brakeInput ? brakeVehicle : 0,drivingGrips,out.trigger[0],hapticNow))
            out.trigger[0]=0;
        // Trainer gamepad throw: hidden from the runtime last, so haptics and the fire guard keep the physical trigger.
        const bool throwBlocked=!motionControls || seatSeated.load() || panel || overlayState.visible || cheekyMenuOpen;
        throwGate.apply(out.trigger,throwBlocked ? 0u : throwWant.load(),throwWantTick.load(),hapticNow);
        throwOwned=throwBlocked ? 0u : throwGate.owned();throwTrigger[0]=throwGate.raw(0);throwTrigger[1]=throwGate.raw(1);
        {
            std::vector<std::string> notes;
            {std::lock_guard<std::mutex> lock(throwNoteMutex);notes.swap(throwNotes);}
            for(const auto& n:notes)log("THROW "+n);
            for(const auto& n:gx_rocket105::drain())log("ROCKET "+n);
            const unsigned want=throwWant.load(),owned=throwOwned.load();
            const bool requested=want && hapticNow-throwWantTick.load()<=gx_throw_aim::STALE_MS;
            if(owned!=throwLoggedOwned || (requested && hapticNow>=throwLogAt)){
                unsigned aim=0,grip=0;
                {std::lock_guard<std::mutex> lock(throwRayMutex);aim=throwAimRays.fresh(hapticNow);grip=throwGripRays.fresh(hapticNow);}
                char line[200];
                sprintf_s(line,"THROW_GATE want=%u requested=%d blocked=%d owned=%u raw=%.2f,%.2f aim_rays=%u grip_rays=%u",
                          want,requested?1:0,throwBlocked?1:0,owned,throwGate.raw(0),throwGate.raw(1),aim,grip);
                log(line);throwLoggedOwned=owned;throwLogAt=hapticNow+1000;
            }
        }
        const bool rainBike=bikeHaptics && !car.vehicle && gripVehicle && script_vehicle()==3;
        const bool rainWanted=(weather&gx_storm::RainTaps) && senseBridge.active && out.head_valid &&
            (rainBike || (!bikeHaptics && !seatSeated.load()));
        if(rainWanted){
            gx_storm::rainRequestedUntil.store(hapticNow+500);
            const float depth=gx_storm::rainLevel(hapticNow,rainBike);
            const bool clear=!striking && hapticNow>=impactMuteUntil && !thunder.active;
            const unsigned wet=clear ? (rainBike ? (fresh && !landing.airborne() && !landing.landed ?
                contact&senseBridge.frame.gripMask : 0u) : out.active_hands) : 0u;
            if(rain.mix(senseBridge.frame,hapticNow,depth,wet,rainBike ? drivingGain : weaponGain) && hapticNow>=rainReport){
                rainReport=hapticNow+5000;
                log("SENSE_RAIN depth="+std::to_string(depth)+" bike="+std::to_string(rainBike)+
                    " gain="+std::to_string(rainBike ? drivingGain : weaponGain)+
                    " levels="+std::to_string(senseBridge.frame.level[0])+","+std::to_string(senseBridge.frame.level[1]));
            }
        }else rain={};
        senseBridge.finish();
        if(!accepted && !compact_logging && (frame<=5 || frame%120==0))
            log("NATIVE_HAPTIC_UNAVAILABLE frame="+std::to_string(frame));
        spatialOwnerGate.owners(out);
    }
    GxInput read_input() {
        demand(!fault,"XR_INPUT_FAULT");
        // Native input also runs when gameplay is paused. Do not depend on PrepareCamera.
        if(!begun)poll();
        demand(!terminal,"XR_TERMINAL");
        const bool gameInput=!panel && !overlayState.visible && !cheekyMenuOpen;
        auto out=actions.read(running&&!terminal,state==XR_SESSION_STATE_FOCUSED,gameInput,
                              gameInput && missionCamera.filming(GetTickCount64()));
        if(actions.questTouch()){
            const auto now=GetTickCount64();
            uint64_t trainerRowAt=0;
            if(questMenu.waiting() && overlayState.visible){
                // The GPU menu publishes its real selected row from PresentShared.
                auto trainer=GetModuleHandleW(L"gtavxr_trainer.dll");
                auto row=trainer ? reinterpret_cast<uint64_t(__cdecl*)()>(GetProcAddress(trainer,"GtavxrTrainerEntryTime1")) : nullptr;
                if(row)trainerRowAt=row();
            }
            const bool available=actions.leftMenuAvailable && !cheekyMenuOpen && !panel &&
                (!overlayState.visible || overlayState.version!=2);
            auto result=questMenu.update(out,available,actions.leftMenuDown,steamVrInput,overlayState.visible!=0,trainerRowAt,now);
            if(result==gx_quest::OpenMenu)log("XR_QUEST left_menu tap");
            if(result==gx_quest::SelectTrainer)log("XR_QUEST Trainer row selected");
        }else questMenu={};
        cheeky_menu_input(out);
        if(steamVrInput)out.reserved|=GX_INPUT_STEAMVR;
        if(actions.remap.menuSeen&&!psvr2MenuLogged){psvr2MenuLogged=true;log("XR_PSVR2 triangle_touch_r3_menu confirmed");}
        if(actions.remap.shiftSeen&&!psvr2ShiftLogged){psvr2ShiftLogged=true;log(actions.questTouch() ? "XR_QUEST thumbrest_dpad confirmed" : "XR_PSVR2 dpad_shift confirmed");}
        if(actions.remap.clickShiftSeen && !l3ShiftLogged){
            l3ShiftLogged=true;log(actions.questTouch() ? "XR_QUEST l3_stick_dpad confirmed" : "XR_PSVR2 l3_stick_dpad confirmed");
        }
        if(actions.physicalNew)log("XR_INPUT first_press buttons=0x"+[](uint32_t v){char t[12];sprintf_s(t,"%02X",v);return std::string(t);}(actions.physicalNew)+" (A1 B2 X4 Y8 L3=10 R3=20 MENU=40)");
        if(actions.modifierNew)log(actions.questTouch() ? "XR_QUEST left_thumbrest first_seen" : "XR_PSVR2 modifier_touch first_seen");
        if(!running||terminal||!anchored||continuity.pending||state!=XR_SESSION_STATE_FOCUSED||!timing.predictedDisplayTime||GetTickCount64()-last_pose_tick>250){finish_input(out);return out;}
        XrViewLocateInfo li{XR_TYPE_VIEW_LOCATE_INFO};li.viewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
        li.displayTime=timing.predictedDisplayTime+timing.predictedDisplayPeriod;li.space=space;
        std::array<XrView,2> v{{{XR_TYPE_VIEW},{XR_TYPE_VIEW}}};
        XrViewState vs{XR_TYPE_VIEW_STATE};uint32_t count=0;
        check(api.LocateViews(session,&li,&vs,2,&count,v.data()),"InputLocateViews");
        constexpr XrViewStateFlags tracked=XR_VIEW_STATE_POSITION_VALID_BIT|XR_VIEW_STATE_ORIENTATION_VALID_BIT|XR_VIEW_STATE_POSITION_TRACKED_BIT|XR_VIEW_STATE_ORIENTATION_TRACKED_BIT;
        if(count==2&&(vs.viewStateFlags&tracked)==tracked){
            std::array<pose075::Pose,2> ps{pose(v[0].pose),pose(v[1].pose)};
            const auto left=gx_pose::validate(ps[0]),right=gx_pose::validate(ps[1]);
            bool rejected=left==gx_pose::Rejected||right==gx_pose::Rejected;
            bool renormalized=left==gx_pose::Renormalized||right==gx_pose::Renormalized;
            if(!rejected){
                auto head=shared086::midpoint(ps[0],ps[1]);const auto result=gx_pose::validate(head);
                rejected=result==gx_pose::Rejected;renormalized|=result==gx_pose::Renormalized;
                if(!rejected && !continuity.discontinuous(head,li.displayTime)){out.head=pod(head);out.reference=pod(reference);out.head_valid=1;out.display_time=li.displayTime;
                    panelHead=out.head;panelHeadValid=true;} // build167 item 1: face the head
            }
            pose_receipt(rejected,renormalized);
        }
        finish_input(out);
        return out;
    }
    // build165 item 18: height of the LOCAL origin above the STAGE floor (m); false = no floor this frame.
    bool read_floor(double&local_above_floor){
        if(!stage_space||!locate_floor||!running||terminal||!timing.predictedDisplayTime)return false;
        XrSpaceLocation l{XR_TYPE_SPACE_LOCATION};
        if(XR_FAILED(locate_floor(space,stage_space,timing.predictedDisplayTime,&l))||!(l.locationFlags&XR_SPACE_LOCATION_POSITION_VALID_BIT))return false;
        const double y=l.pose.position.y;
        if(!(y>-3.0&&y<3.0))return false;
        local_above_floor=y;return true;
    }
    void set_native_rumble(const GxRumble&v){
        demand(gx_haptic::valid(v),"RUMBLE_ABI");
        const uint64_t hapticNow=GetTickCount64();
        // Bike engine/road motors and persistent physical-contact events can renew every frame.
        // The independent grip latch issues its own short edge pulses after raw controller input.
        const auto wheel=carDriverTick.load();
        if((script_vehicle()&1) || wheel)return;
        if(v.version==1){
            nativeRumble=v;rumbleTick=hapticNow<impactMuteUntil ? 0 : hapticNow;
            spatialOwnerGate.general();return;
        }
        // Final native owner commit only; never store or refresh the general clock with v2.
        if(!spatialOwnerGate.take(v,nativeRumble,hapticNow))return;
        float spatial[]={gx_haptic::spatial(v,0),gx_haptic::spatial(v,1)};
        unsigned impacts=0;
        for(unsigned h=0;h<2;++h){
            const auto& swing=swings[h];
            const bool recent=meleeTool ? h==meleeToolHand && heldMelee(hapticNow) &&
                swing.toolContactUntil && hapticNow<=swing.toolContactUntil :
                (striking&(1u<<h)) && swing.fastUntil && hapticNow<=swing.fastUntil;
            if(spatial[h]>0 && recent){
                strikePulse(h,hapticNow,true);
                impacts|=1u<<h;
            }
        }
        if(impacts || hapticNow<impactMuteUntil)return;
        if(!actions.spatial_rumble(spatial[0],spatial[1]))
            if(!compact_logging&&(frame<=5||frame%120==0))log("NATIVE_SPATIAL_HAPTIC_UNAVAILABLE frame="+std::to_string(frame));
    }
    gx_scope_steady::Hand scopeHands[2]{};
    gx_scope_steady::SupportLine scopeLine{};
    int scopeSupport=-1;
    unsigned scopeSceneReports=0;
    GxPose scopeOutput[2]{};
    uint64_t lastScopeFrame=0;
    int64_t lastScopeTime=0,scopeGripSample=0;
    unsigned scopeHandMask=0,scopeGripMask=0,scopeGripFrames=0,scopeAimFrames=0;
    bool nativeScope=false;
    double scopeZoom=0,scopeStickZoom=0,extraScopeStabilization=0,scopePeakZoom=0;
    float scopeStickY=0;
    void clear_scope_tracking(){
        scopeLine={};scopeSupport=-1;scopeHands[0]={};scopeHands[1]={};scopeHandMask=scopeGripMask=0;
        lastScopeFrame=0;lastScopeTime=scopeGripSample=0;scopeZoom=scopeStickZoom=scopePeakZoom=0;nativeScope=false;
        scopeGripFrames=scopeAimFrames=0;
    }
    void note_scope_frame(bool native,unsigned mask,double opticFov,int64_t time){
        if(mask==0){
            if(scopeHandMask)log("SCOPE_STEADY grip_frames="+std::to_string(scopeGripFrames)+
                                 " aim_frames="+std::to_string(scopeAimFrames)+" peak_zoom="+std::to_string(scopePeakZoom)+
                                 " extra_pct="+std::to_string(int(std::lround(100*extraScopeStabilization))));
            clear_scope_tracking();return;
        }
        double dt=double(time-lastScopeTime)*1e-9;
        if(mask!=scopeHandMask || native!=nativeScope || dt<=0 || dt>(native?.30:.10) || lastScopeFrame+1!=frame){
            clear_scope_tracking();dt=0;
        }
        if(native){
            // Native flat panel packets describe screen size only. Use the rendered camera
            // FOV when available and the game's 1.25 s full-stick zoom travel for hosts
            // that report the ordinary gameplay camera FOV during the scope pass.
            if(std::abs(scopeStickY)>=.2f)
                scopeStickZoom=std::clamp(scopeStickZoom+std::min(dt,.05)*scopeStickY/1.25,0.,1.);
            scopeZoom=.60+.40*scopeStickZoom;
            auto sample=scopeFovSample.load();
            if(sample && GetTickCount64()-(sample>>16)<=150)
                scopeZoom=std::max(scopeZoom,gx_scope_steady::fovStrength((sample&65535)*.01));
        }else scopeZoom=gx_scope_steady::fovStrength(opticFov);
        scopePeakZoom=std::max(scopePeakZoom,scopeZoom);
        scopeHandMask=mask;nativeScope=native;lastScopeFrame=frame;lastScopeTime=time;
    }
    bool scope_tracking(const GxFrame& f) const{
        return scopeHandMask && (!nativeScope || gx_scope_scene::scene.aligned()) &&
               lastScopeFrame+1==f.id && f.display_time>lastScopeTime &&
               f.display_time-lastScopeTime<=(nativeScope?300000000:100000000) && !panel && !overlayState.visible &&
               !cheekyMenuOpen && !theatre.active;
    }
    void sample_scope_grips(const GxFrame& f,const GxPose* grip,unsigned tracked){
        if(scopeGripSample==f.display_time && scopeGripMask==(tracked&scopeHandMask))return;
        scopeGripMask=tracked&scopeHandMask;scopeGripSample=f.display_time;
        const double pairMotion=nativeScope && scopeGripMask==3 ?
            std::max(scopeHands[0].nativeMotion(grip[0]),scopeHands[1].nativeMotion(grip[1])) : -1.;
        for(unsigned h=0;h<2;++h){
            if(scopeGripMask&(1u<<h))scopeHands[h].sample(grip[h],f.display_time,scopeZoom,nativeScope,pairMotion,extraScopeStabilization);
            else scopeHands[h]={};
            scopeOutput[h]=scopeHands[h].steady;
        }
        if(!nativeScope && scopeGripMask==3 && scopeSupport>=0){
            scopeLine.apply(scopeSupport,scopeOutput[1-scopeSupport],scopeOutput[scopeSupport],scopeZoom);
        }else scopeLine={};
    }
    void locate_hands(const GxFrame&f,const double*camera,GxHandTargets&out){
        demand(!fault&&begun&&f.size==sizeof(f)&&f.id==frame&&f.generation==generation&&
            f.display_time==timing.predictedDisplayTime&&camera&&out.size==sizeof(out)&&out.version==1,"HANDS_FRAME_ABI");
        out={};out.size=sizeof(out);out.version=1;out.frame=frame;out.generation=generation;out.display_time=f.display_time;
        if(!visible||!anchored||state!=XR_SESSION_STATE_FOCUSED){
            props.hand[0]={};props.hand[1]={};
            footWristTargets.capture(out,false,GetTickCount64());
            if(drivebyOwner)drivebyTarget.publish(drivebyOwner,nullptr,0);
            return;
        }
        out.valid_mask=actions.locate(space,f.display_time,out.local);
        for(unsigned h=0;h<2;++h){
            if(out.valid_mask&(1u<<h))swings[h].track(out.local[h],f.display_time,GetTickCount64());
            else swings[h]={};
        }
        if (rawMapMask) out.reserved=out.valid_mask;
        wristHandFrame=frame;wristHandValid=(out.valid_mask&1)!=0;wristGrip=out.local[0];
        hudHandFrame=frame;hudHandMask=out.valid_mask;hudGrip[0]=out.local[0];hudGrip[1]=out.local[1];
        if(scope_tracking(f)){
            sample_scope_grips(f,out.local,out.valid_mask);
            for(unsigned h=0;h<2;++h)if(scopeGripMask&(1u<<h))out.local[h]=scopeOutput[h];
            if(scopeGripMask)++scopeGripFrames;
        }
        GxPose visual[2]={out.local[0],out.local[1]};
        if(!seatSeated.load() && !markerVehicle && !carIdentity && !panel && !overlayState.visible &&
           !cheekyMenuOpen && !nativeScope && !scopeHandMask)
            props.apply(out.valid_mask,f.display_time,GetTickCount64(),visual);
        seat_refresh();locate_bike_grips(out,visual);
        route_hand_targets(f,camera,out,visual);
    }
    void route_hand_targets(const GxFrame& f,const double* camera,GxHandTargets& out,GxPose (&visual)[2]){
        const bool aiming=markerVehicle && markerVehicle==bikeAimVehicle.load();
        const int phoneBike=bikePhoneVehicle.load();
        const bool phone=phoneBike && !carIdentity && (!markerVehicle || markerVehicle==phoneBike);
        if(phone)out.valid_mask|=hudHandMask&2;
        if(aiming)visual[1]=out.local[1];
        if(phone)visual[1]=hudGrip[1];
        if(carDriverTick.load() || carIdentity)locate_car_wheel(f,camera,out);
        // The host checks the physical wrist in its shoulder volume, including
        // bikes whose fitted skeleton normally owns the right hand target.
        const bool wheelPose=(hudHandMask&2) && (markerVehicle || carIdentity) &&
            (shoulderGrip || gx_holster::nearShoulder(pod(shared086::midpoint(pose(f.eyes[0]),pose(f.eyes[1]))),hudGrip[1],1));
        if(wheelPose){out.valid_mask|=2;visual[1]=hudGrip[1];}
        hand_world(f,camera,out,visual);
        store_throw_rays(throwGripRays,out);
        if(nativeScope)gx_scope_scene::scene.align(out.world,out.valid_mask,GetTickCount64());
        const auto handTick=GetTickCount64();
        const bool footHands=!seatSeated.load() && !panel && !overlayState.visible && !cheekyMenuOpen;
        footWristTargets.capture(out,footHands && !markerVehicle && !carIdentity,handTick);
        pedContact.positions(out,footHands,handTick);
        if(drivebyOwner){
            GxHandTargets aim{};
            aim.valid_mask=actions.locate(space,f.display_time,aim.local,true,2);
            hand_world(f,camera,aim);
            drivebyTarget.publish(drivebyOwner,(aim.valid_mask&2) ? aim.world[1] : nullptr,GetTickCount64());
        }
        if(markerVehicle && skinVehicle.load()==markerVehicle){
            const auto now=GetTickCount64();
            std::lock_guard<std::mutex> lock(skinHandMutex);
            if(skinVehicle.load()==markerVehicle && now-skinLease<=110){
                skinHandMask=out.valid_mask&(phone ? 1u : 3u);skinHandTick=now;
                for(unsigned h=0;h<2;++h)if(skinHandMask&(1u<<h))
                    for(unsigned k=0;k<16;++k)skinHands[16*h+k]=float(out.world[h][k]);
                out.valid_mask&=(aiming || phone || wheelPose) ? ~1u : ~3u;
            }
        }
    }
    void locate_aim(const GxFrame&f,const double*camera,GxHandTargets&out){
        demand(!fault&&begun&&f.size==sizeof(f)&&f.id==frame&&f.generation==generation&&
            f.display_time==timing.predictedDisplayTime&&camera&&out.size==sizeof(out)&&out.version==1,"AIM_FRAME_ABI");
        out={};out.size=sizeof(out);out.version=1;out.frame=frame;out.generation=generation;out.display_time=f.display_time;
        if(!visible||!anchored||state!=XR_SESSION_STATE_FOCUSED)return;
        out.valid_mask=actions.locate(space,f.display_time,out.local,true);
        if(scope_tracking(f)){
            if(scopeGripSample!=f.display_time){
                GxPose grip[2]{};
                auto tracked=actions.locate(space,f.display_time,grip,false,scopeHandMask);
                sample_scope_grips(f,grip,tracked);
            }
            for(unsigned h=0;h<2;++h)if(out.valid_mask&scopeGripMask&(1u<<h)){
                const auto& hand=scopeHands[h];
                out.local[h]=hand.aim(out.local[h],scopeOutput[h]);
            }
            if(out.valid_mask&scopeGripMask)++scopeAimFrames;
        }
        if (script_vehicle()==3 && GetTickCount64()-markerTick<=150)
            out.valid_mask=gx_bike::trackedMask(out.valid_mask,barHeld,markerVehicle,gripVehicle);
        if(carIdentity && current_car(GetTickCount64()).vehicle==carIdentity)out.valid_mask&=~carControls.held;
        hand_world(f,camera,out);
        store_throw_rays(throwAimRays,out);
        if(nativeScope)gx_scope_scene::scene.align(out.world,out.valid_mask,GetTickCount64());
    }
    gx_scope_source::Cache scopeSources;
    bool scopeSourceCaptureEnabled=false; // no extra allocations/copies by default
    bool capture_scope_source(const GxScopeSourceCapture&r,ID3D11Texture2D*source){
        if(!scopeSourceCaptureEnabled)return true;
        if(fault||!begun||!visible||panel||scopePanel.active||!GxScopeEyeFinalSource(r)||
           r.eye>=2||r.frame!=frame||r.generation!=generation||copied!=r.eye||r.stage!=1){scopeSources.invalidate();return false;}
        const bool copiedSource=perf147.gpu(context.Get(),"scope_source",int(r.eye),-1,[&](){return scopeSources.capture(context.Get(),source,r.eye,r.frame,r.generation,gx_scope_source::WorldBeforeUi,static_cast<DXGI_FORMAT>(selected_format));});
        health("scope_source_copy"); // actual device loss stays fatal, ordinary optional rejection does not
        return copiedSource;
    }
    unsigned right_element_layer_allowance(unsigned occupied)const {
        if(occupied>=uiMaxLayers)return 0;
        const unsigned available=uiMaxLayers-occupied;unsigned hands=0,modals=0;
        const auto head=pod(shared086::midpoint(pose(rendered[0].pose),pose(rendered[1].pose)));
        for(unsigned h=0;h<2;++h){const UiPixels*source=nullptr;bool conflict=false;
            for(const auto&p:uiPixels)if(p.texture&&p.captured==frame&&gx_native_ui::handRoute(p.item.route)&&
                gx_native_ui::routeHand(p.item.route)==h){if(source)conflict=true;source=&p;}
            if(!conflict&&source&&gx_native_ui::handItem(source->item)&&source->item.width<=uiMaxWidth&&source->item.height<=uiMaxHeight&&
               gx_hand_display::fresh(h,source->captured,hudHandFrame,frame,hudHandMask,hudGrip[h],head))++hands;
        }
        for(const auto&p:uiPixels)if(p.texture&&p.captured==frame&&gx_ui_visibility::product(uiVisibility,p.item)&&!gx_native_ui::handRoute(p.item.route)&&
            !gx_native_ui::wantedItem(p.item)&&gx_native_ui::fitRoute(p.item)==GX_UI_PANEL&&
            p.item.width<=uiMaxWidth&&p.item.height<=uiMaxHeight)++modals;
        modals=(std::min)(modals,unsigned(uiPanels.size()));
        // Reserve the same feasible hand/modal layers77 could show AFTER its
        // one RIGHT layer. Custom quads cannot silently crowd out those layers.
        const unsigned buttons=buttons_source()?1u:0u; // build167 item 3: the wrist buttons card keeps its layer
        const unsigned reserve=(std::min)(available-1,hands+modals+buttons);
        return available-reserve;
    }
#include "frame_finish.inl"
    void close() {
        throwGate.reset();throwOwned=0;
        driverBrake.read(0,GetTickCount64());
        driverBrake.route(0,0,0,GetTickCount64());
        senseGunRequested=false;
        senseGearRequested=false;
        senseBridge.close();
        clear_scope_tracking();gx_scope_scene::scene.reset();
        select_driveby(0);
        sprintForward=false;footSprintSample=0;jumpReady=false;footJumpRequest=0;
        resultReady=0;resultPress=0;missionCamera.reset();cabinet.publish(0,0,0,nullptr,0);
        weaponWheelInput=0;characterWheel={};characterWheelOpened=0;characterWheelSample=0;
        props={};
        stealthFlick={};nativeFootHeading=false;stealthOnFoot=false;stealthRequest=0;nativeDuckBlockedUntil=0;lastStealthL3=false;
        bikeAimVehicle=0;bikePhoneVehicle=0;bikeHostHandset=0;bikePhoneReport=0;bikePhoneRelease=false;
        bikeAudio.close();thunder.reset();landing.clear();rain={};gx_storm::rainRequestedUntil=0;gx_storm::rainSample=0;engineRunningTick=0;
        set_bar_held(0,GetTickCount64());
        seatSettingsWatch.reset();
        { std::lock_guard<std::mutex> lock(seatMutex); ridingView={}; }
        gx_board::tracker.report(0,0);planningBoard={};
        pacing.close(context.Get());
        perf147.close(context.Get());
        if(!api.module){reset_frame_presentation();return;}
        actions.stop_rumble();rumbleTick=0;close_scope_optics();scopeSources.close();scopeSourceCaptureEnabled=false;spatialOwnerGate=gx_haptic::ImmediateOwnerGate();
        release_frame_images();
        if(begun)finish(0,0,true);
        close_theatre(); // its views of the eye swapchain images go first
        close_eye_chain(); // 167-neural B2: before the swapchains it draws into
        close_timing_panel();
        close_overlay();
        close_cheeky_menu();
        close_wrist();
        close_weapon_hud();
        close_hand_contexts();close_buttons_layer();close_fade_layer();close_native_ui();
        if(session&&running&&!terminal){check(api.RequestExitSession(session),"RequestExit");auto deadline=GetTickCount64()+2000;while(running&&GetTickCount64()<deadline){poll();if(running)Sleep(1);}demand(!running,"XR_EXIT_TIMEOUT");}
        destroy_scope_panel();steamScopeCopy.reset();reset_frame_presentation();
        destroy_panel();
        for(auto&e:eyes){e.images.clear();if(e.swap){check(api.DestroySwapchain(e.swap),"DestroySwapchain");e.swap={};}}
        if(stage_space){api.DestroySpace(stage_space);stage_space={};locate_floor=nullptr;} // build165 item 18: never a fault
        if(head_space){check(api.DestroySpace(head_space),"DestroyHeadSpace");head_space={};}
        actions.close_spaces(); // action spaces are session children, destroy BEFORE session.
        if(space){check(api.DestroySpace(space),"DestroySpace");space={};}if(session){check(api.DestroySession(session),"DestroySession");session={};}
        actions.close();
        if(instance){check(api.DestroyInstance(instance),"DestroyInstance");instance={};}context.Reset();device.Reset();api.Unload();log("CLOSED submitted="+std::to_string(submitted)+" menu_frames="+std::to_string(menu_frames)+" theatre_frames="+std::to_string(theatre_frames));
    }
};
}

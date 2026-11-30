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
#include "frame.h"
#include "native_frustum.h"
#include "readiness.h"
#include "xr_api004.h"
#include "xr_preopened.h"
#include "bridge.h"
#include "actions.h"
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
#include "seat_stabilizer.h" // PSVR2 build: vehicle seat position stabiliser
#include "grip_latch.h" // PSVR2 build: vehicle grip toggle
#include "bike_grips.h"
#include <mutex>
#include "../vr/platform/windows/hands/model_calibration_win.h"
#include "bike_view.h"
#include "bike_audio.h"
#include "bike_bars.h" // PSVR2 build: handlebar steering
#include "haptic_owner_gate.h"
#include "wanted_ui_policy.h"
#include "menu_panel_policy.h"
#include "ui_element_policy.h"
#include "ui_visibility.h"
#include "pause_anchor.h"
#include "scope_panel_policy.h"

#include "perf147_bridge.h"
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
    return ridingView.trackingSpace(f.reference);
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
inline void hand_world(const GxFrame&f,const double*camera,GxHandTargets&out,const GxPose* visual=nullptr){
    // A fully latched pair has no tracked arms to map into GTA world space.
    if (!(out.valid_mask&3)) return;
    double seatCamera[16];std::copy_n(camera,16,seatCamera);const auto viewReference=adjust_camera(f,seatCamera);camera=seatCamera;
    eye036::Matrix base{};std::copy_n(camera,16,base.begin());reference084::rigid(base);
    const auto mapping=eye036::mul(eye036::inverse(reference084::xr_reference(pose(viewReference))),reference084::level(base,{0,0,1}));
    for(unsigned h=0;h<2;++h)if(out.valid_mask&(1u<<h)){
        const auto world=eye036::mul(pose075::pose(pose(visual ? visual[h] : out.local[h])),mapping);
        std::copy(world.begin(),world.end(),out.world[h]);
    }
}
struct Eye {XrSwapchain swap{};std::vector<XrSwapchainImageD3D11KHR> images;bool acquired=false,waited=false;};
struct Session {
    OpenXrApi api;
    XrInstance instance{};XrSystemId system{};XrSession session{};XrSpace space{};
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    Perf147 perf147;
    std::array<Eye,2> eyes;
    std::array<XrView,2> rendered{{{XR_TYPE_VIEW},{XR_TYPE_VIEW}}};
    XrFrameState timing{XR_TYPE_FRAME_STATE};XrSessionState state=XR_SESSION_STATE_UNKNOWN;
    ready078::Gate startup;pose075::Pose reference;Actions actions;
    GxRumble nativeRumble{};uint64_t rumbleTick=0;
    gx_bike::BikeAudio bikeAudio;
    bool bikeHapticActive=false;
    uint64_t bikeHapticCheck=0,bikeContinuousStart=0,bikePulseStart=0;
    gx_haptic::ImmediateOwnerGate spatialOwnerGate; // bridge-private, never crosses ABI
    XrSpace head_space{};bool panel=false;uint64_t menu_frames=0;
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
    // PSVR2 build: vehicle grip toggle (grip_latch.h). %LOCALAPPDATA%\GTAVXR-PSVR2\gtavxr_grip_latch.txt "0" = off.
    gx_grip::Latch gripLatch;
    gx_bars::Bars bikeBars;
    gx_bike::Grips bikeGrips;
    bool gripLatchEnabled=true, bikeBarsEnabled=true, bikeAlignView=true, bikeBodyFit=false;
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

    void clear_vehicle_grip() {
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
    void vehicle_grip(GxInput& in) {
        const uint64_t now=GetTickCount64();
        const bool seated=seatSeated.load() && running && anchored && state==XR_SESSION_STATE_FOCUSED && !cheekyMenuOpen && !panel;
        const bool driver=seated && script_vehicle()==3 && bikeBarsEnabled;
        const int vehicle=driver && now-markerTick<=150 ? markerVehicle : 0;
        if (vehicle!=gripVehicle) {
            gripLatch.release(); bikeBars={}; set_bar_held(0,now);
            gripVehicle=vehicle;
        }
        if (calibrate_grip_center(in,vehicle,now)) return;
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
        set_bar_held(heldMask,now);
        const double left[]={hudGrip[0].x,hudGrip[0].y,hudGrip[0].z}, right[]={hudGrip[1].x,hudGrip[1].y,hudGrip[1].z};
        const double dt=bikeInputMs ? (now-bikeInputMs)*.001 : 0;
        bikeInputMs=now;
        float steer;
        if (bikeBars.update(vehicle!=0,bikeBarsEnabled,held,tracked,left,right,steer,dt,bikeSensitivity)) {
            in.stick[0][0]=steer;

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
        bikeSensitivity=gx_bike_settings::read(gx_bike_settings::sensitivity);
        bikeAlignView=gx_bike_settings::read(gx_bike_settings::alignView)!=0;
        bikeBodyFit=gx_bike_settings::riderPoseMode()!=0;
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
#include "wrist_layer.inl"
#include "weapon_hud_layer.inl"
#include "native_ui_layer.inl"
#include "hand_context_layer.inl"
#include "buttons_layer.inl" // build167 item 3
#include "fade_layer.inl" // build167 item 4
#include "scope_optic_layer.inl"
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

    bool steamVrInput=false,psvr2MenuLogged=false,psvr2ShiftLogged=false;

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
            XrSwapchainCreateInfo sw{XR_TYPE_SWAPCHAIN_CREATE_INFO};sw.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT|XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
            sw.format=selected_format;sw.sampleCount=1;sw.width=w;sw.height=h;sw.faceCount=sw.arraySize=sw.mipCount=1;
            check(api.CreateSwapchain(session,&sw,&eyes[e].swap),"CreateSwapchain");
            check(api.EnumerateSwapchainImages(eyes[e].swap,0,&n,nullptr),"ImageCount");demand(n&&n<=16,"XR_IMAGE_COUNT");
            eyes[e].images.assign(n,{XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
            check(api.EnumerateSwapchainImages(eyes[e].swap,n,&n,reinterpret_cast<XrSwapchainImageBaseHeader*>(eyes[e].images.data())),"Images");
        }
        log("EYE_VIEWS recommended="+std::to_string(configs[0].recommendedImageRectWidth)+"x"+std::to_string(configs[0].recommendedImageRectHeight)+","+
            std::to_string(configs[1].recommendedImageRectWidth)+"x"+std::to_string(configs[1].recommendedImageRectHeight)+" max="+
            std::to_string(configs[0].maxImageRectWidth)+"x"+std::to_string(configs[0].maxImageRectHeight)+" chosen="+std::to_string(w)+"x"+std::to_string(h));
        LARGE_INTEGER frequency;QueryPerformanceFrequency(&frequency);timingFrequency=frequency.QuadPart;
        XrInstanceProperties properties{XR_TYPE_INSTANCE_PROPERTIES};check(api.GetInstanceProperties(instance,&properties),"InstanceProperties");
        steamVrInput=steamvr_runtime(properties.runtimeName);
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
            if(event.type==XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED){log("XR_INPUT_PROFILE "+actions.current_profiles());
                log("XR_INPUT_BOUND "+actions.bound_sources());continue;}
            if(event.type!=XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED)continue;
            auto&s=*reinterpret_cast<XrEventDataSessionStateChanged*>(&event);demand(s.session==session,"XR_EVENT_SESSION");state=s.state;
            log("STATE value="+std::to_string(state));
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
        XrFrameWaitInfo wi{XR_TYPE_FRAME_WAIT_INFO};check(perf147.cpu("xrWaitFrame",[&](){return api.WaitFrame(session,&wi,&timing);}),"WaitFrame");
        {   // build133 FRAME_TIMING: delivered cadence between successive WaitFrame returns, every 600 frames.
            LARGE_INTEGER now;QueryPerformanceCounter(&now);
            if(timingLast&&timingFrequency>0){const double ms=double(now.QuadPart-timingLast)*1000.0/double(timingFrequency);
                const double period=double(timing.predictedDisplayPeriod)/1e6;++timingFrames;timingSumMs+=ms;if(ms>timingMaxMs)timingMaxMs=ms;
                if(period>0&&ms>period*1.5)++timingLate;
                if(timingFrames>=600){std::ostringstream s;s<<std::fixed<<std::setprecision(2)<<"FRAME_TIMING frames="<<timingFrames<<" avg_ms="<<timingSumMs/double(timingFrames)
                    <<" max_ms="<<timingMaxMs<<" period_ms="<<period<<" late="<<timingLate<<" width="<<width<<" height="<<height;log(s.str());
                    timingFrames=timingLate=0;timingSumMs=timingMaxMs=0;}}
            timingLast=now.QuadPart;
        }
        if(pauseSpaceChange&&timing.predictedDisplayTime>=pauseSpaceChange){std::lock_guard<std::mutex> lock(seatMutex);ridingView.leave();pauseAnchor.reset();theatreAnchor.reset();pauseSpaceChange=0;}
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
        return out;
    }
#include "frame_capture.inl"
    void finish_input(GxInput& out){
        const uint64_t hapticNow=GetTickCount64();
        const bool bikeHaptics=(script_vehicle()&1)!=0;
        if(bikeHaptics!=bikeHapticActive){
            bikeHapticActive=bikeHaptics;rumbleTick=0;nativeRumble={};
            if(bikeHaptics){
                bikeContinuousStart=actions.continuousApplications;bikePulseStart=actions.gripApplications;
                bikeHapticCheck=hapticNow;
            }
        }
        const auto engine=engineRunningTick.load();
        const bool engineOn=bikeHaptics && engine && engine+200>hapticNow;
        bikeAudio.enable(engineOn && running && state==XR_SESSION_STATE_FOCUSED && !panel && !cheekyMenuOpen);
        const bool freshRumble=!bikeHaptics && rumbleTick && hapticNow-rumbleTick<=200;
        spatialOwnerGate.input(hapticNow,freshRumble?nativeRumble.heavy:0,freshRumble?nativeRumble.light:0);
        bool accepted=true;
        if(!bikeHaptics)accepted=actions.native_rumble(spatialOwnerGate.issuedHeavy,spatialOwnerGate.issuedLight);
        vehicle_grip(out);
        if(bikeHaptics){
            auto audio=bikeAudio.read();
            audio.frame=audio.frame.forGrips(barHeld);
            accepted=actions.audio_rumble(audio.frame);
            if(hapticNow-bikeHapticCheck>=5000){
                bikeHapticCheck=hapticNow;
                log("BIKE haptics held="+std::to_string(barHeld)+" continuous_xr_calls="+
                    std::to_string(actions.continuousApplications-bikeContinuousStart)+" grip_pulses="+
                    std::to_string(actions.gripApplications-bikePulseStart)+" engine="+std::to_string(engineOn)+
                    " audio_hr="+std::to_string(audio.status)+" left_hz/amp="+std::to_string(audio.frame.side[0].hz)+"/"+
                    std::to_string(audio.frame.side[0].amplitude)+" right_hz/amp="+std::to_string(audio.frame.side[1].hz)+"/"+
                    std::to_string(audio.frame.side[1].amplitude));
            }
        }
        if(!accepted && !compact_logging && (frame<=5 || frame%120==0))
            log("NATIVE_HAPTIC_UNAVAILABLE frame="+std::to_string(frame));
        spatialOwnerGate.owners(out);
    }
    GxInput read_input() {
        demand(!fault,"XR_INPUT_FAULT");
        // Native input also runs when gameplay is paused. Do not depend on PrepareCamera.
        if(!begun)poll();
        demand(!terminal,"XR_TERMINAL");
        auto out=actions.read(running&&!terminal,state==XR_SESSION_STATE_FOCUSED);
        cheeky_menu_input(out);
        if(steamVrInput)out.reserved|=GX_INPUT_STEAMVR;
        if(actions.remap.menuSeen&&!psvr2MenuLogged){psvr2MenuLogged=true;log("XR_PSVR2 triangle_touch_r3_menu confirmed");}
        if(actions.remap.shiftSeen&&!psvr2ShiftLogged){psvr2ShiftLogged=true;log("XR_PSVR2 dpad_shift confirmed");}
        if(actions.physicalNew)log("XR_INPUT first_press buttons=0x"+[](uint32_t v){char t[12];sprintf_s(t,"%02X",v);return std::string(t);}(actions.physicalNew)+" (A1 B2 X4 Y8 L3=10 R3=20 MENU=40)");
        if(actions.modifierNew)log("XR_PSVR2 modifier_touch first_seen");
        if(!running||terminal||!anchored||state!=XR_SESSION_STATE_FOCUSED||!timing.predictedDisplayTime||GetTickCount64()-last_pose_tick>250){finish_input(out);return out;}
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
                if(!rejected){out.head=pod(head);out.reference=pod(reference);out.head_valid=1;out.display_time=li.displayTime;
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
        if(script_vehicle()&1)return;
        if(v.version==1){nativeRumble=v;rumbleTick=hapticNow;spatialOwnerGate.general();return;}
        // Final native owner commit only; never store or refresh the general clock with v2.
        if(!spatialOwnerGate.take(v,nativeRumble,hapticNow))return;
        if(!actions.spatial_rumble(gx_haptic::spatial(v,0),gx_haptic::spatial(v,1)))
            if(!compact_logging&&(frame<=5||frame%120==0))log("NATIVE_SPATIAL_HAPTIC_UNAVAILABLE frame="+std::to_string(frame));
    }
    void locate_hands(const GxFrame&f,const double*camera,GxHandTargets&out){
        demand(!fault&&begun&&f.size==sizeof(f)&&f.id==frame&&f.generation==generation&&
            f.display_time==timing.predictedDisplayTime&&camera&&out.size==sizeof(out)&&out.version==1,"HANDS_FRAME_ABI");
        out={};out.size=sizeof(out);out.version=1;out.frame=frame;out.generation=generation;out.display_time=f.display_time;
        if(!visible||!anchored||state!=XR_SESSION_STATE_FOCUSED)return;
        out.valid_mask=actions.locate(space,f.display_time,out.local);
        if (rawMapMask) out.reserved=out.valid_mask;
        wristHandFrame=frame;wristHandValid=(out.valid_mask&1)!=0;wristGrip=out.local[0];
        hudHandFrame=frame;hudHandMask=out.valid_mask;hudGrip[0]=out.local[0];hudGrip[1]=out.local[1];
        GxPose visual[2]={out.local[0],out.local[1]};
        seat_refresh();locate_bike_grips(out,visual);hand_world(f,camera,out,visual);
        if(markerVehicle && skinVehicle.load()==markerVehicle){
            const auto now=GetTickCount64();
            std::lock_guard<std::mutex> lock(skinHandMutex);
            if(skinVehicle.load()==markerVehicle && now-skinLease<=110){
                skinHandMask=out.valid_mask&3u;skinHandTick=now;
                for(unsigned h=0;h<2;++h)if(skinHandMask&(1u<<h))
                    for(unsigned k=0;k<16;++k)skinHands[16*h+k]=float(out.world[h][k]);
                out.valid_mask&=~3u;
            }
        }
    }
    void locate_aim(const GxFrame&f,const double*camera,GxHandTargets&out){
        demand(!fault&&begun&&f.size==sizeof(f)&&f.id==frame&&f.generation==generation&&
            f.display_time==timing.predictedDisplayTime&&camera&&out.size==sizeof(out)&&out.version==1,"AIM_FRAME_ABI");
        out={};out.size=sizeof(out);out.version=1;out.frame=frame;out.generation=generation;out.display_time=f.display_time;
        if(!visible||!anchored||state!=XR_SESSION_STATE_FOCUSED)return;
        out.valid_mask=actions.locate(space,f.display_time,out.local,true);
        if (script_vehicle()==3 && GetTickCount64()-markerTick<=150)
            out.valid_mask=gx_bike::trackedMask(out.valid_mask,barHeld,markerVehicle,gripVehicle);
        hand_world(f,camera,out);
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
        bikeAudio.close();engineRunningTick=0;
        set_bar_held(0,GetTickCount64());
        seatSettingsWatch.reset();
        { std::lock_guard<std::mutex> lock(seatMutex); ridingView={}; }
        perf147.close(context.Get());
        if(!api.module){reset_frame_presentation();return;}
        actions.stop_rumble();rumbleTick=0;close_scope_optics();scopeSources.close();scopeSourceCaptureEnabled=false;spatialOwnerGate=gx_haptic::ImmediateOwnerGate();
        release_frame_images();
        if(begun)finish(0,0,true);
        close_theatre(); // its views of the eye swapchain images go first
        close_eye_chain(); // 167-neural B2: before the swapchains it draws into
        close_overlay();
        close_cheeky_menu();
        close_wrist();
        close_weapon_hud();
        close_hand_contexts();close_buttons_layer();close_fade_layer();close_native_ui();
        if(session&&running&&!terminal){check(api.RequestExitSession(session),"RequestExit");auto deadline=GetTickCount64()+2000;while(running&&GetTickCount64()<deadline){poll();if(running)Sleep(1);}demand(!running,"XR_EXIT_TIMEOUT");}
        destroy_scope_panel();reset_frame_presentation();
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

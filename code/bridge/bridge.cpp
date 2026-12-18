#include "exe_export_fix.h"
#include "bike_map_105.h"
#include "bike_frame_timing.h"
#include "cheeky_host.h"
#include "session.h"
#include "haptics_menu_105.h"
#include "mission_lens.h"
#include "story_origin.h"
#include "eye_query.h"
#include "first_image.h"
#include "test_picture.h"
#include "rider_image.h"
#include "bike_body_eye.h"
#include "mg_reload_105.h"
#include "scope_scene_105.h"
#include <memory>
#include <atomic>

namespace {
thread_local std::string error_text;
// Repair the game exe's export directory while the bridge DLL loads (kernel32 only), before the eye-size query or any
// OpenXR layer can load d3d12.dll. Logged by the first create().
static const bool gxExportRepairedAtLoad=(gx_exe::load_time_result()=gx_exe::repair_export_directory(),true);
native_xr::PreopenedXr preopened; // Once per process, before the first SteamVR session.
struct Bridge {
    gx_bike::FrameTiming rideTiming;
    unsigned lastGesture=0,gestureReports=0;
    uint64_t filmFrame=0,filmReport=0;
    double filmFov=0;
    native_xr::TestPicture testPicture;
    gx_bike::MapHandMask105 bikeMap;
    native_xr::Session xr;
    HANDLE log=INVALID_HANDLE_VALUE;
    // build143 P2 (TWO_FRAMES): calls from DIFFERENT threads serialize briefly (update-thread input/rumble/scope-viewing
    // may now run without the engine D3D context while the render thread is inside a capture); same-thread reentry is
    // still refused. Lock order is always engine context -> bridge lock; the bridge never takes the engine context.
    SRWLOCK lock=SRWLOCK_INIT;
    std::atomic<DWORD> owner{0};
    ~Bridge(){if(log!=INVALID_HANDLE_VALUE)CloseHandle(log);}
    void write(const std::string&s) {
        auto line=s+"\r\n";DWORD n=0;
        if(!WriteFile(log,line.data(),DWORD(line.size()),&n,nullptr)||n!=line.size())throw std::runtime_error("XR_LOG_WRITE");
    }
};
// GxApi::compose has no handle. Serialize registration and destruction
// with this optional lookup. Always acquire this lock before the bridge lock.
std::mutex filmLifetime;
Bridge* filmBridge=nullptr;
gx_camera::VideoLens filmLens;
gx_story::Origin storyOrigin;
template<class F> int guarded(void*h,F f,bool allow_fault=false,const char*perfPhase147=nullptr) noexcept {
    if(!h){error_text="NULL_BRIDGE";return 1;}auto&b=*static_cast<Bridge*>(h);
    if(b.owner.load()==GetCurrentThreadId()){error_text="REENTRANT_BRIDGE_CALL";return 1;}
    if (!b.xr.perf147.enabled) perfPhase147=nullptr;
    const long long lockStart147=perfPhase147?native_xr::Perf147::now():0;
    AcquireSRWLockExclusive(&b.lock);b.owner.store(GetCurrentThreadId());
    const long long lockEnd147=perfPhase147?native_xr::Perf147::now():0;
    int result=0;
    try{native_xr::demand(allow_fault||!b.xr.fault,"BRIDGE_FAULTED");f(b);}
    catch(const std::exception&e){
        error_text=e.what();b.xr.last_error=error_text;
        // Only the polled terminal event at a closed frame is restartable.
        // Partial frame, device, ownership, copy and arbitrary runtime errors stay fatal.
        const bool restart=b.xr.restartable_terminal(e.what());
        b.xr.fault=!restart;result=restart?3:1;
        try{b.write((restart?"SESSION_ENDED ":"FAULT ")+b.xr.last_error);}catch(...) {b.xr.fault=true;result=1;}
    }
    catch(...){b.xr.fault=true;b.xr.last_error=error_text="UNKNOWN_BRIDGE_ERROR";result=1;}
    if(perfPhase147&&b.xr.frame&&b.xr.generation&&(strcmp(perfPhase147,"begin")||b.xr.begun)){try{std::ostringstream s;s<<"event=PERF147_BRIDGE_LOCK phase="<<perfPhase147<<" frame="<<b.xr.frame<<" generation="<<b.xr.generation<<" lock_ms="<<std::fixed<<std::setprecision(6)<<b.xr.perf147.ms(lockEnd147-lockStart147)<<" result="<<result;b.xr.perf147.emit(s.str());}catch(...){}}
    b.owner.store(0);ReleaseSRWLockExclusive(&b.lock);return result;
}
int GX_CALL create(const GxConfig*c,void**out) noexcept {
    if(!out){error_text="NULL_CREATE_OUTPUT";return 1;}*out=nullptr;
    try {
        native_xr::demand(c&&c->size==sizeof(*c)&&!c->reserved&&c->log_path,"CREATE_CONFIG");
        auto b=std::make_unique<Bridge>();
        b->log=CreateFileW(c->log_path,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        native_xr::demand(b->log!=INVALID_HANDLE_VALUE,"EXCLUSIVE_LOG_CREATE");
        // Return the failed partially initialized handle too, so cleanup never loses ownership.
        auto*p=b.release();*out=p;p->xr.log=[p](const std::string&s){p->write(s);};
        {const auto fixed=gx_exe::repair_export_directory();const auto&early=gx_exe::load_time_result();   // normally already done at load
         if(!early.empty()){p->write(early+" at=load");gx_exe::load_time_result().clear();}else if(!fixed.empty())p->write(fixed);}
        {const auto cheeky=gx_cheeky::start_once();if(!cheeky.empty())p->write(cheeky);}    // before the eye chain loads nvngx_dlss.dll
        static const bool hapticMenu=gx_haptic_menu::install(gx_support105::locate()!=nullptr);
        p->write(hapticMenu ? "HAPTICS_MENU native 5 rows" : "HAPTICS_MENU fallback weather rows");
        static const bool manualParts=gx_support105::adjustCompactAndReload();
        p->write(manualParts ? "Machine Pistol wrap aim, manual part pickup 7.5 cm" : "Stock compact aim and manual part pickup");
        static const bool levelScope=gx_scope_scene::install();
        p->write(levelScope ? "Native scope camera uses final muzzle, centred display and world up" : "Stock native scope horizon");
        static const bool mgParts=gx_mg105::install();
        p->write(mgParts ? "MG reload geometry active" : "Stock MG reload geometry");
        static const bool rocketTube=gx_rocket105::install(gx_support105::locate()!=nullptr);
        p->write(rocketTube ? "Rocket tube reload magnet active" : "Stock rocket tube reload");
        static const bool boltStops=gx_support105::tightenBoltStops();
        p->write(boltStops ? "Manual bolt stops 90/15" : "Stock manual bolt stops");
        static const bool wideSupport=gx_support105::mainHandPickupOnce();
        p->write(wideSupport ? "COMPACT main-hand pickup 25 cm" : "COMPACT stock pickup");
        p->xr.rawMapMask=p->bikeMap.enable();
        p->write(p->xr.rawMapMask ? "BIKE map raw wrist enabled" : "BIKE map stock wrist gate");
        const std::wstring path(c->log_path);const auto directory=path.substr(0,path.find_last_of(L"/\\"));
        wchar_t play[8]={},diagnostic[8]={};
        GetEnvironmentVariableW(L"GTAVXR_USER_PLAY",play,8);GetEnvironmentVariableW(L"GTAVXR_DIAGNOSTIC",diagnostic,8);
        p->xr.compact_logging=!wcscmp(play,L"1")&&wcscmp(diagnostic,L"1");
        // 167-neural B2: NGX writes its own logs next to ours; the forwarder copies sit next to this DLL
        p->xr.chainDataDir=directory;{HMODULE self=nullptr;wchar_t module[MAX_PATH]={};
            if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&create),&self)&&
               GetModuleFileNameW(self,module,MAX_PATH)<MAX_PATH){std::wstring m(module);p->xr.chainBridgeDir=m.substr(0,m.find_last_of(L"/\\"));}}
        p->xr.perf147.init(false,p->xr.log); // build148: perf telemetry OFF (user closed the performance section)
        (void)gx_dlss::settings(); // Snapshot the session, including when SR is off.
        native_xr::arm_rider_image(p->xr,directory);
        p->xr.finalWorldImage=[p](ID3D11Texture2D*t,unsigned e){p->testPicture.stage(p->xr,t,e);};
        if(!p->xr.compact_logging)p->xr.first_image=[p,directory](ID3D11Texture2D*t,unsigned e){native_xr::save_first_image(p->xr,t,e,directory);};
        const int rc=guarded(p,[&](Bridge&v){v.xr.initialize(static_cast<ID3D11Device*>(c->d3d_device),c->width,c->height,c->loader_path,&preopened);});
        if(!rc && p->xr.compact_logging && !p->xr.perf147.enabled)
            p->xr.pacing.init(p->xr.perf147.frequency,p->xr.device.Get());
        if(!rc){std::lock_guard<std::mutex> guard(filmLifetime);filmBridge=p;}
        return rc;
    }catch(const std::exception&e){error_text=e.what();return 1;}catch(...){error_text="CREATE_EXCEPTION";return 1;}
}
int GX_CALL begin(void*h,uint64_t generation,GxFrame*out) noexcept {
    return guarded(h,[&](Bridge&b){native_xr::demand(out&&out->size==sizeof(*out),"FRAME_OUTPUT_SIZE");*out=b.xr.begin(generation);
        if(native_xr::bodyAuto.exchange(b.xr.bikeBodyFit)!=b.xr.bikeBodyFit){
            native_xr::bodyEyeRequest=0;
            ++native_xr::bodyRevision;
        }
        native_xr::bodyMenu=b.xr.panel || b.xr.cheekyMenuOpen || b.xr.state!=XR_SESSION_STATE_FOCUSED;
        native_xr::bodyHeld=b.xr.barHeld;
        b.rideTiming.begin(out->id,out->renderable!=0,native_xr::Perf147::now());},false,"begin");
}
// One sample on request. Keep script diagnostics off the render thread.
struct StoryViewSample {
    std::atomic<bool> requested{false};
    std::mutex mutex;
    uint64_t tick=0;
    float position[6]{};
    void record(const double* camera,const GxViews& views){
        if(!requested.load(std::memory_order_relaxed))return;
        std::lock_guard<std::mutex> lock(mutex);
        if(!requested.exchange(false))return;
        for(unsigned k=0;k<3;++k){
            position[k]=float(camera[12+k]);
            position[k+3]=float(.5*(views.camera[0][12+k]+views.camera[1][12+k]));
        }
        tick=GetTickCount64();
    }
    int poll(float* out){
        if(!out)return 0;
        std::lock_guard<std::mutex> lock(mutex);
        requested=true;
        if(!tick)return 0;
        const auto age=GetTickCount64()-tick;tick=0;
        if(age>200)return 0;
        std::copy_n(position,6,out);
        return int(age)+1;
    }
} storyView;
bool film_views(const GxFrame& f,double n,double z,GxViews& out){
    if(!f.renderable || !filmLens.wanted())return false;
    std::lock_guard<std::mutex> guard(filmLifetime);
    gx_camera::Lens lens;
    if(!filmBridge || !filmLens.read(GetTickCount64(),lens))return false;
    bool accepted=false;
    guarded(filmBridge,[&](Bridge& b){
        if(b.xr.theatre.active || b.xr.overlayState.visible || b.xr.cheekyMenuOpen ||
           b.xr.state!=XR_SESSION_STATE_FOCUSED)return;
        auto request=lens.request(n,z);
        if(b.xr.compose_theatre(f,lens.vi.data(),request,out)!=GX_THEATRE_ARMED)return;
        b.filmFrame=f.id;b.filmFov=lens.fov;accepted=true;
    });
    return accepted;
}
int GX_CALL compose(const GxFrame*f,const double*camera,double n,double z,GxViews*out) noexcept {
    try{native_xr::demand(f&&out&&camera,"COMPOSE_POINTER");
        if(!film_views(*f,n,z,*out)){
            native_xr::compose(*f,camera,n,z,*out);
            storyOrigin.record(*out,GetTickCount64());
            if(gx_board::tracker.sample.load(std::memory_order_relaxed))
                gx_board::tracker.record(*f,*out,GetTickCount64());
        }
        storyView.record(camera,*out);native_xr::record_body_eye(*out); native_xr::record_rider_views(*f,*out);return 0;}
    catch(const std::exception&e){error_text=e.what();return native_xr::transient_compose_error(e.what())?2:1;}catch(...){error_text="COMPOSE_EXCEPTION";return 1;}
}
int GX_CALL capture(void*h,uint64_t f,uint64_t g,uint32_t e,void*t) noexcept {
    return guarded(h,[&](Bridge&b){
        if (b.rideTiming.began && e<2) b.rideTiming.eyeStart[e]=native_xr::Perf147::now();
        b.xr.capture(f,g,e,static_cast<ID3D11Texture2D*>(t));
        if(e==1)b.testPicture.save(b.xr);
        if (b.rideTiming.began) b.rideTiming.eyeEnd[e]=native_xr::Perf147::now();
    });
}
int GX_CALL finish(void*h,uint64_t f,uint64_t g) noexcept {
    return guarded(h,[&](Bridge& b) {
        const auto submittedBefore=b.xr.submitted;
        b.xr.finish(f,g);
        if(b.filmFrame==f && b.xr.theatre.active && b.xr.submitted!=submittedBefore &&
           (!b.filmReport || f-b.filmReport>=45)){
            b.filmReport=f;
            b.write("MISSION_VIDEO submitted frame="+std::to_string(f)+" fov="+std::to_string(b.filmFov));
        }
        if(gx_drive_trace::recorder.active() && b.xr.submitted!=submittedBefore && !b.xr.theatre.active)
            gx_drive_trace::recorder.frame(b.xr.traceInput,gx_drive_trace::clockUs(),f,double(b.xr.timing.predictedDisplayPeriod)*1e-6);
        if (!b.rideTiming.began || b.xr.panel || b.xr.scopePanel.active || b.xr.theatre.active) return;
        const unsigned mode=native_xr::script_vehicle()==3 ? (b.xr.barHeld ? 2 : 1) : 0;
        if (!mode && native_xr::seatSeated.load()) return;
        std::array<double,4> avg{};
        if (b.rideTiming.record(mode,native_xr::Perf147::now(),double(b.xr.perf147.frequency),avg)) {
            std::ostringstream msg;
            msg<<std::fixed<<std::setprecision(2)<<"RIDE frame spans state="<<(mode==2?"gripped":mode==1?"mounted":"foot")
               <<" samples=16 before_eye0_ms="<<avg[0]<<" between_eyes_ms="<<avg[1]
               <<" eye_copies_ms="<<avg[2]<<" after_eye1_ms="<<avg[3];
            b.write(msg.str());
        }
    },false,"finish");
}
int GX_CALL cancel(void*h) noexcept {return guarded(h,[](Bridge&b){b.xr.finish(0,0,true);},true);}
int GX_CALL destroy(void*h) noexcept {
    if(!h)return 0;
    {std::lock_guard<std::mutex> guard(filmLifetime);
        if(filmBridge==h){filmBridge=nullptr;filmLens.publish(nullptr,0);storyOrigin.poll(0,nullptr,0);}}
    auto rc=guarded(h,[](Bridge&b){b.xr.close();},true);
    if(!rc)delete static_cast<Bridge*>(h); // retain ownership on cleanup failure; do not unload live runtime.
    return rc;
}
const char* GX_CALL error(void*h) noexcept {
    if(h&&!static_cast<Bridge*>(h)->xr.last_error.empty())return static_cast<Bridge*>(h)->xr.last_error.c_str();
    return error_text.c_str();
}
}
extern "C" int GX_CALL GTAVXR_GetOpenXR(uint32_t version,uint32_t size,GxApi*out) noexcept {
    if(version!=1||size!=sizeof(GxApi)||!out)return 1;
    *out={sizeof(GxApi),1,create,begin,compose,capture,finish,cancel,destroy,error};return 0;
}
extern "C" int GX_CALL GTAVXR_ReadInput(void*h,GxInput*out) noexcept {
    return guarded(h,[&](Bridge&b){
        native_xr::demand(out&&out->size==sizeof(*out)&&out->version==1,"INPUT_ABI");
        *out=b.xr.read_input();
        const unsigned gesture=gx_mg105::gestureState.load(std::memory_order_relaxed);
        if(gesture!=b.lastGesture && b.gestureReports<350){
            b.lastGesture=gesture;++b.gestureReports;
            b.write("RELOAD_GESTURE time="+std::to_string(GetTickCount64())+
                " active="+std::to_string(gesture&1)+" near="+std::to_string((gesture>>1)&1)+
                " held="+std::to_string((gesture>>2)&1)+" raised="+std::to_string((gesture>>3)&1)+
                " rear="+std::to_string((gesture>>4)&1)+" loaded="+std::to_string((gesture>>5)&1)+
                " owner="+std::to_string((gesture>>6)&1)+" busy="+std::to_string((gesture>>7)&1)+
                " tracked="+std::to_string((gesture>>8)&1));
        }
        const auto& xr=b.xr;
        const auto now=GetTickCount64();
        if (xr.bodyRelativeOnFoot && !native_xr::nativeFootHeading.load() && out->head_valid && xr.state==XR_SESSION_STATE_FOCUSED &&
            !xr.panel && !xr.overlayState.visible && !xr.cheekyMenuOpen && !native_xr::seatSeated.load() &&
            native_xr::stealthOnFoot.load() && now-native_xr::crouchReportMs.load()<200) {
            const unsigned hands=xr.frame-xr.hudHandFrame<=2 ? xr.hudHandMask : 0;
            // GTA reads this yaw for the ped heading. Eyes and controller poses have independent paths.
            const bool moving=(xr.actions.stickActive&1) && !xr.actions.modifierActive &&
                              std::hypot(out->stick[0][0],out->stick[0][1])>.18f;
            const bool straight=moving && gx_body_heading::forwardIntent(out->stick[0][0],out->stick[0][1]);
            const double offset=b.xr.footHeading.update(out->head,xr.hudGrip,hands,now,moving,straight);
            if(moving && now>=b.xr.nextFootHeadingLog){
                b.xr.nextFootHeadingLog=now+2000;
                b.write("FOOT movement heading head_deg="+std::to_string(xr.footHeading.headDegrees())+
                    " torso_deg="+std::to_string(xr.footHeading.torsoDegrees())+
                    " applied_delta_deg="+std::to_string(offset*180/gx_body_heading::Pi)+
                    " stick_x="+std::to_string(out->stick[0][0])+" stick_y="+std::to_string(out->stick[0][1])+
                    " hand_offset_deg="+std::to_string(xr.footHeading.handOffsetDegrees())+
                    " straight="+std::to_string(straight)+" aligned="+std::to_string(xr.footHeading.hasWalkCue())+
                    " hands="+std::to_string(hands)+" cue="+xr.footHeading.inputSource());
            }
            gx_body_heading::rotateYaw(out->head,offset);
        } else {
            b.xr.footHeading.reset();
        }
        const bool gameplay=xr.state==XR_SESSION_STATE_FOCUSED && !xr.panel && !xr.overlayState.visible &&
            !xr.cheekyMenuOpen && !xr.theatre.active && !xr.scopePanel.active && !xr.actions.modifierActive &&
            !native_xr::seatSeated.load() && native_xr::stealthOnFoot.load() &&
            now-native_xr::crouchReportMs.load()<200 && !filmLens.wanted();
        if(storyOrigin.input(*out,gameplay,now))b.write("STORY_ORIGIN host recenter gesture completed");
    });
}
// build165 item 18: the runtime floor (STAGE); valid 0 = no floor (the EXE falls back to the countdown).
extern "C" int GX_CALL GtavxrReadFloor1(void*h,GxFloor*out) noexcept {
    return guarded(h,[&](Bridge&b){
        native_xr::demand(out&&out->size==sizeof(*out)&&out->version==1,"FLOOR_ABI");
        double y=0;const bool ok=b.xr.read_floor(y);out->valid=ok?1u:0u;out->local_above_floor=ok?y:0.0;
    });
}
extern "C" int GX_CALL GTAVXR_SetNativeRumble(void*h,const GxRumble*state) noexcept {
    return guarded(h,[&](Bridge&b){native_xr::demand(state,"RUMBLE_POINTER");b.xr.set_native_rumble(*state);});
}
extern "C" int GX_CALL GTAVXR_SetMenuPanel(void*h) noexcept {
    bool accepted=false;
    const int result=guarded(h,[&](Bridge&b){accepted=b.xr.set_menu_panel();});
    return result?result:(accepted?0:1);
}
extern "C" int GX_CALL GTAVXR_SetMenuAppearance(void*h,const menyoo_vr::Appearance*state) noexcept {
    return guarded(h,[&](Bridge&b){native_xr::demand(state,"MENU_APPEARANCE_POINTER");b.xr.set_menu_appearance(*state);});
}
extern "C" int GX_CALL GTAVXR_SetOverlay(void*h,const GxOverlay*state) noexcept {
    return guarded(h,[&](Bridge&b){native_xr::demand(state,"OVERLAY_POINTER");b.xr.set_overlay(*state);});
}
extern "C" int GX_CALL GTAVXR_SetWristProfiles(void*h,const GxWristProfiles*state) noexcept {
    return guarded(h,[&](Bridge&b){native_xr::demand(state,"WRIST_PROFILE_POINTER");b.xr.set_wrist_profiles(*state);});
}
extern "C" int GX_CALL GTAVXR_SetUiElementProfiles(void*h,const GxUiElementProfiles*state) noexcept {
    return guarded(h,[&](Bridge&b){native_xr::demand(state,"UI_ELEMENT_PROFILE_POINTER");b.xr.set_ui_element_profiles(*state);});
}
// build167 items 1/2/3: where each HUD panel is drawn (anchor, offset, scale, face the head) + the vehicle anchor pose;
// ABI 2 (source-v16) adds the wrist buttons card, so the export name changed with the struct
extern "C" int GX_CALL GtavxrSetPanelPlacements2(void*h,const GxPanelPlacements2*state) noexcept {
    return guarded(h,[&](Bridge&b){
        GxPanelPlacements next;
        native_xr::demand(state&&gx_panel::upgrade(*state,next),"PANEL_PLACEMENT_V2_ABI");
        b.xr.set_panel_placements(next);
    });
}
extern "C" int GX_CALL GtavxrSetPanelPlacements3(void*h,const GxPanelPlacements*state) noexcept {
    return guarded(h,[&](Bridge&b){native_xr::demand(state,"PANEL_PLACEMENT_POINTER");b.xr.set_panel_placements(*state);});
}
// PSVR2 build: GTA's own stealth / low-cover state from the PSVR2 crouch script, every game tick
// (bits 0-1: 0 standing, 1 stealth, 2 low cover; bit 2: on a bike; bit 3: its driver). No handle: the script only
// knows this module by name. An older script sends only 0..2.
extern "C" int GX_CALL GtavxrPsvr2SetCrouch1(int state) noexcept {
    const int crouch=state&3;native_xr::crouchState=crouch<=2?crouch:0;native_xr::scriptVehicle=(state>>2)&3;
    const auto now=GetTickCount64();
    const bool foot=(state&16)!=0;
    native_xr::nativeFootHeading=foot && (state&native_xr::nativeTravel)!=0;
    native_xr::stealthOnFoot=foot;
    native_xr::passengerSeatTick=(state&256) && !foot ? now : 0;
    native_xr::crouchReportMs=now;
    return native_xr::takeStealthControls(state,now);
}
// Companion script sample. Copy the complete tick while the script owns its buffer.
extern "C" int GX_CALL GtavxrPsvr2SetBikeGrips3(int vehicle,uint32_t model,const float* points,const float* arms) noexcept {
    std::lock_guard<std::mutex> lock(native_xr::bikeReportMutex);
    auto& report=native_xr::bikeReport;
    if (vehicle!=report.vehicle || model!=report.model) {
        const auto nextMount=report.mount+1;
        report={}; report.mount=nextMount; native_xr::lastBikeMount=nextMount;
        native_xr::skinVehicle=0;native_xr::bodyEyeRequest=0; native_xr::bodyHeld=0;
        native_xr::refitBike=0; native_xr::fitGripVehicle=0;
    }
    report.vehicle=vehicle;
    report.tick=GetTickCount64();
    report.model=model;
    if (vehicle && points) std::copy_n(points,report.points.size(),report.points.begin());
    else report.points={};
    if (vehicle && points && arms) std::copy_n(arms,report.arms.size(),report.arms.begin());
    else report.arms={};
    if (!arms || !vehicle) return 0;
    int contact=vehicle;
    if (report.tick>=native_xr::bikeContactAfter.load() && native_xr::requestBikeContact.compare_exchange_strong(contact,0)) return 2;
    return native_xr::requestBikeFace.load()==vehicle ? 1 : 0;
}
extern "C" int GX_CALL GtavxrCasSharpness1(int percent) noexcept {
    try { return gx_graphics::configure(percent); } catch(...) { return -1; }
}
extern "C" void GX_CALL GtavxrPlanningBoard1(int mask) noexcept {
    gx_board::tracker.report(unsigned(mask),GetTickCount64());
}
extern "C" int GX_CALL GtavxrWheelSelectionInput1() noexcept {
    const auto sample=native_xr::weaponWheelInput.load();
    return sample && GetTickCount64()-(sample>>4)<=150 ? int(sample&15) : 0;
}
extern "C" void GX_CALL GtavxrHudTiming1(int flags) noexcept {
    native_xr::StartupPacing::reportHud(unsigned(flags),GetTickCount64());
}
extern "C" int GX_CALL GtavxrWeatherOptions1() noexcept {
    return gx_haptic_menu::options.load();
}
extern "C" void GX_CALL GtavxrStereoThunder1(int active) noexcept {
    gx_storm::publish(GetTickCount64(),unsigned(active));
}
extern "C" int GX_CALL GtavxrRainExposure1(float level,int bike) noexcept {
    const auto now=GetTickCount64();
    const bool wanted=now<gx_storm::rainRequestedUntil.load();
    if(level>=0)gx_storm::reportRain(now,wanted ? level : 0.f,bike);
    return wanted ? 1 : 0;
}
extern "C" int GX_CALL GtavxrPerformanceOverlay1(int value) noexcept {
    try { return gx_graphics::configureOverlay(value); } catch(...) { return -1; }
}
extern "C" int GX_CALL GtavxrStereoBatch1(int value) noexcept {
    try { return gx_graphics::configureBatch(value); } catch(...) { return -1; }
}
extern "C" int GX_CALL GtavxrDlssSetting1(int field,int value) noexcept {
    try { return gx_dlss::settings().configure(field,value); } catch(...) { return -1; }
}
extern "C" int GX_CALL GtavxrWideSharpness1(int value) noexcept {
    try { return gx_graphics::configureWide(value); } catch(...) { return -1; }
}
extern "C" int GX_CALL GtavxrRegenSettings1(int value) noexcept {
    try { return gx_regen::installed() ? gx_graphics::configureRegen(value) : -1; } catch(...) { return -1; }
}
extern "C" int GX_CALL GtavxrDrivingTrace1(int action) noexcept {
    if(!action && !gx_drive_trace::recorder.active())return gx_drive_trace::recorder.status();
    return gx_drive_trace::recorder.control(action,gx_drive_trace::clockUs());
}
extern "C" int GX_CALL GtavxrDrivingPoll1(const wchar_t* folder,const char* vehicle,int role) noexcept {
    return gx_drive_trace::recorder.poll(gx_drive_trace::clockUs(),folder,vehicle,role>0,role<0);
}
// PSVR2 build: Trainer gamepad throw. want: bit 0 left, bit 1 right = hands the Trainer wants while a throwable is equipped.
// rays[12]: per hand origin xyz + unit aim direction xyz in world space; trigger[2]: the real trigger values.
// Returns hands the Trainer owns (bits 0-1) | hands with a fresh ray << 2.
extern "C" int GX_CALL GtavxrPsvr2ThrowAim1(int want,float* rays,float* trigger) noexcept {
    using namespace native_xr;
    const auto now=GetTickCount64();
    throwWant=unsigned(want)&3u;throwWantTick=now;
    unsigned fresh=0;
    {
        std::lock_guard<std::mutex> lock(throwRayMutex);
        const unsigned aim=throwAimRays.fresh(now),grip=throwGripRays.fresh(now);
        for(unsigned h=0;h<2;++h){
            const auto* source=aim&(1u<<h)?throwAimRays.ray[h]:grip&(1u<<h)?throwGripRays.ray[h]:nullptr;
            if(source)fresh|=1u<<h;
            if(rays)for(unsigned k=0;k<6;++k)rays[6*h+k]=source?source[k]:0.f;
        }
    }
    if(trigger){trigger[0]=throwTrigger[0].load();trigger[1]=throwTrigger[1].load();}
    return int(throwOwned.load()|(fresh<<2));
}
// Trainer gamepad throw: one call per projectile launched. Returns the new throw count.
extern "C" int GX_CALL GtavxrPsvr2ThrowShot1(unsigned weapon) noexcept {
    native_xr::throwShotWeapon=weapon;
    return int(++native_xr::throwShotSerial);
}
// Companion script: throws counted so far and the last thrown weapon, so it can take that ammo.
extern "C" unsigned GX_CALL GtavxrPsvr2ThrowShots1(unsigned* weapon) noexcept {
    if(weapon)*weapon=native_xr::throwShotWeapon.load();
    return native_xr::throwShotSerial.load();
}
// Trainer gamepad throw arc: count points (xyz) along the flight, the last one the first impact when landed != 0.
// count 0 clears it. The companion script reads it with GtavxrPsvr2ThrowArc1 and draws it.
extern "C" int GX_CALL GtavxrPsvr2ThrowArcSet1(const float* points,int count,int landed) noexcept {
    using namespace native_xr;
    if(count<0 || count>ThrowArc::MAX_POINTS || (count && !points))return 1;
    std::lock_guard<std::mutex> lock(throwArcMutex);
    std::copy_n(points ? points : throwArc.points,3*count,throwArc.points);
    throwArc.count=count;throwArc.landed=count && landed;throwArc.tick=GetTickCount64();
    return 0;
}
// Companion script: copies a fresh arc (published within 150 ms) into points[3*max]; returns its point count.
extern "C" int GX_CALL GtavxrPsvr2ThrowArc1(float* points,int max,int* landed) noexcept {
    using namespace native_xr;
    if(landed)*landed=0;
    if(!points || max<=0)return 0;
    std::lock_guard<std::mutex> lock(throwArcMutex);
    if(!throwArc.count || GetTickCount64()-throwArc.tick>150)return 0;
    const int count=throwArc.count<max ? throwArc.count : max;
    std::copy_n(throwArc.points,3*count,points);
    if(landed)*landed=throwArc.landed && count==throwArc.count;
    return count;
}
// Diagnostics for the Trainer gamepad throw; written to xr.log as "THROW <text>".
extern "C" int GX_CALL GtavxrPsvr2ThrowNote1(const char* text) noexcept {
    try{native_xr::throw_note(text);}catch(...){return 1;}
    return 0;
}
extern "C" int GX_CALL GtavxrTestPicture1(int request) noexcept {
    return native_xr::pictureTimer.status(GetTickCount64(),request!=0);
}
extern "C" int GX_CALL GtavxrPsvr2RiderImagePending1(int vehicle) noexcept {
    std::lock_guard<std::mutex> lock(native_xr::bikeReportMutex);
    const auto& r=native_xr::bikeReport;
    if(!vehicle || r.vehicle!=vehicle || r.mount==native_xr::capturedHeldMount.load())return 0;
    if(r.mount!=native_xr::capturedRiderMount.load() || native_xr::bodyHeld.load()==3)return 1;
    return 2; // wait for the held picture without polling all skeleton landmarks
}
// -1 disables a pose, 0 has no fresh eye sample, 1 has a world-space eye midpoint.
extern "C" int GX_CALL GtavxrPsvr2BikeBodyEye1(int vehicle,int measuring,float* eye,int* revision,int* held) noexcept {
    using namespace native_xr;
    if(!vehicle || !eye || !revision || !held)return -1;
    const auto r=current_bike_report();
    *revision=bodyRevision.load(); *held=int(bodyHeld.load());
    // New riders receive weapon ownership separately from fit/eye validity.
    const bool weaponAware=(measuring&4)!=0;
    const bool phoneAware=(measuring&8)!=0;
    measuring&=~12;
    if(phoneAware && r.vehicle==vehicle && bikePhoneVehicle.load()==vehicle && GetTickCount64()-r.tick<=150){
        *held=(*held&1)|8;
    }
    if(r.vehicle==vehicle && bikeAimVehicle.load()==vehicle && GetTickCount64()-r.tick<=150){
        if(!weaponAware)return -2;
        *held=(*held&1)|4;
    }
    if(!seatSeated.load() || r.vehicle!=vehicle || !r.mount || GetTickCount64()-r.tick>150 ||
       !bodyAuto.load())return -1;
    fittingRiderMount=r.mount;
    if(measuring==2 || measuring==3)fittedRiderMount=r.mount;
    if(measuring==3)measuring=1;
    bodyEyeRequest=measuring==1 ? r.mount : 0;
    if(measuring!=1 || bodyMenu.load())return 0;
    std::lock_guard<std::mutex> lock(bodyEyeMutex);
    if(bodyEyeMount!=r.mount || GetTickCount64()-bodyEyeTick>100)return 0;
    std::copy_n(bodyEyeWorld,3,eye);return 1;
}
// Centidegrees. A missing fit returns -1. Each bike record identifies its rider model.
extern "C" int GX_CALL GtavxrPsvr2BikeLean1(unsigned model,unsigned ped,int centidegrees) noexcept {
    if(!model || !ped || centidegrees>5000)return -1;
    const auto dir=gx_bike_settings::directory();
    if(dir.empty())return -1;
    const auto path=dir+L"\\bike.ini",section=gx_bike_settings::section(model);
    if(centidegrees<0)return gx_bike_settings::readBodyLean(model,ped);
    wchar_t value[64];
    swprintf_s(value,L"%u %d",ped,centidegrees);
    return WritePrivateProfileStringW(section.c_str(),L"BodyLean1",value,path.c_str()) ? centidegrees : -1;
}
extern "C" int GX_CALL GtavxrBikeRidingClip1(unsigned model,unsigned rider,int clip) noexcept {
    if(!model || !rider || clip< -2 || clip>3)return -1;
    if(clip==-1)return gx_bike_settings::ridingClip(model,rider);
    if(clip==-2){
        if(gx_bike_settings::ridingClip(model,rider)>=0)gx_bike_settings::saveRidingClip(model,rider,-1);
        return -1;
    }
    return gx_bike_settings::saveRidingClip(model,rider,clip) ? clip : -1;
}
// The parked eye is in vehicle-local millimetres, so it survives world travel and remount.
extern "C" int GX_CALL GtavxrBikeSkinAnchor1(unsigned model,unsigned rider,int clip,int* xyz) noexcept {
    if(!model || !rider || !xyz)return -1;
    gx_bike_settings::SkinAnchor a;
    if(clip==-1){
        if(!gx_bike_settings::loadAnchor(model,rider,a))return -1;
        xyz[0]=a.x;xyz[1]=a.y;xyz[2]=a.z;return a.clip;
    }
    if(clip==-2){
        if(gx_bike_settings::loadAnchor(model,rider,a))gx_bike_settings::saveAnchor(model,rider,nullptr);
        return -1;
    }
    a={clip,xyz[0],xyz[1],xyz[2]};
    return gx_bike_settings::saveAnchor(model,rider,&a) ? clip : -1;
}
// Bicycle angles share the per-model fit slot so the trainer clears them together.
extern "C" int GX_CALL GtavxrBikeCycleFit1(unsigned model,unsigned rider,int save,int* angles) noexcept {
    if(!model || !rider || !angles)return 0;
    const auto dir=gx_bike_settings::directory();
    if(dir.empty())return 0;
    const auto section=gx_bike_settings::section(model),path=dir+L"\\bike.ini";
    wchar_t line[96],extra;unsigned owner=0;int torso=0,neck=0;
    if(!save){
        if(gx_bike_settings::ridingClip(model,rider)!=0 ||
           !GetPrivateProfileStringW(section.c_str(),L"FixedRider1",L"",line,96,path.c_str()) ||
           swscanf_s(line,L"cycle1 %u %d %d %lc",&owner,&torso,&neck,&extra,1u)!=3 ||
           owner!=rider || torso< -45 || torso>45 || neck< -45 || neck>45)return 0;
        angles[0]=torso;angles[1]=neck;return 1;
    }
    if(angles[0]< -45 || angles[0]>45 || angles[1]< -45 || angles[1]>45 ||
       (!CreateDirectoryW(dir.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS))return 0;
    swprintf_s(line,L"cycle1 %u %d %d",rider,angles[0],angles[1]);
    return WritePrivateProfileStringW(section.c_str(),L"FixedRider1",line,path.c_str()) &&
           gx_bike_settings::saveRidingClip(model,rider,0);
}
extern "C" int GX_CALL GtavxrBikeApproach1(int vehicle,float* xyz) noexcept {
    using namespace native_xr;
    std::lock_guard<std::mutex> lock(approachMutex);
    if(!xyz || !vehicle || vehicle!=barApproach.vehicle || GetTickCount64()-barApproach.tick>110)return 0;
    approachReaderVehicle=vehicle;approachReadTick=GetTickCount64();
    std::copy_n(barApproach.delta,6,xyz);
    return int(barApproach.mask&3);
}
extern "C" int GX_CALL GtavxrDrivingEngine4(int vehicle,int radio,float rpm,float throttle,int gear,int inAir,float velocityZ) noexcept {
    using namespace native_xr;
    std::lock_guard<std::mutex> lock(motorMutex);
    auto tick=GetTickCount64();
    if(vehicle!=motor.vehicle)motor={};
    motor.vehicle=vehicle;motor.tick=tick;motor.radio=radio!=0;
    motor.inAir=inAir;motor.velocityZ=velocityZ;
    if(motor.radio)motor.lastRadio=tick;
    motor.rpm=rpm;motor.throttle=throttle;motor.gear=unsigned(std::clamp(gear,0,20));
    // Bit 1 requests the radio-safe RPM path even with the station off.
    return (senseGearRequested.load(std::memory_order_relaxed) ? 1 : 0) |
           ((gx_storm::current(tick)&gx_storm::MuteThunder) ? 2 : 0);
}
extern "C" int GX_CALL GtavxrDrivingEngine2(int vehicle,int radio,float rpm,float throttle,int gear) noexcept {
    return GtavxrDrivingEngine4(vehicle,radio,rpm,throttle,gear,-1,0);
}
extern "C" int GX_CALL GtavxrDrivingEngine3(int vehicle,int radio,float rpm,float throttle,int gear,int /*brake*/) noexcept {
    return GtavxrDrivingEngine2(vehicle,radio,rpm,throttle,gear);
}
extern "C" void GX_CALL GtavxrDrivingEngine1(int vehicle,int radio,float rpm,float throttle) noexcept {
    GtavxrDrivingEngine2(vehicle,radio,rpm,throttle,0);
}
extern "C" void GX_CALL GtavxrPictureContext1(const char* context) noexcept {
    std::lock_guard<std::mutex> lock(native_xr::carPictureMutex);
    auto& sample=native_xr::pictureContext;
    strncpy_s(sample.text,context ? context : "player=unavailable",_TRUNCATE);
    sample.tick=GetTickCount64();
}
extern "C" void GX_CALL GtavxrCarPictureSample1(int car,int driveBy,float left,float right) noexcept {
    std::lock_guard<std::mutex> lock(native_xr::carPictureMutex);
    native_xr::carPictureSample={car,driveBy,left,right,GetTickCount64()};
}
extern "C" int GX_CALL GtavxrPsvr2DriverFireAim1(int vehicle,float* ray) noexcept {
    return native_xr::drivebyTarget.claimFire(vehicle,ray,GetTickCount64());
}
extern "C" void GX_CALL GtavxrScopeBarrel1(float x,float y,float z) noexcept {
    gx_scope_scene::scene.sample(0,x,y,z,GetTickCount64());
}
extern "C" void GX_CALL GtavxrScopeBarrel2(unsigned weapon,float x,float y,float z) noexcept {
    gx_scope_scene::scene.sample(weapon,x,y,z,GetTickCount64());
}
extern "C" int GX_CALL GtavxrPassengerFire1(int ped,float* ray) noexcept {
    using namespace native_xr;
    const auto now=GetTickCount64();
    passengerRequest.store(ped>0 ? (now<<32)|uint32_t(ped) : 0);
    if(ped<=0 || !drivebyTarget.claimFire(-ped,ray,now))return 0;
    return int(fireInput(now)&6u);
}
extern "C" int GX_CALL GtavxrPsvr2BikeFireAim1(int vehicle,float* ray) noexcept {
    return native_xr::drivebyTarget.claimFire(vehicle,ray,GetTickCount64());
}
extern "C" int GX_CALL GtavxrPsvr2DrivebyAim1(int vehicle,float* ray) noexcept {
    return native_xr::drivebyTarget.read(vehicle,ray,GetTickCount64());
}
extern "C" float GX_CALL GtavxrDriverBrake1(int vehicle) noexcept {
    return native_xr::driverBrake.read(vehicle,GetTickCount64());
}
extern "C" float GX_CALL GtavxrPsvr2BikeDriveStick1(int vehicle) noexcept {
    return native_xr::drivebyTarget.readStick(vehicle,GetTickCount64());
}
// The car driver checks GTA's phone-created and script-stowing flags before
// inserting CTaskMobilePhone. Keep these observations independent of the ped task.
extern "C" int GX_CALL GtavxrBikeHandsetState1(int vehicle) noexcept {
    using namespace native_xr;
    if(!vehicle)return 0;
    const bool host=recentPhoneReport(bikeHostHandset.load(),vehicle,GetTickCount());
    static const auto base=[]()->const unsigned char*{
        if(!gx_support105::locate())return nullptr;
        const auto p=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));
        const unsigned char closed[]={0xc6,0x05,0x7c,0xb7,0xab,0x02,0x00};
        const unsigned char stow[]={0x0f,0x95,0x05,0x65,0xbc,0xf5,0x01};
        return !std::memcmp(p+0x40b173,closed,sizeof(closed)) &&
               !std::memcmp(p+0xf6db79,stow,sizeof(stow)) ? p : nullptr;
    }();
    if(!base)return -1;
    return (host ? 1 : 0) | (base[0x2ec68f6] ? 2 : 0) | (base[0x2ec97e5] ? 4 : 0);
}
extern "C" void GX_CALL GtavxrBikePhone1(int vehicle) noexcept {
    native_xr::reportBikePhone(vehicle,GetTickCount());
}
extern "C" float GX_CALL GtavxrPhoneDriveStick1(int* hostPhone) noexcept {
    return hostPhone ? native_xr::drivebyTarget.readPhoneStick(*hostPhone,GetTickCount64()) : 2.f;
}
extern "C" void GX_CALL GtavxrPsvr2WeaponFeedback1(int family,int mask,int driver) noexcept {
    native_xr::weaponFeedback(family,mask,driver!=0,GetTickCount64());
}
extern "C" void GX_CALL GtavxrPsvr2WeaponFeedback2(int family,int mask,int driver,int kind) noexcept {
    native_xr::weaponFeedback(family,mask,driver!=0,GetTickCount64(),unsigned(kind));
}
extern "C" int GX_CALL GtavxrPsvr2WeaponFeedback3(int family,int mask,int driver,int kind,int gunMask) noexcept {
    native_xr::weaponFeedback(family,mask,driver!=0,GetTickCount64(),unsigned(kind),unsigned(gunMask));
    return native_xr::senseGunRequested.load(std::memory_order_relaxed) ? 1 : 0;
}
extern "C" int GX_CALL GtavxrPsvr2FireInput1() noexcept {
    return native_xr::fireInput(GetTickCount64());
}
extern "C" int GX_CALL GtavxrCarControl1(int car,float* values,int direct,float travelDegrees) noexcept {
    return int(native_xr::readCarCommand(car,values,direct!=0,GetTickCount64(),travelDegrees));
}
extern "C" int GX_CALL GtavxrCarControl2(int car,float* values,int direct,float travel,int mask,uint64_t tick,const float* palms) noexcept {
    return native_xr::carPalmCommand(car,values,direct!=0,travel,mask,tick,palms,GetTickCount64());
}
extern "C" int GX_CALL GtavxrCarWheel1(int vehicle,int engine,int measured,const float* geometry) noexcept {
    using namespace native_xr;
    std::lock_guard<std::mutex> lock(carMutex);
    if(carReport.vehicle!=vehicle){carReport.travelDegrees=90;carReport.palms={};}
    carReport.vehicle=vehicle;carReport.engine=engine!=0;carReport.tick=GetTickCount64();
    carReport.measured=geometry && measured && std::all_of(geometry,geometry+6,[](float v){return std::isfinite(v);});
    if(carReport.measured)std::copy_n(geometry,6,carReport.geometry);
    carDriverTick=vehicle ? carReport.tick : 0;
    return vehicle && measuredWheelVehicle.load()==vehicle;
}
extern "C" void GX_CALL GtavxrBikeEngine1(int running) noexcept {
    native_xr::engineRunningTick.store(running ? GetTickCount64() : 0);
}
// Lease the two rendered wrist overrides only while the script owns a fitted rider mesh.
extern "C" int GX_CALL GtavxrBikeSkinHands1(int vehicle,int enable,float* positions) noexcept {
    using namespace native_xr;
    std::lock_guard<std::mutex> lock(skinHandMutex);
    if(!enable){if(skinVehicle.load()==vehicle)skinVehicle=0;return 0;}
    const auto r=current_bike_report();
    const auto now=GetTickCount64();
    if(!positions || !vehicle || r.vehicle!=vehicle || now-r.tick>150 || !bodyAuto.load() || !seatSeated.load())return -1;
    if(skinVehicle.load()!=vehicle || now-skinLease>110)skinHandMask=0;
    skinVehicle=vehicle;skinLease=now;
    if(now-skinHandTick>110)return 0;
    std::copy_n(skinHands,32,positions);return int(skinHandMask);
}
static int reportBikeFace(int vehicle,uint32_t model,int eyes,float x,float y,float z,bool world,double pivotZ,double shoulderZ) noexcept {
    std::lock_guard<std::mutex> lock(native_xr::bikeReportMutex);
    auto& r=native_xr::bikeReport;
    if (!vehicle || native_xr::requestBikeFace.load()!=vehicle || vehicle!=r.vehicle || model!=r.model ||
        GetTickCount64()-r.tick>150 || (world ? !std::isfinite(shoulderZ) : !(r.arms[3]>0 && r.arms[7]>0))) return 0;
    const auto& s=r.arms;
    const auto& b=r.points;
    const double span=std::hypot(b[0]-b[3],b[1]-b[4],b[2]-b[5]);
    if (!(span>.20 && span<1.8)) return 0;
    r.face=gx_bike_settings::fromBones(x-.5*(b[0]+b[3]),y-.5*(b[1]+b[4]),z-.5*(b[2]+b[5]),
        x-.5*(s[0]+s[4]),y-.5*(s[1]+s[5]),z-.5*(s[2]+s[6]),std::hypot(s[0]-s[4],s[1]-s[5],s[2]-s[6]),eyes!=0,0,0,0);
    const double shoulderSpan=std::hypot(s[0]-s[4],s[1]-s[5],s[2]-s[6]);
    r.worldEyeZ=pivotZ+(eyes ? 0. : .18*shoulderSpan);
    r.worldShoulderZ=shoulderZ;
    r.worldSample=world;
    r.worldLandmarks=world && std::isfinite(shoulderZ) && r.worldEyeZ-shoulderZ>.055 && r.worldEyeZ-shoulderZ<.5;
    r.faceTick=GetTickCount64();
    r.facialEyes=eyes!=0;
    return 0;
}
extern "C" int GX_CALL GtavxrPsvr2SetBikeFace1(int v,uint32_t m,int e,float x,float y,float z) noexcept {
    return reportBikeFace(v,m,e,x,y,z,false,0,0);
}
extern "C" int GX_CALL GtavxrPsvr2SetBikeFace2(int v,uint32_t m,int e,float x,float y,float z,float pivotZ,
        float shoulderZ,float,float,float) noexcept {
    return reportBikeFace(v,m,e,x,y,z,true,pivotZ,shoulderZ);
}
extern "C" int GX_CALL GtavxrPsvr2RefitBike1(uint32_t model) noexcept {
    std::lock_guard<std::mutex> lock(native_xr::bikeReportMutex);
    const auto& report=native_xr::bikeReport;
    if (!model || report.model!=model || !report.vehicle) return 0;
    ++native_xr::bodyRevision;
    native_xr::refitBike=report.vehicle;
    return 1;
}
extern "C" int GX_CALL GtavxrPsvr2FitGripCenter1(uint32_t model,int enable) noexcept {
    std::lock_guard<std::mutex> lock(native_xr::bikeReportMutex);
    const auto& report=native_xr::bikeReport;
    if (!model || model!=report.model || !report.vehicle) return 0;
    native_xr::fitGripVehicle=enable ? report.vehicle : 0;
    return 1;
}
extern "C" int GX_CALL GtavxrPsvr2SetBikeGrips2(int vehicle,uint32_t model,const float* points) noexcept {
    return GtavxrPsvr2SetBikeGrips3(vehicle,model,points,nullptr);
}
extern "C" int GX_CALL GtavxrPsvr2SetBikeGrips1(int vehicle,const float* points) noexcept {
    return GtavxrPsvr2SetBikeGrips2(points ? vehicle : 0,0,points);
}
extern "C" uint32_t GX_CALL GtavxrPsvr2BikeModel1() noexcept {
    // Trainer editing may pause simulation. The script clears identity on dismount
    // and shutdown; only live steering needs the 150 ms marker expiry.
    const auto r=native_xr::current_bike_report();
    return r.vehicle ? r.model : 0;
}
extern "C" int GX_CALL GtavxrPsvr2SetBikeContact1(int vehicle,int valid,const float* errors) noexcept {
    std::lock_guard<std::mutex> lock(native_xr::bikeReportMutex);
    auto& report=native_xr::bikeReport;
    if (vehicle && report.vehicle==vehicle && errors) {
        report.contactTick=GetTickCount64();
        report.contactMask=unsigned(valid)&3;
        std::copy_n(errors,report.palmError.size(),report.palmError.begin());
    }
    return 0;
}
// build167 item 4: the head inside a wall, 0 = clear .. 1 = black world (sent every frame while dark)
extern "C" int GX_CALL GtavxrSetViewFade1(void*h,float alpha) noexcept {
    return guarded(h,[&](Bridge&b){b.xr.set_view_fade(alpha);});
}
extern "C" int GX_CALL GTAVXR_SetUiVisibility(void*h,const GxUiVisibility*state) noexcept {
    return guarded(h,[&](Bridge&b){native_xr::demand(state,"UI_VISIBILITY_POINTER");b.xr.set_ui_visibility(*state);});
}
extern "C" int GX_CALL GTAVXR_CaptureWrist(void*h,const GxWristCapture*state,void*source) noexcept {
    return guarded(h,[&](Bridge&b){native_xr::demand(state,"WRIST_POINTER");b.xr.capture_wrist(*state,static_cast<ID3D11Texture2D*>(source));});
}
extern "C" int GX_CALL GTAVXR_CaptureWeaponHud(void*h,const GxWristCapture*state,void*source) noexcept {
    return guarded(h,[&](Bridge&b){native_xr::demand(state,"WEAPON_HUD_POINTER");b.xr.capture_weapon_hud(*state,static_cast<ID3D11Texture2D*>(source));});
}
extern "C" int GX_CALL GTAVXR_CaptureNativeUi(void*h,const GxUiCapture*state,void*source) noexcept {
    int delivery=GX_UI_CAPTURE_REJECTED;
    const int result=guarded(h,[&](Bridge&b){native_xr::demand(state,"UI_POINTER");
        delivery=b.xr.capture_native_ui(*state,static_cast<ID3D11Texture2D*>(source))?GX_UI_CAPTURE_OK:GX_UI_CAPTURE_REJECTED;});
    return result?result:delivery;
}
extern "C" int GX_CALL GTAVXR_LocateHands(void*h,const GxFrame*f,const double*camera,GxHandTargets*out) noexcept {
    return guarded(h,[&](Bridge&b){native_xr::demand(f&&out,"HANDS_POINTER");b.xr.locate_hands(*f,camera,*out);});
}
extern "C" int GX_CALL GTAVXR_LocateAim(void*h,const GxFrame*f,const double*camera,GxHandTargets*out) noexcept {
    return guarded(h,[&](Bridge&b){native_xr::demand(f&&out,"AIM_POINTER");b.xr.locate_aim(*f,camera,*out);});
}

// build133: one-shot runtime per-eye size for the engine's scene size, before any XR session exists.
extern "C" int GX_CALL GtavxrQueryEyeSize1(const wchar_t*loader,const GxEyeSizeRequest*r,GxEyeSizeResult*out) noexcept {
    if(!r||!out||r->size!=sizeof(GxEyeSizeRequest)||r->version!=1||out->size!=sizeof(GxEyeSizeResult)||out->version!=1)return GX_EYE_ABI;
    try{
        if(!loader||!*loader){out->status=GX_EYE_LOADER;return GX_EYE_LOADER;}
        const bool retain=native_xr::steamvr_bootstrap_requested()&&!preopened.instance;
        // Allocate the path before taking ownership of any runtime handle.
        std::wstring path=retain?loader:L"";
        OpenXrApi api;
        if(!api.Load(loader)){api.Unload();out->status=GX_EYE_LOADER;return GX_EYE_LOADER;}
        XrInstance instance=XR_NULL_HANDLE;XrSystemId system=XR_NULL_SYSTEM_ID;
        const uint32_t status=native_xr::query_eye_size(api,*r,*out,retain?&instance:nullptr,retain?&system:nullptr);
        if(instance){
            preopened.loader.swap(path);preopened.api=api;
            preopened.instance=instance;preopened.system=system;
        }else api.Unload();
        return int(status);
    }catch(...){out->status=GX_EYE_EXCEPTION;return GX_EYE_EXCEPTION;}
}

extern "C" int GX_CALL GtavxrEnableScopeSource1(void*h,uint32_t enabled) noexcept {
 if(enabled>1)return 1;
 return guarded(h,[&](Bridge&b){b.xr.scopeSourceCaptureEnabled=enabled!=0;b.xr.scopeSources.invalidate();});
}
extern "C" int GX_CALL GtavxrCaptureScopeSource1(void*h,const GxScopeSourceCapture*r,void*source) noexcept {
 if(!r||!source)return 1;bool accepted=false;
 const int status=guarded(h,[&](Bridge&b){accepted=b.xr.capture_scope_source(*r,static_cast<ID3D11Texture2D*>(source));});
 return status?status:(accepted?0:1);
}

extern "C" int GX_CALL GtavxrSetScopeOptic1(void*h,const GxScopeOptic*r) noexcept {
 if(!r)return 1;bool accepted=false;
 const int status=guarded(h,[&](Bridge&b){accepted=b.xr.set_scope_optic(*r);});
 return status?status:(accepted?0:1);
}

extern "C" int GX_CALL GtavxrReadScopeViewing1(void*h,GxScopeViewing*out) noexcept {
 if(!out||out->size!=sizeof(*out)||out->version!=1)return 1;
 return guarded(h,[&](Bridge&b){b.xr.read_scope_viewing(*out);});
}

extern "C" int GX_CALL GtavxrCaptureScopeReticle1(void*h,const GxScopeReticleCapture*r,void*source) noexcept {
 if(!r||!source)return 1;bool accepted=false;
 const int result=guarded(h,[&](Bridge&b){accepted=b.xr.capture_scope_reticle(*r,static_cast<ID3D11Texture2D*>(source));});
 return result?result:(accepted?0:1);
}
extern "C" int GX_CALL GtavxrBindScopeReticle1(void*h,const GxScopeReticleBinding*r) noexcept {
 if(!r)return 1;bool accepted=false;
 const int result=guarded(h,[&](Bridge&b){accepted=b.xr.bind_scope_reticle(*r);});
 return result?result:(accepted?0:1);
}

// 167-neural B2 (eye_chain.h ABI): the per-eye NR/SR chain. Configure: 0 = NR/SR ready, 1 = runs as the bilinear blit
// (reason in the log and the status), -1 = error (the EXE faults). Guides/params/status: 0 ok, 1 = no chain, -1 = error.
extern "C" int GX_CALL GtavxrConfigureEyeChain1(void*h,const GxEyeChainConfig*k) noexcept {
    int state=-1;
    const int r=guarded(h,[&](Bridge&b){native_xr::demand(k&&k->size==sizeof(*k)&&k->version==1,"EYE_CHAIN_ABI");state=b.xr.configure_eye_chain(*k);});
    return r?-1:state;
}
extern "C" int GX_CALL GtavxrCaptureEyeGuides1(void*h,const GxEyeGuides*g,void*depth) noexcept {
    bool active=false;
    const int r=guarded(h,[&](Bridge&b){active=b.xr.eye_chain_guides(g,static_cast<ID3D11Resource*>(depth));});
    return r?-1:(active?0:1);
}
extern "C" int GX_CALL GtavxrSetNeuralParams1(void*h,uint32_t enabled,uint32_t intensity,uint32_t compare) noexcept {
    bool active=false;
    const int r=guarded(h,[&](Bridge&b){active=b.xr.set_neural_params(enabled,intensity,compare);});
    return r?-1:(active?0:1);
}
extern "C" int GX_CALL GtavxrReadEyeChainStatus1(void*h,GxEyeChainStatus*out) noexcept {
    if(!out)return -1;
    const int r=guarded(h,[&](Bridge&b){b.xr.eyeChain.status(*out);},true);
    return r?-1:0;
}

// Optional native flat scope presentation. Ordinary ABI/order/conflict rejection
// returns a refusal without throwing through guarded() and faulting the session.
// build143 P2: engine feature probe. bit0 = cross-thread calls serialize (guarded) instead of being refused, so the
// update thread may read input/rumble/scope viewing without the engine D3D context while the render thread captures.
extern "C" int GX_CALL GtavxrBridgeFeatures1(uint32_t*mask) noexcept {if(!mask)return 1;*mask=1u;return 0;}
// Optional stereo theatre for cutscenes (theatre_api.h). GX_THEATRE_ARMED: the views are the filming pair and
// this frame presents them on the room-fixed screen. GX_THEATRE_REFUSED: nothing changed, the caller composes
// this frame with its ordinary camera. A refusal or a presentation failure never faults the session.
extern "C" int GX_CALL GtavxrComposeTheatre1(void*h,const GxFrame*f,const double*camera,const GxTheatre*r,GxViews*out) noexcept {
    if(!f||!camera||!r||!out)return 1;
    int state=GX_THEATRE_REFUSED;
    const int result=guarded(h,[&](Bridge&b){state=b.xr.compose_theatre(*f,camera,*r,*out);});
    return result?result:state;
}
extern "C" int GX_CALL GtavxrSetScopePanel1(void*h,const GxScopePanel*p) noexcept {
    bool accepted=false;
    const int result=guarded(h,[&](Bridge&b){accepted=b.xr.set_scope_panel(p);});
    return result?result:(accepted?0:1);
}

extern "C" int GX_CALL GtavxrReadFootWristTargets1(float* sample) noexcept {
    return sample ? native_xr::footWristTargets.read(sample,GetTickCount64()) : 0;
}
extern "C" int GX_CALL GtavxrReadPedHands1(float* sample) noexcept {
    return sample ? native_xr::pedContact.read(sample,GetTickCount64()) : 0;
}
extern "C" void GX_CALL GtavxrSetPedHands1(int mask,const float* delta) noexcept {
    if(delta)native_xr::pedContact.write(mask,delta,GetTickCount64());
}

extern "C" int GX_CALL GtavxrStoryView1(float* sample) noexcept {
    return storyView.poll(sample);
}
extern "C" int GX_CALL GtavxrStoryCabinet1(int mode,float x,float y,float* sample) noexcept {
    return native_xr::cabinet.publish(mode,x,y,sample,GetTickCount64());
}
extern "C" int GX_CALL GtavxrStoryScene1(int mode,float x,float y,float* sample) noexcept {
    return native_xr::cabinet.publishScene(mode,x,y,sample,GetTickCount64());
}
extern "C" int GX_CALL GtavxrStoryOrigin1(int mode,float* sample) noexcept {
    return storyOrigin.poll(mode,sample,GetTickCount64());
}
extern "C" int GX_CALL GtavxrMissionLens1(const float* lens) noexcept {
    return filmLens.publish(lens,GetTickCount64()) ? 1 : 0;
}
extern "C" int GX_CALL GtavxrMissionCamera1(int view,float* axes) noexcept {
    return native_xr::missionCamera.poll(view,axes,GetTickCount64());
}
extern "C" unsigned GX_CALL GtavxrCharacterWheelAxes1(int opened) noexcept {
    if(opened<0){native_xr::characterWheelOpened=0;return 0;}
    auto sample=native_xr::characterWheelSample.load();
    auto now=GetTickCount64();
    if(!sample || now-(sample>>17)>100)return 0;
    if(opened)native_xr::characterWheelOpened=now;
    return unsigned(sample&0x1ffffu);
}
extern "C" void GX_CALL GtavxrScopedCameraFov1(float degrees) noexcept {
    if(std::isfinite(degrees) && degrees>=.1f && degrees<179.f)
        native_xr::scopeFovSample.store((GetTickCount64()<<16)|uint64_t(std::lround(degrees*100.f)));
}
// Read the active manual magazine/bolt machine, including its weapon-instance token.
extern "C" unsigned GX_CALL GtavxrManualChamberState1(uint64_t* token) noexcept {
    static const auto machine=[]()->const void*{
        if(!gx_support105::locate())return nullptr;
        auto image=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));
        const unsigned char site[]={0x48,0x8d,0x0d,0x18,0x82,0x6f,0x02,0xe8,0x73,0xe4,0x0c,0x00};
        return !std::memcmp(image+0x124831,site,sizeof(site)) ? image+0x281ca50 : nullptr;
    }();
    struct { unsigned mag,slide; unsigned char chambered,started; unsigned char pad[6];uint64_t weapon; } s{};
    SIZE_T copied=0;
    if(!token || !machine || !ReadProcessMemory(GetCurrentProcess(),machine,&s,sizeof(s),&copied) ||
       copied!=sizeof(s) || !s.started || !s.weapon || s.mag>5 || s.slide>2)return 0;
    *token=s.weapon;
    return 1u | (s.slide<<1) | (s.chambered?8u:0u) | (s.mag==0?16u:0u) | (s.mag<<5);
}
extern "C" unsigned GX_CALL GtavxrMgReloadPose1(unsigned hash,uint64_t* token,float* cover,float* bolt) noexcept {
    return gx_mg105::pose(hash,token,cover,bolt);
}
extern "C" void GX_CALL GtavxrReloadClick1() noexcept {
    native_xr::reloadClick=GetTickCount64();
}
extern "C" unsigned GX_CALL GtavxrReadMeleeAudio1() noexcept {
    return native_xr::meleeAudio.read(GetTickCount64()) | native_xr::meleeMotionQuery.exchange(0);
}
extern "C" int GX_CALL GtavxrWeaponSupportHand1() noexcept {
    const auto now=GetTickCount64();
    native_xr::weaponFitWanted.store(now,std::memory_order_relaxed);
    const auto sample=native_xr::weaponFitHand.load();
    return sample && now-(sample>>2)<85 ? int(sample&3)-1 : -1;
}
// The 1.0.5 compact WRAP solver reads this gun-local frame under its gameplay lock.
extern "C" int GX_CALL GtavxrCompactWrap1(unsigned kind, uintptr_t object, int side,
                                          float x,float y,float z) noexcept {
    if((kind!=1 && kind!=2) || !object || side!=0 ||
       !(std::abs(x)<.30f && std::abs(y)<.15f && std::abs(z)<.20f))return 0;
    static const auto image=[]()->unsigned char*{
        if(!gx_support105::locate())return nullptr;
        auto base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
        const unsigned char lock[]={0xf0,0x44,0x0f,0xb1,0x2d,0xdb,0xca,0xa4,0x02};
        const unsigned char holds[]={0x4c,0x8d,0x05,0x43,0xd3,0xa6,0x02};
        return !std::memcmp(base+0x751d8,lock,sizeof(lock)) &&
               !std::memcmp(base+0x751f6,holds,sizeof(holds)) ? base : nullptr;
    }();
    if(!image)return 0;
    auto gate=reinterpret_cast<volatile LONG*>(image+0x2ac1cbc);
    if(InterlockedCompareExchange(gate,1,0)!=0)return 0;
    auto hold=image+0x2ae2540; // slot zero, left support
    uintptr_t owner=0;
    std::memcpy(&owner,hold,sizeof(owner));
    const bool matches=owner==object && hold[8]==1;
    if(matches){
        // Captured skeleton calibration: palm to middle knuckle = -row1,
        // little to index knuckle = -row2. The left fingers curl toward -Y.
        const double hand[12]={0,-1,0,-1,0,0,0,0,-1,x,y,z};
        // Under the fore-end, knuckles face across the receiver and fingers curl upward.
        constexpr double c=.8660254037844386;
        const double under[12]={0,0,1,-.5,c,0,-c,-.5,0,x,y,z};
        std::memcpy(hold+24,kind==2 ? under : hand,sizeof(hand));
        hold[10]=0x3d; // Only this acquired frame owns its final support point.
    }
    InterlockedExchange(gate,0);
    return matches;
}
extern "C" int GX_CALL GtavxrPistolWrap1(unsigned weapon, uintptr_t object, int side,
                                        float x,float y,float z) noexcept {
    return weapon==0x1b06d571 ? GtavxrCompactWrap1(1,object,side,x,y,z) : 0;
}
extern "C" unsigned GX_CALL GtavxrShotgunLight1(unsigned weapon) noexcept {
    const auto now=GetTickCount64();
    native_xr::shotgunLightContext=weapon ? (uint64_t(weapon)<<32)|uint32_t(now) : 0;
    const auto request=native_xr::shotgunLightRequest.exchange(0);
    const auto held=native_xr::shotgunSupport.load();
    const unsigned binding=weapon && uint32_t(held>>32)==weapon && uint32_t(now)-(uint32_t(held)&~7u)<90 ? unsigned(held)&6u : 0u;
    const bool edge=weapon && uint32_t(request>>32)==weapon && uint32_t(now)-(uint32_t(request)&~1u)<=180;
    return binding|(edge ? ((request&1) ? 1u : 8u) : 0u);
}
extern "C" void GX_CALL GtavxrHeldMelee1(unsigned hand,unsigned family) noexcept {
    native_xr::heldMeleeSample=hand<2 && family>0 && family<=3 ? (GetTickCount64()<<3)|(hand<<2)|family : 0;
}
extern "C" void GX_CALL GtavxrMeleeSwingHaptic1(unsigned hand,unsigned fistOnly) noexcept {
    if(hand<2)native_xr::meleeSwingRequest[hand]=(GetTickCount64()<<1)|(fistOnly!=0);
}
extern "C" void GX_CALL GtavxrPedDamageImpact1(unsigned hand) noexcept {
    if(hand<2)native_xr::pedDamageImpact[hand]=GetTickCount64();
}
extern "C" void GX_CALL GtavxrPalmImpact1(unsigned hand) noexcept {
    if(hand<2)native_xr::palmImpact[hand]=GetTickCount64();
}

extern "C" int GX_CALL GtavxrFootSqueeze1(float* out) noexcept {
    return out ? native_xr::pedContact.squeeze(out,GetTickCount64()) : 0;
}

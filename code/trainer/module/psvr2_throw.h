#pragma once
// PSVR2 build: Grenade Throw Mode (gamepad style). With a throwable equipped on foot, the bridge hides that hand's
// trigger from the VR runtime (throw_aim.h), so the hand-speed throw never fires. Holding the trigger shows the arc (drawn
// by the companion script) from the controller's aim ray and a reticle where it first lands; releasing throws with that
// exact launch velocity.
// Other weapons, vehicles and an open menu or pause menu keep the original controls.
#include "../../shared/bike_settings.h"
#include "../../shared/throw_arc.h"
#include "trainer_world.h"
#include "menu_transport.h"
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>

namespace menyoo_vr {
class Psvr2Throw {
    struct Setting { const wchar_t* key; int minimum, maximum, initial, step; };
    static constexpr Setting enabledSetting{L"Enabled",0,1,0,1};
    static constexpr Setting speedSetting{L"SpeedMs",8,35,18,1};
    static constexpr Setting liftSetting{L"LiftDeg",0,30,10,1};
    static constexpr Setting arcSetting{L"ShowArc",0,1,1,1};
    static std::wstring file() {
        const auto dir=gx_bike_settings::directory();
        return dir.empty() ? dir : dir+L"\\throw.ini";
    }
    static int read(const Setting& s) {
        const auto path=file();
        return path.empty() ? s.initial : int(GetPrivateProfileIntW(L"Throw",s.key,s.initial,path.c_str()));
    }
    static int clamp(const Setting& s,int v) { return v<s.minimum ? s.minimum : v>s.maximum ? s.maximum : v; }
    static bool write(const Setting& s,int v) {
        const auto dir=gx_bike_settings::directory();
        if (dir.empty() || (!CreateDirectoryW(dir.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS)) return false;
        return WritePrivateProfileStringW(L"Throw",s.key,std::to_wstring(v).c_str(),file().c_str())!=0;
    }
    static const uint32_t GROUP_THROWABLE=0x5C4C5883u;
    // Projectile model per throwable, used when the held prop is unavailable.
    static uint32_t projectileModel(uint32_t weapon) {
        switch (weapon) {
        case 0x93E220BDu: return 0x1152354Bu; // grenade        w_ex_grenadefrag
        case 0x2C3731D9u: return 0xBDD3A2FFu; // sticky bomb    w_ex_pe
        case 0xFDBC8A50u: case 0xA0973D5Eu: return 0x5EDD1FDAu; // smoke / BZ gas  w_ex_grenadesmoke
        case 0x24B17070u: return 0xCB82F7CDu; // molotov        w_ex_molotov
        case 0xAB564B93u: return 0x6FD84B0Au; // proximity mine w_ex_apmine
        case 0xBA45E8B8u: return 0xF5A94D45u; // pipe bomb      w_ex_pipebomb
        case 0x497FACC3u: return 0xA2C44E80u; // flare          w_am_flare
        case 0x0787F0BBu: return 0x4D5603F0u; // snowball       w_ex_snowball
        case 0x23C9F95Cu: return 0xE91D62D5u; // ball           w_am_baseball
        default: return 0;
        }
    }
    using ThrowAim=int (__cdecl*)(int,float*,float*);
    using ThrowNote=int (__cdecl*)(const char*);
    using ThrowShot=int (__cdecl*)(unsigned);
    using ThrowArcSet=int (__cdecl*)(const float*,int,int);
    ThrowArcSet arcSet_=nullptr;
    bool arcShown_=false;
    ThrowAim bridge_=nullptr;
    ThrowNote note_=nullptr;
    ThrowShot shot_=nullptr;
    // Diagnostics (bridge xr.log "THROW ..."): transitions and a 1 Hz summary while the mode is engaged.
    bool wasReady_=false, wasHeld_=false, arcNoted_=false;
    int lastState_=-2;
    ULONGLONG summaryAt_=0;
    void note(const char* format,...) {
        if (!note_) return;
        char text[240]; va_list args; va_start(args,format); vsprintf_s(text,format,args); va_end(args);
        note_(text);
    }
    int enabled_=-1, speed_=0, lift_=0, showArc_=1;
    int hand_=1;            // hand holding the throwable: 0 left, 1 right
    bool held_=false;       // trigger pressed while this mode owns the hand
    float rays_[12]{};
    unsigned freshRays_=0;
    // Launch velocity is applied to the spawned projectile on this or the next few ticks.
    struct Pending { uint32_t model=0; int prop=0, tries=0; tw::V3 origin{}, velocity{}; } pending_;

    void load() {
        if (enabled_>=0) return;
        enabled_=clamp(enabledSetting,read(enabledSetting));
        speed_=clamp(speedSetting,read(speedSetting));
        lift_=clamp(liftSetting,read(liftSetting));
        showArc_=clamp(arcSetting,read(arcSetting));
    }
    ThrowAim bridge() {
        if (!bridge_) {
            const auto module=GetModuleHandleW(L"gtavxr_native_openxr.dll");
            bridge_=module ? reinterpret_cast<ThrowAim>(GetProcAddress(module,"GtavxrPsvr2ThrowAim1")) : nullptr;
            note_=module ? reinterpret_cast<ThrowNote>(GetProcAddress(module,"GtavxrPsvr2ThrowNote1")) : nullptr;
            shot_=module ? reinterpret_cast<ThrowShot>(GetProcAddress(module,"GtavxrPsvr2ThrowShot1")) : nullptr;
            arcSet_=module ? reinterpret_cast<ThrowArcSet>(GetProcAddress(module,"GtavxrPsvr2ThrowArcSet1")) : nullptr;
        }
        return bridge_;
    }
    static gx_throw_arc::V arc(const tw::V3& v) { return {v.x,v.y,v.z}; }
    static tw::V3 game(const gx_throw_arc::V& v) { return tw::v3(v.x,v.y,v.z); }
    static bool probe(const tw::V3& from,const tw::V3& to,int ignore,tw::V3& hit) {
        const int test=sn::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from,to,-1,ignore,7);
        int any=0,entity=0; tw::V3 normal=tw::v3(0,0,0); hit=to;
        return sn::GET_SHAPE_TEST_RESULT(test,&any,&hit,&normal,&entity)==2 && any;
    }
    // Hand whose controller is nearest the held prop; keeps the last choice without a prop.
    void chooseHand(int ped) {
        const int prop=sn::GET_CURRENT_PED_WEAPON_ENTITY_INDEX(ped,0);
        if (!tw::exists(prop) || (freshRays_&3)!=3) return;
        const tw::V3 p=tw::position(prop);
        const float d0=tw::distance(p,tw::v3(rays_[0],rays_[1],rays_[2])),d1=tw::distance(p,tw::v3(rays_[6],rays_[7],rays_[8]));
        hand_=d0<d1 ? 0 : 1;
    }
    bool launch(int ped,tw::V3& origin,tw::V3& velocity) const {
        const float* r=&rays_[6*hand_];
        const auto dir=gx_throw_arc::lifted({r[3],r[4],r[5]},float(lift_));
        origin=tw::add(tw::v3(r[0],r[1],r[2]),tw::mul(game(dir),.30f)); // ahead of the hand and the held prop
        velocity=game(gx_throw_arc::velocity(dir,float(speed_),arc(sn::GET_ENTITY_VELOCITY(ped))));
        return true;
    }
    // The arc is drawn by the companion script: draw calls made from the Trainer host do not appear in VR.
    // Points every half step along the flight; the last point is the first impact when landed.
    void publishArc(int ped,const tw::V3& origin,const tw::V3& velocity) {
        if (!arcSet_) return;
        const float step=.10f; const int steps=40;
        float points[3*(2*steps+1)]; int count=0;
        auto add=[&](const tw::V3& p){ points[3*count]=p.x; points[3*count+1]=p.y; points[3*count+2]=p.z; ++count; };
        add(origin);
        tw::V3 from=origin,hit;
        bool landed=false;
        int i=1;
        for (;i<=steps && !landed;++i) {
            const tw::V3 to=game(gx_throw_arc::at(arc(origin),arc(velocity),step*i));
            landed=probe(from,to,ped,hit);
            if (landed) { add(tw::add(from,tw::mul(tw::sub(hit,from),.5f))); add(hit); }
            else { add(game(gx_throw_arc::at(arc(origin),arc(velocity),step*(i-.5f)))); add(to); }
            from=to;
        }
        arcSet_(points,count,landed ? 1 : 0);
        arcShown_=true;
        if (!arcNoted_) {
            arcNoted_=true;
            const float* e=&points[3*(count-1)];
            note("arc origin=%.2f,%.2f,%.2f velocity=%.2f,%.2f,%.2f end=%.2f,%.2f,%.2f landed=%d points=%d",
                 origin.x,origin.y,origin.z,velocity.x,velocity.y,velocity.z,e[0],e[1],e[2],landed?1:0,count);
        }
    }
    void clearArc() {
        if (!arcShown_ || !arcSet_) return;
        arcSet_(nullptr,0,0);
        arcShown_=false;
    }
    // The Trainer host has no ammo getter; the companion script takes one round per reported throw and
    // removes the weapon at zero, so an empty throwable is no longer equipped.
    void fire(int ped,uint32_t weapon) {
        const unsigned failures=sn::binding().failures;
        tw::V3 origin,velocity; launch(ped,origin,velocity);
        const int prop=sn::GET_CURRENT_PED_WEAPON_ENTITY_INDEX(ped,0);
        uint32_t model=tw::exists(prop) ? tw::model(prop) : 0;
        if (!model) model=projectileModel(weapon);
        const float speed=tw::length(velocity);
        sn::SHOOT_SINGLE_BULLET_BETWEEN_COORDS(origin,tw::add(origin,tw::mul(tw::normal(velocity),5.f)),0,true,int(weapon),ped,true,false,speed);
        pending_.model=model; pending_.prop=prop; pending_.tries=4; pending_.origin=origin; pending_.velocity=velocity;
        note("shot origin=%.2f,%.2f,%.2f velocity=%.2f,%.2f,%.2f model=%08X prop=%d native_failures=%u",
             origin.x,origin.y,origin.z,velocity.x,velocity.y,velocity.z,model,prop,sn::binding().failures-failures);
        settle();
        const int count=shot_ ? shot_(weapon) : -1;
        note("ammo reported throw_count=%d",count);
    }
    // Give the spawned projectile the previewed velocity, so it follows the drawn arc.
    void settle() {
        if (!pending_.tries) return;
        --pending_.tries;
        std::vector<int> objects; tw::nearby(QueryObjects,pending_.origin,2.5f,objects);
        int best=0; float bestDistance=1e9f;
        for (size_t i=0;i<objects.size();++i) {
            const int e=objects[i];
            if (e==pending_.prop || !tw::exists(e) || (pending_.model && tw::model(e)!=pending_.model)) continue;
            const float d=tw::distance(tw::position(e),pending_.origin);
            if (d<bestDistance) { bestDistance=d; best=e; }
        }
        if (!best) {
            if (!pending_.tries) note("projectile not found near=%u model=%08X",unsigned(objects.size()),pending_.model);
            return;
        }
        sn::SET_ENTITY_VELOCITY(best,pending_.velocity);
        note("projectile entity=%d distance=%.2f velocity set",best,bestDistance);
        pending_.tries=0;
    }
public:
    // Once per UPDATE. menuOpen: the Trainer or VR menu has the controllers.
    void tick(bool menuOpen) {
        load();
        settle();
        const auto aim=bridge();
        if (!aim) return;
        const int ped=tw::ped();
        int weapon=0;
        const bool ready=enabled_ && !menuOpen && tw::exists(ped) && !sn::IS_ENTITY_DEAD(ped,false) &&
            !sn::IS_PED_IN_ANY_VEHICLE(ped,false) && !sn::IS_PAUSE_MENU_ACTIVE() &&
            sn::GET_CURRENT_PED_WEAPON(ped,&weapon,true) &&
            uint32_t(sn::GET_WEAPONTYPE_GROUP(weapon))==GROUP_THROWABLE;
        if (ready && !held_) chooseHand(ped);
        float trigger[2]{};
        const int state=aim(ready ? 1<<hand_ : 0,rays_,trigger);
        freshRays_=state>=0 ? unsigned(state>>2)&3u : 0u;
        const unsigned bit=1u<<hand_;
        const ULONGLONG now=GetTickCount64();
        if (ready!=wasReady_ || (ready && (state!=lastState_ || now>=summaryAt_))) {
            note("tick enabled=%d ready=%d weapon=%08X group=%08X hand=%d state=%d trigger=%.2f,%.2f held=%d native_failures=%u last_failed=%llX",
                 enabled_,ready?1:0,uint32_t(weapon),weapon ? uint32_t(sn::GET_WEAPONTYPE_GROUP(weapon)) : 0u,hand_,state,
                 trigger[0],trigger[1],held_?1:0,sn::binding().failures,(unsigned long long)sn::binding().lastFailed);
            wasReady_=ready; lastState_=state; summaryAt_=now+1000;
        }
        if (!ready || state<0 || !(state&bit)) { held_=false; clearArc(); return; }
        if (trigger[hand_]>=.55f) held_=true;
        if (held_!=wasHeld_) {
            note("held=%d hand=%d trigger=%.2f fresh_rays=%u ray=%.2f,%.2f,%.2f dir=%.2f,%.2f,%.2f",held_?1:0,hand_,trigger[hand_],freshRays_,
                 rays_[6*hand_],rays_[6*hand_+1],rays_[6*hand_+2],rays_[6*hand_+3],rays_[6*hand_+4],rays_[6*hand_+5]);
            wasHeld_=held_; if (held_) arcNoted_=false;
        }
        if (!held_ || !(freshRays_&bit)) { clearArc(); return; }
        if (trigger[hand_]<.2f) { held_=false; clearArc(); fire(ped,uint32_t(weapon)); return; }
        if (!showArc_) { clearArc(); return; }
        tw::V3 origin,velocity; launch(ped,origin,velocity);
        publishArc(ped,origin,velocity);
    }
    bool page(Transport& m) {
        load();
        m.setTitle("Grenade Throw Mode");
        bool ok=true;
        const bool available=bridge()!=nullptr;
        if (m.add("Gamepad Throw",ChoiceRow,enabled_ ? "On" : "Off",-1,0,Psvr2Setting) &&
            (m.event()==Accept || m.event()==Left || m.event()==Right)) {
            if (!available) tw::notify("Gamepad throw requires the matching OpenXR bridge.");
            else if (write(enabledSetting,!enabled_)) enabled_=!enabled_;
            else ok=false;
        }
        m.description("With a grenade or other throwable equipped on foot, hold the trigger to aim the arc and release to throw.");
        char value[16];
        sprintf_s(value,"%d m/s",speed_);
        if (m.add("Throw Strength",NumberRow,value,-1,0,Psvr2Setting) && (m.event()==Left || m.event()==Right)) {
            const int next=clamp(speedSetting,speed_+(m.event()==Right ? 1 : -1));
            if (write(speedSetting,next)) speed_=next; else ok=false;
        }
        sprintf_s(value,"%.0f m",gx_throw_arc::level_range(float(speed_),45.f));
        m.description(("Launch speed. Longest level throw: about "+std::string(value)+".").c_str());
        sprintf_s(value,"%d deg",lift_);
        if (m.add("Arc Lift",NumberRow,value,-1,0,Psvr2Setting) && (m.event()==Left || m.event()==Right)) {
            const int next=clamp(liftSetting,lift_+(m.event()==Right ? 1 : -1));
            if (write(liftSetting,next)) lift_=next; else ok=false;
        }
        m.description("Raises the throw above where the controller points, so a level aim lobs forward.");
        if (m.add("Show Arc",ChoiceRow,showArc_ ? "On" : "Off",-1,0,Psvr2Setting) &&
            (m.event()==Accept || m.event()==Left || m.event()==Right)) {
            if (write(arcSetting,!showArc_)) showArc_=!showArc_; else ok=false;
        }
        m.description("Shows the flight path and landing marker while you hold the trigger.");
        return ok;
    }
};
}

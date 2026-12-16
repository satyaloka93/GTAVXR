#pragma once
// PSVR2 build: muzzle-loaded rocket reload (RPG, Homing Launcher, Firework Launcher) in the 1.0.5 runtime.
// The runtime judges a held rocket against its tube every frame (gx_reload_geometry::seat): a small wrist turn swings
// the measured point off the port, the round falls back to "held", and deep in the tube it can never re-enter (entry
// needs the mouth), so it passes through. Round 7 wrapped one of the two gates (0x7ff1e -> 0x1e6544); live play uses the
// other (0x1c500c -> 0x115248, tube frame from the weapon), so it never ran. This version hooks seat() itself at both of
// its call sites (0x1153ec in the live gate, 0x1ec1de in tube()) and, for rocket ports only, makes the rocket snap in:
//   capture: within 60 degrees of the tube, at the mouth (depth -0.3 .. 0.6 of the stroke), within port + 6 cm sideways;
//   then:    pushing 15% of the stroke further (or reaching 60% deep) seats it at once; it stays on the port while held
//            unless pulled clearly back out (depth < -0.35) or moved far to the side (port + 15 cm).
// Rocket ports are recognised by their radius, read from the runtime's port table (RPG 0.0447, Homing/Firework 0.0288);
// no other weapon uses those values. Everything else (Musket, Grenade Launcher, ...) gets the stock result.
// Verified against GTAVXR_SourceBaseline.exe (timestamp 0x6afd6b18): seat 0x1e59a8, port table 0x1fc4980.
#include <windows.h>
#include <cmath>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace gx_rocket105 {
struct Gate { double distance,lateral,axis,front,depth; bool at,on; };
static_assert(offsetof(Gate,depth)==0x20 && offsetof(Gate,at)==0x28 && offsetof(Gate,on)==0x29,"runtime Gate layout");
// seat(V item, V axis, const Frame& frame, V centre, double travel, double dir, double radius): vectors by reference,
// Gate returned through the hidden first pointer.
using Seat=Gate* (__fastcall*)(Gate*,const void*,const void*,const void*,const void*,double,double,double);
inline Seat original=nullptr;
inline double rocketRadius[3]{};      // RPG, Homing, Firework (exact table values)
inline uint32_t rocketHash[3]{0xB1CA77B1u,0x63AB0442u,0x7F7497E5u};

// Diagnostics, drained into xr.log ("ROCKET ...") by the session.
inline std::mutex noteMutex;
inline std::vector<std::string> notes;
inline void note(const char* format,...){
    char text[240];va_list args;va_start(args,format);vsprintf_s(text,format,args);va_end(args);
    std::lock_guard<std::mutex> lock(noteMutex);
    if(notes.size()<64)notes.emplace_back(text);
}
inline std::vector<std::string> drain(){
    std::vector<std::string> out;
    std::lock_guard<std::mutex> lock(noteMutex);out.swap(notes);return out;
}

inline int rocketPort(double radius){
    for(int i=0;i<3;++i)if(rocketRadius[i]>.001 && radius==rocketRadius[i])return i;
    return -1;
}

struct Snap { bool captured=false,seated=false; double start=0; uint64_t tick=0,noteAt=0; int port=-1; };
inline Snap snap; // game update thread only

constexpr double ENTRY_AXIS=.5;        // 60 degrees
constexpr double ENTRY_NEAR=-.3,ENTRY_FAR=.6;
constexpr double ENTRY_SIDE=.06;       // beyond the port radius
constexpr double PUSH=.15,DEEP=.6;     // of the stroke
constexpr double PULLED=-.35,AWAY=.15;

// Pure rule, shared by the hook and the tests: adjusts g for a rocket port.
inline void apply(Gate& g,double radius,int port,uint64_t now){
    if(snap.captured && (now-snap.tick>150 || port!=snap.port)){
        note("release reason=%s port=%d",now-snap.tick>150 ? "idle" : "weapon",snap.port);
        snap=Snap{};
    }
    snap.tick=now;
    if(!std::isfinite(g.depth) || !std::isfinite(g.lateral))return;
    if(!snap.captured){
        const bool entry=g.depth>=ENTRY_NEAR && g.depth<=ENTRY_FAR && g.lateral<=radius+ENTRY_SIDE && g.axis>=ENTRY_AXIS;
        if(entry){
            snap.captured=true;snap.seated=false;snap.port=port;
            snap.start=g.depth<0 ? 0 : (g.depth>.35 ? .35 : g.depth);
            note("capture port=%d depth=%.2f lateral=%.3f axis=%.2f stock_at=%d stock_on=%d",port,g.depth,g.lateral,g.axis,g.at?1:0,g.on?1:0);
            g.at=true;g.on=true;g.depth=snap.start;
        }else if(now>=snap.noteAt){
            snap.noteAt=now+250;
            note("held port=%d depth=%.2f lateral=%.3f axis=%.2f at=%d on=%d",port,g.depth,g.lateral,g.axis,g.at?1:0,g.on?1:0);
        }
        return;
    }
    const double raw=g.depth,side=g.lateral;
    if(raw<PULLED || side>radius+AWAY){
        note("release reason=%s port=%d depth=%.2f lateral=%.3f",raw<PULLED ? "pulled_out" : "away",port,raw,side);
        snap=Snap{};
        g.on=false;g.at=false;
        return;
    }
    g.on=true;g.at=false;
    if(snap.seated || raw>=snap.start+PUSH || raw>=DEEP){
        if(!snap.seated)note("seat port=%d depth=%.2f lateral=%.3f axis=%.2f",port,raw,side,g.axis);
        snap.seated=true;
        g.depth=1;
    }else{
        g.depth=raw>snap.start ? raw : snap.start;
        if(now>=snap.noteAt){snap.noteAt=now+250;note("push port=%d depth=%.2f lateral=%.3f axis=%.2f",port,raw,side,g.axis);}
    }
}

inline Gate* __fastcall seat(Gate* out,const void* item,const void* axis,const void* frame,const void* centre,
                             double travel,double dir,double radius) noexcept {
    Gate* g=original(out,item,axis,frame,centre,travel,dir,radius);
    const int port=rocketPort(radius);
    if(g && port>=0 && travel>.001)apply(*g,radius,port,GetTickCount64());
    return g;
}

// An executable jump within rel32 reach of the image: mov rax,target; jmp rax.
inline unsigned char* nearThunk(unsigned char* base,SIZE_T imageSize,const void* target){
    SYSTEM_INFO si;GetSystemInfo(&si);
    const uintptr_t step=si.dwAllocationGranularity,first=(uintptr_t(base)+imageSize+step)&~(step-1);
    for(uintptr_t a=first;a<uintptr_t(base)+0x70000000;a+=step){
        auto* p=static_cast<unsigned char*>(VirtualAlloc(reinterpret_cast<void*>(a),4096,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE));
        if(!p)continue;
        const uint64_t address=uint64_t(target);
        p[0]=0x48;p[1]=0xb8;std::memcpy(p+2,&address,8);p[10]=0xff;p[11]=0xe0;
        DWORD previous=0;VirtualProtect(p,4096,PAGE_EXECUTE_READ,&previous);
        FlushInstructionCache(GetCurrentProcess(),p,12);
        return p;
    }
    return nullptr;
}
inline bool redirect(unsigned char* call,unsigned char* thunk){
    const int64_t rel=int64_t(thunk)-int64_t(call+5);
    if(rel<INT32_MIN || rel>INT32_MAX)return false;
    unsigned char patch[5]={0xe8};const int32_t rel32=int32_t(rel);std::memcpy(patch+1,&rel32,4);
    DWORD previous=0,ignored=0;
    if(!VirtualProtect(call,sizeof(patch),PAGE_EXECUTE_READWRITE,&previous))return false;
    std::memcpy(call,patch,sizeof(patch));
    FlushInstructionCache(GetCurrentProcess(),call,sizeof(patch));
    VirtualProtect(call,sizeof(patch),previous,&ignored);
    return true;
}

// verified: gx_support105::locate() accepted the image (timestamp and size checked there).
inline bool install(bool verified){
    if(!verified)return false;
    auto base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    // Both calls to seat (0x1e59a8): the live gate (0x115248) and tube() (0x1ec118). Bytes before each call are the
    // final argument store "mov [rsp+0x20],rax"; the rel32 values are checked so only these exact calls are changed.
    unsigned char* live=base+0x1153ec;unsigned char* tube=base+0x1ec1de;
    const unsigned char liveBytes[]={0x48,0x89,0x44,0x24,0x20,0xe8,0xb7,0x05,0x0d,0x00};
    const unsigned char tubeBytes[]={0x48,0x89,0x44,0x24,0x20,0xe8,0xc5,0x97,0xff,0xff};
    const unsigned char prologue[]={0x48,0x8b,0xc4,0x55,0x48,0x8b,0xec,0x48,0x81,0xec,0x80,0,0,0};
    if(std::memcmp(live-5,liveBytes,sizeof(liveBytes)) || std::memcmp(tube-5,tubeBytes,sizeof(tubeBytes)) ||
       std::memcmp(base+0x1e59a8,prologue,sizeof(prologue)))return false;
    const int rows[3]={12,13,14};
    for(int i=0;i<3;++i){
        uint32_t h=0;std::memcpy(&h,base+0x1fc4980+rows[i]*0x18,4);std::memcpy(&rocketRadius[i],base+0x1fc4980+rows[i]*0x18+8,8);
        if(h!=rocketHash[i] || !(rocketRadius[i]>.02 && rocketRadius[i]<.05))return false;
    }
    auto* thunk=nearThunk(base,0x4290000,reinterpret_cast<const void*>(&seat));
    if(!thunk)return false;
    original=reinterpret_cast<Seat>(base+0x1e59a8);
    return redirect(live,thunk) && redirect(tube,thunk);
}
}

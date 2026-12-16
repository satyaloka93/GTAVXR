#pragma once
#include "weapon_support_105.h"
#include "mg_reload_parts.h"
#include "bolt_gesture.h"
#include <atomic>

namespace gx_mg105 {
using gx_pistol::Input;
static_assert(sizeof(Input)==0x78 && offsetof(Input,weapon)==8 && offsetof(Input,freeTracked)==0x1d &&
              offsetof(Input,nearSlide)==0x38 && offsetof(Input,pull)==0x40 && offsetof(Input,cover01)==0x70);
static_assert(offsetof(gx_pistol::Output,slideBack)==0x20 && offsetof(gx_pistol::Output,cover)==0x38);

inline unsigned char* image=nullptr;
inline gx_mg::Capture capture;
inline gx_gesture::Bolt gesture;
inline std::atomic<unsigned> gestureState{0};
struct Pose { uint32_t hash,flags; uint64_t token,tick; float cover,bolt; };
inline SRWLOCK poseLock=SRWLOCK_INIT;
inline Pose published{};
template<class T> T load(const unsigned char* p){
    T value;std::memcpy(&value,p,sizeof(value));return value;
}
inline void publish(Pose p){
    AcquireSRWLockExclusive(&poseLock);published=p;ReleaseSRWLockExclusive(&poseLock);
}
inline unsigned pose(uint32_t hash,uint64_t* token,float* cover,float* bolt){
    if(!token || !cover || !bolt)return 0;
    AcquireSRWLockShared(&poseLock);const Pose p=published;ReleaseSRWLockShared(&poseLock);
    if(hash!=p.hash || !p.flags || GetTickCount64()-p.tick>160){*token=0;*cover=*bolt=0;return 0;}
    *token=p.token;*cover=p.cover;*bolt=p.bolt;return p.flags;
}
inline gx_mg::Point localHand(const unsigned char* ctx){
    double delta[3],out[3]{};
    for(int i=0;i<3;++i)delta[i]=load<float>(ctx+0xd0+i*4)-load<float>(ctx+0x90+i*4);
    for(int axis=0;axis<3;++axis)
        for(int i=0;i<3;++i)out[axis]+=delta[i]*load<float>(ctx+0x60+axis*16+i*4);
    return {out[0],out[1],out[2]};
}
inline Input* __fastcall build(Input* in) noexcept {
    // Verified caller frame: input at rbp+0x510, reload context at rbp+0xea0.
    auto ctx=reinterpret_cast<unsigned char*>(reinterpret_cast<uintptr_t>(in)+0x990);
    using Build=Input* (__fastcall*)(const void*,Input*);
    reinterpret_cast<Build>(image+0x1e4b14)(ctx,in);
    const auto atlas=load<uintptr_t>(ctx+0x30);
    const auto first=reinterpret_cast<uintptr_t>(image+0x1fe22b8);
    const bool bolt=in->live && in->weapon && in->bolt && in->stroke>.08 && in->stroke<.09 &&
        (atlas==first-6*0x88 || atlas==first-5*0x88) &&
        load<uint32_t>(reinterpret_cast<const unsigned char*>(atlas)+0x18)==0x9a109a0f;
    if(!bolt && (gesture.token || gestureState.load(std::memory_order_relaxed))){
        gesture={};gestureState.store(0,std::memory_order_relaxed);
    }
    if(!in->live || !in->weapon || (!bolt && (atlas<first || atlas-first>=4*0x88 || (atlas-first)%0x88))){
        if(capture.token){capture={};publish({});}
        return in;
    }
    if(bolt && capture.token){capture={};publish({});}
    auto machine=image+0x281ca50;
    auto visual=image+0x281c9f0;
    const bool same=machine[9] && load<uint64_t>(machine+16)==in->weapon;
    const bool coverHeld=same && machine[0x4d], slideHeld=same && load<unsigned>(machine+4)==gx_pistol::SLIDE_HELD;
    const double cover=same ? load<double>(machine+0x50) : 0.;
    const double back=same && image[0x281c9e0] && load<uintptr_t>(image+0x281c9e8)==load<uintptr_t>(ctx+0x10)
        ? load<double>(visual+0x20) : 0.;
    if(!(cover>=0 && cover<=1 && back>=0 && back<=.15))return in;
    const bool coverBone=ctx[0x46] && in->coverPresent;
    // Keep the native free-hand capture exclusion (1a5ce6..1a5d1d). It is
    // separate from freeTracked: the off hand can still be tracked while in use.
    const unsigned hand=load<unsigned>(ctx+0x40);
    const auto info=load<uintptr_t>(ctx+0x18);
    const bool potentialConflict=hand<2 && (load<unsigned>(image+0x2ae0b04)&(1u<<hand)) && info;
    bool reserved=false;
    if(potentialConflict){
        struct Query { uintptr_t info; unsigned char locked; } q{info,1};
        using Exclude=bool (__fastcall*)(const Query*);
        reserved=reinterpret_cast<Exclude>(image+0x74e78)(&q);
    }
    if(bolt){
        const bool raised=same && machine[0x48], rear=same && machine[0x49];
        if(same && !load<unsigned>(machine) && (slideHeld || raised || rear || !machine[8]))
            gesture.update(localHand(ctx),slideHeld,raised,rear,reserved,*in);
        else gesture={};
        const unsigned state=1u | (in->nearSlide?2u:0u) | (slideHeld?4u:0u) | (raised?8u:0u) |
            (rear?16u:0u) | (same && machine[8]?32u:0u) | (in->freeOwned?64u:0u) |
            (reserved?128u:0u) | (in->freeTracked?256u:0u);
        gestureState.store(state,std::memory_order_relaxed);
        return in;
    }
    const auto& p=gx_mg::parts[(atlas-first)/0x88];
    capture.update(p,localHand(ctx),coverBone,coverHeld,slideHeld,cover,back,*in);
    if(reserved)in->nearCover=in->nearSlide=false;
    const unsigned flags=1u|(coverHeld?2u:0u)|(slideHeld?4u:0u)|(machine[8]?8u:0u)|(coverBone?16u:0u);
    publish(same ? Pose{p.hash,flags,in->weapon,GetTickCount64(),float(cover),float(std::clamp(back/p.stroke,0.,1.))} : Pose{});
    return in;
}
inline bool install(){
    if(!gx_support105::locate())return false;
    auto base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    auto site=base+0x124810;
    const unsigned char siteAndCaller[]={
        0x48,0x8d,0x95,0x10,0x05,0,0,0x48,0x8d,0x8d,0xa0,0x0e,0,0,0xe8,0xf1,2,0x0c,0,
        0x4c,0x8d,0x85,0x10,5,0,0,0x48,0x8d,0x95,0x20,3,0,0,
        0x48,0x8d,0x0d,0x18,0x82,0x6f,2,0xe8,0x73,0xe4,0x0c,0
    };
    const unsigned char predicate[]={0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20};
    if(std::memcmp(site,siteAndCaller,sizeof(siteAndCaller)) ||
       std::memcmp(base+0x74e78,predicate,sizeof(predicate)))return false;
    for(size_t i=0;i<4;++i){
        auto row=base+0x1fe22b8+i*0x88;
        if(load<uint32_t>(row)!=gx_mg::parts[i].hash || load<uint16_t>(row+0x18)!=0x9a0f ||
           load<uint16_t>(row+0x3c)!=(i==3?0:0xf15) ||
           std::abs(load<float>(row+0x14)-gx_mg::parts[i].stroke)>.001)return false;
    }
    unsigned char call[]={0x48,0x8d,0x8d,0x10,5,0,0,0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xd0};
    const auto address=reinterpret_cast<uintptr_t>(&build);
    std::memcpy(call+9,&address,sizeof(address));
    DWORD previous,ignored;
    if(!VirtualProtect(site,sizeof(call),PAGE_EXECUTE_READWRITE,&previous))return false;
    HMODULE self=nullptr;
    const bool pinned=GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
                                        reinterpret_cast<LPCWSTR>(&build),&self)!=0;
    if(pinned){image=base;std::memcpy(site,call,sizeof(call));FlushInstructionCache(GetCurrentProcess(),site,sizeof(call));}
    VirtualProtect(site,sizeof(call),previous,&ignored);
    return pinned;
}
}

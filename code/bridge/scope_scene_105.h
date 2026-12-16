#pragma once
#include "scope_scene.h"
#include "weapon_support_105.h"
#include "../vr/core/scope/scope_mode.h"

namespace gx_scope_scene {
inline unsigned weaponIdentity(uintptr_t object, uint64_t now){
    struct Identity {uintptr_t object{};uint64_t time{};unsigned hash{};};
    thread_local Identity cached;
    if(object==cached.object && now-cached.time<100)return cached.hash;
    cached={object,now,0};
    uintptr_t info=0;
    SIZE_T read=0;
    if(object && ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(object+0x40),&info,sizeof(info),&read) &&
       read==sizeof(info) && info){
        unsigned hash=0;
        if(ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(info+0x10),&hash,sizeof(hash),&read) &&
           read==sizeof(hash))cached.hash=hash;
    }
    return cached.hash;
}
inline bool snapshotBasis(const unsigned char* snapshot,double* right,double* forward,double* up) noexcept {
    uintptr_t object;
    double axis[3];
    std::memcpy(&object,snapshot,sizeof(object));
    std::memcpy(axis,snapshot+0x28,sizeof(axis));
    uint64_t now=GetTickCount64();
    Axis solved=scene.direction(weaponIdentity(object,now),object,{axis[0],axis[1],axis[2]},now);
    double direction[]={solved.x,solved.y,solved.z};
    const double vertical[]={0,0,1};
    return gx_scope::cameraBasis(direction,vertical,right,forward,up);
}
inline bool install(){
    if(!gx_support105::locate())return false;
    auto site=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+0x56532;
    constexpr unsigned char original[]={
        0x4c,0x8d,0x4d,0xc0,0x4c,0x8d,0x45,0xa8,0x48,0x8d,0x95,0xa0,0,0,0,
        0x48,0x8d,0x8d,0x88,0,0,0,0x48,0x89,0x44,0x24,0x20,0xe8,0xca,0xd9,0x14,0};
    if(std::memcmp(site,original,sizeof(original)))return false;
    // The four arguments reference the existing scope snapshot, right, forward and up.
    unsigned char call[]={0x48,0x8d,0x4d,0x60,0x48,0x8d,0x55,0xa8,0x4c,0x8d,0x45,0xc0,
        0x4c,0x8d,0x4d,0xd8,0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xd0,0x90,0x90,0x90,0x90};
    static_assert(sizeof(call)==sizeof(original));
    auto fn=&snapshotBasis;
    std::memcpy(call+18,&fn,sizeof(fn));
    HMODULE pinned=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(fn),&pinned))return false;
    DWORD previous,ignored;
    if(!VirtualProtect(site,sizeof(call),PAGE_EXECUTE_READWRITE,&previous))return false;
    std::memcpy(site,call,sizeof(call));
    FlushInstructionCache(GetCurrentProcess(),site,sizeof(call));
    VirtualProtect(site,sizeof(call),previous,&ignored);
    return true;
}
}

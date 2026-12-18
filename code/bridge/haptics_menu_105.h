#pragma once
#include "../shared/bike_settings.h"
#include <atomic>
#include <cstdint>
#include <cstring>

// Native 1.0.5 VR Settings page 19. Keep the host's strength slider, engine
// flag, language, presentation and input repeat logic. Append two local flags
// before Back, without extending the host's settings structure.
namespace gx_haptic_menu {
using Byte=unsigned char;
using Toggle=void(*)(void*,void*,unsigned,const char*,const char*,bool,const char*,const char*);
inline Toggle toggle=nullptr;
inline std::atomic<int> options{-1};
inline constexpr gx_bike_settings::Setting weather{L"StereoThunder",0,1,1,1,L"Haptics"};
inline constexpr gx_bike_settings::Setting rain{L"SenseRainTaps",0,1,1,1,L"Haptics"};
inline void draw(void* menu,void* page) noexcept {
    const auto* state=*reinterpret_cast<Byte**>(static_cast<Byte*>(menu)+8);
    const int flags=options.load();
    toggle(menu,page,1,"Vibración del vehículo","Vehicle Rumble",state[0xd3]!=0,
        "Motor, carretera, aterrizajes y freno adaptativo.","Engine, road, landings and adaptive braking.");
    toggle(menu,page,2,"Vibración del clima","Weather Haptics",(flags&1)!=0,
        "Truenos y gotas de lluvia.","Thunder and rain. Off uses engine RPM during storms.");
    toggle(menu,page,3,"Gotas de lluvia PSVR2","PSVR2 Rain Taps",(flags&2)!=0,
        "Requiere vibración del clima y el puente Sense.","Requires Weather Haptics and the Sense bridge.");
}
inline bool change(Byte* state) noexcept {
    unsigned row=0;
    std::memcpy(&row,state+0x28,sizeof(row));
    if(row==1){state[0xd3]=!state[0xd3];return true;}
    if(row!=2 && row!=3)return false;
    const int bit=row==2 ? 1 : 2;
    const int next=options.load()^bit;
    try {
        if(!gx_bike_settings::write(row==2 ? weather : rain,(next&bit)!=0))return false;
        options.store(next);
        return true;
    }catch(...){return false;}
}
struct Site { unsigned rva,length,hash; };
inline constexpr Site sites[]={
    {0x1b2a34,78,0x9cf71160}, // engine row through Back index
    {0x1f6f2f,26,0xf02d281f}, // Accept, excluding the common exit
    {0x19cd1c,31,0x6aed1d61}, // Left / Right
    {0x1e350d,9,0x6a17da8d}, // page-specific row count branch
    {0x14025c,159,0x9f5cdffd}, // host toggle builder
    {0x19dd10,27,0x9649a438}, // selection handler epilogue
    {0x1e3392,6,0x650432f3}   // return 5
};
inline bool matches(const Byte* base){
    for(auto site:sites){
        uint32_t hash=2166136261u;
        for(unsigned i=0;i<site.length;++i)hash=(hash^base[site.rva+i])*16777619u;
        if(hash!=site.hash)return false;
    }
    return true;
}
inline void emit(Byte* base){
    // Each site is in a function with Win64 shadow space. No stack or
    // nonvolatile register changes. Keep the host Back branch intact.
    auto call=[](Byte* dst,uintptr_t fn){
        dst[0]=0x48;dst[1]=0xb8;std::memcpy(dst+2,&fn,8);
        dst[10]=0xff;dst[11]=0xd0;
    };
    Byte* render=base+sites[0].rva;
    std::memset(render,0x90,sites[0].length);
    const Byte args[]={0x48,0x8b,0xcf,0x48,0x8d,0x55,0x60}; // menu=rdi, page=rbp+60
    std::memcpy(render,args,sizeof(args));
    call(render+sizeof(args),uintptr_t(&draw));
    const Byte back[]={0x41,0xb8,4,0,0,0}; // r8d = Back index
    std::memcpy(render+sizeof(args)+12,back,sizeof(back));
    for(unsigned i:{1u,2u}){
        auto* input=base+sites[i].rva;
        const Byte end[]={0x83,0x7f,0x28,4,0x0f,0x83}; // cmp selected,4 / jae original Back
        std::memcpy(input,end,sizeof(end));
        std::memcpy(input+10,args,3);
        call(input+13,uintptr_t(&change));
        input[25]=0x90;
        if(i==2){ // return change's AL directly
            const int32_t rel=0x19dd10-(0x19cd1c+31);
            std::memcpy(input+27,&rel,4);
        }
    }
    const int32_t count=0x1e3392-0x1e3516;
    std::memcpy(base+0x1e3512,&count,4);
}
inline bool install(bool verified){
    if(!verified)return false;
    auto* base=reinterpret_cast<Byte*>(GetModuleHandleW(nullptr));
    if(!base || !matches(base))return false;
    int flags;
    try{flags=gx_bike_settings::read(weather)|(gx_bike_settings::read(rain)<<1);}
    catch(...){return false;}
    // Install only during bridge initialization, before menus can open.
    HMODULE owner=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(&draw),&owner))return false;
    DWORD old[4]{},ignored=0;
    unsigned n=0;
    while(n<4 && VirtualProtect(base+sites[n].rva,sites[n].length,PAGE_EXECUTE_READWRITE,&old[n]))++n;
    const bool ready=n==4;
    if(ready){
        toggle=reinterpret_cast<Toggle>(base+0x14025c);
        options.store(flags);
        emit(base);
    }
    while(n){
        const auto& site=sites[--n];
        if(ready)FlushInstructionCache(GetCurrentProcess(),base+site.rva,site.length);
        VirtualProtect(base+site.rva,site.length,old[n],&ignored);
    }
    return ready;
}
}

#include "effects.h"
#include <tlhelp32.h>
#include <filesystem>
#include <iostream>
#define PSVR2TK_EXPORT
#include "psvr2tk_capi.h"

namespace fs=std::filesystem;
using namespace gx_sense;
static LONG stopping=0;
static BOOL WINAPI stop(DWORD){InterlockedExchange(&stopping,1);return TRUE;}

// Use the Toolkit installed next to the PSVR2 driver that SteamVR actually loaded.
static fs::path driverDirectory(){
    HANDLE processes=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(processes==INVALID_HANDLE_VALUE)return {};
    PROCESSENTRY32W pe{sizeof(pe)};fs::path dir;
    for(BOOL ok=Process32FirstW(processes,&pe);ok;ok=Process32NextW(processes,&pe)){
        if(_wcsicmp(pe.szExeFile,L"vrserver.exe"))continue;
        HANDLE mods=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pe.th32ProcessID);
        if(mods==INVALID_HANDLE_VALUE)continue;
        MODULEENTRY32W me{sizeof(me)};
        for(BOOL found=Module32FirstW(mods,&me);found;found=Module32NextW(mods,&me)){
            if(!_wcsicmp(me.szModule,L"driver_playstation_vr2.dll")){
                dir=fs::path(me.szExePath).parent_path();break;
            }
        }
        CloseHandle(mods);
        if(!dir.empty())break;
    }
    CloseHandle(processes);return dir;
}
struct Device {
    HMODULE dll{};
    decltype(&psvr2_toolkit_init) init{};
    decltype(&psvr2_toolkit_deinit) deinit{};
    decltype(&psvr2_toolkit_get_driver_active) active{};
    decltype(&psvr2_toolkit_wait_for_pcm) wait{};
    decltype(&psvr2_toolkit_write_pcm) write{};
    decltype(&psvr2_toolkit_set_trigger_effect) trigger{};
    bool claimed=false;
    bool open(){
        const auto dir=driverDirectory();
        if(dir.empty())return false;
        dll=LoadLibraryExW((dir/L"psvr2_toolkit_capi.dll").c_str(),nullptr,
            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!dll)return false;
#define GX_TOOLKIT(field,name) field=reinterpret_cast<decltype(field)>(GetProcAddress(dll,"psvr2_toolkit_" #name))
        GX_TOOLKIT(init,init);GX_TOOLKIT(deinit,deinit);GX_TOOLKIT(active,get_driver_active);
        GX_TOOLKIT(wait,wait_for_pcm);GX_TOOLKIT(write,write_pcm);GX_TOOLKIT(trigger,set_trigger_effect);
#undef GX_TOOLKIT
        claimed=init && deinit && active && wait && write && trigger && init()==0;
        return claimed && active();
    }
    int effect(unsigned side,Trigger t){
        ScePadTriggerEffectCommand cmd{};
        if(t.mode==1){
            cmd.mode=SCE_PAD_TRIGGER_EFFECT_MODE_FEEDBACK;
            cmd.commandData.feedbackParam.position=uint8_t(t.position);
            cmd.commandData.feedbackParam.strength=uint8_t(t.power);
        }else if(t.mode==2){
            cmd.mode=SCE_PAD_TRIGGER_EFFECT_MODE_WEAPON;
            auto& w=cmd.commandData.weaponParam;
            w.startPosition=uint8_t(t.position);w.endPosition=5;w.strength=uint8_t(t.power);
        }else if(t.mode==5){
            cmd.mode=SCE_PAD_TRIGGER_EFFECT_MODE_SLOPE_FEEDBACK;
            auto& b=cmd.commandData.slopeFeedbackParam;
            b.startPosition=uint8_t(t.position);b.endPosition=8;
            b.startStrength=1;b.endStrength=uint8_t(t.power);
        }else if(t.mode==3){
            cmd.mode=SCE_PAD_TRIGGER_EFFECT_MODE_VIBRATION;
            auto& v=cmd.commandData.vibrationParam;
            v.position=uint8_t(t.position);v.amplitude=uint8_t(t.power);v.frequency=uint8_t(t.hz);
        }
        return trigger(static_cast<VRControllerType>(side),cmd);
    }
    ~Device(){if(claimed)deinit();if(dll)FreeLibrary(dll);}
};
int wmain(int argc,wchar_t** argv){
    const bool check=argc==2 && !_wcsicmp(argv[1],L"--check");
    HANDLE owner=CreateMutexW(nullptr,TRUE,ownerName);
    if(!owner || GetLastError()==ERROR_ALREADY_EXISTS){std::cerr<<"GTA Sense bridge already running or unavailable.\n";return 2;}
    Device dev;
    if(!dev.open()){std::cerr<<"Start SteamVR with the PSVR2 Toolkit driver installed, then reopen this bridge.\n";return 3;}
    if(check){std::cout<<"Toolkit CAPI active. No actuator commands sent.\n";return 0;}
    HANDLE map=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Channel),mappingName);
    Channel* c=map ? static_cast<Channel*>(MapViewOfFile(map,FILE_MAP_ALL_ACCESS,0,0,sizeof(Channel))) : nullptr;
    if(!c)return 4;
    SetConsoleCtrlHandler(stop,TRUE);
    const uint32_t epoch=GetCurrentProcessId();
    put(c->ready,0);put(c->epoch,epoch);put(c->signature,version);
    Frame frame{};Effects effects;Trigger previous[2]{};
    bool ok=true,gameActive=false;
    std::cout<<"GTA Sense bridge ready. Leave this window open while playing.\n";
    while(!load(stopping) && ok){
        if(!dev.active() || dev.wait()!=0){ok=false;break;}
        const uint32_t now=GetTickCount();
        put(c->heartbeat,now);put(c->ready,1);
        Frame next{};
        if(snapshot(*c,next))frame=next;
        if(frame.server!=epoch || now-frame.tick>leaseMs)frame={};
        if(gameActive!=bool(frame.game)){
            gameActive=bool(frame.game);
            std::cout<<(gameActive ? "GTA haptics connected.\n" : "GTA haptics idle.\n");
        }
        effects.update(frame,now);
        for(unsigned h=0;h<2 && ok;++h){
            const auto t=effects.trigger(h,frame,now);
            if(!(t==previous[h])){
                ok=dev.effect(h,t)==0;
                if(!ok)break;
                previous[h]=t;
            }
            unsigned char pcm[32]{};
            if(effects.pcm(h,frame,now,pcm))ok=dev.write(static_cast<VRControllerType>(h),pcm)==0;
        }
    }
    put(c->ready,0);
    for(unsigned h=0;h<2;++h)if(previous[h].mode)dev.effect(h,{});
    UnmapViewOfFile(c);CloseHandle(map);CloseHandle(owner);
    if(!ok)std::cerr<<"Toolkit output unavailable. GTA will use OpenXR.\n";
    return ok ? 0 : 5;
}

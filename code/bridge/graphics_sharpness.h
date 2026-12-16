#pragma once
#include "../shared/bike_settings.h"
#include <atomic>

namespace gx_graphics {
inline std::wstring settingsFile() {
    const auto dir=gx_bike_settings::directory();
    return dir.empty() ? dir : dir+L"\\graphics.ini";
}
inline std::atomic<int>& percent() {
    static std::atomic<int> current{[] {
        const auto file=settingsFile();
        if(file.empty()) return 0;
        const UINT n=GetPrivateProfileIntW(L"Graphics",L"CasSharpnessPercent",0,file.c_str());
        return n<=100 ? int(n) : 0;
    }()};
    return current;
}
inline int configure(int value) {
    if(value==-1)return percent().load();
    if(value<0||value>100)return -1;
    const auto dir=gx_bike_settings::directory(), file=settingsFile();
    if(dir.empty()||(!CreateDirectoryW(dir.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS))return -1;
    if(!WritePrivateProfileStringW(L"Graphics",L"CasSharpnessPercent",std::to_wstring(value).c_str(),file.c_str()))return -1;
    percent().store(value);
    return value;
}
inline const char* filterName(int mode){return mode==2?"Wide+":mode==1?"Wide":"CAS";}
// Keep the original key so existing Wide selections are preserved.
inline std::atomic<int>& wide() {
    static std::atomic<int> current{[] {
        const auto file=settingsFile();
        if(file.empty()) return 0;
        const UINT n=GetPrivateProfileIntW(L"Graphics",L"WideSharpness",0,file.c_str());
        return n<=2 ? int(n) : 0;
    }()};
    return current;
}
inline int configureWide(int value) {
    if(value==-1)return wide().load();
    if(value<0||value>2)return -1;
    const auto dir=gx_bike_settings::directory(), file=settingsFile();
    if(dir.empty()||(!CreateDirectoryW(dir.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS))return -1;
    if(!WritePrivateProfileStringW(L"Graphics",L"WideSharpness",std::to_wstring(value).c_str(),file.c_str()))return -1;
    wide().store(value);
    return value;
}
inline std::atomic<int>& stereoBatch() {
    static std::atomic<int> enabled{[] {
        const auto file=settingsFile();
        return file.empty() || GetPrivateProfileIntW(L"Graphics",L"StereoBatch",1,file.c_str())==1 ? 1 : 0;
    }()};
    return enabled;
}
inline int configureBatch(int value) {
    if(value==-1)return stereoBatch().load();
    if(value<0||value>1)return -1;
    const auto dir=gx_bike_settings::directory(),file=settingsFile();
    if(dir.empty()||(!CreateDirectoryW(dir.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS))return -1;
    if(!WritePrivateProfileStringW(L"Graphics",L"StereoBatch",value?L"1":L"0",file.c_str()))return -1;
    stereoBatch().store(value);
    return value;
}
inline std::atomic<int>& performanceOverlay() {
    static std::atomic<int> enabled{[] {
        const auto file=settingsFile();
        const UINT v=file.empty()?0:GetPrivateProfileIntW(L"Graphics",L"PerformanceOverlay",0,file.c_str());
        return v<=2 ? int(v) : 0;
    }()};
    return enabled;
}
inline int configureOverlay(int value) {
    if(value==-1)return performanceOverlay().load();
    if(value<0||value>2)return -1;
    const auto dir=gx_bike_settings::directory(),file=settingsFile();
    if(dir.empty()||(!CreateDirectoryW(dir.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS))return -1;
    if(!WritePrivateProfileStringW(L"Graphics",L"PerformanceOverlay",std::to_wstring(value).c_str(),file.c_str()))return -1;
    performanceOverlay().store(value);
    return value;
}
// Bit 0 enables REGEN. Bit 1 selects the reduced foveated model input.
inline std::atomic<int>& regen() {
    static std::atomic<int> current{[] {
        const auto file=settingsFile();
        if(file.empty())return 2;
        const UINT value=GetPrivateProfileIntW(L"Graphics",L"CheekyRegen",2,file.c_str());
        return value<=3 ? int(value) : 2;
    }()};
    return current;
}
inline int configureRegen(int value) {
    if(value==-1)return regen().load(std::memory_order_relaxed);
    if(value<0 || value>3)return -1;
    const auto dir=gx_bike_settings::directory(),file=settingsFile();
    if(dir.empty() || (!CreateDirectoryW(dir.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS))return -1;
    if(!WritePrivateProfileStringW(L"Graphics",L"CheekyRegen",std::to_wstring(value).c_str(),file.c_str()))return -1;
    regen().store(value,std::memory_order_relaxed);
    return value;
}
}

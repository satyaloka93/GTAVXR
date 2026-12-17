#pragma once
#include <algorithm>
#include <cmath>

namespace gx_bike_settings
{
struct Setting { const wchar_t* key; int minimum, maximum, initial, step; const wchar_t* group=nullptr; };
inline constexpr Setting scopeStabilization{L"HighZoomStabilizationPercent",0,100,0,10,L"Scope"};
inline constexpr Setting bodyHeading{L"BodyRelativeOnFoot",0,1,0,1,L"Movement"};
inline constexpr Setting riderEye{L"StandingEyeHeightCm",0,230,0,1};
inline constexpr Setting sensitivity{L"SensitivityPercent",50,200,100,10};
inline constexpr Setting deadzoneCompensation{L"SteeringDeadzoneCompensationPercent",0,100,0,10};
inline constexpr Setting viewHeight{L"ViewHeightCm",-20,20,-6,1};
inline constexpr Setting viewForward{L"ViewForwardCm",-20,20,8,1};
inline constexpr Setting riderPose{L"BikeRiderPose1",0,1,1,1};
inline constexpr Setting bikeWeaponChord{L"BikeWeaponChord",0,1,1,1};
inline constexpr Setting carWeaponChord{L"CarWeaponChord",0,1,1,1};
inline constexpr Setting alignView{L"AlignViewOnGrip",0,1,1,1};
}

#ifdef _WIN32
#include <windows.h>
#include <string>
#include <cwchar>

namespace gx_bike_settings
{
inline std::wstring directory()
{
    wchar_t local[MAX_PATH];
    const DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",local,MAX_PATH);
    return n && n<MAX_PATH ? std::wstring(local)+L"\\GTAVXR-PSVR2" : std::wstring();
}
inline std::wstring section(unsigned model)
{
    if (!model) return L"Bike";
    wchar_t name[24];
    swprintf_s(name,L"Bike.%08X",model);
    return name;
}
inline int read(const Setting& setting,unsigned model=0,bool* found=nullptr)
{
    const auto dir=directory();
    wchar_t value[32];
    if (found) *found=false;
    if (dir.empty() || !GetPrivateProfileStringW(setting.group ? setting.group : section(model).c_str(),setting.key,L"",value,32,(dir+L"\\bike.ini").c_str()))
        return model ? read(setting) : setting.initial;
    wchar_t* end=nullptr;
    const long result=std::wcstol(value,&end,10);
    if (end==value || *end || result<setting.minimum || result>setting.maximum)
        return model ? read(setting) : setting.initial;
    if (found) *found=true;
    return int(result);
}
// Migrate an explicit preference from the previous combined calibration control.
inline int riderPoseMode() {
    bool found=false;
    const int mode=read(riderPose,0,&found);
    if(found)return mode;
    const int legacy=read(alignView,0,&found);
    return found ? legacy : riderPose.initial;
}
inline bool write(const Setting& setting,int value,unsigned model=0)
{
    const auto dir=directory();
    if (dir.empty() || value<setting.minimum || value>setting.maximum) return false;
    if (!CreateDirectoryW(dir.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS) return false;
    return WritePrivateProfileStringW(setting.group ? setting.group : section(model).c_str(),setting.key,std::to_wstring(value).c_str(),(dir+L"\\bike.ini").c_str())!=0;
}
// XR seat-local axes (right, up, back). One record commits both grips together.
struct GripCenter { int x{},y{},z{}; };
inline bool readGripCenter(unsigned model,GripCenter& center) {
    wchar_t value[64],extra; GripCenter next;
    const auto dir=directory();
    if (!model || dir.empty() || !GetPrivateProfileStringW(section(model).c_str(),L"GripCenterMm1",L"",value,64,(dir+L"\\bike.ini").c_str()) ||
        swscanf_s(value,L"%d %d %d %lc",&next.x,&next.y,&next.z,&extra,1u)!=3 ||
        std::hypot(double(next.x),double(next.y),double(next.z))>451.) { center={}; return false; }
    center=next; return true;
}
inline bool saveGripCenter(unsigned model,const GripCenter* center) {
    const auto dir=directory();
    if (!model || dir.empty() || (!CreateDirectoryW(dir.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS)) return false;
    wchar_t value[64]{};
    if (center) {
        if (std::hypot(double(center->x),double(center->y),double(center->z))>451.) return false;
        swprintf_s(value,L"%d %d %d",center->x,center->y,center->z);
    }
    return WritePrivateProfileStringW(section(model).c_str(),L"GripCenterMm1",center ? value : nullptr,(dir+L"\\bike.ini").c_str())!=0;
}

}
#endif

#pragma once
#include <windows.h>
#include <atomic>
#include <string>
#include <iterator>
#include "eye_chain.h"

namespace gx_dlss {
// The Suite copies the session INI back to this profile on exit. Keep the
// launcher's graphics category, SR resolution, and NGX model request distinct.
inline constexpr const wchar_t* levels[]={L"off",L"quality",L"balanced",L"performance",L"ultra"};
inline constexpr const wchar_t* presets[]={L"Auto",L"J",L"K",L"L",L"M"};
inline constexpr const char* names[]={"Auto","J","K","L","M"};
inline constexpr unsigned hint[]={0,10,11,12,13};
inline constexpr const char* keys[]={nullptr,"DLSS.Hint.Render.Preset.Quality","DLSS.Hint.Render.Preset.Balanced",
    "DLSS.Hint.Render.Preset.Performance","DLSS.Hint.Render.Preset.UltraPerformance"};
static_assert(sizeof(levels)/sizeof(levels[0])==gx_eye_chain::UPSCALE_COUNT);
class Settings {
    std::wstring path_;
    bool fallback_=false;
    int initial_[2]{};
    std::atomic<int> selected_[2]{};
public:
    Settings(){
        wchar_t file[32768];
        const DWORD len=GetEnvironmentVariableW(L"GTAVXR_VR_SETTINGS",file,DWORD(std::size(file)));
        if(!len || len>=std::size(file) || GetFileAttributesW(file)==INVALID_FILE_ATTRIBUTES)return;
        path_=file;
        const auto dir=path_.substr(0,path_.find_last_of(L"\\/")+1);
        fallback_=GetFileAttributesW((dir+L"before-graphics-fallback.ini").c_str())!=INVALID_FILE_ATTRIBUTES;
        for(int i=0;i<2;++i){
            wchar_t text[32]{};
            GetPrivateProfileStringW(L"Graphics",key(i),L"",text,DWORD(std::size(text)),file);
            for(int j=0;j<5;++j)if(!_wcsicmp(text,label(i,j)))initial_[i]=j;
            selected_[i].store(initial_[i]);
        }
    }
    static const wchar_t* key(int field){return field?L"dlss_sr_preset":L"upscale";}
    static const wchar_t* label(int field,int value){return field?presets[value]:levels[value];}
    // IDs 0/1 edit the next launch. IDs 2/3 report the immutable startup selection.
    int configure(int field,int value){
        if(path_.empty() || field<0 || field>3)return -1;
        if(field>=2)return value==-1?initial_[field-2]:-1;
        if(value==-1)return selected_[field].load();
        if(value<0 || value>=5)return -1;
        if(fallback_)return -2;
        if(GetFileAttributesW(path_.c_str())==INVALID_FILE_ATTRIBUTES ||
           !WritePrivateProfileStringW(L"Graphics",key(field),label(field,value),path_.c_str()))return -1;
        selected_[field].store(value);
        return value;
    }
    int model()const{return initial_[1];}
};
inline Settings& settings(){static Settings current;return current;}
}

// Standalone Windows test. Run against a private session file, never the active profile.
#include "../dlss_settings.h"
#include <filesystem>
#include <fstream>
#include <cstdio>
#include <stdexcept>
namespace fs=std::filesystem;
static void require(bool value){if(!value)throw std::runtime_error("DLSS setting check failed");}

int main() try {
    const auto dir=fs::temp_directory_path()/(L"gtavxr-dlss-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    require(fs::create_directory(dir));
    const auto file=dir/L"vr-settings.ini";
    require(SetEnvironmentVariableW(L"GTAVXR_VR_SETTINGS",file.c_str())!=0);
    require(gx_dlss::Settings().configure(0,2)<0);
    std::ofstream(file)<<"[VR]\nsmooth=1\n[Graphics]\npreset=performance\nupscale=quality\nneural=0\nneural_intensity=70\ndlss_sr_preset=invalid\n";
    gx_dlss::Settings current;
    require(current.configure(0,-1)==1 && current.model()==0);
    require(current.configure(1,5)<0 && current.configure(0,-2)<0 && current.configure(3,1)<0);
    for(int level=0;level<5;++level){
        for(int model=0;model<5;++model){
            require(current.configure(0,level)==level && current.configure(1,model)==model);
            require(current.configure(2,-1)==1 && current.configure(3,-1)==0 && current.model()==0);
            gx_dlss::Settings next;
            require(next.configure(0,-1)==level && next.configure(1,-1)==model && next.model()==model);
        }
    }
    require(GetPrivateProfileIntW(L"VR",L"smooth",0,file.c_str())==1);
    require(GetPrivateProfileIntW(L"Graphics",L"neural_intensity",0,file.c_str())==70);
    std::ofstream(dir/L"before-graphics-fallback.ini")<<"[Graphics]\nupscale=quality\n";
    gx_dlss::Settings fallback;
    require(fallback.configure(0,1)==-2 && fallback.configure(1,0)==-2);
    require(gx_dlss::Settings().configure(0,-1)==4 && gx_dlss::Settings().model()==4);
    fs::remove_all(dir);
    puts("PASS 25 DLSS choices, next-session persistence, startup values, fallback and unrelated settings");
    return 0;
}catch(const std::exception& e){fprintf(stderr,"%s\n",e.what());return 1;}

#pragma once
#include "bike_settings.h"
#include <cmath>

namespace gx_bike_settings
{
// Eye position relative to the neutral bar midpoint, in GTA vehicle axes (mm).
// Preserve the trim fields in the persisted RiderFit1 format. The camera reads the live sliders.
struct RiderFit {
    int right=0, forward=0, up=0, eyeCm=0, heightTrim=0, forwardTrim=0;
    bool valid() const {
        return right>=-500 && right<=500 && forward>=-1200 && forward<=500 &&
               up>=-300 && up<=1200 && (eyeCm==-1 || (eyeCm>=90 && eyeCm<=230)) &&
               heightTrim>=viewHeight.minimum && heightTrim<=viewHeight.maximum &&
               forwardTrim>=viewForward.minimum && forwardTrim<=viewForward.maximum;
    }
};
// Both offsets are measured in the same bike axes (right, forward, up).
// An unset physical height still permits a fit from the actual seated skeleton.
inline RiderFit fromBones(double x,double y,double z,double sx,double sy,double sz,
                          double shoulderSpan,bool eyes,int heightCm,int heightTrim,int forwardTrim) {
    if (!(shoulderSpan>.20 && shoulderSpan<.66)) return {};
    if (!eyes) { y+=.22*shoulderSpan; z+=.18*shoulderSpan; sy+=.22*shoulderSpan; sz+=.18*shoulderSpan; }
    const double neck=std::hypot(sx,sy,sz);
    if (!(neck>.09 && neck<.55 && std::abs(x)<=.5 && std::abs(y)<1.3 && std::abs(z)<1.3)) return {};
    RiderFit result{int(std::lround(x*1000)),int(std::lround((y+.025)*1000)),int(std::lround(z*1000)),
                    heightCm>0 ? heightCm : -1,heightTrim,forwardTrim};
    return result.valid() ? result : RiderFit{};
}
#ifdef _WIN32
inline int standingEyeCm() {
    int cm=read(riderEye);
    if (cm>=90 && cm<=230) return cm;
    wchar_t path[MAX_PATH];
    const DWORD n=GetEnvironmentVariableW(L"GTAVXR_VR_SETTINGS",path,MAX_PATH);
    cm=n && n<MAX_PATH ? GetPrivateProfileIntW(L"VR",L"eye_height_cm165",0,path) : 0;
    return cm>=90 && cm<=230 ? cm : 0;
}
inline RiderFit readFit(unsigned model) {
    RiderFit fit;
    const auto dir=directory();
    wchar_t value[96], extra;
    if (!model || dir.empty() || !GetPrivateProfileStringW(section(model).c_str(),L"RiderFit1",L"",value,96,(dir+L"\\bike.ini").c_str())) return {};
    // Older Trainer versions wrote "manual" when clearing. Treat it as an empty fit.
    if (swscanf_s(value,L"%d %d %d %d %d %d %lc",&fit.right,&fit.forward,&fit.up,&fit.eyeCm,&fit.heightTrim,&fit.forwardTrim,&extra,1u)!=6 || !fit.valid()) return {};
    return fit;
}
inline int readBodyLean(unsigned model,unsigned ped=0) {
    const auto dir=directory();
    wchar_t value[64],extra;
    unsigned rider=0;int angle=-1;
    if(!model || dir.empty() || !GetPrivateProfileStringW(section(model).c_str(),L"BodyLean1",L"",value,64,(dir+L"\\bike.ini").c_str()) ||
       swscanf_s(value,L"%u %d %lc",&rider,&angle,&extra,1u)!=2 ||
       !rider || (ped && rider!=ped) || angle<0 || angle>5000)return -1;
    return angle;
}
inline bool clearBodyLean(unsigned model) {
    const auto dir=directory();
    return model && !dir.empty() && WritePrivateProfileStringW(section(model).c_str(),L"BodyLean1",nullptr,(dir+L"\\bike.ini").c_str())!=0;
}
// Clip IDs belong to the native animation fitter. Old BodyLean1 angles cannot select a clip.
inline int ridingClip(unsigned model,unsigned ped=0) {
    const auto dir=directory();
    wchar_t value[64],extra;
    unsigned rider=0;
    int clip=-1;
    if (!model || dir.empty() || !GetPrivateProfileStringW(section(model).c_str(),L"RidingClip2",L"",value,64,(dir+L"\\bike.ini").c_str()) ||
        swscanf_s(value,L"%u %d %lc",&rider,&clip,&extra,1u)!=2 || !rider || (ped && ped!=rider) || clip<0 || clip>3) return -1;
    return clip;
}
inline bool saveRidingClip(unsigned model,unsigned rider,int clip) {
    const auto dir=directory();
    if (!model || dir.empty() || clip>3 || clip< -1 || (clip>=0 && !rider)) return false;
    if (!CreateDirectoryW(dir.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS) return false;
    wchar_t value[64];
    swprintf_s(value,L"%u %d",rider,clip);
    return WritePrivateProfileStringW(section(model).c_str(),L"RidingClip2",clip<0 ? nullptr : value,(dir+L"\\bike.ini").c_str())!=0;
}
struct SkinAnchor { int clip=0,x=0,y=0,z=0; };
inline bool validAnchor(const SkinAnchor& a) {
    return a.clip>=1 && a.clip<=3 && a.x>=-750 && a.x<=750 && a.y>=-1500 && a.y<=1500 && a.z>=-1000 && a.z<=2000;
}
inline bool loadAnchor(unsigned model,unsigned ped,SkinAnchor& a) {
    const auto dir=directory();unsigned owner=0;wchar_t line[96],extra;
    return model && !dir.empty() && GetPrivateProfileStringW(section(model).c_str(),L"FixedRider1",L"",line,96,(dir+L"\\bike.ini").c_str()) &&
        swscanf_s(line,L"%u %d %d %d %d %lc",&owner,&a.clip,&a.x,&a.y,&a.z,&extra,1u)==5 && owner && (!ped || owner==ped) && validAnchor(a);
}
inline bool saveAnchor(unsigned model,unsigned rider,const SkinAnchor* a) {
    const auto dir=directory();wchar_t line[96]{};
    if(!model || dir.empty() || (a && (!rider || !validAnchor(*a))))return false;
    if(!CreateDirectoryW(dir.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS)return false;
    if(a)swprintf_s(line,L"%u %d %d %d %d",rider,a->clip,a->x,a->y,a->z);
    return WritePrivateProfileStringW(section(model).c_str(),L"FixedRider1",a?line:nullptr,(dir+L"\\bike.ini").c_str())!=0;
}
inline bool hasBodyPose(unsigned model) {
    SkinAnchor a;return ridingClip(model)>=0 || loadAnchor(model,0,a);
}
inline bool clearBodyPose(unsigned model) {
    return saveRidingClip(model,0,-1) && saveAnchor(model,0,nullptr);
}
inline bool hasRiderFit(unsigned model) { return readFit(model).valid() || hasBodyPose(model); }
inline bool saveFit(unsigned model,const RiderFit* fit) {
    const auto dir=directory();
    if (!model || dir.empty() || (fit && !fit->valid())) return false;
    if (!CreateDirectoryW(dir.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS) return false;
    wchar_t value[96]{};
    if (fit) swprintf_s(value,L"%d %d %d %d %d %d",fit->right,fit->forward,fit->up,fit->eyeCm,fit->heightTrim,fit->forwardTrim);
    const auto path=dir+L"\\bike.ini", key=section(model);
    if(!fit && !clearBodyPose(model))return false;
    if(!fit && !WritePrivateProfileStringW(key.c_str(),L"BodyLean1",nullptr,path.c_str()))return false;
    return WritePrivateProfileStringW(key.c_str(),L"RiderFit1",fit?value:nullptr,path.c_str())!=0;
}
#endif
}

#pragma once
#include "trainer_world.h"
#include "../../shared/bike_rider_fit.h"
#include "../../vr/core/xr/height_measure.h"

namespace menyoo_vr {
inline int nativeStandingEyeCm() {
    wchar_t path[MAX_PATH];
    const auto n=GetEnvironmentVariableW(L"GTAVXR_VR_SETTINGS",path,MAX_PATH);
    const int cm=n && n<MAX_PATH ? GetPrivateProfileIntW(L"VR",L"eye_height_cm165",0,path) : 0;
    return gx_height::plausible(cm) ? cm : 0;
}
inline bool requestBikeRiderFit(unsigned model) {
    using Refit=int (__cdecl*)(unsigned);
    const auto bridge=GetModuleHandleW(L"gtavxr_native_openxr.dll");
    const auto refit=bridge ? reinterpret_cast<Refit>(GetProcAddress(bridge,"GtavxrPsvr2RefitBike1")) : nullptr;
    return refit && refit(model);
}
}

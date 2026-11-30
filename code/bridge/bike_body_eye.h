#pragma once

namespace native_xr {
// The companion asks for world eyes only while fitting a parked motorcycle.
inline std::atomic<uint64_t> bodyEyeRequest{0};
inline std::atomic<bool> bodyAuto{false}, bodyMenu{false};
inline std::atomic<int> bodyRevision{0};
inline std::atomic<unsigned> bodyHeld{0};
inline std::mutex bodyEyeMutex;
inline uint64_t bodyEyeMount=0,bodyEyeTick=0;
inline float bodyEyeWorld[3]{};
inline void record_body_eye(const GxViews& v){
    const auto mount=bodyEyeRequest.load(std::memory_order_relaxed);
    if(!mount || mount!=lastBikeMount.load() || !seatSeated.load())return;
    std::lock_guard<std::mutex> lock(bodyEyeMutex);
    for(int k=0;k<3;++k)bodyEyeWorld[k]=float(.5*(v.camera[0][12+k]+v.camera[1][12+k]));
    bodyEyeMount=mount;bodyEyeTick=GetTickCount64();
}
}

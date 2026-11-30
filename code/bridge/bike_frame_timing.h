#pragma once
#include <array>
#include <cstdint>

// Wall time across the public bridge boundaries. The spans include any GPU or
// runtime wait on the calling thread. One sample every eight rendered pairs.
namespace gx_bike {
struct FrameTiming {
    struct Bucket { unsigned count{}; std::array<double,4> sums{}; };
    std::array<Bucket,3> buckets{};
    int64_t began{},eyeStart[2]{},eyeEnd[2]{};

    void begin(uint64_t frame,bool world,int64_t now) {
        began=(world && frame%8==0) ? now : 0;
        eyeStart[0]=eyeStart[1]=eyeEnd[0]=eyeEnd[1]=0;
    }
    bool record(unsigned mode,int64_t ended,double frequency,std::array<double,4>& averages) {
        if (!began || mode>=buckets.size() || frequency<=0 ||
            eyeStart[0]<began || eyeEnd[0]<eyeStart[0] || eyeStart[1]<eyeEnd[0] ||
            eyeEnd[1]<eyeStart[1] || ended<eyeEnd[1]) return false;
        const int64_t ticks[]={eyeStart[0]-began,eyeStart[1]-eyeEnd[0],
            eyeEnd[0]-eyeStart[0]+eyeEnd[1]-eyeStart[1],ended-eyeEnd[1]};
        auto& bucket=buckets[mode];
        for (unsigned i=0;i<4;++i) bucket.sums[i]+=ticks[i]*1000./frequency;
        if (++bucket.count<16) return false;
        for (unsigned i=0;i<4;++i) averages[i]=bucket.sums[i]/bucket.count;
        bucket={};
        return true;
    }
};
}

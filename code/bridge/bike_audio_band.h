#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace gx_bike {
struct BassChannel { float amplitude=0, hz=0; };
struct BassFrame {
    BassChannel side[2]{};
    BassFrame forGrips(unsigned held) const {
        return {{held&1u ? side[0] : BassChannel{}, held&2u ? side[1] : BassChannel{}}};
    }
};

// The radio shares GTA's final stereo mix. With a station selected, generate
// engine feedback exclusively from normalized vehicle revs and throttle.
inline BassFrame engineRevs(float rpm,float throttle,float gain){
    if(!(rpm>0 && rpm<=1.2f && std::isfinite(throttle) && gain>0))return {};
    rpm=std::min(rpm,1.f);
    float load=std::clamp(std::abs(throttle),0.f,1.f);
    float hz=32.f+116.f*rpm;
    float amplitude=std::min(.65f,gain*(.018f+.15f*rpm+.14f*load*rpm));
    return {{ {amplitude,hz},{amplitude,hz} }};
}

enum class DrivingSource { Silent, Stereo, Revs };
inline DrivingSource drivingSource(bool enabled,bool radio,bool mixClear){
    if(!enabled)return DrivingSource::Silent;
    if(radio)return DrivingSource::Revs;
    return mixClear ? DrivingSource::Stereo : DrivingSource::Silent;
}
inline BassFrame drivingFrame(DrivingSource source,const BassFrame& stereo,float rpm,float throttle,float gain,unsigned grips){
    if(source==DrivingSource::Revs)return engineRevs(rpm,throttle,gain).forGrips(grips);
    if(source==DrivingSource::Stereo)return stereo.forGrips(grips);
    return {};
}

// 44.1 kHz stereo PCM. Filter before decimation, then measure each channel
// independently over a 61 ms Hann window with a 30 ms hop.
class StereoBass {
    static constexpr int size=128, decimation=21, bins=33;
    float window[size], coefficient[bins];
    float highPassMean[2]{}, low1[2]{}, low2[2]{}, samples[2][size]{};
    int cursor=0, filled=0, phase=0;
public:
    BassFrame lowBand{};
    StereoBass(){
        constexpr double tau=6.283185307179586;
        for(int i=0;i<size;++i)window[i]=float(.5-.5*std::cos(tau*i/(size-1)));
        for(int b=0;b<bins;++b)coefficient[b]=float(2*std::cos(tau*(32+6*b)/2100.));
    }
    bool push(int16_t left,int16_t right,BassFrame& frame){
        const float input[]={left/32768.f,right/32768.f};
        for(int h=0;h<2;++h){
            highPassMean[h]+=.0034f*(input[h]-highPassMean[h]);
            low1[h]+=.036f*(input[h]-highPassMean[h]-low1[h]);
            low2[h]+=.036f*(low1[h]-low2[h]);
        }
        if(++phase<decimation)return false;
        phase=0;
        for(int h=0;h<2;++h)samples[h][cursor]=low2[h];
        cursor=(cursor+1)%size;
        if(filled<size)++filled;
        if(filled<size || cursor%(size/2))return false;
        for(int h=0;h<2;++h){
            float weighted[size],best=0,low=0,moment=0;int peak=0;
            for(int i=0;i<size;++i)weighted[i]=samples[h][(cursor+i)%size]*window[i];
            for(int b=0;b<bins;++b){
                float x=0,y=0;
                for(float sample:weighted){float next=sample+coefficient[b]*x-y;y=x;x=next;}
                float power=x*x+y*y-coefficient[b]*x*y;
                if(b<=11 && power>0){low+=power;moment+=power*(32+6*b);}
                if(power>best){best=power;peak=b;}
            }
            // Independent 32-98 Hz energy and centroid, before road gain or
            // clipping. Correct overlap by bin spacing / Hann noise bandwidth.
            constexpr float weight=6.f*(size-1)/(1.5f*2100.f);
            lowBand.side[h]={std::sqrt(low*weight)*(4.f/(size-1)),low>0 ? moment/low : 0.f};
            float level=std::sqrt(best)*(4.f/(size-1));
            float amplitude=std::clamp((level-.002f)*4.f,0.f,.85f);
            frame.side[h]={amplitude,amplitude>0 ? float(32+6*peak) : 0.f};
        }
        return true;
    }
};
}

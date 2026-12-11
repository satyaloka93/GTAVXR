#pragma once
#include "../../code/shared/sense_channel.h"
#include <algorithm>
#include <cmath>

namespace gx_sense {
struct Trigger {
    int mode=0,position=0,power=0,hz=0;
    bool operator==(const Trigger&) const=default;
};
class Effects {
    uint32_t game=0,vehicle=0,gear=0,previousGrip=0,shotId=0,shotStamp=0,shiftStamp=0;
    bool fired=false,shifted=false;
    unsigned kind=0,hand=0,support=0;
    float shotLevel=0;
    double roadPhase[2]{},shotPhase[2]{};
public:
    void reset(){*this={};}
    void update(const Frame& f,uint32_t now){
        if(!f.game || now-f.tick>leaseMs){reset();return;}
        if(game!=f.game){reset();game=f.game;}
        if(vehicle!=f.vehicle || !(f.gripMask&2) || !f.strength)shifted=false;
        else if((previousGrip&2) && gear && f.gear && gear!=f.gear){
            shiftStamp=now;shifted=true;
        }
        previousGrip=f.gripMask;vehicle=f.vehicle;gear=f.gear;
        if(f.shotId && (f.shotId!=shotId || f.shotTick!=shotStamp) && now-f.shotTick<100 &&
           f.hand<2 && f.kind>=Single && f.kind<=Shotgun){
            shotId=f.shotId;shotStamp=f.shotTick;kind=f.kind;hand=f.hand;support=f.support;
            shotLevel=std::min(f.shotLevel,1000u)*.001f;fired=shotLevel>0;
            shotPhase[0]=shotPhase[1]=0;
        }
    }
    unsigned duration() const {return kind==Shotgun ? 115 : kind==Heavy ? 86 : kind==Automatic ? 31 : 49;}
    Trigger trigger(unsigned side,const Frame& f,uint32_t now) const {
        if(!game)return {};
        if(fired && side==hand && now-shotStamp<(kind==Shotgun ? 65u : duration())){
            int power=std::clamp(int(std::lround(shotLevel*(kind==Shotgun ? 8 : 6))),1,8);
            return {3,2,power,kind==Automatic ? 31 : kind==Shotgun ? 18 : 24};
        }
        if((f.gunMask&(1u<<side)) && f.gunPull)
            return {2,2,int(std::min(3u,f.gunPull)),0};
        if(side==0 && f.brakePull)return {5,1,int(std::min(6u,f.brakePull)),0};
        if(side==1 && vehicle && (f.gripMask&2) && f.strength){
            if(shifted && now-shiftStamp<72)return {3,2,int(std::min(8u,f.strength)),26};
            return {1,3,int(std::min(3u,f.strength)),0};
        }
        return {};
    }
    bool pcm(unsigned side,const Frame& f,uint32_t now,unsigned char (&out)[32]){
        if(!game)return false;
        constexpr double tau=6.283185307179586;
        const double road=(f.gripMask&(1u<<side)) ? std::min(f.level[side],1000u)*.001 : 0;
        const bool shot=fired && (side==hand || support) && now-shotStamp<duration();
        if(!road && !shot)return false;
        for(int i=0;i<32;++i){
            roadPhase[side]=std::fmod(roadPhase[side]+tau*std::min(f.hz[side],250u)/3000.,tau);
            double sample=road*std::sin(roadPhase[side]);
            if(shot){
                const double t=(now-shotStamp+i/3.)/duration();
                if(t<1){
                    const double hz=kind==Shotgun ? 55+70*(1-t) : kind==Automatic ? 157 : kind==Heavy ? 95 : 138;
                    shotPhase[side]=std::fmod(shotPhase[side]+tau*hz/3000.,tau);
                    sample+=shotLevel*(side==hand ? 1. : .48)*std::exp(-3*t)*
                        std::clamp(4*std::sin(shotPhase[side]),-1.,1.);
                }
            }
            out[i]=static_cast<unsigned char>(static_cast<int8_t>(std::lround(127*std::clamp(sample,-1.,1.))));
        }
        return true;
    }
};
}

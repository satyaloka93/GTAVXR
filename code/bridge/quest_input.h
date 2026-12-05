#pragma once
#include "input.h"

namespace gx_quest {
enum TapAction { NoAction, OpenMenu, SelectTrainer };
struct TrainerTap {
    bool ready=false,down=false,releaseChord=false;
    uint64_t pressAt=0,openAt=0;
    bool waiting()const{return openAt!=0;}

    TapAction update(GxInput& input,bool available,bool pressed,bool steam,bool visible,
                     uint64_t trainerRowAt,uint64_t now){
        if(!available){*this={};return NoAction;}
        // After focus or a controller reconnect, require a released sample before arming.
        if(!ready){ready=!pressed;return NoAction;}
        if(releaseChord){
            releaseChord=false;
            input.buttons&=~uint32_t(GX_LCLICK|GX_RCLICK);
            input.reserved|=GX_INPUT_BOTH_CLICKS;
            for(auto& stick:input.stick)stick[0]=stick[1]=0;
            return NoAction;
        }
        if(pressed && !down){pressAt=now;openAt=0;}
        const bool tap=!pressed && down && now-pressAt<=350;
        down=pressed;
        if(tap){
            openAt=visible ? 0 : now;
            if(steam){
                input.buttons|=GX_LCLICK|GX_RCLICK;
                input.reserved|=GX_INPUT_BOTH_CLICKS;
                for(auto& stick:input.stick)stick[0]=stick[1]=0;
                releaseChord=true;
            }else input.buttons|=GX_MENU;
            return OpenMenu;
        }
        if(!waiting())return NoAction;
        if(now-openAt>750 || input.buttons){openAt=0;return NoAction;}
        if(visible && trainerRowAt>=openAt && trainerRowAt<=now && now-trainerRowAt<=150){
            input.buttons|=GX_A;
            for(auto& stick:input.stick)stick[0]=stick[1]=0;
            openAt=0;
            return SelectTrainer;
        }
        return NoAction;
    }
};
}

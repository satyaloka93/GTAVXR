#pragma once
// PSVR2 Sense through SteamVR (always the Oculus Touch profile). Pure post-processing of one GxInput read;
// with psvr2=false it only derives GX_INPUT_BOTH_CLICKS, exactly as before, so other headsets are unchanged.
//   modifier            = left Triangle touch (secondary_touch) or SteamVR's dpad_shift (thumbrest touch) binding.
//   modifier + R3       = menu. Bare R3 is unchanged; an R3 already held when the modifier starts stays R3.
//   held L3 + R stick also shifts on Quest and Sense. Centered L3 keeps its usual action.
//   modifier + R stick  = D-pad: L3+R3 is held so the game's own stick-click D-pad chord picks the direction.
//                         The clicks appear only past 0.5 deflection (never the centred-sticks menu chord) and
//                         stay until the modifier lifts. Below that the right stick is zeroed so turning cannot fire.
//   menu (Create, etc.) = on SteamVR the game ignores Menu and opens its VR menu on L3+R3 released with centred
//                         sticks, so menu is replayed as exactly that chord while held.
#include "input.h"
#include <cmath>
namespace gx_psvr2 {
struct StealthFlick {
    bool armed=false;
    bool update(bool eligible,float x,float y){
        if(!eligible || !std::isfinite(x) || !std::isfinite(y)){armed=false;return false;}
        if(std::abs(x)<.30f && std::abs(y)<.30f){armed=true;return false;}
        if(!armed)return false;
        if(std::abs(x)>.50f || y>.50f){armed=false;return false;}
        if(y>-.72f)return false;
        armed=false;return true;
    }
};
// Only intercept a shifted right tilt when the rider reports a shotgun with a lamp.
struct WeaponLight {
    bool latched=false,captured=false;
    bool route(GxInput& in,bool eligible,bool shifted,bool capture=true){
        const float x=in.stick[1][0],y=in.stick[1][1];
        if(!eligible || !shifted || !std::isfinite(x) || !std::isfinite(y) ||
           x<(latched?.30f:.5f) || x<=std::abs(y)){
            latched=captured=false;return false;
        }
        const bool edge=!latched;latched=true;
        if(edge)captured=capture;
        if(!captured)return edge;
        in.stick[1][0]=in.stick[1][1]=0;
        in.buttons&=~uint32_t(GX_LCLICK|GX_RCLICK);
        return edge;
    }
};
struct CharacterWheel {
    bool selecting=false,moved=false,drain=false;
    // Bit 16 signals a held Down chord before a selection direction is available.
    // GTA's selector reads separate analog axes and commits on release.
    unsigned route(GxInput& in,bool eligible,bool open){
        if(!eligible){selecting=moved=drain=false;return 0;}
        float x=in.stick[1][0],y=in.stick[1][1];
        if(!std::isfinite(x)||!std::isfinite(y)||std::fabs(x)>1||std::fabs(y)>1){
            selecting=moved=drain=false;return 0;
        }
        const unsigned chord=GX_LCLICK|GX_RCLICK;
        const bool held=(in.buttons&chord)==chord && !(in.buttons&GX_MENU);
        const bool down=y<-.5f && -y>std::fabs(x);
        if(!held){
            drain|=selecting;selecting=moved=false;
            if(drain){drain=x*x+y*y>.09f;in.stick[1][0]=in.stick[1][1]=0;}
            return 0;
        }
        drain=false;
        // The script must keep acknowledging the same selector. A cut,
        // actor change or stale heartbeat must not keep synthesizing Down.
        if(!open)selecting=moved=false;
        else selecting=true;
        if(!selecting)return down ? 0x10000u : 0;
        in.stick[1][0]=0;in.stick[1][1]=-1;
        moved|=!down;
        if(!moved || x*x+y*y<=.09f)return 0x10000u;
        return 0x10000u|(unsigned(std::lround(x*127)+128)<<8)|unsigned(std::lround(-y*127)+128);
    }
};
struct Remap {
    bool r3Held=false,r3Menu=false,shiftLatch=false;
    bool clickShift=false,bothPressed=false,clickShiftSeen=false;
    bool menuSeen=false,shiftSeen=false; // one-time log lines
    void reset(){*this=Remap();}
    // clickHands: bit h = that hand's stick_click action is active and pressed.
    void apply(GxInput& out,bool psvr2,bool modifier,unsigned clickHands,bool quest=false,bool allowClickShift=true,bool filming=false){
        if(!psvr2 && !quest){bothPressed=clickShift=r3Held=r3Menu=shiftLatch=false;if(clickHands==3)out.reserved|=GX_INPUT_BOTH_CLICKS;return;}
        const bool r3=(out.buttons&GX_RCLICK)!=0;
        if(r3&&!r3Held)r3Menu=psvr2&&modifier&&!shiftLatch;
        r3Held=r3;if(!r3)r3Menu=false;
        if(r3Menu){out.buttons=(out.buttons&~uint32_t(GX_RCLICK))|GX_MENU;clickHands&=~2u;menuSeen=true;}
        // Keep the explicit menu gesture above, but a resting thumb or
        // pressing L3 while zooming must not turn video panning into D-pad.
        if(filming){modifier=false;allowClickShift=false;}
        const float rx=out.stick[1][0],ry=out.stick[1][1];
        const bool tilted=std::fabs(rx)>.5f || std::fabs(ry)>.5f;
        const bool l3=(out.buttons&GX_LCLICK)!=0;
        if(!l3)bothPressed=false;
        else if(r3 && !clickShift)bothPressed=true;
        if(!l3 || !allowClickShift || r3Menu)clickShift=false;
        else if(!bothPressed && !r3 && tilted && !(out.buttons&GX_MENU)){clickShift=true;clickShiftSeen=true;}
        if((!modifier && !clickShift) || r3Menu)shiftLatch=false;
        else if(tilted){shiftLatch=true;if(modifier)shiftSeen=true;}
        if((modifier || clickShift) && !r3Menu){
            if(shiftLatch){out.buttons|=GX_LCLICK|GX_RCLICK;clickHands=0;}
            else out.stick[1][0]=out.stick[1][1]=0;
        }
        if(clickHands==3)out.reserved|=GX_INPUT_BOTH_CLICKS;
        if(shiftLatch){out.buttons&=~uint32_t(GX_MENU);return;} // the D-pad shift owns the chord
        if(psvr2 && (out.buttons&GX_MENU)){
            out.buttons=(out.buttons&~uint32_t(GX_MENU))|GX_LCLICK|GX_RCLICK;out.reserved|=GX_INPUT_BOTH_CLICKS;
            out.stick[0][0]=out.stick[0][1]=out.stick[1][0]=out.stick[1][1]=0;
        }
    }
};
}

#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>
#include <mutex>
#include "input.h"

namespace gx_camera {
// Shared with MissionCamera in Psvr2Crouch.cs. The game thread identifies
// the actual view. XR samples between game ticks, including very short taps.
enum View : int { Off=0, OpenGlasses=1, Glasses=2, Phone=3, Video=4, CaseButton=5, ScriptedWalkLock=6, CaseScene=ScriptedWalkLock, ZoomOnly=7 };
enum Sample : int { Live=1, Press=2 };
class Input {
    std::mutex lock;
    std::atomic<bool> wanted{false};
    int view=Off;
    uint64_t requested=0, sampled=0, press=0;
    float axes[3]{};
    bool armed=false;
    // These two fields belong exclusively to the XR input thread.
    bool drainA=false, drainRT=false;
    void clearSample(){sampled=press=0;armed=false;}
    static bool fresh(uint64_t now,uint64_t stamp){
        return stamp && now>=stamp && now-stamp<=120;
    }
    static float axis(float f){
        return std::isfinite(f) && std::abs(f)<=1 && std::abs(f)>.12f ? f : 0.f;
    }
public:
    bool filming(uint64_t now){
        if(!wanted.load())return false;
        std::lock_guard<std::mutex> guard(lock);
        return view==Video && fresh(now,requested);
    }
    int poll(int next,float* out,uint64_t now){
        std::lock_guard<std::mutex> guard(lock);
        if(next<Off || next>ZoomOnly || !out)next=Off;
        if(next!=view || !fresh(now,requested))clearSample();
        view=next; requested=now;
        wanted.store(view!=Off);
        if(!out)return 0;
        out[0]=out[1]=out[2]=0;
        if(!view || !fresh(now,sampled))return 0;
        for(unsigned i=0;i<3;++i)out[i]=axes[i];
        const bool edge=fresh(now,press);
        press=0;
        return Live | (edge ? Press : 0);
    }
    bool route(GxInput& in,bool eligible,unsigned triggers,unsigned sticks,uint64_t now){
        const bool right=(in.active_hands&2)!=0;
        const bool tracked=right && (triggers&2) && std::isfinite(in.trigger[1]) &&
            in.trigger[1]>=0 && in.trigger[1]<=1;
        const bool a=(in.buttons&GX_A)!=0;
        const float rt=in.trigger[1];
        // Never release a held camera press into gameplay after a view change.
        if(drainA && right){drainA=a;in.buttons&=~unsigned(GX_A);}
        if(drainRT && tracked){drainRT=rt>.2f;in.trigger[1]=0;}
        if(!wanted.load())return false;
        std::lock_guard<std::mutex> guard(lock);
        // Snapmatic owns its shutter, navigation and right stick. Convert
        // only left Y to GTA's zoom direction while the preview is live.
        if(view==ZoomOnly){
            if(!eligible || !(sticks&in.active_hands&1) || !fresh(now,requested) ||
               (in.buttons&(GX_MENU|GX_LCLICK|GX_RCLICK|GX_B))){
                clearSample();return false;
            }
            sampled=now;
            axes[0]=axes[1]=0;
            axes[2]=-axis(in.stick[0][1]);
            in.stick[0][1]=0;
            return true;
        }
        // Only during a confirmed stationary scripted task. Let the game
        // keep B, look, and the scripted movement. A missed heartbeat fails open.
        if(view==ScriptedWalkLock){
            if(!eligible || !(sticks&in.active_hands&1) || (in.buttons&GX_MENU) ||
               !fresh(now,requested)){clearSample();return false;}
            sampled=now;
            axes[0]=in.stick[0][0];axes[1]=in.stick[0][1];axes[2]=0;
            in.stick[0][0]=in.stick[0][1]=0;
            return true;
        }
        // This observer never consumes B or sticks. The game script still owns
        // case selection. Retain a short press even between two script ticks.
        if(view==CaseButton){
            if(!eligible || !right || !fresh(now,requested) ||
               (in.buttons&(GX_MENU|GX_LCLICK|GX_RCLICK|GX_A|GX_X|GX_Y))){
                clearSample();return false;
            }
            if(!fresh(now,sampled))clearSample();
            sampled=now;
            axes[0]=axes[1]=axes[2]=0;
            const bool b=(in.buttons&GX_B)!=0;
            if(armed && b)press=now;
            armed=!b;
            return false;
        }
        if(!view || !eligible || !right || !fresh(now,requested) ||
           (in.buttons&GX_MENU) || (in.buttons&(GX_LCLICK|GX_RCLICK))==(GX_LCLICK|GX_RCLICK) ||
           (view!=Video && (in.buttons&(GX_LCLICK|GX_RCLICK|GX_B|GX_X|GX_Y)))){
            clearSample();return false;
        }
        if(!fresh(now,sampled))clearSample();
        sampled=now;
        const bool framing=view==Glasses || view==Video;
        axes[0]=framing && (sticks&2) ? axis(in.stick[1][0]) : 0;
        axes[1]=framing && (sticks&2) ? -axis(in.stick[1][1]) : 0;
        axes[2]=framing && (sticks&in.active_hands&1) ? -axis(in.stick[0][1]) : 0;
        if(framing){
            in.stick[1][0]=in.stick[1][1]=0;
            in.stick[0][1]=0;
        }
        // Video is automatic. It has no shutter. Leave ordinary phone A
        // navigation to the host and add RT as a separate shutter shortcut.
        if(view==Video)return true;
        const bool accept=view!=Phone && a;
        if(view!=Phone){drainA=a;in.buttons&=~unsigned(GX_A);}
        if(tracked){drainRT=rt>.2f;in.trigger[1]=0;}
        if(!tracked || (view==Phone && a)){armed=false;press=0;return true;}
        if(!a && rt<=.2f)armed=true;
        if(armed && (accept || rt>=.55f)){press=now;armed=false;}
        return true;
    }
    void reset(){
        poll(Off,nullptr,0);
        drainA=drainRT=false;
    }
};
}

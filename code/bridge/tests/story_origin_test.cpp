#include "../story_origin.h"
#include "../mission_camera.h"
#include <cassert>
#include <cstring>
#include <initializer_list>
namespace game105 {
#include "../../vr/core/core/steamvr_menu_gesture.h"
}
static GxInput sample(bool steam){
    GxInput in{};in.head_valid=1;in.active_hands=3;
    in.reserved=GX_INPUT_BOTH_CLICKS|(steam ? GX_INPUT_STEAMVR : 0);
    in.head.z=.12;in.reference.z=.44;
    return in;
}
int main(){
    for(bool steam:{false,true})for(unsigned dt:{8,11,16,23,33,49}){
        gx_camera::Input camera;float axes[3]{};
        gx_story::Origin origin;GxViews views{};float out[5]{};
        game105::gx_steam_menu::Gesture host;
        int triggers=0,done=0;
        views.camera[0][12]=1;views.camera[1][12]=2;
        for(unsigned t=1000;t<2100;t+=dt){
            auto in=sample(steam);
            // Walking into a display, B down, then held forward through the scene.
            in.stick[0][1]=1;
            if(t<1100)in.buttons=GX_B;
            bool scene=t>=1100 && t<1700;
            camera.poll(scene ? gx_camera::CaseScene : gx_camera::CaseButton,axes,t);
            assert(camera.route(in,true,3,3,t)==scene);
            assert(in.stick[0][1]==(scene ? 0 : 1));
            assert(in.buttons==(t<1100 ? GX_B : 0));
            origin.record(views,t);
            if(t<1700 && !done)origin.poll(t>1120?2:1,out,t);
            else origin.poll(0,nullptr,t);
            if(origin.input(in,true,t))++done;
            game105::GxInput runtime{};static_assert(sizeof(runtime)==sizeof(in));
            std::memcpy(&runtime,&in,sizeof(in));auto r=host.update(runtime,true,false,t);
            assert(r.gameButtons==(t<1100 ? GX_B : 0) && !(r.menuButtons&GX_MENU));
            if(r.recenter)++triggers;
        }
        assert(triggers==1 && done==1);
        assert(out[0]==1.5f && std::abs(out[3]-.32f)<.001);
        assert(!origin.poll(2,out,3100));
    }
    for(int kind=0;kind<8;++kind){
        gx_story::Recenter r;
        for(unsigned t=1;t<=400;++t){
            auto in=sample(true);
            switch(kind){
            case 0:in.buttons=GX_B;break;
            case 1:in.stick[0][1]=1;break;
            case 2:in.stick[1][0]=.45f;break;
            case 3:in.head_valid=0;break;
            case 4:in.active_hands=1;break;
            case 5:in.trigger[0]=.7f;break;
            case 6:in.reserved=0;break;
            case 7:in.buttons=GX_MENU;break;
            }
            auto before=in;
            assert(!r.apply(in,true,t) && !std::memcmp(&before,&in,sizeof(in)));
        }
    }
}

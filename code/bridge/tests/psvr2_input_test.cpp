// Host test for psvr2_input.h:  g++ -std=c++17 -I.. psvr2_input_test.cpp -o t && ./t
#include "../psvr2_input.h"
#include "../quest_input.h"
#include <cstdio>
#include <initializer_list>
#include <cstring>
#include <math.h>
namespace game105 {
#include "../../vr/core/core/steamvr_menu_gesture.h"
}
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static GxInput in(uint32_t buttons, float lx = 0, float ly = 0, float rx = 0, float ry = 0) {
    GxInput i{}; i.size = sizeof(i); i.version = 1; i.active_hands = 3; i.buttons = buttons;
    i.stick[0][0] = lx; i.stick[0][1] = ly; i.stick[1][0] = rx; i.stick[1][1] = ry; return i;
}
static unsigned clicks(uint32_t b) { return ((b & GX_LCLICK) ? 1u : 0u) | ((b & GX_RCLICK) ? 2u : 0u); }
static GxInput step(gx_psvr2::Remap& m, bool psvr2, bool mod, GxInput i) { m.apply(i, psvr2, mod, clicks(i.buttons)); return i; }

int main() {
    for(bool quest:{false,true})for(bool steam:{false,true}){
        gx_psvr2::Remap remap;gx_psvr2::CharacterWheel wheel;game105::gx_steam_menu::Gesture host;
        unsigned axes=0;uint64_t now=1000;
        auto replay=[&](unsigned buttons,float x,float y,bool open=false){
            GxInput raw=in(buttons,0,0,x,y);raw.head_valid=1;
            if(steam)raw.reserved|=GX_INPUT_STEAMVR;
            // Both click actions are bound even when R3 is physically released.
            remap.apply(raw,!quest,false,3,quest);
            axes=wheel.route(raw,true,open);
            game105::GxInput input;
            static_assert(sizeof(input)==sizeof(raw),"bridge/host input layout");
            std::memcpy(&input,&raw,sizeof(raw));now+=16;
            auto routed=host.update(input,true,false,now);
            CHECK(!routed.recenter && !(routed.menuButtons&GX_MENU));
            if(wheel.selecting)CHECK(raw.stick[1][0]==0 && raw.stick[1][1]==-1);
            return routed.gameButtons;
        };
        const unsigned chord=GX_LCLICK|GX_RCLICK;
        replay(0,0,0);
        replay(GX_LCLICK,0,0);now+=250;
        CHECK(replay(GX_LCLICK,0,0)==GX_LCLICK && !remap.clickShift);
        // The native arbiter can consume the transition frame and must then pass the chord.
        replay(GX_LCLICK,0,-1);
        CHECK(replay(GX_LCLICK,0,-1)==chord && remap.clickShift && axes==0x10000);
        CHECK(replay(GX_LCLICK,0,0,true)==chord);
        CHECK(replay(GX_LCLICK,-1,0,true)==chord && axes==0x10180);
        CHECK(replay(GX_LCLICK,0,1,true)==chord && axes==0x18001);
        CHECK(replay(GX_LCLICK,1,0,true)==chord && axes==0x1ff80);
        CHECK(replay(GX_LCLICK,0,-1,true)==chord && axes==0x180ff);
        CHECK(replay(0,1,0)==0 && axes==0 && !remap.clickShift);
        replay(0,0,0);
        replay(chord,0,0);
        replay(chord,1,0);
        replay(GX_LCLICK,1,0);
        CHECK(!remap.clickShift); // releasing a real R3 ends its two-click chord
    }
    for(bool quest:{false,true})for(bool realClicks:{false,true}){
        gx_psvr2::Remap remap;gx_psvr2::CharacterWheel wheel;
        auto route=[&](float x,float y,bool held,bool opened){
            GxInput sample=in(realClicks && held ? GX_LCLICK|GX_RCLICK : 0,0,0,x,y);
            remap.apply(sample,!quest,!realClicks && held,clicks(sample.buttons),quest);
            unsigned axes=wheel.route(sample,true,opened);
            if(wheel.selecting)CHECK(sample.stick[1][0]==0 && sample.stick[1][1]==-1);
            if(!held)CHECK(!axes && sample.stick[1][0]==0 && sample.stick[1][1]==0);
            return axes;
        };
        CHECK(route(0,1,true,false)==0);
        CHECK(route(0,-1,true,false)==0x10000);
        CHECK(route(0,-1,true,true)==0x10000);
        CHECK(route(0,0,true,true)==0x10000);
        CHECK(route(-1,0,true,true)==0x10180); // Michael
        CHECK(route(0,1,true,true)==0x18001);  // Franklin
        CHECK(route(1,0,true,true)==0x1ff80);  // Trevor
        CHECK(route(0,-1,true,true)==0x180ff);
        CHECK(route(1,0,false,false)==0);
        CHECK(route(0,0,false,false)==0);
        CHECK(route(-1,0,true,false)==0);
        CHECK(route(0,-1,true,false)==0x10000);
        CHECK(route(0,-1,true,true)==0x10000);
        CHECK(route(1,0,true,true)==0x1ff80);
        CHECK(route(1,0,true,false)==0 && !wheel.selecting && !wheel.moved);
        CHECK(route(0,-1,true,false)==0x10000 && !wheel.selecting);
        CHECK(route(0,-1,true,true)==0x10000 && !wheel.moved);
        GxInput canceled=in(GX_LCLICK|GX_RCLICK,0,0,.6f,.5f);
        CHECK(!wheel.route(canceled,false,true) && !wheel.selecting);
        CHECK(canceled.stick[1][0]==.6f && canceled.stick[1][1]==.5f);
    }
    {
        gx_psvr2::StealthFlick flick;
        CHECK(!flick.update(true,0,-1)); // already deflected at startup
        CHECK(!flick.update(true,0,0) && flick.update(true,.1f,-.8f));
        CHECK(!flick.update(true,0,-1) && !flick.update(true,0,-.4f) && !flick.update(true,0,-1));
        CHECK(!flick.update(true,0,0) && flick.update(true,0,-1));
        CHECK(!flick.update(true,0,0) && !flick.update(true,.8f,-.8f) && !flick.update(true,0,-1));
        CHECK(!flick.update(true,0,0) && !flick.update(false,0,-1) && !flick.update(true,0,-1));
    }
    // Other headsets: every button/stick combination passes through untouched, even with the modifier
    // action reporting true (it is never read off-PSVR2, but the policy must not depend on that).
    {
        gx_psvr2::Remap m;
        const uint32_t all[] = {0, GX_A, GX_B, GX_X, GX_Y, GX_LCLICK, GX_RCLICK, GX_MENU, GX_LCLICK | GX_RCLICK,
                                GX_MENU | GX_X, GX_RCLICK | GX_MENU, GX_A | GX_B | GX_X | GX_Y | GX_LCLICK | GX_RCLICK | GX_MENU};
        for (uint32_t b : all) for (int mod = 0; mod < 2; ++mod) {
            GxInput i = in(b, .3f, -.7f, .9f, -.2f), o = step(m, false, mod != 0, i);
            CHECK(o.buttons == i.buttons);
            CHECK(std::memcmp(o.stick, i.stick, sizeof i.stick) == 0);
            CHECK(((o.reserved & GX_INPUT_BOTH_CLICKS) != 0) == ((b & (GX_LCLICK | GX_RCLICK)) == (GX_LCLICK | GX_RCLICK)));
        }
        CHECK(!m.menuSeen && !m.shiftSeen);
    }
    // PSVR2 without the modifier: ordinary input unchanged.
    {
        gx_psvr2::Remap m;
        GxInput o = step(m, true, false, in(GX_A | GX_RCLICK, .5f, .5f, .8f, 0));
        CHECK(o.buttons == (GX_A | GX_RCLICK) && o.stick[1][0] == .8f && !(o.reserved & GX_INPUT_BOTH_CLICKS));
        o = step(m, true, false, in(GX_LCLICK | GX_RCLICK));
        CHECK(o.buttons == (GX_LCLICK | GX_RCLICK) && (o.reserved & GX_INPUT_BOTH_CLICKS)); // real L3+R3 menu chord
    }
    // PSVR2 Create (menu action): replayed as L3+R3 with centred sticks while held; release clears it.
    {
        gx_psvr2::Remap m;
        GxInput o = step(m, true, false, in(GX_MENU, .4f, .4f, .6f, .6f));
        CHECK(o.buttons == (GX_LCLICK | GX_RCLICK) && (o.reserved & GX_INPUT_BOTH_CLICKS));
        CHECK(o.stick[0][0] == 0 && o.stick[0][1] == 0 && o.stick[1][0] == 0 && o.stick[1][1] == 0);
        o = step(m, true, false, in(0));
        CHECK(o.buttons == 0 && !(o.reserved & GX_INPUT_BOTH_CLICKS));
    }
    // PSVR2 modifier + R3 with centred stick: menu chord, logged once; releasing R3 ends it.
    {
        gx_psvr2::Remap m;
        GxInput o = step(m, true, true, in(0));
        CHECK(o.buttons == 0);
        o = step(m, true, true, in(GX_RCLICK));
        CHECK(o.buttons == (GX_LCLICK | GX_RCLICK) && (o.reserved & GX_INPUT_BOTH_CLICKS) && m.menuSeen);
        o = step(m, true, true, in(0));
        CHECK(o.buttons == 0);
    }
    // R3 held before the modifier stays R3.
    {
        gx_psvr2::Remap m;
        step(m, true, false, in(GX_RCLICK));
        GxInput o = step(m, true, true, in(GX_RCLICK));
        CHECK(o.buttons == GX_RCLICK && !m.menuSeen);
    }
    // PSVR2 modifier + right stick: zeroed below 0.5, then L3+R3 held with the stick passed through, without
    // the both-clicks menu flag, until the modifier lifts; centring the stick mid-hold keeps the latch.
    {
        gx_psvr2::Remap m;
        GxInput o = step(m, true, true, in(GX_A, 0, 0, .3f, 0));
        CHECK(o.stick[1][0] == 0 && o.buttons == GX_A); // no turn while selecting
        o = step(m, true, true, in(0, 0, 0, 0, .9f));
        CHECK(o.buttons == (GX_LCLICK | GX_RCLICK) && o.stick[1][1] == .9f && m.shiftSeen);
        CHECK(!(o.reserved & GX_INPUT_BOTH_CLICKS));
        o = step(m, true, true, in(0));
        CHECK(o.buttons == (GX_LCLICK | GX_RCLICK) && !(o.reserved & GX_INPUT_BOTH_CLICKS));
        o = step(m, true, true, in(GX_RCLICK, -.8f, 0, -.9f, 0)); // physical R3 during the shift is not menu
        CHECK(o.buttons == (GX_LCLICK | GX_RCLICK) && o.stick[1][0] == -.9f && o.stick[0][0] == -.8f);
        o = step(m, true, false, in(0, 0, 0, .9f, 0));
        CHECK(o.buttons == 0 && o.stick[1][0] == .9f); // modifier lifted: turning back
    }
    // Create during an active D-pad shift does not open the menu.
    {
        gx_psvr2::Remap m;
        step(m, true, true, in(0, 0, 0, .9f, 0));
        GxInput o = step(m, true, true, in(GX_MENU, 0, 0, .9f, 0));
        CHECK(o.buttons == (GX_LCLICK | GX_RCLICK));
        CHECK(!(o.reserved & GX_INPUT_BOTH_CLICKS));
    }
    // Quest's thumbrest shifts the right stick in all four directions. R3 is independent.
    for(unsigned axis=0;axis<2;++axis)for(float direction:{-1.f,1.f}){
        gx_psvr2::Remap map;
        auto neutral=in(0,.4f,0,.25f,.25f);map.apply(neutral,false,true,3,true);
        CHECK(!neutral.buttons && neutral.stick[1][0]==0 && neutral.stick[1][1]==0);
        auto shifted=in(0,.4f,0);shifted.stick[1][axis]=direction;map.apply(shifted,false,true,3,true);
        CHECK(shifted.buttons==(GX_LCLICK|GX_RCLICK) && shifted.stick[1][axis]==direction &&
              shifted.stick[0][0]==.4f && !(shifted.reserved&GX_INPUT_BOTH_CLICKS));
        auto released=in(GX_RCLICK,0,0,.9f,0);map.apply(released,false,false,3,true);
        CHECK(released.buttons==GX_RCLICK && released.stick[1][0]==.9f && !map.menuSeen);
    }
    for(bool steam:{false,true}){
        gx_quest::TrainerTap menu;
        auto sample=[&](uint64_t t,bool down,bool visible,uint64_t entry,bool active=true){
            auto input=in(0);auto action=menu.update(input,active,down,steam,visible,entry,t);
            if(action==gx_quest::OpenMenu)CHECK(input.buttons==uint32_t(steam ? GX_LCLICK|GX_RCLICK : GX_MENU));
            if(action==gx_quest::SelectTrainer)CHECK(input.buttons==GX_A);
            return action;
        };
        CHECK(sample(100,false,false,0)==gx_quest::NoAction);
        CHECK(sample(110,true,false,0)==gx_quest::NoAction);
        CHECK(sample(210,false,false,0)==gx_quest::OpenMenu);
        CHECK(sample(225,false,false,0)==gx_quest::NoAction);
        CHECK(sample(240,false,true,120)==gx_quest::NoAction); // unrelated old menu
        CHECK(sample(260,false,true,250)==gx_quest::SelectTrainer);
        CHECK(sample(280,false,true,270)==gx_quest::NoAction);
        sample(300,true,true,0);CHECK(sample(375,false,true,350)==gx_quest::OpenMenu);
        CHECK(!menu.waiting());sample(395,false,false,0);
        sample(410,true,false,0);CHECK(sample(900,false,false,0)==gx_quest::NoAction);
        sample(920,true,false,0);sample(940,true,false,0,false);
        CHECK(sample(960,false,false,0)==gx_quest::NoAction);
    }
    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures != 0;
}

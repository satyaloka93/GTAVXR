#include "../mission_camera.h"
#include "../psvr2_input.h"
#include <cassert>
using namespace gx_camera;
int main(){
    Input input; float axes[3]; GxInput pad{};
    pad.active_hands=3;pad.stick[0][1]=.8f;pad.stick[1][0]=-.4f;pad.stick[1][1]=.5f;
    auto sample=[&](int t,unsigned b,bool eligible=true){
        pad.buttons=b;
        assert(!input.route(pad,eligible,3,3,t));
        assert(pad.buttons==b && pad.stick[0][1]==.8f);
        assert(pad.stick[1][0]==-.4f && pad.stick[1][1]==.5f);
    };
    for(int view:{int(Video),int(ZoomOnly)}){
        for(float zoom:{1.f,-1.f,.1f,0.f}){
            Input camera;
            assert(!camera.poll(view,axes,100));
            GxInput frame=pad;
            frame.buttons=GX_A;frame.trigger[1]=.87f;frame.stick[0][0]=.34f;
            frame.stick[0][1]=zoom;
            assert(camera.route(frame,true,3,3,104));
            assert(camera.poll(view,axes,108)==Live);
            assert(axes[2]==(std::abs(zoom)>.12f ? -zoom : 0.f));
            assert(frame.stick[0][1]==0 && frame.stick[0][0]==.34f);
            assert(frame.buttons==GX_A && frame.trigger[1]==.87f);
            if(view==ZoomOnly)assert(frame.stick[1][0]==-.4f && frame.stick[1][1]==.5f && !axes[0] && !axes[1]);
            else assert(!frame.stick[1][0] && !frame.stick[1][1] && axes[0]==-.4f && axes[1]==-.5f);
            frame=pad;
            assert(!camera.route(frame,false,3,3,111) && frame.stick[0][1]==.8f);
            assert(!camera.poll(view,axes,112) && !axes[2]);
            assert(!camera.route(frame,true,3,3,240) && frame.stick[0][1]==.8f);
            assert(!camera.poll(Off,axes,241) && !camera.route(frame,true,3,3,242));
        }
    }
    auto poll=[&](int t){return input.poll(CaseButton,axes,t);};
    assert(!poll(1));
    sample(2,GX_B);assert(poll(3)==Live);
    sample(4,0);sample(5,GX_B);sample(6,0);
    assert(poll(8)==(Live|Press));assert(poll(9)==Live);
    sample(10,GX_B);assert(poll(11)==(Live|Press));
    sample(12,GX_B);assert(poll(13)==Live);
    sample(14,0);sample(15,GX_B);sample(16,GX_B,false);assert(!poll(17));
    sample(18,GX_B);assert(poll(19)==Live);
    sample(20,0);sample(21,GX_B);assert(!poll(160));
    sample(161,0);sample(162,GX_B);assert(!input.poll(Video,axes,163));
    pad.buttons=0;assert(input.route(pad,true,3,3,164));
    assert(input.poll(Video,axes,165)==Live && axes[0]==-.4f && axes[1]==-.5f && axes[2]==-.8f);
    assert(pad.stick[0][1]==0 && pad.stick[1][0]==0 && pad.stick[1][1]==0);
    for(int sense=0;sense<2;++sense){
        gx_psvr2::Remap remap;
        const unsigned now=166+4*sense;assert(input.filming(now));
        pad.buttons=GX_LCLICK;pad.stick[1][0]=.95f;pad.stick[0][1]=-.8f;
        remap.apply(pad,sense,true,1,!sense,true,true);
        assert(!remap.shiftLatch && input.route(pad,true,3,3,now));
        assert(input.poll(Video,axes,now+1)==Live && axes[0]==.95f && axes[2]==.8f);
        pad.buttons=GX_LCLICK|GX_RCLICK;
        assert(!input.route(pad,true,3,3,now+2));
        pad.buttons=0;pad.stick[1][0]=.95f;
        remap.apply(pad,sense,true,0,!sense,true,false);
        assert(remap.shiftLatch);
    }
    assert(!input.filming(310));
    assert(!input.poll(CaseScene,axes,320));
    pad.buttons=GX_B;pad.stick[0][0]=-.6f;pad.stick[0][1]=.8f;pad.stick[1][0]=.5f;
    assert(input.route(pad,true,3,3,321));
    assert(pad.buttons==GX_B && !pad.stick[0][0] && !pad.stick[0][1] && pad.stick[1][0]==.5f);
    assert(input.poll(CaseScene,axes,322)==Live && axes[0]==-.6f && axes[1]==.8f);
    pad.stick[0][1]=.8f;pad.stick[1][0]=-.4f;pad.stick[1][1]=.5f;
    sample(323,GX_MENU);sample(324,0,false);sample(445,0);
    assert(!poll(446));sample(447,0);sample(448,GX_B);
    assert(poll(449)==(Live|Press) && !axes[0] && !axes[1]);
    input.reset();pad.buttons=GX_B;assert(!input.route(pad,true,3,3,166) && pad.buttons==GX_B);
}

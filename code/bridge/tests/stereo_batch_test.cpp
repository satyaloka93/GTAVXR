// Pass the test-only forwarder directory for WARP, or the real forwarder
// directory and DLSS directory for an isolated hardware run. No OpenXR runtime.
#include "../session.h"
#include <filesystem>
#include <fstream>
#include <memory>
#include <cstdio>
using namespace native_xr;
namespace fs=std::filesystem;

static int acquired=0,released=0,waited=0;
static bool failRight=false,timeoutRight=false,timeoutPanel=false;
static XrSwapchain handle(unsigned eye){return reinterpret_cast<XrSwapchain>(uintptr_t(eye+1));}
static XrResult XRAPI_PTR acquire(XrSwapchain s,const XrSwapchainImageAcquireInfo*,uint32_t* i){
    if(failRight && s==handle(1))return XR_ERROR_RUNTIME_FAILURE;
    *i=0;++acquired;return XR_SUCCESS;
}
static XrResult XRAPI_PTR waitImage(XrSwapchain s,const XrSwapchainImageWaitInfo*){
    if(timeoutPanel && s==handle(3))return XR_TIMEOUT_EXPIRED;
    if(timeoutRight && s==handle(1))return XR_TIMEOUT_EXPIRED;
    ++waited;return XR_SUCCESS;
}
static XrResult XRAPI_PTR release(XrSwapchain,const XrSwapchainImageReleaseInfo*){++released;return XR_SUCCESS;}
static ID3D11Texture2D* hudTexture{};
static int hudSide=0,destructions=0;
static XrResult XRAPI_PTR createPanel(XrSession,const XrSwapchainCreateInfo* sw,XrSwapchain* out){
    if(sw->width!=512 || sw->height!=172)return XR_ERROR_RUNTIME_FAILURE;
    *out=handle(3);return XR_SUCCESS;
}
static XrResult XRAPI_PTR enumeratePanel(XrSwapchain,uint32_t cap,uint32_t* n,XrSwapchainImageBaseHeader* images){
    *n=1;if(cap)reinterpret_cast<XrSwapchainImageD3D11KHR*>(images)->texture=hudTexture;
    return XR_SUCCESS;
}
static XrResult XRAPI_PTR destroyPanel(XrSwapchain){++destructions;return XR_SUCCESS;}
static XrResult XRAPI_PTR endFrame(XrSession,const XrFrameEndInfo* info){
    hudSide=0;
    for(unsigned i=0;i<info->layerCount;++i){
        const auto* l=info->layers[i];
        if(l->type!=XR_TYPE_COMPOSITION_LAYER_QUAD)continue;
        auto* q=reinterpret_cast<const XrCompositionLayerQuad*>(l);
        if(q->subImage.swapchain==handle(3) && q->eyeVisibility==XR_EYE_VISIBILITY_BOTH)
            hudSide=q->pose.position.x<0?1:2;
    }
    return XR_SUCCESS;
}
int wmain(int argc,wchar_t** argv) try{
    demand(argc==2 || argc==3,"test-only directory or forwarder and DLSS directories");
    const bool hw=argc==3;
    const auto dir=fs::temp_directory_path()/(L"gtavxr-batch-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    demand(fs::create_directory(dir) && SetEnvironmentVariableW(L"LOCALAPPDATA",dir.c_str()),"temp");
    SetEnvironmentVariableW(L"GTAVXR_VR_SETTINGS",nullptr);
    if(!hw)std::ofstream(dir/L"nvngx_dlss.dll")<<"test marker";
    auto ptr=std::make_unique<Session>();
    auto& x=*ptr;
    x.width=hw?1536:256;x.height=hw?1536:256;
    const unsigned rw=hw?1024:256;
    x.chainDataDir=dir.wstring();x.compact_logging=true;
    x.api.AcquireSwapchainImage=acquire;x.api.WaitSwapchainImage=waitImage;
    x.api.ReleaseSwapchainImage=release;x.api.EndFrame=endFrame;
    x.log=[](const std::string& s){if(s.find("EYE_CHAIN")!=std::string::npos)puts(s.c_str());};
    demand(SUCCEEDED(D3D11CreateDevice(nullptr,hw?D3D_DRIVER_TYPE_HARDWARE:D3D_DRIVER_TYPE_WARP,nullptr,
        0,nullptr,0,D3D11_SDK_VERSION,&x.device,nullptr,&x.context)),"device");
    auto& chain=x.eyeChain;
    chain.log=x.log;
    GxEyeChainConfig config{sizeof(config),1,rw,rw,x.width,x.height,1,0,0,0,hw?argv[2]:dir.c_str(),argv[1]};
    demand(!chain.configure(x.device.Get(),x.context.Get(),config,x.chainDataDir,x.chainDataDir),"chain");
    ComPtr<ID3D11Texture2D> game,z,eyes[2],readback;
    D3D11_TEXTURE2D_DESC d{};
    d.Width=d.Height=rw;d.ArraySize=d.MipLevels=d.SampleDesc.Count=1;
    d.BindFlags=D3D11_BIND_SHADER_RESOURCE;d.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
    auto texture=[&](auto& t){demand(SUCCEEDED(x.device->CreateTexture2D(&d,nullptr,&t)),"texture");};
    texture(game);d.Format=DXGI_FORMAT_R32_TYPELESS;texture(z);
    std::vector<float> depths(rw*rw,.2f);
    x.context->UpdateSubresource(z.Get(),0,nullptr,depths.data(),4*rw,0);
    d.Width=x.width;d.Height=x.height;d.BindFlags=D3D11_BIND_RENDER_TARGET;d.Format=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    for(unsigned i:{0,1}){
        texture(eyes[i]);x.eyes[i].swap=handle(i);
        x.eyes[i].images={{XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR,nullptr,eyes[i].Get()}};
    }
    d.BindFlags=0;d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;texture(readback);
    auto hash=[&](unsigned i){
        x.context->CopyResource(readback.Get(),eyes[i].Get());
        D3D11_MAPPED_SUBRESOURCE m{};
        demand(SUCCEEDED(x.context->Map(readback.Get(),0,D3D11_MAP_READ,0,&m)),"read");
        uint64_t h=14695981039346656037ULL;
        for(unsigned j=0;j<x.height;j++){
            auto row=static_cast<unsigned char*>(m.pData)+m.RowPitch*j;
            for(unsigned k=0;k<x.width*4;k++)h=(h^row[k])*1099511628211ULL;
        }
        x.context->Unmap(readback.Get(),0);return h;
    };
    std::vector<unsigned> pixels(rw*rw);
    int finals=0;
    x.finalWorldImage=[&](ID3D11Texture2D* t,unsigned e){
        demand(x.eyes[e].acquired && x.eyes[e].waited && t==eyes[e].Get() && e==finals++,"final image order");
    };
    auto begin=[&](bool batch){
        demand(acquired==released && waited==released && !chain.staged(),"leaked image");
        acquired=waited=released=finals=0;x.copied=0;x.begun=x.visible=true;
        ++x.frame;++x.generation;x.reset_frame_presentation();gx_graphics::stereoBatch().store(batch);
    };
    auto eye=[&](unsigned i,bool depth=true,bool reset=true,bool stale=false){
        // The game is allowed to reuse one texture for the two eyes.
        for(unsigned j=0;j<pixels.size();j++)pixels[j]=(i?0xff802010u:0xff104080u)+(j%70)*0x010101u;
        x.context->UpdateSubresource(game.Get(),0,nullptr,pixels.data(),4*rw,0);
        GxEyeGuides g{sizeof(g),1};g.eye=i;g.generation=x.generation-stale;g.frame=x.frame;
        g.render_width=g.render_height=rw;g.reset=reset;g.jitter_px[0]=i?.25f:-.25f;
        for(int j:{0,5,10,15})g.clip_from_rel[j]=g.rel_from_clip[j]=g.prev_clip_from_rel[j]=1;
        if(!x.panel)chain.guides(&g,depth?z.Get():nullptr);
        x.capture(x.frame,x.generation,i,game.Get());
    };
    auto pair=[&](bool batch){
        const unsigned pairsBefore=chain.batchedPairs,singlesBefore=chain.singleEyes;
        begin(batch);eye(0);
        demand(chain.staged()==batch && acquired==!batch && released==!batch,"left ownership");
        gx_graphics::stereoBatch().store(!batch);
        eye(1);
        demand(finals==2 && released==2 && !chain.staged(),"pair completion");
        demand(chain.batchedPairs==pairsBefore+unsigned(batch) && chain.singleEyes==singlesBefore+(batch?0:2),"submission counts");
        GxEyeChainStatus st{};chain.status(st);demand(st.state==gx_eye_chain::CHAIN,"unexpected fallback");
        return std::array<uint64_t,2>{hash(0),hash(1)};
    };
    gx_graphics::percent().store(85);gx_graphics::wide().store(2);
    const auto reference=pair(false);
    demand(reference[0]!=reference[1] && pair(true)==reference,"eye mismatch");
    begin(true);eye(0);x.finish(0,0,true);
    demand(acquired==0 && !chain.staged(),"cancel");
    begin(true);eye(0);failRight=true;
    bool failed=false;try{eye(1);}catch(const std::exception&){failed=true;}failRight=false;
    demand(failed && acquired==1 && released==1 && !chain.staged(),"right acquisition failure");
    begin(true);eye(0);timeoutRight=true;
    failed=false;try{eye(1);}catch(const std::exception&){failed=true;}timeoutRight=false;
    demand(failed && acquired==2 && released==1 && !chain.staged() && !x.eyes[0].acquired && !x.eyes[1].waited,"timeout");
    x.release_frame_images();
    demand(released==2,"cleanup after timeout");
    begin(true);eye(0);eye(1,true,true,true);
    demand(hash(0)!=hash(1) && finals==2 && acquired==released,"stale guides");
    begin(true);eye(0);eye(1,false);
    demand(hash(0)!=hash(1) && finals==2 && acquired==released,"missing depth pair");
    begin(true);x.panel=true;x.panelEye.swap=handle(2);x.panelWidth=x.panelHeight=rw;
    ComPtr<ID3D11Texture2D> menu;d.Width=d.Height=rw;d.Usage=D3D11_USAGE_DEFAULT;d.CPUAccessFlags=0;d.BindFlags=D3D11_BIND_RENDER_TARGET;
    texture(menu);x.panelEye.images={{XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR,nullptr,menu.Get()}};
    eye(0);eye(1);demand(!chain.staged() && acquired==1 && released==1 && !finals,"menu");
    demand(pair(true)==reference,"return to world");
    for(int i=0;i<16;i++){
        begin(i%3!=0);eye(0,true,false);eye(1,true,false);
        demand(finals==2 && released==2 && !chain.staged(),"ring wrap");
    }
    demand(pair(true)==reference && pair(false)==reference,"after ring wrap");
    // Exercise the compact path with real D3D11 timestamps and identical images.
    LARGE_INTEGER hz{};QueryPerformanceFrequency(&hz);
    auto& p=x.pacing;
    p.init(hz.QuadPart,x.device.Get());
    demand(p.enabled && p.gpuEnabled,"pacing support");
    x.state=XR_SESSION_STATE_FOCUSED;x.timing.predictedDisplayPeriod=11111111;
    x.frame=41;
    for(auto& view:x.rendered)view.pose.orientation.w=1;
    for(unsigned i=0;i<20;++i){
        begin(true);
        p.beginWait(p.now());p.mark(StartupPacing::Setup);p.open(x.context.Get(),x.frame,true);
        eye(0);
        if(!i){
            demand(p.active!=nullptr,"sampled cancellation");
            x.finish(0,0,true);
            demand(!p.active && p.n.skipped==1 && !p.previous,"cancelled timing");
            continue;
        }
        eye(1);
        x.finish(x.frame,x.generation);
        demand(hash(0)==reference[0] && hash(1)==reference[1],"timed eye mismatch");
    }
    demand(p.n.frames==19 && p.n.pairs==19 && p.n.intervals==18 && p.n.gpu>=1 && !p.n.invalid,
        "batched timing");
    printf("PASS sampled queue spans left %.3f to-right %.3f pair %.3f ms\n",p.n.queue[0]/p.n.gpu,p.n.queue[1]/p.n.gpu,p.n.queue[2]/p.n.gpu);
    auto& hud=x.timingPanel;
    ComPtr<ID3D11Texture2D> timingTexture;
    d.Width=hud.W;d.Height=hud.H;d.Format=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    texture(timingTexture);hudTexture=timingTexture.Get();
    x.api.CreateSwapchain=createPanel;x.api.EnumerateSwapchainImages=enumeratePanel;
    x.api.DestroySwapchain=destroyPanel;
    x.head_space=reinterpret_cast<XrSpace>(1);x.prepare_timing_panel();
    demand(hud.swap && !hud.failed && !hud.uploaded,"hud creation");
    const auto setting=gx_graphics::configureOverlay;
    demand(setting(-1)==0 && setting(3)==-1,"hud default");
    auto show=[&](int side,unsigned copies){
        begin(true);
        p.beginWait(p.now());p.mark(StartupPacing::Setup);p.open(x.context.Get(),x.frame,true);
        eye(0);eye(1);x.finish(x.frame,x.generation);
        demand(hudSide==side && unsigned(acquired)==copies && acquired==released,"layer side / reuse");
        demand(hash(0)==reference[0] && hash(1)==reference[1],"hud changed eyes");
    };
    p.display={89.9,11.12,11.96,8.1,3.81,.21,1};
    show(0,2);
    demand(setting(1)==1 && GetPrivateProfileIntW(L"Graphics",L"PerformanceOverlay",0,gx_graphics::settingsFile().c_str())==1,"persist");
    show(1,3);show(1,2);
    demand(hud.uploaded && hud.pixels,"hud paint");
    if(GetEnvironmentVariableW(L"GTAVXR_HUD_TEST_PREVIEW",nullptr,0)){
        std::ofstream preview("hud-preview.bgra",std::ios::binary);
        preview.write(static_cast<char*>(hud.pixels),hud.W*hud.H*4);
    }
    demand(setting(2)==2,"right");
    show(2,2);x.uiMaxLayers=1;show(0,2);x.uiMaxLayers=16;
    p.display.revision++;
    XrCompositionLayerQuad qhud{XR_TYPE_COMPOSITION_LAYER_QUAD};
    timeoutPanel=true;
    demand(!x.timing_layer(qhud,2) && hud.acquired && !hud.waited && !hud.failed,"hud pending");
    timeoutPanel=false;
    demand(x.timing_layer(qhud,2) && !hud.acquired && hud.revision==2 && acquired==released,"hud resumed");
    GxOverlay menuState{};
    menuState.size=sizeof(menuState);menuState.visible=1;menuState.version=3;
    x.set_overlay(menuState);show(2,2);
    demand(p.n.group[StartupPacing::Menu].frames==1,"Trainer attribution");
    menuState.version=2;menuState.row_count=8;x.set_overlay(menuState);
    // Keep the wheel texture resident, so this pass only exercises composition.
    x.overlayEye.swap=handle(4);x.overlayUploaded=true;
    x.overlayRevision=menuState.revision;show(2,2);
    demand(p.n.group[StartupPacing::Wheel].frames==1,"wheel attribution");
    demand(x.timing_layer(qhud,2) && qhud.pose.position.x-qhud.size.width*.5f>.52f,"wheel overlap");
    x.overlayEye.swap={};menuState.visible=0;x.set_overlay(menuState);
    StartupPacing::reportHud(3,100);
    demand(StartupPacing::latestHud(219)==7 && !StartupPacing::latestHud(220),"expire stale HUD");
    demand(StartupPacing::classify(0,false,6)==StartupPacing::Held &&
           StartupPacing::classify(0,false,5)==StartupPacing::Wheel &&
           StartupPacing::classify(3,false,7)==StartupPacing::Mixed &&
           StartupPacing::classify(1,false,4)==StartupPacing::Menu &&
           StartupPacing::classify(0,true,4)==StartupPacing::Cheeky,"HUD mode classification");
    StartupPacing::reportHud(3,GetTickCount64());show(2,2);
    demand(p.n.group[StartupPacing::Wheel].frames==2 && p.n.nativeWheel==1 &&
           p.n.versions[2]==1 && p.n.versions[3]==1,"native wheel without radial layer");
    StartupPacing::reportHud(0,GetTickCount64());
    demand(setting(0)==0,"off");show(0,2);
    demand(p.n.reports==2 && p.n.nativeWheel==1 && p.n.held==1,"native wheel cleared");
    puts("PASS independent native HUD, stale-state expiry, held input, mixed menus and legacy radial layer");
    x.close_timing_panel();
    demand(destructions==1 && !hud.swap,"hud teardown");
    puts("PASS overlay persistence, both sides, live off, reuse, layer budget, timeout recovery, teardown and identical eyes");
    p.close(x.context.Get());
    StartupPacing q;
    std::string report;
    q.init(1000,nullptr);
    auto simulated=[&](long long t,bool world,StartupPacing::Mode mode=StartupPacing::Play){
        q.beginWait(t);
        for(int i=1;i<StartupPacing::Done;++i)q.t[i]=t+i;
        q.finish(t+8,1,11.111,world,0,[&](const auto& line){report=line;},mode);
    };
    simulated(1,true);simulated(12,true,StartupPacing::Menu);simulated(28,true,StartupPacing::Wheel);simulated(42,false);
    simulated(993,true);
    demand(report.find("world=4 skipped=1")!=std::string::npos &&
        report.find("intervals=2 over110=1 interval_ms=13.500 p95_ms=16.000 max_ms=16.000 outside_ms=5.500")!=std::string::npos &&
        report.find("before_left_ms=1.000")!=std::string::npos,"world intervals");
    q.beginWait(90000);
    q.finish(90001,2,11,false,0,[](const auto&){throw 1;});
    demand(q.enabled && !q.gpuEnabled && report.find("menu_frames=1")!=std::string::npos &&
           report.find("wheel_frames=1 wheel_intervals=1 wheel_over110=1")!=std::string::npos,"mode attribution");
    simulated(146000,true);simulated(146011,true);simulated(147000,true);
    demand(q.display.revision>=3 && report.find("elapsed_s=147.007")!=std::string::npos,"full session");
    puts("PASS menu and wheel attribution, timing beyond 90s and logging failure");
#include "planning_board.inl"
    chain.close();fs::remove_all(dir);
    puts("PASS stereo batching, eye isolation, live toggle, cancellation, failed acquire, timeout, stale guides, missing depth, menu return and allocator reuse");
    return 0;
}catch(const std::exception& e){fprintf(stderr,"FAIL %s\n",e.what());return 1;}
catch(const gx_chain::Error& e){fprintf(stderr,"FAIL %s %lx\n",e.stage,e.code);return 1;}

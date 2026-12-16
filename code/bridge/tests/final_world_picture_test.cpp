// Exercise the actual world capture path on D3D11 WARP. No game, display or XR runtime required.
#include "../session.h"
#include "../first_image.h"
#include "../test_picture.h"
#include <filesystem>
#include <memory>

namespace fs=std::filesystem;
using namespace native_xr;

static std::string readFile(const fs::path& path){
    std::ifstream f(path,std::ios::binary);
    demand(f.good(),"missing file");
    return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};
}
int main() try {
    const auto dir=fs::temp_directory_path()/(L"gtavxr-eye-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    demand(fs::create_directory(dir) && SetEnvironmentVariableW(L"LOCALAPPDATA",dir.c_str()),"temp");
    demand(gx_graphics::configureWide(-1)==0 && gx_graphics::configureWide(3)==-1,"wide default and validation");
    auto session=std::make_unique<Session>();
    auto& x=*session;
    x.chainDataDir=dir.wstring();
    x.width=57;x.height=34;x.begun=x.visible=true;x.generation=1;
    x.api.AcquireSwapchainImage=[](XrSwapchain,const XrSwapchainImageAcquireInfo*,uint32_t*i){*i=0;return XR_SUCCESS;};
    x.api.WaitSwapchainImage=[](XrSwapchain,const XrSwapchainImageWaitInfo*){return XR_SUCCESS;};
    x.api.ReleaseSwapchainImage=[](XrSwapchain,const XrSwapchainImageReleaseInfo*){return XR_SUCCESS;};
    demand(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&x.device,nullptr,&x.context)),"warp");
    TestPicture picture;
    x.finalWorldImage=[&](ID3D11Texture2D*t,unsigned e){
        demand(x.eyes[e].acquired && x.eyes[e].waited,"swap image lifetime");
        picture.stage(x,t,e);
    };
    D3D11_TEXTURE2D_DESC d{};
    d.Width=x.width;d.Height=x.height;d.SampleDesc.Count=d.MipLevels=d.ArraySize=1;
    d.BindFlags=D3D11_BIND_SHADER_RESOURCE;d.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
    std::vector<uint32_t> pixels(x.width*x.height);
    for(unsigned i=0;i<pixels.size();++i)pixels[i]=0xff507080+0x010101*((i%7)*12);
    D3D11_SUBRESOURCE_DATA init{pixels.data(),x.width*4,0};
    ComPtr<ID3D11Texture2D> source;
    demand(SUCCEEDED(x.device->CreateTexture2D(&d,&init,&source)),"source");
    const std::string original(reinterpret_cast<char*>(pixels.data()),pixels.size()*4);
    for(bool rgba:{false,true}){
        x.swapRgba=rgba;
        d.Format=rgba?DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:DXGI_FORMAT_B8G8R8A8_UNORM;
        d.BindFlags=D3D11_BIND_RENDER_TARGET;
        ComPtr<ID3D11Texture2D> eyes[2];
        for(unsigned e:{0,1}){
            demand(SUCCEEDED(x.device->CreateTexture2D(&d,nullptr,&eyes[e])),"target");
            x.eyes[e].images={{XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR,nullptr,eyes[e].Get()}};
        }
        auto capture=[&](int wide,int percent){
            demand(gx_graphics::configureWide(wide)==wide && gx_graphics::configure(percent)==percent,"configure");
            x.copied=0;++x.frame;
            pictureTimer.status(0,true);
            for(unsigned e:{0,1}){
                x.capture(x.frame,x.generation,e,source.Get());
                demand(!x.eyes[e].acquired,"release");
                // Simulate immediate swapchain reuse, and a filter change between eyes.
                std::vector<uint32_t> black(pixels.size(),0);
                x.context->UpdateSubresource(eyes[e].Get(),0,nullptr,black.data(),x.width*4,0);
                if(!e){gx_graphics::wide().store(!wide); gx_graphics::percent().store(95);}
            }
            picture.save(x);
            demand(pictureTimer.status(GetTickCount64())==gx_picture::Saved,"stereo photo");
            auto base=dir/("test-picture-1-"+std::to_string(x.frame));
            auto left=readFile(base.wstring()+L"-L.bmp");
            demand(left==readFile(base.wstring()+L"-R.bmp") && left.size()==54+original.size(),"matched eyes");
            auto note=readFile(base.wstring()+L".txt");
            auto expected=std::string("stage=final_world size=57x34 filter=")+(wide==2?"Wide+":wide?"Wide":"CAS")+" sharpness_percent="+std::to_string(percent);
            demand(note.find(expected)!=std::string::npos,"receipt");
            return left.substr(54);
        };
        demand(capture(false,0)==original && capture(true,0)==original,"zero bypass");
        auto cas=capture(false,40),wide=capture(true,40);
        demand(cas!=original && wide!=original && wide!=cas && capture(true,75)!=wide,"filter output");
        auto plus=capture(2,100);
        demand(capture(2,0)==original && plus!=capture(1,100) && plus!=capture(2,50),"Wide+ output");
        demand(capture(false,40)==cas,"restore CAS");
    }
    fs::remove_all(dir);
    puts("PASS final eye photos, paired settings, swapchain lifetime, BGRA, RGBA sRGB, Wide+, Wide, CAS, bypass");
    return 0;
}catch(const std::exception& e){fprintf(stderr,"%s\n",e.what());return 1;}

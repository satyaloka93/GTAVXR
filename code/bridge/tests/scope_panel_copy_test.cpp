// Offline D3D11 test. Queue a fresh serial into each rotating panel and
// check the actual contents immediately, without letting Map block the CPU.
#include "../scope_panel_copy.h"
#include <cstdio>
using Microsoft::WRL::ComPtr;
int main(){
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,
            D3D11_SDK_VERSION,&device,nullptr,&context)))return 1;
    D3D11_TEXTURE2D_DESC d{1920,1080,1,1,DXGI_FORMAT_B8G8R8A8_UNORM_SRGB,{1,0},D3D11_USAGE_DEFAULT,D3D11_BIND_RENDER_TARGET};
    ComPtr<ID3D11Texture2D> src,targets[3],read;
    if(FAILED(device->CreateTexture2D(&d,nullptr,&src)))return 2;
    for(auto& t:targets)if(FAILED(device->CreateTexture2D(&d,nullptr,&t)))return 3;
    d.Width=d.Height=1;d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;d.BindFlags=0;
    if(FAILED(device->CreateTexture2D(&d,nullptr,&read)))return 4;
    gx_scope_panel::PanelCopy copy;
    for(unsigned epoch=0;epoch<2;++epoch){
        for(unsigned i=1;i<=1024;++i){
            auto target=targets[i%3].Get();
            unsigned serial=i+epoch*1024;
            D3D11_BOX box{0,0,0,1,1,1};
            context->UpdateSubresource(src.Get(),0,&box,&serial,4,0);
            context->CopyResource(target,src.Get());
            context->CopySubresourceRegion(read.Get(),0,0,0,0,target,0,&box);
            copy.flush(device.Get(),context.Get());
            D3D11_MAPPED_SUBRESOURCE m{};
            if(FAILED(context->Map(read.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m)))return 5;
            unsigned result=*static_cast<unsigned*>(m.pData);
            context->Unmap(read.Get(),0);
            if(result!=serial)return 6;
        }
        std::printf("frames=%llu mean_ms=%.3f peak_ms=%.3f failures=%llu timeouts=%llu\n",
             copy.frames,copy.totalMs/1024.,copy.peakMs,copy.failures,copy.timeouts);
        if(copy.frames!=1024 || copy.failures || copy.timeouts)return 7;
        copy.reset();
        if(copy.event || copy.frames || copy.disabled)return 8;
    }
}

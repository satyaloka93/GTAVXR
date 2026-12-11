#include "regen_api.h"
#include <d3d11_4.h>
#include <DirectXPackedVector.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <vector>

using Microsoft::WRL::ComPtr;
using DirectX::PackedVector::XMConvertFloatToHalf;
using DirectX::PackedVector::XMConvertHalfToFloat;
namespace {
void check(HRESULT hr) { if(FAILED(hr))throw std::runtime_error("D3D12 test operation failed"); }
constexpr unsigned width=2048,height=2048,channels=4;
struct Harness {
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> commands;
    ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D12Resource> eye,upload,readback;
    ComPtr<ID3D11Device> device11;
    ComPtr<ID3D11DeviceContext> context11;
    ComPtr<ID3D11Texture2D> sharedEye, readback11;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    UINT64 value=0;

    void sync() {
        check(queue->Signal(fence.Get(),++value));
        HANDLE evt=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        if(!evt)throw std::runtime_error("Fence event allocation failed");
        check(fence->SetEventOnCompletion(value,evt));
        const DWORD result=WaitForSingleObject(evt,30000);CloseHandle(evt);
        if(result!=WAIT_OBJECT_0)throw std::runtime_error("GPU test timeout");
    }
    ComPtr<ID3D12Resource> makeBuffer(D3D12_HEAP_TYPE type,UINT64 bytes) {
        D3D12_HEAP_PROPERTIES hp{};hp.Type=type;hp.CreationNodeMask=hp.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
        d.Width=bytes;d.Height=d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;
        d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        ComPtr<ID3D12Resource> out;
        check(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,
              type==D3D12_HEAP_TYPE_UPLOAD ? D3D12_RESOURCE_STATE_GENERIC_READ:D3D12_RESOURCE_STATE_COPY_DEST,
              nullptr,IID_PPV_ARGS(&out)));
        return out;
    }
    explicit Harness(const wchar_t* fixture=nullptr) {
        ComPtr<IDXGIFactory6> factory;check(CreateDXGIFactory2(0,IID_PPV_ARGS(&factory)));
        ComPtr<IDXGIAdapter1> adapter;
        check(factory->EnumAdapterByGpuPreference(0,DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,IID_PPV_ARGS(&adapter)));
        DXGI_ADAPTER_DESC1 ident{};check(adapter->GetDesc1(&ident));std::printf("GPU: %ls\n",ident.Description);
        check(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&device)));
        D3D12_COMMAND_QUEUE_DESC q{};check(device->CreateCommandQueue(&q,IID_PPV_ARGS(&queue)));
        check(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)));
        check(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator)));
        check(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,IID_PPV_ARGS(&commands)));
        check(commands->Close());
        check(D3D11CreateDevice(adapter.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                               nullptr,0,D3D11_SDK_VERSION,&device11,nullptr,&context11));
        D3D11_TEXTURE2D_DESC eyeDesc{};
        eyeDesc.Width=width;eyeDesc.Height=height;eyeDesc.MipLevels=eyeDesc.ArraySize=eyeDesc.SampleDesc.Count=1;
        eyeDesc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;eyeDesc.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
        eyeDesc.MiscFlags=D3D11_RESOURCE_MISC_SHARED|D3D11_RESOURCE_MISC_SHARED_NTHANDLE;
        check(device11->CreateTexture2D(&eyeDesc,nullptr,&sharedEye));
        ComPtr<IDXGIResource1> resource;check(sharedEye.As(&resource));
        HANDLE share=nullptr;check(resource->CreateSharedHandle(nullptr,DXGI_SHARED_RESOURCE_READ|DXGI_SHARED_RESOURCE_WRITE,nullptr,&share));
        const auto opened=device->OpenSharedHandle(share,IID_PPV_ARGS(&eye));CloseHandle(share);check(opened);
        eyeDesc.MiscFlags=eyeDesc.BindFlags=0;eyeDesc.Usage=D3D11_USAGE_STAGING;eyeDesc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        check(device11->CreateTexture2D(&eyeDesc,nullptr,&readback11));
        const auto d=eye->GetDesc();
        UINT64 total=0;device->GetCopyableFootprints(&d,0,1,0,&footprint,nullptr,nullptr,&total);
        upload=makeBuffer(D3D12_HEAP_TYPE_UPLOAD,total);readback=makeBuffer(D3D12_HEAP_TYPE_READBACK,total);
        const D3D12_RANGE empty{0,0};void* data=nullptr;check(upload->Map(0,&empty,&data));
        std::ifstream input;
        if(fixture) {
            input.open(std::filesystem::path(fixture),std::ios::binary);
            if(!input)throw std::runtime_error("Could not open FP16 test eye");
        }
        for(unsigned y=0;y<height;++y) {
            auto* row=reinterpret_cast<uint16_t*>(static_cast<char*>(data)+y*footprint.Footprint.RowPitch);
            if(fixture) {
                if(!input.read(reinterpret_cast<char*>(row),width*channels*sizeof(uint16_t)))
                    throw std::runtime_error("Incomplete FP16 test eye");
                continue;
            }
            for(unsigned x=0;x<width;++x) {
                const unsigned k=channels*x;
                row[k]=XMConvertFloatToHalf(.22f+.41f*float(x)/width);
                row[k+1]=XMConvertFloatToHalf(.16f+.45f*float(y)/height);
                row[k+2]=XMConvertFloatToHalf(((x/96+y/80)&1) ? .38f:.62f);
                row[k+3]=0x3c00;
            }
        }
        upload->Unmap(0,nullptr);
    }
    void transfer(bool reset, ID3D12Resource* target=nullptr) {
        check(allocator->Reset());check(commands->Reset(allocator.Get(),nullptr));
        if(!target)target=eye.Get();
        D3D12_TEXTURE_COPY_LOCATION tex{target,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
        D3D12_TEXTURE_COPY_LOCATION buf{reset?upload.Get():readback.Get(),D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
        buf.PlacedFootprint=footprint;
        D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition={target,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,D3D12_RESOURCE_STATE_COMMON,
                      reset?D3D12_RESOURCE_STATE_COPY_DEST:D3D12_RESOURCE_STATE_COPY_SOURCE};
        commands->ResourceBarrier(1,&b);
        commands->CopyTextureRegion(reset?&tex:&buf,0,0,0,reset?&buf:&tex,nullptr);
        std::swap(b.Transition.StateBefore,b.Transition.StateAfter);commands->ResourceBarrier(1,&b);
        check(commands->Close());ID3D12CommandList* lists[]{commands.Get()};queue->ExecuteCommandLists(1,lists);sync();
    }
    std::array<uint16_t,4> sample(unsigned x,unsigned y) {
        const SIZE_T offset=y*footprint.Footprint.RowPitch+x*channels*sizeof(uint16_t);
        const D3D12_RANGE range{offset,offset+channels*sizeof(uint16_t)};
        void* data=nullptr;check(readback->Map(0,&range,&data));
        const auto* pixel=reinterpret_cast<const uint16_t*>(static_cast<const char*>(data)+offset);
        const std::array<uint16_t,4> result{pixel[0],pixel[1],pixel[2],pixel[3]};
        const D3D12_RANGE empty{0,0};readback->Unmap(0,&empty);
        return result;
    }
    std::array<uint16_t,4> sample11(unsigned x,unsigned y) {
        context11->CopyResource(readback11.Get(),sharedEye.Get());
        D3D11_MAPPED_SUBRESOURCE mapping{};check(context11->Map(readback11.Get(),0,D3D11_MAP_READ,0,&mapping));
        const auto* pixel=reinterpret_cast<const uint16_t*>(static_cast<const char*>(mapping.pData)+y*mapping.RowPitch)+x*channels;
        const std::array<uint16_t,4> result{pixel[0],pixel[1],pixel[2],pixel[3]};
        context11->Unmap(readback11.Get(),0);
        return result;
    }
    void dump(const std::filesystem::path& file) {
        std::ofstream output(file,std::ios::binary);
        if(!output)throw std::runtime_error("Could not write FP16 test eye");
        const D3D12_RANGE range{0,SIZE_T(height)*footprint.Footprint.RowPitch};
        void* data=nullptr;check(readback->Map(0,&range,&data));
        for(unsigned y=0;y<height;++y)
            output.write(static_cast<const char*>(data)+y*footprint.Footprint.RowPitch,width*channels*sizeof(uint16_t));
        const D3D12_RANGE empty{0,0};readback->Unmap(0,&empty);
        if(!output)throw std::runtime_error("Could not finish writing FP16 test eye");
    }
    ComPtr<ID3D12Resource> secondEye() {
        D3D11_TEXTURE2D_DESC desc{};
        sharedEye->GetDesc(&desc);
        ComPtr<ID3D11Texture2D> texture;
        check(device11->CreateTexture2D(&desc,nullptr,&texture));
        ComPtr<IDXGIResource1> resource;
        check(texture.As(&resource));
        HANDLE handle=nullptr;
        check(resource->CreateSharedHandle(nullptr,DXGI_SHARED_RESOURCE_READ|DXGI_SHARED_RESOURCE_WRITE,nullptr,&handle));
        ComPtr<ID3D12Resource> result;
        const auto status=device->OpenSharedHandle(handle,IID_PPV_ARGS(&result));
        CloseHandle(handle);
        check(status);
        return result;
    }
    std::vector<uint16_t> snapshot(ID3D12Resource* target) {
        transfer(false,target);
        const D3D12_RANGE range{0,SIZE_T(height)*footprint.Footprint.RowPitch};
        std::vector<uint16_t> pixels;
        pixels.reserve(SIZE_T(width)*height*channels);
        void* data=nullptr;
        check(readback->Map(0,&range,&data));
        for(unsigned y=0;y<height;++y) {
            const auto* row=reinterpret_cast<const uint16_t*>(static_cast<const char*>(data)+y*footprint.Footprint.RowPitch);
            pixels.insert(pixels.end(),row,row+width*channels);
        }
        const D3D12_RANGE empty{0,0};
        readback->Unmap(0,&empty);
        return pixels;
    }
};

float maxDifference(const std::vector<uint16_t>& a,const std::vector<uint16_t>& b) {
    float largest=0.f;
    for(size_t i=0;i<a.size();++i) {
        const float delta=std::abs(XMConvertHalfToFloat(a[i])-XMConvertHalfToFloat(b[i]));
        if(!std::isfinite(delta))throw std::runtime_error("Non-finite eye pixel");
        largest=std::max(largest,delta);
    }
    return largest;
}
}
int wmain(int argc,wchar_t** argv) {
    if(argc!=2 && argc!=4)return 2;
    try {
        Harness gpu(argc==4?argv[2]:nullptr);
        std::unique_ptr<void,decltype(&CheekyRegenDestroy1)> module(
            CheekyRegenCreate1(gpu.device.Get(),gpu.queue.Get(),argv[1]),CheekyRegenDestroy1);
        if(!module)throw std::runtime_error(CheekyRegenLastError1());
        gpu.transfer(true);gpu.transfer(false);
        const auto originalCenter=gpu.sample(width/2,height/2),originalEdge=gpu.sample(128,128);
        for(unsigned foveated : {1u,0u}) {
            cheeky_regen::Stats stats{};
            std::vector<float> times;
            unsigned lastCompleted=0;
            for(unsigned i=0;i<30;++i) {
                gpu.transfer(true);
                if(CheekyRegenProcess1(module.get(),gpu.eye.Get(),foveated,.5f,.5f,&stats)!=1)
                    throw std::runtime_error(CheekyRegenLastError1());
                gpu.sync();
                if(stats.completed>lastCompleted && i>=12)times.push_back(stats.gpuMs);
                lastCompleted=stats.completed;
            }
            gpu.transfer(false);
            if(argc==4)gpu.dump(std::wstring(argv[3])+(foveated?L"-foveated.raw":L"-full.raw"));
            const auto center=gpu.sample(width/2,height/2),edge=gpu.sample(128,128);
            if(center!=gpu.sample11(width/2,height/2) || edge!=gpu.sample11(128,128) ||
                center==originalCenter || center[3]!=originalCenter[3] ||
                (edge==originalEdge)!=bool(foveated) || stats.inputSide!=(foveated?192u:320u) || times.empty())
                throw std::runtime_error("REGEN output or compute-size verification failed");
            std::sort(times.begin(),times.end());
            std::printf("PASS %s %ux%u center changed, edge %s, GPU median %.2f ms/eye\n",
                        foveated?"foveated":"full eye",stats.inputSide,stats.inputSide,
                        foveated?"preserved":"changed",times[times.size()/2]);
        }
        const auto right=gpu.secondEye();
        const auto seed=[&]() {
            gpu.transfer(true);
            gpu.transfer(true,right.Get());
        };
        const auto process=[&](ID3D12Resource* eye,float x) {
            if(CheekyRegenProcess1(module.get(),eye,1,x,.50f,nullptr)!=1)
                throw std::runtime_error(CheekyRegenLastError1());
        };
        seed();
        process(gpu.eye.Get(),.66f);
        const auto serialLeft=gpu.snapshot(gpu.eye.Get());
        if(argc==4)gpu.dump(std::wstring(argv[3])+L"-serial-left.raw");
        process(right.Get(),.34f);
        const auto serialRight=gpu.snapshot(right.Get());
        if(argc==4)gpu.dump(std::wstring(argv[3])+L"-serial-right.raw");
        seed();
        process(gpu.eye.Get(),.66f);
        process(right.Get(),.34f);
        const auto queuedLeft=gpu.snapshot(gpu.eye.Get());
        if(argc==4)gpu.dump(std::wstring(argv[3])+L"-queued-left.raw");
        const auto queuedRight=gpu.snapshot(right.Get());
        if(argc==4)gpu.dump(std::wstring(argv[3])+L"-queued-right.raw");
        const float error=std::max(maxDifference(queuedLeft,serialLeft),maxDifference(queuedRight,serialRight));
        // Allow for roundoff from FP16 DirectML reductions across separate submissions.
        constexpr float tolerance=.003f;
        if(error>tolerance || maxDifference(serialLeft,serialRight)<=tolerance)
            throw std::runtime_error("Queued stereo eyes disagreed with their individually submitted references");
        std::printf("PASS back-to-back eye submissions max normalized RGB difference %.6f\n",error);
    } catch(const std::exception& error) {
        std::fprintf(stderr,"%s\n",error.what());return 1;
    }
}

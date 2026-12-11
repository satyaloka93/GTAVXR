#define REGEN_EXPORTS
#include "regen_api.h"
#include "shaders.h"
#include <d3dcompiler.h>
#include <DirectML.h>
#include <onnxruntime_cxx_api.h>
#include <dml_provider_factory.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>

using Microsoft::WRL::ComPtr;
using namespace cheeky_regen;
namespace {
thread_local std::string lastError;
constexpr unsigned slotCount=6;
constexpr unsigned modeCount=2;
constexpr std::array<uint32_t,modeCount> sides{fullEyeSide,foveatedSide};

void require(bool ok,const char* reason) {
    if(!ok)throw std::runtime_error(reason);
}
void check(HRESULT hr,const char* reason) {
    if(FAILED(hr))throw std::runtime_error(std::string(reason)+" ("+std::to_string(hr)+")");
}
UINT64 bytes(uint32_t side) { return 3ull*side*side*2; }
D3D12_RESOURCE_BARRIER transition(ID3D12Resource* resource,D3D12_RESOURCE_STATES before,D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition={resource,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,before,after};
    return b;
}
D3D12_RESOURCE_BARRIER uav(ID3D12Resource* resource) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;
    b.UAV.pResource=resource;
    return b;
}
ComPtr<ID3D12Resource> buffer(ID3D12Device* device,UINT64 size,D3D12_HEAP_TYPE type) {
    const bool gpu=type==D3D12_HEAP_TYPE_DEFAULT;
    D3D12_HEAP_PROPERTIES hp{};hp.Type=type;hp.CreationNodeMask=hp.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;desc.Width=size;desc.Height=1;
    desc.DepthOrArraySize=1;desc.MipLevels=1;desc.SampleDesc.Count=1;desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    desc.Flags=gpu ? D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS : D3D12_RESOURCE_FLAG_NONE;
    ComPtr<ID3D12Resource> resource;
    check(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&desc,
        gpu ? D3D12_RESOURCE_STATE_UNORDERED_ACCESS : D3D12_RESOURCE_STATE_COPY_DEST,nullptr,
        IID_PPV_ARGS(&resource)),"REGEN buffer allocation");
    return resource;
}
struct BufferBinding {
    ComPtr<ID3D12Resource> resource;
    const OrtDmlApi* api=nullptr;
    void* allocation=nullptr;
    ~BufferBinding(){if(allocation){auto* status=api->FreeGPUAllocation(allocation);if(status)Ort::GetApi().ReleaseStatus(status);}}
    void init(ID3D12Device* device,const OrtDmlApi* provider) {
        api=provider;
        resource=buffer(device,bytes(fullEyeSide),D3D12_HEAP_TYPE_DEFAULT);
        Ort::ThrowOnError(api->CreateGPUAllocationFromD3DResource(resource.Get(),&allocation));
        require(allocation!=nullptr,"REGEN DirectML tensor allocation");
    }
};
struct Bindings {
    Ort::Value input{nullptr},output{nullptr};
    Ort::IoBinding io{nullptr};
};
struct Slot {
    BufferBinding input,output;
    std::array<Bindings,modeCount> binding;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> pack, composite;
    ComPtr<ID3D12Resource> heldEye;
    UINT64 fence=0;
    unsigned mode=0;
};

struct Constants {
    float x,y,extentX,extentY;
    uint32_t width,height,side,foveated;
};
static_assert(sizeof(Constants)==8*sizeof(uint32_t));

class Regen {
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<IDMLDevice> dml;
    Ort::Env env{ORT_LOGGING_LEVEL_WARNING,"Cheeky REGEN"};
    const OrtDmlApi* ep=nullptr;
    Ort::MemoryInfo memory{"DML",OrtDeviceAllocator,0,OrtMemTypeDefault};
    std::array<Ort::Session,modeCount> model{Ort::Session{nullptr},Ort::Session{nullptr}};
    Ort::RunOptions runOptions;
    std::array<Slot,slotCount> slots;
    ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D12QueryHeap> queries;
    ComPtr<ID3D12Resource> readback;
    ComPtr<ID3D12DescriptorHeap> descriptors;
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> packPipeline, compositePipeline;
    UINT64 nextFence=0, frequency=0;
    unsigned nextSlot=0, descriptorSize=0;
    std::array<Stats,modeCount> latest{};

    ComPtr<ID3D12PipelineState> pipeline(const char* entry) {
        ComPtr<ID3DBlob> code,error;
        if(FAILED(D3DCompile(regenShader,sizeof(regenShader)-1,"REGEN",nullptr,nullptr,entry,"cs_5_1",
                             D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&error))) {
            throw std::runtime_error(error ? static_cast<const char*>(error->GetBufferPointer()) : "REGEN shader compilation");
        }
        D3D12_COMPUTE_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature=root.Get();desc.CS={code->GetBufferPointer(),code->GetBufferSize()};
        ComPtr<ID3D12PipelineState> state;
        check(device->CreateComputePipelineState(&desc,IID_PPV_ARGS(&state)),"REGEN pipeline");
        return state;
    }
    void initShaders() {
        D3D12_DESCRIPTOR_RANGE ranges[2]{};
        ranges[0]={D3D12_DESCRIPTOR_RANGE_TYPE_SRV,1,0,0,0};
        ranges[1]={D3D12_DESCRIPTOR_RANGE_TYPE_UAV,3,0,0,1};
        D3D12_ROOT_PARAMETER params[2]{};
        params[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[0].DescriptorTable={2,ranges};
        params[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[1].Constants={0,0,8};
        D3D12_STATIC_SAMPLER_DESC sampler{};
        sampler.Filter=D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.ComparisonFunc=D3D12_COMPARISON_FUNC_NEVER;sampler.MaxAnisotropy=1;
        sampler.MaxLOD=D3D12_FLOAT32_MAX;
        D3D12_ROOT_SIGNATURE_DESC rd{2,params,1,&sampler,D3D12_ROOT_SIGNATURE_FLAG_NONE};
        ComPtr<ID3DBlob> serialized;
        check(D3D12SerializeRootSignature(&rd,D3D_ROOT_SIGNATURE_VERSION_1,&serialized,nullptr),"REGEN root signature");
        check(device->CreateRootSignature(0,serialized->GetBufferPointer(),serialized->GetBufferSize(),
                                          IID_PPV_ARGS(&root)),"REGEN create root signature");
        packPipeline=pipeline("Pack");
        compositePipeline=pipeline("Composite");
        D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,slotCount*8,
                                      D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE,0};
        check(device->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&descriptors)),"REGEN descriptor heap");
        descriptorSize=device->GetDescriptorHandleIncrementSize(hd.Type);
    }
    void initMode(unsigned i,const wchar_t* path) {
        Ort::SessionOptions options;
        options.DisableMemPattern().SetExecutionMode(ORT_SEQUENTIAL).SetGraphOptimizationLevel(ORT_ENABLE_ALL);
        options.SetIntraOpNumThreads(1).AddConfigEntry("session.disable_cpu_ep_fallback","1");
        options.AddFreeDimensionOverrideByName("height",sides[i]).AddFreeDimensionOverrideByName("width",sides[i]);
        Ort::ThrowOnError(ep->SessionOptionsAppendExecutionProvider_DML1(options,dml.Get(),queue.Get()));
        model[i]=Ort::Session(env,path,options);
        const std::vector<int64_t> shape{1,3,sides[i],sides[i]};
        for(bool input : {true,false}) {
            const auto type=input ? model[i].GetInputTypeInfo(0) : model[i].GetOutputTypeInfo(0);
            const auto tensor=type.GetTensorTypeAndShapeInfo();
            require(tensor.GetElementType()==ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16 && tensor.GetShape()==shape,
                    "Unexpected REGEN tensor shape");
        }
    }
    void initSlot(Slot& slot) {
        slot.input.init(device.Get(),ep);slot.output.init(device.Get(),ep);
        for(unsigned i=0;i<modeCount;++i) {
            const std::array<int64_t,4> shape{1,3,sides[i],sides[i]};
            auto& binding=slot.binding[i];
            binding.input=Ort::Value::CreateTensor(memory,slot.input.allocation,bytes(sides[i]),
                shape.data(),shape.size(),ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16);
            binding.output=Ort::Value::CreateTensor(memory,slot.output.allocation,bytes(sides[i]),
                shape.data(),shape.size(),ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16);
            binding.io=Ort::IoBinding(model[i]);
            binding.io.BindInput("input",binding.input);
            binding.io.BindOutput("output",binding.output);
        }
        check(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&slot.allocator)),"REGEN allocator");
        for(auto* list : {std::addressof(slot.pack),std::addressof(slot.composite)}) {
            check(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,slot.allocator.Get(),nullptr,
                                            IID_PPV_ARGS(list->GetAddressOf())),"REGEN list");
            check((*list)->Close(),"REGEN close new command list");
        }
    }
    D3D12_CPU_DESCRIPTOR_HANDLE cpu(unsigned offset) {
        auto h=descriptors->GetCPUDescriptorHandleForHeapStart();h.ptr+=size_t(offset)*descriptorSize;return h;
    }
    void configureViews(Slot& slot,unsigned n,ID3D12Resource* scene) {
        D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
        srv.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;srv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
        srv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;srv.Texture2D.MipLevels=1;
        device->CreateShaderResourceView(scene,&srv,cpu(n));
        device->CreateShaderResourceView(nullptr,&srv,cpu(n+4));
        D3D12_UNORDERED_ACCESS_VIEW_DESC buf{};
        buf.Format=DXGI_FORMAT_R32_TYPELESS;buf.ViewDimension=D3D12_UAV_DIMENSION_BUFFER;
        buf.Buffer.NumElements=uint32_t(bytes(fullEyeSide)/4);buf.Buffer.Flags=D3D12_BUFFER_UAV_FLAG_RAW;
        for(unsigned pass : {0u,4u}) {
            device->CreateUnorderedAccessView(slot.input.resource.Get(),nullptr,&buf,cpu(n+pass+1));
            device->CreateUnorderedAccessView(slot.output.resource.Get(),nullptr,&buf,cpu(n+pass+2));
        }
        D3D12_UNORDERED_ACCESS_VIEW_DESC out{};
        out.Format=srv.Format;out.ViewDimension=D3D12_UAV_DIMENSION_TEXTURE2D;
        device->CreateUnorderedAccessView(nullptr,nullptr,&out,cpu(n+3));
        device->CreateUnorderedAccessView(scene,nullptr,&out,cpu(n+7));
    }
    void setup(ID3D12GraphicsCommandList* list,Slot& slot,ID3D12PipelineState* pipeline,
               unsigned descriptor,const Constants& constants) {
        check(list->Reset(slot.allocator.Get(),pipeline),"REGEN reset command list");
        ID3D12DescriptorHeap* heaps[]={descriptors.Get()};
        list->SetDescriptorHeaps(1,heaps);list->SetComputeRootSignature(root.Get());
        auto gpu=descriptors->GetGPUDescriptorHandleForHeapStart();gpu.ptr+=UINT64(descriptor)*descriptorSize;
        list->SetComputeRootDescriptorTable(0,gpu);
        list->SetComputeRoot32BitConstants(1,8,&constants,0);
    }
    void dispatch(ID3D12GraphicsCommandList* list) {
        check(list->Close(),"REGEN close command list");
        ID3D12CommandList* lists[]={list};queue->ExecuteCommandLists(1,lists);
    }
    void harvest(Slot& slot,unsigned index) {
        if(!slot.fence)return;
        const SIZE_T offset=SIZE_T(index)*16;
        const D3D12_RANGE range{offset,offset+16};void* base=nullptr;
        if(frequency && SUCCEEDED(readback->Map(0,&range,&base))) {
            auto* values=reinterpret_cast<const UINT64*>(static_cast<const char*>(base)+offset);
            auto& out=latest[slot.mode];
            out.inputSide=sides[slot.mode];
            ++out.completed;
            out.gpuMs=float(double(values[1]-values[0])*1000.0/double(frequency));
            const D3D12_RANGE empty{0,0};readback->Unmap(0,&empty);
        }
        slot.fence=0;slot.heldEye.Reset();
    }
public:
    Regen(ID3D12Device* dev,ID3D12CommandQueue* q,const wchar_t* path):device(dev),queue(q) {
        D3D12_FEATURE_DATA_FORMAT_SUPPORT caps{DXGI_FORMAT_R16G16B16A16_FLOAT};
        check(device->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT,&caps,sizeof(caps)),"REGEN texture format");
        require((caps.Support2&D3D12_FORMAT_SUPPORT2_UAV_TYPED_LOAD)!=0,"REGEN requires RGBA16F UAV loads");
        check(DMLCreateDevice(device.Get(),DML_CREATE_DEVICE_FLAG_NONE,IID_PPV_ARGS(&dml)),"REGEN DirectML device");
        Ort::ThrowOnError(Ort::GetApi().GetExecutionProviderApi("DML",ORT_API_VERSION,reinterpret_cast<const void**>(&ep)));
        require(ep!=nullptr,"DirectML provider unavailable");
        for(unsigned i=0;i<modeCount;++i)initMode(i,path);
        runOptions.AddConfigEntry("disable_synchronize_execution_providers","1");
        initShaders();
        check(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)),"REGEN fence");
        check(queue->GetTimestampFrequency(&frequency),"REGEN timestamp frequency");
        const D3D12_QUERY_HEAP_DESC qd{D3D12_QUERY_HEAP_TYPE_TIMESTAMP,slotCount*2,0};
        check(device->CreateQueryHeap(&qd,IID_PPV_ARGS(&queries)),"REGEN query heap");
        readback=buffer(device.Get(),slotCount*16,D3D12_HEAP_TYPE_READBACK);
        for(auto& slot:slots)initSlot(slot);
    }
    ~Regen() {
        if(!queue || !fence)return;
        const UINT64 done=++nextFence;
        if(FAILED(queue->Signal(fence.Get(),done)))return;
        if(fence->GetCompletedValue()<done) {
            HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
            if(event) {
                if(SUCCEEDED(fence->SetEventOnCompletion(done,event)))WaitForSingleObject(event,INFINITE);
                CloseHandle(event);
            }
        }
    }
    bool ready() const {
        const UINT64 completed=fence->GetCompletedValue();
        return slots[nextSlot%slotCount].fence<=completed && slots[(nextSlot+1)%slotCount].fence<=completed;
    }
    int process(ID3D12Resource* scene,uint32_t foveated,float x,float y,Stats* stats) {
        const auto desc=scene->GetDesc();
        require((desc.Format==DXGI_FORMAT_R16G16B16A16_FLOAT || desc.Format==DXGI_FORMAT_R16G16B16A16_TYPELESS) &&
            (desc.Flags&D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS)!=0 && desc.DepthOrArraySize==1 &&
            desc.MipLevels==1 && desc.SampleDesc.Count==1,"REGEN source eye format");
        const unsigned mode=foveated ? 1u : 0u;
        const unsigned index=nextSlot%slotCount;
        auto& slot=slots[index];
        if(slot.fence>fence->GetCompletedValue())return 0;
        harvest(slot,index);
        if(stats)*stats=latest[mode];
        const unsigned start=index*8;
        const float extent=foveated ? .58f : 1.f;
        const float u=std::clamp(std::isfinite(x)?x:.5f,0.f,1.f);
        const float v=std::clamp(std::isfinite(y)?y:.5f,0.f,1.f);
        const Constants constants{foveated ? u-extent/2 : 0.f,foveated ? v-extent/2 : 0.f,extent,extent,
                                  uint32_t(desc.Width),desc.Height,sides[mode],foveated};
        configureViews(slot,start,scene);
        slot.heldEye=scene;
        check(slot.allocator->Reset(),"REGEN reset allocator");
        auto* pack=slot.pack.Get();
        setup(pack,slot,packPipeline.Get(),start,constants);
        pack->EndQuery(queries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,index*2);
        auto a=transition(scene,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        pack->ResourceBarrier(1,&a);
        pack->Dispatch((sides[mode]*sides[mode]+255)/256,1,1);
        const D3D12_RESOURCE_BARRIER after[]={uav(slot.input.resource.Get()),
            transition(scene,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COMMON)};
        pack->ResourceBarrier(2,after);
        dispatch(pack);
        model[mode].Run(runOptions,slot.binding[mode].io);
        auto* composite=slot.composite.Get();
        setup(composite,slot,compositePipeline.Get(),start+4,constants);
        const D3D12_RESOURCE_BARRIER before[]={uav(slot.output.resource.Get()),
            transition(scene,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_UNORDERED_ACCESS)};
        composite->ResourceBarrier(2,before);
        composite->Dispatch((constants.width+7)/8,(constants.height+7)/8,1);
        a=transition(scene,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COMMON);
        composite->ResourceBarrier(1,&a);
        composite->EndQuery(queries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,index*2+1);
        composite->ResolveQueryData(queries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,index*2,2,readback.Get(),index*16);
        dispatch(composite);
        check(queue->Signal(fence.Get(),++nextFence),"REGEN queue signal");
        slot.fence=nextFence;slot.mode=mode;
        ++nextSlot;
        return 1;
    }
};
}

void* CheekyRegenCreate1(ID3D12Device* device,ID3D12CommandQueue* queue,const wchar_t* path) {
    try {
        require(device&&queue&&path&&*path,"Missing REGEN configuration");
        return new Regen(device,queue,path);
    } catch(const std::exception& error) {
        lastError=error.what();return nullptr;
    }
}
int CheekyRegenProcess1(void* handle,ID3D12Resource* eye,uint32_t foveated,float x,float y,Stats* stats) {
    try {
        require(handle&&eye&&foveated<=1,"Invalid REGEN eye");
        return static_cast<Regen*>(handle)->process(eye,foveated,x,y,stats);
    } catch(const std::exception& error) {
        lastError=error.what();return -1;
    }
}
bool CheekyRegenReady1(void* handle) { return handle && static_cast<Regen*>(handle)->ready(); }
void CheekyRegenDestroy1(void* handle) { delete static_cast<Regen*>(handle); }
const char* CheekyRegenLastError1() { return lastError.c_str(); }

#pragma once
#include "cheeky_host.h"
#include "../../tools/cheeky-regen/regen_api.h"
#include <array>
#include <chrono>
#include <future>
#include <memory>
#include <wrl/client.h>

namespace gx_regen {
using Microsoft::WRL::ComPtr;

inline std::wstring directory() {
    const auto& cheeky=gx_cheeky::folder();
    return cheeky.empty() ? L"" : cheeky+L"\\Regen";
}
inline bool installed() {
    static const bool result=[] {
        const auto path=directory();
        return !path.empty() &&
            GetFileAttributesW((path+L"\\CheekyRegen.dll").c_str())!=INVALID_FILE_ATTRIBUTES &&
            GetFileAttributesW((path+L"\\REGEN-GTA-Cityscapes-FP16.onnx").c_str())!=INVALID_FILE_ATTRIBUTES;
    }();
    return result;
}

using Center=std::array<float,2>;
using Stereo=std::array<Center,2>;
inline constexpr Stereo centered{{{.5f,.5f},{.5f,.5f}}};

class Effect {
    struct Runtime {
        HMODULE module=nullptr;
        void* instance=nullptr;
        cheeky_regen::Destroy destroy=nullptr;
        cheeky_regen::Process process=nullptr;
        cheeky_regen::Ready ready=nullptr;
        cheeky_regen::LastError error=nullptr;
        std::string failure;
        ~Runtime(){
            if(instance && destroy)destroy(instance);
            if(module)FreeLibrary(module);
        }
    };
    std::future<std::unique_ptr<Runtime>> loading;
    std::unique_ptr<Runtime> runtime;
    bool attempted=false,failed=false;
    int lastMode=-1,pairMode=0;
    unsigned lastSamples=0;
    Stereo pairCenters=centered;

    static std::unique_ptr<Runtime> open(ComPtr<ID3D12Device> device,ComPtr<ID3D12CommandQueue> queue) {
        auto api=std::make_unique<Runtime>();
        const auto dir=directory();
        if(dir.empty()) { api->failure="Cheeky folder unavailable"; return api; }
        api->module=LoadLibraryExW((dir+L"\\CheekyRegen.dll").c_str(),nullptr,
                                   LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!api->module) { api->failure="LoadLibrary error "+std::to_string(GetLastError());return api; }
        auto create=reinterpret_cast<cheeky_regen::Create>(GetProcAddress(api->module,"CheekyRegenCreate1"));
        api->destroy=reinterpret_cast<cheeky_regen::Destroy>(GetProcAddress(api->module,"CheekyRegenDestroy1"));
        api->process=reinterpret_cast<cheeky_regen::Process>(GetProcAddress(api->module,"CheekyRegenProcess1"));
        api->ready=reinterpret_cast<cheeky_regen::Ready>(GetProcAddress(api->module,"CheekyRegenReady1"));
        api->error=reinterpret_cast<cheeky_regen::LastError>(GetProcAddress(api->module,"CheekyRegenLastError1"));
        if(!create || !api->destroy || !api->process || !api->ready || !api->error) {
            api->failure="REGEN plugin ABI mismatch";return api;
        }
        api->instance=create(device.Get(),queue.Get(),(dir+L"\\REGEN-GTA-Cityscapes-FP16.onnx").c_str());
        if(!api->instance)api->failure=api->error();
        return api;
    }
public:
    template<class Log>
    void prepare(int mode,const Stereo& centers,ID3D12Device* device,ID3D12CommandQueue* queue,Log&& log) {
        pairMode=0;
        if(!mode || !device || !queue || failed || !installed())return;
        try {
            if(!attempted) {
                attempted=true;
                loading=std::async(std::launch::async,&Effect::open,ComPtr<ID3D12Device>(device),
                                   ComPtr<ID3D12CommandQueue>(queue));
                log("CHEEKY_REGEN loading DirectML");
            }
            if(!runtime && loading.valid() && loading.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
                runtime=loading.get();
                if(!runtime || !runtime->instance) {
                    failed=true;log("CHEEKY_REGEN unavailable: "+(runtime?runtime->failure:"initialization failed"));return;
                }
                log("CHEEKY_REGEN ready");
            }
            if(runtime && runtime->instance && runtime->ready(runtime->instance)) {
                pairMode=mode;pairCenters=centers;
            }
        } catch(const std::exception& error) {
            failed=true;log(std::string("CHEEKY_REGEN unavailable: ")+error.what());
        }
    }
    template<class Log>
    void apply(unsigned eye,ID3D12Resource* texture,Log&& log) {
        if(!pairMode || failed)return;
        const bool foveated=pairMode==1;
        cheeky_regen::Stats timing{};
        const auto& pos=pairCenters[eye];
        const int result=runtime->process(runtime->instance,texture,foveated,pos[0],pos[1],&timing);
        if(result<0) {
            failed=true;pairMode=0;log(std::string("CHEEKY_REGEN disabled: ")+runtime->error());return;
        }
        if(result!=1)return;
        if(lastMode!=pairMode) {
            lastMode=pairMode;lastSamples=0;
            log(std::string("CHEEKY_REGEN mode=")+(foveated?"foveated":"full")+
                " input="+std::to_string(foveated?cheeky_regen::foveatedSide:cheeky_regen::fullEyeSide));
        }
        if(timing.completed>=lastSamples+120) {
            lastSamples=timing.completed;
            log("CHEEKY_REGEN gpu_eye_ms="+std::to_string(timing.gpuMs)+" input="+std::to_string(timing.inputSide));
        }
    }
    void close() {
        if(loading.valid())try{loading.get();}catch(...) {}
        runtime.reset();attempted=false;failed=false;lastMode=-1;pairMode=0;
    }
};
}

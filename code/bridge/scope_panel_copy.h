#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>

namespace gx_scope_panel {
// SteamVR can present an older quad while a newly released copy is still pending.
// End the event on the immediate context that issued the copy. Flush alone only
// submits work. Keep the existing release path on unsupported devices or timeout.
struct PanelCopy {
    Microsoft::WRL::ComPtr<ID3D11Query> event;
    long long frequency=0;
    std::uint64_t frames=0, timeouts=0, failures=0;
    double totalMs=0, peakMs=0;
    bool disabled=false;

    static long long now(){
        LARGE_INTEGER t{};
        QueryPerformanceCounter(&t);
        return t.QuadPart;
    }
    void reset(){ *this=PanelCopy{}; }
    void flush(ID3D11Device* device,ID3D11DeviceContext* context){
        if(!event && !disabled){
            D3D11_QUERY_DESC desc{D3D11_QUERY_EVENT,0};
            LARGE_INTEGER f{};
            if(!QueryPerformanceFrequency(&f) || f.QuadPart<=0 ||
               FAILED(device->CreateQuery(&desc,event.GetAddressOf()))){
                disabled=true;
                ++failures;
            }
            frequency=f.QuadPart;
        }
        if(disabled){context->Flush();return;}
        const auto start=now();
        const auto deadline=start+frequency/125; // Bound the polling loop to 8 ms.
        context->End(event.Get());
        context->Flush();
        for(;;){
            HRESULT status=context->GetData(event.Get(),nullptr,0,D3D11_ASYNC_GETDATA_DONOTFLUSH);
            if(status==S_OK)break;
            if(status!=S_FALSE){disabled=true;++failures;break;}
            if(now()>=deadline){++timeouts;break;}
            SwitchToThread();
        }
        const double ms=(now()-start)*1000.0/frequency;
        ++frames;
        totalMs+=ms;
        if(ms>peakMs)peakMs=ms;
    }
};
}

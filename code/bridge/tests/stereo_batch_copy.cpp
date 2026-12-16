// Test-only SR stand-in for the software adapter. It preserves the D3D12
// resource state contract and checks that each eye gets its own jitter.
#include <d3d12.h>
#include <cstring>
#include "../ngx_iface.h"

struct Params {
    ID3D12Resource* src=nullptr;
    ID3D12Resource* dst=nullptr;
    float jitter=0;
    unsigned eye=0;
};
static unsigned nextEye;
#define API extern "C" __declspec(dllexport)
API int gx_nr_load(const wchar_t*,GxFwdExports* ex){*ex={1,1,1,1,1,1,1,0};return 0;}
API void gx_nr_set_feature(unsigned){}
API int gx_nr_init(unsigned long long,const wchar_t*,ID3D12Device*){nextEye=0;return 1;}
API int gx_nr_alloc(void** p){auto a=new Params;a->eye=nextEye++;*p=a;return 1;}
API int gx_nr_destroy(void* p){delete static_cast<Params*>(p);return 1;}
API int gx_nr_set_u32(void*,const char*,unsigned){return 1;}
API int gx_nr_set_f32(void* p,const char* name,float value){
    if(!strcmp(name,"Jitter.Offset.X"))static_cast<Params*>(p)->jitter=value;
    return 1;
}
API int gx_nr_set_res(void* p,const char* name,ID3D12Resource* r){
    auto a=static_cast<Params*>(p);
    if(!strcmp(name,"Color"))a->src=r;
    if(!strcmp(name,"Output"))a->dst=r;
    return 1;
}
API int gx_nr_create(ID3D12GraphicsCommandList*,void* p,void** h){*h=p;return 1;}
API int gx_nr_release(void*){return 1;}
API int gx_nr_shutdown(ID3D12Device*){return 1;}
API int gx_nr_evaluate(ID3D12GraphicsCommandList* list,void* h,void* p){
    const auto a=static_cast<Params*>(p);
    if(h!=p || !a->src || !a->dst || a->jitter!=(a->eye?.25f:-.25f))return int(0xBAD00001);
    D3D12_RESOURCE_BARRIER b[2]{};
    b[0].Transition={a->src,0,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_SOURCE};
    b[1].Transition={a->dst,0,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COPY_DEST};
    list->ResourceBarrier(2,b);
    list->CopyResource(a->dst,a->src);
    for(auto& barrier:b){
        auto& t=barrier.Transition;
        auto u=t.StateBefore;t.StateBefore=t.StateAfter;t.StateAfter=u;
    }
    list->ResourceBarrier(2,b);
    return 1;
}

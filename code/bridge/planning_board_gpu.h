#pragma once
#include "planning_board.h"
#include "eye_chain_gpu.h"
#include "board_shaders.h"

namespace gx_board {
using Microsoft::WRL::ComPtr;
using gx_chain::Hr;
using gx_chain::Need;

class Renderer {
    ComPtr<ID3DDeviceContextState> state;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11SamplerState> linear,nearest;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11Buffer> cb;
    ComPtr<ID3D11Texture2D> tile;
    ComPtr<ID3D11ShaderResourceView> color;
    D3D11_TEXTURE2D_DESC desc{};
    uint64_t saved{},generation{};
    void init(ID3D11Device* dev){
        if(cb)return;
        ComPtr<ID3D11Device1> d;
        Hr(dev->QueryInterface(IID_PPV_ARGS(&d)),"board_device");
        auto level=d->GetFeatureLevel();
        Hr(d->CreateDeviceContextState(0,&level,1,D3D11_SDK_VERSION,__uuidof(ID3D11Device1),nullptr,&state),"board_state");
        Hr(d->CreateVertexShader(BoardVS,sizeof(BoardVS),nullptr,&vs),"board_vs");
        Hr(d->CreatePixelShader(BoardPS,sizeof(BoardPS),nullptr,&ps),"board_ps");
        D3D11_SAMPLER_DESC sd{};
        sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        Hr(d->CreateSamplerState(&sd,&linear),"board_linear");
        sd.Filter=D3D11_FILTER_MIN_MAG_MIP_POINT;
        Hr(d->CreateSamplerState(&sd,&nearest),"board_nearest");
        D3D11_RASTERIZER_DESC rd{};
        rd.FillMode=D3D11_FILL_SOLID;rd.CullMode=D3D11_CULL_NONE;rd.DepthClipEnable=TRUE;
        Hr(d->CreateRasterizerState(&rd,&raster),"board_rs");
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth=sizeof(Plane);bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        Hr(d->CreateBuffer(&bd,nullptr,&cb),"board_cb");
    }
public:
    void discard(){color.Reset();tile.Reset();desc={};saved=generation=0;}
    bool pending()const{return tile!=nullptr;}
    // Save just the left crop before XR release, including a bilinear border.
    void copy(ID3D11Device* d,ID3D11DeviceContext* c,ID3D11Texture2D* source,Frame& f){
        saved=0;
        D3D11_TEXTURE2D_DESC src{};source->GetDesc(&src);
        bool srgb=false;
        auto format=gx_chain::TargetView(src.Format,srgb);
        Need(format!=DXGI_FORMAT_UNKNOWN && src.SampleDesc.Count==1,"board_source");
        const UINT dim[]={src.Width,src.Height};
        UINT lo[2],hi[2];
        for(int k=0;k<2;++k){
            lo[k]=UINT(std::max(0,int(f.low[k]*dim[k])-2));
            hi[k]=std::min(dim[k],UINT(f.high[k]*dim[k])+3);
        }
        const UINT w=hi[0]-lo[0],h=hi[1]-lo[1];
        if(desc.Width<w || desc.Height<h || desc.Format!=format){
            const auto tw=std::max(desc.Width,(w+255)&~255u),th=std::max(desc.Height,(h+255)&~255u);
            discard();
            D3D11_TEXTURE2D_DESC td{};
            td.Width=tw;td.Height=th;td.Format=format;
            td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;td.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            Hr(d->CreateTexture2D(&td,nullptr,&tile),"board_tile");
            Hr(d->CreateShaderResourceView(tile.Get(),nullptr,&color),"board_color");
            desc=td;
        }
        auto& k=f.plane;
        k.crop[0]=float(src.Width)/desc.Width;k.crop[1]=float(src.Height)/desc.Height;
        k.crop[2]=-float(lo[0])/desc.Width;k.crop[3]=-float(lo[1])/desc.Height;
        k.options[1]=1.f/float(std::min(src.Width,src.Height));
        D3D11_BOX box{lo[0],lo[1],0,hi[0],hi[1],1};
        c->CopySubresourceRegion(tile.Get(),0,0,0,0,source,0,&box);
        saved=f.id;generation=f.generation;
    }
    bool draw(ID3D11Device* d,ID3D11DeviceContext* c,ID3D11Texture2D* target,Frame& f,
              ID3D11Texture2D* leftDepth,ID3D11Texture2D* rightDepth){
        if(!saved || saved!=f.id || generation!=f.generation || !color)return false;
        saved=0;
        const bool depth=leftDepth && rightDepth;
        if(!depth && !f.closeView)return false;
        init(d);
        D3D11_TEXTURE2D_DESC td{};target->GetDesc(&td);
        D3D11_RENDER_TARGET_VIEW_DESC view{};
        bool srgb=false;
        view.Format=gx_chain::TargetView(td.Format,srgb);
        view.ViewDimension=D3D11_RTV_DIMENSION_TEXTURE2D;
        Need(view.Format==desc.Format && (td.BindFlags&D3D11_BIND_RENDER_TARGET),"board_target");
        ComPtr<ID3D11RenderTargetView> dst;
        Hr(d->CreateRenderTargetView(target,&view,&dst),"board_rtv");
        ComPtr<ID3D11ShaderResourceView> lz,rz;
        if(depth){
            Hr(d->CreateShaderResourceView(leftDepth,nullptr,&lz),"board_left_depth");
            Hr(d->CreateShaderResourceView(rightDepth,nullptr,&rz),"board_right_depth");
        }
        f.plane.options[0]=depth?1.f:0.f;
        ComPtr<ID3D11DeviceContext1> ctx;
        Hr(c->QueryInterface(IID_PPV_ARGS(&ctx)),"board_context");
        gx_chain::StateScope scope(ctx.Get(),state.Get());
        Need(scope.valid(),"board_state_swap");
        ctx->ClearState();
        ctx->UpdateSubresource(cb.Get(),0,nullptr,&f.plane,0,0);
        D3D11_VIEWPORT vp{0,0,float(td.Width),float(td.Height),0,1};
        ctx->RSSetViewports(1,&vp);ctx->RSSetState(raster.Get());
        ctx->OMSetRenderTargets(1,dst.GetAddressOf(),nullptr);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        ctx->VSSetShader(vs.Get(),nullptr,0);ctx->PSSetShader(ps.Get(),nullptr,0);
        ctx->VSSetConstantBuffers(0,1,cb.GetAddressOf());ctx->PSSetConstantBuffers(0,1,cb.GetAddressOf());
        ID3D11SamplerState* samplers[]={linear.Get(),nearest.Get()};
        ID3D11ShaderResourceView* images[]={color.Get(),lz.Get(),rz.Get()};
        ctx->PSSetSamplers(0,2,samplers);ctx->PSSetShaderResources(0,3,images);
        ctx->Draw(4,0);ctx->ClearState();return true;
    }
};
}

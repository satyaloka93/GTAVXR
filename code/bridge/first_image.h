#pragma once
// A bounded set of matched pairs, not per-frame readback. Native final pre-HUD BGRA8 only.
namespace native_xr {
// Queue the copy while the caller still owns the source. Only the staging texture survives XR release.
inline ComPtr<ID3D11Texture2D> stage_image(Session&x,ID3D11Texture2D*source,bool finalWorld){
    D3D11_TEXTURE2D_DESC d{};source->GetDesc(&d);
    demand(finalWorld ? x.shaped(d,x.width,x.height) : x.compatible(d),"SCREENSHOT_SHAPE");
    d.Usage=D3D11_USAGE_STAGING;d.BindFlags=0;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;d.MiscFlags=0;
    ComPtr<ID3D11Texture2D> staging;demand(SUCCEEDED(x.device->CreateTexture2D(&d,nullptr,&staging)),"SCREENSHOT_STAGING");
    x.context->CopyResource(staging.Get(),source);return staging;
}
inline void save_staged_image(Session&x,const ComPtr<ID3D11Texture2D>&staging,const std::wstring&name){
    D3D11_TEXTURE2D_DESC d{};staging->GetDesc(&d);
    D3D11_MAPPED_SUBRESOURCE m{};
    demand(SUCCEEDED(x.context->Map(staging.Get(),0,D3D11_MAP_READ,0,&m)),"SCREENSHOT_MAP");
    HANDLE f=INVALID_HANDLE_VALUE;
    try {
        f=CreateFileW(name.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        demand(f!=INVALID_HANDLE_VALUE,"SCREENSHOT_CREATE");
        auto write=[&](const void*p,DWORD n){DWORD got=0;demand(WriteFile(f,p,n,&got,nullptr)&&got==n,"SCREENSHOT_WRITE");};
        BITMAPFILEHEADER fh{};BITMAPINFOHEADER ih{};fh.bfType=0x4d42;fh.bfOffBits=sizeof(fh)+sizeof(ih);fh.bfSize=fh.bfOffBits+d.Width*d.Height*4;
        ih.biSize=sizeof(ih);ih.biWidth=d.Width;ih.biHeight=-LONG(d.Height);ih.biPlanes=1;ih.biBitCount=32;ih.biCompression=BI_RGB;
        write(&fh,sizeof(fh));write(&ih,sizeof(ih));
        const bool rgba=d.Format==DXGI_FORMAT_R8G8B8A8_UNORM || d.Format==DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || d.Format==DXGI_FORMAT_R8G8B8A8_TYPELESS;
        std::vector<unsigned char> bgra(rgba ? d.Width*4 : 0);
        for(UINT y=0;y<d.Height;++y){
            const auto* row=static_cast<const unsigned char*>(m.pData)+y*m.RowPitch;
            if(rgba){
                std::copy_n(row,bgra.size(),bgra.data());
                for(size_t i=0;i<bgra.size();i+=4)std::swap(bgra[i],bgra[i+2]);
                row=bgra.data();
            }
            write(row,d.Width*4);
        }
        demand(FlushFileBuffers(f),"SCREENSHOT_FLUSH");CloseHandle(f);f=INVALID_HANDLE_VALUE;
    }catch(...){if(f!=INVALID_HANDLE_VALUE){CloseHandle(f);DeleteFileW(name.c_str());}x.context->Unmap(staging.Get(),0);throw;}
    x.context->Unmap(staging.Get(),0);
}
inline void save_first_image(Session&x,ID3D11Texture2D*source,unsigned eye,const std::wstring&directory,const std::wstring&label={}){
    const auto prefix=!label.empty()?label:x.submitted==0?std::wstring(L"/first"):L"/sample-"+std::to_wstring(x.frame);
    const auto name=directory+prefix+(eye?L"-R.bmp":L"-L.bmp");
    save_staged_image(x,stage_image(x,source,false),name);
    x.log(std::string(x.submitted==0?"FIRST_IMAGE eye=":"SAMPLED_IMAGE eye=")+std::to_string(eye)+" frame="+std::to_string(x.frame)+" generation="+std::to_string(x.generation));
}
}

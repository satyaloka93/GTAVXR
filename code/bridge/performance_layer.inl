// Inside Session. The optional panel gets only a spare layer after gameplay UI.
// Reuse the most recent released image. Never wait for an image in the frame loop.
struct TimingPanel {
    static constexpr int W=512,H=172;
    XrSwapchain swap{};
    std::array<XrSwapchainImageD3D11KHR,16> images{};
    uint32_t count{},index{};
    bool acquired{},waited{},uploaded{},failed{};
    unsigned revision{};
    HDC dc{};HBITMAP bitmap{};HGDIOBJ previous{};HFONT label{},number{};
    void* pixels{};
    ~TimingPanel(){clear();}
    void clear() noexcept {
        if(dc && previous)SelectObject(dc,previous);
        if(dc)DeleteDC(dc);
        if(bitmap)DeleteObject(bitmap);
        if(label)DeleteObject(label);
        if(number)DeleteObject(number);
        dc=nullptr;previous=nullptr;bitmap=nullptr;label=number=nullptr;pixels=nullptr;
    }
    bool init() noexcept {
        dc=CreateCompatibleDC(nullptr);
        if(!dc)return false;
        BITMAPINFO bi{};
        bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth=W;bi.bmiHeader.biHeight=-H;
        bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
        bitmap=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&pixels,nullptr,0);
        if(!bitmap || !pixels)return false;
        previous=SelectObject(dc,bitmap);
        label=CreateFontW(-27,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe UI");
        number=CreateFontW(-41,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe UI");
        return previous && label && number;
    }
    bool paint(const StartupPacing::Display& d,bool rgba) noexcept {
        if(!dc && !init())return false;
        const COLORREF accent=RGB(98,232,207);
        auto* bits=static_cast<uint32_t*>(pixels);
        std::fill_n(bits,W*H,0x00121d29u);
        SetBkMode(dc,TRANSPARENT);
        auto cell=[&](int left,int top,const wchar_t* name,double value,bool fps=false){
            RECT r{left,top,left+155,top+32};
            constexpr UINT flags=DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX;
            SelectObject(dc,label);SetTextColor(dc,accent);
            DrawTextW(dc,name,-1,&r,flags);
            r.top+=28;r.bottom+=44;
            wchar_t text[32]=L"--";
            if(value>0)swprintf_s(text,fps?L"%.1f":L"%.2f",value);
            SelectObject(dc,number);SetTextColor(dc,RGB(245,249,255));
            DrawTextW(dc,text,-1,&r,flags);
        };
        cell(8,5,L"FPS",d.fps,true);cell(178,5,L"Frame ms",d.interval);cell(348,5,L"P95 ms",d.p95);
        cell(8,87,L"GPU ms",d.gpu);cell(178,87,L"DLSS+ ms",d.pair);cell(348,87,L"HUD ms",d.hud);
        GdiFlush();
        for(int i=0;i<W*H;++i){
            uint32_t v=bits[i]&0xffffff;
            const uint32_t alpha=v==0x121d29u?0xd8000000u:0xff000000u;
            if(rgba)v=((v&255)<<16)|(v&0xff00)|((v>>16)&255);
            bits[i]=v|alpha;
        }
        return true;
    }
} timingPanel;
void disable_timing_panel(const char* phase) noexcept {
    timingPanel.failed=true;
    try{log(std::string("PERFORMANCE_OVERLAY unavailable=")+phase);}catch(...){}
}
void prepare_timing_panel() noexcept {
    auto& p=timingPanel;
    if(!compact_logging || uiMaxLayers<2 || uiMaxWidth<p.W || uiMaxHeight<p.H)return;
    XrSwapchainCreateInfo sw{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    sw.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT|XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
    sw.format=selected_format;sw.sampleCount=sw.faceCount=sw.arraySize=sw.mipCount=1;
    sw.width=p.W;sw.height=p.H;
    if(XR_FAILED(api.CreateSwapchain(session,&sw,&p.swap)))return disable_timing_panel("create");
    for(auto& image:p.images)image.type=XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR;
    if(XR_FAILED(api.EnumerateSwapchainImages(p.swap,uint32_t(p.images.size()),&p.count,
        reinterpret_cast<XrSwapchainImageBaseHeader*>(p.images.data()))) || !p.count || p.count>p.images.size())
        return disable_timing_panel("images");
}
bool timing_image_ready(XrDuration timeout) noexcept {
    auto& p=timingPanel;
    if(p.waited)return true;
    XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};wi.timeout=timeout;
    const auto result=api.WaitSwapchainImage(p.swap,&wi);
    if(result==XR_TIMEOUT_EXPIRED)return false;
    if(XR_FAILED(result)){disable_timing_panel("wait");return false;}
    p.waited=true;return true;
}
bool release_timing_image() noexcept {
    auto& p=timingPanel;
    XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    if(XR_FAILED(api.ReleaseSwapchainImage(p.swap,&ri))){disable_timing_panel("release");return false;}
    p.acquired=p.waited=false;return true;
}
bool timing_layer(XrCompositionLayerQuad& q,int side) noexcept {
    auto& p=timingPanel;
    if(!side || !pacing.enabled || !head_space || !p.swap || p.failed)return false;
    const auto& d=pacing.display;
    if(!p.uploaded || p.revision!=d.revision){
        if(!p.acquired){
            XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
            if(XR_FAILED(api.AcquireSwapchainImage(p.swap,&ai,&p.index))){disable_timing_panel("acquire");return false;}
            p.acquired=true;
        }
        if(!timing_image_ready(0))return false;
        auto* tex=p.index<p.count?p.images[p.index].texture:nullptr;
        D3D11_TEXTURE2D_DESC desc{};
        if(tex)tex->GetDesc(&desc);
        if(!tex || desc.Width!=p.W || desc.Height!=p.H || !swap_format(desc.Format) ||
           !p.paint(d,swapRgba)){
            release_timing_image();disable_timing_panel("texture");return false;
        }
        context->UpdateSubresource(tex,0,nullptr,p.pixels,p.W*4,0);
        context->Flush();
        if(!release_timing_image())return false;
        p.revision=d.revision;p.uploaded=true;
    }
    q.space=head_space;q.eyeVisibility=XR_EYE_VISIBILITY_BOTH;
    q.layerFlags=XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT|XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT;
    q.subImage.swapchain=p.swap;q.subImage.imageRect.extent={p.W,p.H};
    // Allow room for the centered radial panel, which is wider than the Trainer.
    const float offset=overlayState.visible ? (overlayState.version==3?.59f:.76f) : .53f;
    q.pose.orientation.w=1;q.pose.position={side==2?offset:-offset,.31f,-1.35f};
    q.size={.435f,.435f*p.H/p.W};
    return true;
}
void close_timing_panel() noexcept {
    auto& p=timingPanel;
    if(p.swap){
        if(p.acquired && timing_image_ready(100000000))release_timing_image();
        api.DestroySwapchain(p.swap);p.swap={};
    }
    p.clear();
}

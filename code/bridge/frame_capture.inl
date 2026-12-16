// Actual Session capture/storage/cleanup; included by CPU service doubles too.
    gx_board::Renderer planningBoard;
    gx_board::Frame boardFrame;
    uint64_t lastBoardFrame{};
    bool boardFailed{};
    void correct_board(unsigned eye,ID3D11Texture2D* target,ID3D11Texture2D* left) noexcept {
        if(boardFailed)return;
        try{
            if(!eye || left){
                boardFrame={};
                if(!gx_board::tracker.read(frame,generation,GetTickCount64(),boardFrame)){
                    if(planningBoard.pending() && frame>lastBoardFrame+90)planningBoard.discard();
                    return;
                }
                planningBoard.copy(device.Get(),context.Get(),left?left:target,boardFrame);
            }
            if(!eye || boardFrame.id!=frame || boardFrame.generation!=generation)return;
            auto* lz=eyeChain.board_depth(0,frame,generation,boardFrame.plane.jitter);
            auto* rz=eyeChain.board_depth(1,frame,generation,boardFrame.plane.jitter+2);
            const bool drawn=(!eyeChain.active() || (lz && rz)) &&
                planningBoard.draw(device.Get(),context.Get(),target,boardFrame,lz,rz);
            if(!lastBoardFrame || frame-lastBoardFrame>=180){
                lastBoardFrame=frame;
                log("PLANNING_BOARD frame="+std::to_string(frame)+" site="+gx_board::sites[boardFrame.site].name+
                    " depth="+std::to_string(lz && rz)+" submitted="+std::to_string(drawn));
            }
        }catch(...){
            boardFailed=true;planningBoard={};
            try{log("PLANNING_BOARD unavailable");}catch(...){}
        }
    }
    int loggedWorldSharpness=-1;
    int loggedFilter=-1;
    bool previousFlat=false; // the last captured eye 0 was a pause/scope panel frame (diagnostic)
    // 167-neural B2: with the chain the world eye arrives at the render size and leaves at the swapchain (output) size
    bool compatible(const D3D11_TEXTURE2D_DESC&d)const {return eyeChain.active()?shaped(d,eyeChain.render_width(),eyeChain.render_height()):shaped(d,width,height);}
    bool shaped(const D3D11_TEXTURE2D_DESC&d,uint32_t w,uint32_t h)const {
        return d.Width==w&&d.Height==h&&d.ArraySize==1&&d.MipLevels==1&&d.SampleDesc.Count==1&&d.SampleDesc.Quality==0&&
            swap_format(d.Format); // 167-neural A2: BGRA, or RGBA when the runtime has no BGRA swapchains
    }
    void destroy_panel(){panelEye.images.clear();if(panelEye.swap){check(api.DestroySwapchain(panelEye.swap),"DestroyPanelSwapchain");panelEye.swap={};}panelWidth=panelHeight=0;}
    void ensure_panel(uint32_t w,uint32_t h){
        if(panelEye.swap&&panelWidth==w&&panelHeight==h)return;
        demand(!panelEye.acquired&&w&&h&&w<=4096&&h<=4096&&w<=uiMaxWidth&&h<=uiMaxHeight&&selected_format,"XR_PANEL_SIZE");
        destroy_panel();
        XrSwapchainCreateInfo sw{XR_TYPE_SWAPCHAIN_CREATE_INFO};sw.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT|XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
        sw.format=selected_format;sw.sampleCount=1;sw.width=w;sw.height=h;sw.faceCount=sw.arraySize=sw.mipCount=1;
        check(perf147.cpu("xrCreateSwapchain",[&](){return api.CreateSwapchain(session,&sw,&panelEye.swap);}),"CreatePanelSwapchain");
        uint32_t n=0;check(perf147.cpu("xrEnumerateSwapchainImages",[&](){return api.EnumerateSwapchainImages(panelEye.swap,0,&n,nullptr);}),"PanelImageCount");demand(n&&n<=16,"XR_PANEL_IMAGE_COUNT");
        panelEye.images.assign(n,{XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
        check(api.EnumerateSwapchainImages(panelEye.swap,n,&n,reinterpret_cast<XrSwapchainImageBaseHeader*>(panelEye.images.data())),"PanelImages");
        panelWidth=w;panelHeight=h;log("PANEL_SWAPCHAIN width="+std::to_string(w)+" height="+std::to_string(h));
    }
    ID3D11Texture2D* acquire_capture(Eye& eye,uint32_t targetWidth,uint32_t targetHeight,ID3D11Texture2D* source){
        uint32_t index=0;XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
        check(perf147.cpu("xrAcquireSwapchainImage",[&](){return api.AcquireSwapchainImage(eye.swap,&ai,&index);}),"AcquireImage");eye.acquired=true;
        XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};wi.timeout=1000000000;
        demand(perf147.cpu("xrWaitSwapchainImage",[&](){return api.WaitSwapchainImage(eye.swap,&wi);})==XR_SUCCESS,"XR_WAIT_NOT_READY");eye.waited=true;
        demand(index<eye.images.size(),"XR_IMAGE_INDEX");auto*target=eye.images[index].texture;demand(target,"XR_NULL_IMAGE");
        D3D11_TEXTURE2D_DESC d{};target->GetDesc(&d);demand(shaped(d,targetWidth,targetHeight)&&source!=target,"XR_TARGET_SHAPE_OR_ALIAS");
        ComPtr<ID3D11Device> target_device;target->GetDevice(&target_device);demand(target_device.Get()==device.Get(),"XR_TARGET_DEVICE");
        return target;
    }
    void release_capture(Eye& eye){
        XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        check(perf147.cpu("xrReleaseSwapchainImage",[&](){return api.ReleaseSwapchainImage(eye.swap,&ri);}),"ReleaseImage");
        eye.acquired=eye.waited=false;
    }
    void abandon_capture(Eye& eye) noexcept {
        if(!eye.acquired || !eye.waited)return; // teardown retries timed-out waits
        XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        if(XR_SUCCEEDED(api.ReleaseSwapchainImage(eye.swap,&ri)))eye.acquired=eye.waited=false;
    }
    void capture(uint64_t id,uint64_t gen,unsigned e,ID3D11Texture2D*source) {
        demand(!fault&&begun&&visible&&id==frame&&gen==generation&&e<2&&copied==e&&source,"XR_CAPTURE_IDENTITY_OR_ORDER");
        pacing.mark(e?StartupPacing::Right:StartupPacing::Left);
        if(!e)pacing.stamp(context.Get(),1);
        // Flat pause/scope frames copy once into independent window-sized swapchains.
        // World eyes retain their exact runtime-driven shape and two copies.
        const bool flat=panel||scopePanel.active;
        D3D11_TEXTURE2D_DESC s{};source->GetDesc(&s);demand(flat?shaped(s,s.Width,s.Height):compatible(s),"XR_SOURCE_SHAPE");
        ComPtr<ID3D11Device> source_device;source->GetDevice(&source_device);demand(source_device.Get()==device.Get(),"XR_SOURCE_DEVICE");
        // The pair is already discarded: the guides the game handed over for this eye are not consumed.
        if(theatre.discard){eyeChain.cancel_pair();eyeChain.drop_pending();}
        if((flat&&e==1)||theatre.discard){++copied;return;}
        // A panel skipped world evaluations. Restart both temporal histories on the first stereo pair.
        if(e==0){if(!flat&&previousFlat)eyeChain.invalidate_history();previousFlat=flat;}
        if(!flat&&e==0&&theatre.active!=theatrePreviousWorld){
            eyeChain.invalidate_history();
            theatrePreviousWorld=theatre.active;
        }
        if(panel)ensure_panel(s.Width,s.Height);
        else if(scopePanel.active)ensure_scope_panel(s.Width,s.Height);
        const bool probe=!flat&&steamVrInput&&worldProbePairs<6&&(worldProbePairs==0||frame%120==0);
        const bool sample=!flat&&first_image&&(submitted==0||frame==120||frame==1200||frame==2400||frame==3600);
        if(e==0){
            eyeChain.sharpness=flat||theatre.active ? 0.f : gx_graphics::percent().load(std::memory_order_relaxed)*.01f;
            eyeChain.filter=gx_graphics::wide().load(std::memory_order_relaxed);
            if(!flat&&!theatre.active&&!probe&&!sample&&eyeChain.active()&&
               gx_graphics::stereoBatch().load(std::memory_order_relaxed)&&!(gx_graphics::regen().load(std::memory_order_relaxed)&1)&&
               eyeChain.stage_left(context.Get(),gen,source)){
                ++copied;
                pacing.mark(StartupPacing::Between);
                if(rider_image)rider_image(source,e);
                return;
            }
        }
        const bool pair=eyeChain.staged();
        demand(!pair||(e==1&&!flat&&!theatre.active),"XR_STAGED_PAIR_TRANSITION");
        Eye&eye=scopePanel.active?scopePanelEye:panel?panelEye:eyes[e];
        const uint32_t targetWidth=scopePanel.active?scopePanelWidth:panel?panelWidth:width,
            targetHeight=scopePanel.active?scopePanelHeight:panel?panelHeight:height;
        try {
            // Both swapchains are independent. Only acquire the left image once the
            // right source exists. Both final copies precede either release.
            auto* left=pair?acquire_capture(eyes[0],width,height,source):nullptr;
            auto* target=acquire_capture(eye,targetWidth,targetHeight,source);
            // On the single-eye path the interval starts at the first copy.
            if(pair || !e)pacing.stamp(context.Get(),2);
            const auto completedPairs=eyeChain.batchedPairs;
            perf147.gpu(context.Get(),flat?"flat_copy":theatre.active?"theatre_screen":"eye_copy",int(e),flat?0:-1,[&](){
                if(!flat&&theatre.active)theatre_capture(e,gen,source,target);
                else if(!flat&&eyeChain.active())present_eye(e,gen,source,target,left);
                else swap_copy(target,source,0,0,nullptr,false,!flat&&steamVrInput,eyeChain.sharpness,eyeChain.filter);
            });
            if(!flat && !theatre.active && (gx_board::tracker.sample.load(std::memory_order_relaxed) || planningBoard.pending()))
                correct_board(e,target,left);
            if(e==1){
                pacing.stamp(context.Get(),3);
                if(pacing.enabled)pacing.paired=pair && eyeChain.batchedPairs!=completedPairs;
            }
            if(e==1&&!flat&&!theatre.active){
                const int percent=int(eyeChain.sharpness*100.f+.5f);
                if(percent!=loggedWorldSharpness || loggedFilter!=eyeChain.filter){
                    log("WORLD_SHARPNESS percent="+std::to_string(percent)+" filter="+gx_graphics::filterName(eyeChain.filter)+" target="+std::to_string(targetWidth)+"x"+std::to_string(targetHeight));
                    loggedWorldSharpness=percent;loggedFilter=eyeChain.filter;
                }
            }
            if(probe){
                worldProbe[e].Queue(device.Get(),context.Get(),source,target,true,frame,generation);
                if(e==1)++worldProbePairs;
            }
            if(!flat&&!theatre.active&&finalWorldImage){
                if(pair)finalWorldImage(left,0);
                finalWorldImage(target,e);
            }
            if(scopePanel.active && steamVrInput)
                steamScopeCopy.flush(device.Get(),context.Get());
            else context->Flush();
            health("capture_after");
            // First pair + four spaced pairs only; never continuous GPU readback.
            // These frame IDs also have the existing pose telemetry (multiples of120).
            if(sample)first_image(source,e);
            if(pair)release_capture(eyes[0]);
            release_capture(eye);
        } catch(...) {
            eyeChain.cancel_pair();
            abandon_capture(eye);
            if(pair)abandon_capture(eyes[0]);
            throw;
        }
        ++copied;
        pacing.mark(e?StartupPacing::Tail:StartupPacing::Between);
        if(rider_image && !flat && !theatre.active)rider_image(source,e);
    }
    void release_frame_images(){
        eyeChain.cancel_pair();
        // A timed-out acquired image must finish waiting before release. No copy on cleanup.
        for(Eye*cleanupEye:{&eyes[0],&eyes[1],&panelEye,&scopePanelEye})if(cleanupEye->acquired){Eye&e=*cleanupEye;if(!e.waited){XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};wi.timeout=1000000000;demand(perf147.cpu("xrWaitSwapchainImage",[&](){return api.WaitSwapchainImage(e.swap,&wi);})==XR_SUCCESS,"XR_CLEANUP_IMAGE_TIMEOUT");e.waited=true;}XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};check(perf147.cpu("xrReleaseSwapchainImage",[&](){return api.ReleaseSwapchainImage(e.swap,&ri);}),"CleanupRelease");e.acquired=e.waited=false;}
    }

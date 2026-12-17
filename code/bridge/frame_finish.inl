// Actual Session finish/layer selection; included by CPU service doubles too.
    void finish(uint64_t id,uint64_t gen,bool cancel=false) {
        if(cancel)eyeChain.cancel_pair();
        if(!begun){scopeSources.invalidate();demand(cancel||!id,"XR_NO_FRAME");return;}
        const long long perfStart147=Perf147::now();perf147.steps.reset(perfStart147);
        demand(cancel||(!fault&&id==frame&&gen==generation),"XR_FINISH_IDENTITY");
        for(auto&e:eyes)demand(!e.acquired,"XR_UNRELEASED_IMAGE");demand(!panelEye.acquired&&!scopePanelEye.acquired,"XR_UNRELEASED_IMAGE");
        bool submit=!cancel&&visible&&!theatre.discard;demand(!submit||(copied==2&&!eyeChain.staged()),"XR_INCOMPLETE_PAIR");
        std::array<XrCompositionLayerProjectionView,2> views{{{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW},{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}}};
        for(unsigned e=0;e<2;++e){views[e].pose=rendered[e].pose;views[e].fov=rendered[e].fov;views[e].subImage.swapchain=eyes[e].swap;views[e].subImage.imageRect.extent={int32_t(width),int32_t(height)};}
        XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};layer.space=space;layer.viewCount=2;layer.views=views.data();
        const auto*ptr=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer);
        XrCompositionLayerQuad menuLayer{XR_TYPE_COMPOSITION_LAYER_QUAD};
        XrCompositionLayerQuad scopeLayer{XR_TYPE_COMPOSITION_LAYER_QUAD};
        if(scopePanel.active&&submit){
            pauseAnchor.reset();perf147.cpu("scope_panel_layer",[&](){return scope_panel_layer(scopeLayer);});
            ptr=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&scopeLayer);
        }else if(panel&&submit){
            demand(space!=XR_NULL_HANDLE,"XR_MENU_SPACE");
            const GxPose head=pod(shared086::midpoint(pose(rendered[0].pose),pose(rendered[1].pose)));
            demand(pauseAnchor.enter(head),"XR_PAUSE_ANCHOR_POSE");
            const GxPose&anchor=pauseAnchor.pose();menuLayer.space=space;menuLayer.eyeVisibility=XR_EYE_VISIBILITY_BOTH;
            demand(panelEye.swap&&panelWidth&&panelHeight,"XR_PANEL_IMAGE");
            menuLayer.subImage.swapchain=panelEye.swap;menuLayer.subImage.imageArrayIndex=0;menuLayer.subImage.imageRect.offset={0,0};
            menuLayer.subImage.imageRect.extent={int32_t(panelWidth),int32_t(panelHeight)};
            menuLayer.pose.orientation={float(anchor.qx),float(anchor.qy),float(anchor.qz),float(anchor.qw)};
            menuLayer.pose.position={float(anchor.x),float(anchor.y),float(anchor.z)};
            const float wide=2.8f*uiVisibility.pausePercent*.01f;menuLayer.size={wide,wide*float(panelHeight)/float(panelWidth)};
            ptr=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&menuLayer);
        }else if(!panel)pauseAnchor.reset();
        const XrCompositionLayerBaseHeader*layers[16]={ptr};unsigned count=submit?1:0;
        const bool world=submit&&!panel&&!scopePanel.active;
        XrCompositionLayerQuad fadeQuad{XR_TYPE_COMPOSITION_LAYER_QUAD}; // build167 item 4: right above the world
        const bool haveFade=world&&count<uiMaxLayers&&perf147.cpu("fade_layer",[&](){return fade_layer(fadeQuad);});
        if(haveFade)
            layers[count++]=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&fadeQuad);
        XrCompositionLayerQuad subtitles{XR_TYPE_COMPOSITION_LAYER_QUAD};
        const bool haveSubtitles=world&&count<uiMaxLayers&&perf147.cpu("subtitle_layer",[&](){
            return native_ui_layer(subtitles,true,0,1,true);
        });
        // Reserve one slot while optional HUD rows are composed, then present the subtitle above them.
        const unsigned layerLimit=uiMaxLayers-(haveSubtitles?1u:0u);
        XrCompositionLayerQuad wrist{XR_TYPE_COMPOSITION_LAYER_QUAD};
        const bool mapGeometry=world&&count<layerLimit&&perf147.cpu("wrist_layer",[&](){return wrist_layer(wrist,true);});
        const bool mapVisible=mapGeometry&&gx_ui_visibility::enabled(uiVisibility,gx_ui_visibility::Map);
        if(mapVisible)layers[count++]=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&wrist);
        XrCompositionLayerQuad wanted{XR_TYPE_COMPOSITION_LAYER_QUAD};
        if(world&&count<layerLimit&&perf147.cpu("wanted_ui_layer",[&](){return wanted_ui_layer(wanted,mapGeometry?&wrist:nullptr);}))layers[count++]=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&wanted);
        XrCompositionLayerQuad weaponHud{XR_TYPE_COMPOSITION_LAYER_QUAD};
        if(world&&count<layerLimit&&perf147.cpu("weapon_hud_layer",[&](){return weapon_hud_layer(weaponHud);}))layers[count++]=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&weaponHud);
        XrCompositionLayerQuad rightHud{XR_TYPE_COMPOSITION_LAYER_QUAD};
        const bool composeRight=world&&count<layerLimit;
        if(composeRight&&perf147.cpu("native_ui_layer",[&](){return native_ui_layer(rightHud,false,0,right_element_layer_allowance(count+(haveSubtitles?1u:0u)));}))
            layers[count++]=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&rightHud);
        std::array<XrCompositionLayerQuad,gx_ui_element::Count> rightElements{};
        if(composeRight&&!overlayState.visible&&rightPlanFrame==frame&&elementUiFrame==frame&&
           elementUiEye.swap&&!elementUiEye.acquired)for(unsigned k=0;k<rightElements.size();++k){
            rightElements[k].type=XR_TYPE_COMPOSITION_LAYER_QUAD;
            if(!(rightPlan.admittedMask&(1u<<k)))continue;
            demand(count<layerLimit,"UI_ELEMENT_LAYER_PREFLIGHT");
            if(perf147.cpu("native_ui_element_layer",[&](){return native_ui_element_layer(rightElements[k],k);}))layers[count++]=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&rightElements[k]);
        }
        std::array<XrCompositionLayerQuad,2> handContexts{};
        if(world)for(unsigned h=0;h<handContexts.size();++h){
            handContexts[h].type=XR_TYPE_COMPOSITION_LAYER_QUAD;
            if(count>=layerLimit){if(frame<=5||frame%120==0)log("UI_GAP reason=hand_layer_budget");break;}
            if(perf147.cpu("hand_context_layer",[&](){return hand_context_layer(handContexts[h],h);}))layers[count++]=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&handContexts[h]);
        }
        XrCompositionLayerQuad buttonsQuad{XR_TYPE_COMPOSITION_LAYER_QUAD}; // build167 item 3: the wrist buttons card
        if(world&&count<layerLimit&&perf147.cpu("buttons_layer",[&](){return buttons_layer(buttonsQuad);}))
            layers[count++]=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&buttonsQuad);
        std::array<XrCompositionLayerQuad,8> nativePanels{};
        if(world)for(unsigned n=0;n<nativePanels.size();++n){
            nativePanels[n].type=XR_TYPE_COMPOSITION_LAYER_QUAD;
            if(count>=layerLimit){if(frame<=5||frame%120==0)log("UI_GAP reason=runtime_layer_budget");break;}
            if(perf147.cpu("native_ui_layer",[&](){return native_ui_layer(nativePanels[n],true,n);}))layers[count++]=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&nativePanels[n]);
        }
        XrCompositionLayerQuad options{XR_TYPE_COMPOSITION_LAYER_QUAD};
        const auto modalStart=pacing.enabled && world && overlayState.visible ? Perf147::now():0;
        if(world&&count<layerLimit&&overlayState.visible){
            if(overlayState.version==3){
                if(perf147.cpu("native_menu_layer",[&](){return native_menu_layer(options);}))layers[count++]=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&options);
            }else{
            perf147.cpu("upload_overlay",[&](){upload_overlay();});options.space=head_space;options.eyeVisibility=XR_EYE_VISIBILITY_BOTH;
            options.layerFlags=XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT|XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT;
            options.subImage.swapchain=overlayEye.swap;options.subImage.imageRect.extent={gx_ui::Width,gx_ui::Height};
            options.pose.orientation.w=1;options.pose.position={0,0,-1.4f};options.size={1.04f,1.04f*static_cast<float>(gx_ui::Height)/static_cast<float>(gx_ui::Width)};
            layers[count++]=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&options);
            }
        }
        if(modalStart)pacing.overlayMs=double(Perf147::now()-modalStart)*1000./double(pacing.frequency);
        XrCompositionLayerQuad cheekyMenu{XR_TYPE_COMPOSITION_LAYER_QUAD};
        if(world&&count<layerLimit&&perf147.cpu("cheeky_menu_layer",[&](){return cheeky_menu_layer(cheekyMenu);}))
            layers[count++]=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&cheekyMenu);
        else if(!world&&cheekyMenuOpen)cheeky_menu_closed();
        std::array<XrCompositionLayerQuad,4> opticLayers{};unsigned opticCount=0;
        if(world&&count<layerLimit&&perf147.cpu("scope_optic_layers",[&](){return scope_optic_layers(opticLayers.data(),layerLimit-count,opticCount);}))
            for(unsigned i=0;i<opticCount;++i)layers[count++]=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&opticLayers[i]);
        const bool steadyEligible=submit && state==XR_SESSION_STATE_FOCUSED && !panel && !theatre.active &&
            !cheekyMenuOpen && !overlayState.visible;
        unsigned steadyMask=scopePanel.active ? 3u : opticCount ? scopeViewingMask : 0u;
        double opticFov=32.;
        if(!scopePanel.active && steadyMask){
            opticFov=scopeOptics[(steadyMask&1u)?0:1].halfAngle*(360./3.141592653589793);
            if(scopeSupport>=0)steadyMask|=1u<<scopeSupport;
        }
        gx_scope_scene::scene.present(world && steadyEligible,scopePanel.active && steadyEligible,GetTickCount64(),scopeZoom,
                                      gx_scope_steady::highZoomAmount(scopeZoom,extraScopeStabilization));
        if((scopePanel.active!=nativeScope) && scopeSceneReports<160 && steadyEligible){
            ++scopeSceneReports;
            if(!scopePanel.active && steamVrInput){
                const auto& copy=steamScopeCopy;
                log("SCOPE_COPY cumulative_frames="+std::to_string(copy.frames)+
                    " mean_ms="+std::to_string(copy.frames?copy.totalMs/copy.frames:0.)+
                    " peak_ms="+std::to_string(copy.peakMs)+" timeouts="+std::to_string(copy.timeouts)+
                    " failures="+std::to_string(copy.failures));
            }
            log("SCOPE_SCENE frame="+std::to_string(frame)+" live="+std::to_string(scopePanel.active)+
                " entry_delta_deg="+std::to_string(gx_scope_scene::scene.entryDegrees.load()));
        }
        note_scope_frame(scopePanel.active,steadyEligible?steadyMask:0u,opticFov,timing.predictedDisplayTime);
        if(haveSubtitles)layers[count++]=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&subtitles);
        XrCompositionLayerQuad performance{XR_TYPE_COMPOSITION_LAYER_QUAD};
        if(world && !theatre.active && count<uiMaxLayers && count<std::size(layers) && pacing.enabled &&
           timingPanel.swap && timing_layer(performance,gx_graphics::performanceOverlay().load(std::memory_order_relaxed))){
            layers[count++]=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&performance);
            pacing.drawn=true;
        }
        XrFrameEndInfo ei{XR_TYPE_FRAME_END_INFO};ei.displayTime=timing.predictedDisplayTime;ei.environmentBlendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;ei.layerCount=count;ei.layers=submit?layers:nullptr;
        if(submit&&!cancel)publish_cheeky_gaze(); // read by Cheeky at the next frame's DLSS evaluations
        const bool pacedWorld=world && !theatre.active && state==XR_SESSION_STATE_FOCUSED;
        pacing.overlayVersion=overlayState.visible ? overlayState.version : 0;
        pacing.hudFlags=pacing.enabled ? StartupPacing::latestHud(GetTickCount64()) : 0;
        const auto mode=StartupPacing::classify(pacing.overlayVersion,cheekyMenuOpen,pacing.hudFlags);
        pacing.seal(context.Get(),pacedWorld,mode);
        health("end_before");perf147.seal(context.Get());
        pacing.mark(StartupPacing::End);
        check(perf147.cpu("xrEndFrame",[&](){return api.EndFrame(session,&ei);}),"EndFrame");
        if(pacing.enabled)pacing.finish(Perf147::now(),frame,double(timing.predictedDisplayPeriod)*1e-6,pacedWorld,script_vehicle(),log,mode,submit && panel);
        begun=false;scopeSources.invalidate();invalidate_scope_optics(!cancel);health("end_after");if(submit){if(scopePanel.active)++scope_frames;else if(panel)++menu_frames;else{++submitted;if(theatre.active)++theatre_frames;}}
        perf147.cpuRecord(frame,generation,cancel?"cancel":"finish",timing.predictedDisplayTime,timing.predictedDisplayPeriod,timing.shouldRender!=0,perfStart147,Perf147::now());
        LARGE_INTEGER qpc;QueryPerformanceCounter(&qpc);
        if(!compact_logging||frame<=5||frame%120==0)log("FRAME id="+std::to_string(frame)+" generation="+std::to_string(generation)+" display_time="+std::to_string(timing.predictedDisplayTime)+" qpc="+std::to_string(qpc.QuadPart)+" copies="+std::to_string(copied)+" layers="+std::to_string(ei.layerCount)+" mode="+(scopePanel.active?"SCOPE":panel?"MENU":theatre.active?"THEATRE":"WORLD")+" projection="+(world?"1":"0")+" subtitles="+(haveSubtitles?"1":"0")+
            " wanted="+(wanted.subImage.swapchain?"1":"0")+" map="+(mapVisible?"1":"0"));
    }

#pragma once

namespace native_xr {
// compose() has no session handle. Match the candidate views to the captured
// display time as well as frame and generation across OpenXR activations.
inline std::atomic<bool> recordRiderViews{false};
inline std::atomic<uint64_t> capturedRiderMount{0}, capturedHeldMount{0}, lastBikeMount{0};
inline std::atomic<uint64_t> fittingRiderMount{0}, fittedRiderMount{0};
inline std::mutex riderViewsMutex;
inline uint64_t riderFrame=0,riderGeneration=0;
inline int64_t riderDisplayTime=0;
inline GxViews riderViews{};
inline void record_rider_views(const GxFrame& frame,const GxViews& views) {
    if(!recordRiderViews.load(std::memory_order_relaxed))return;
    std::lock_guard<std::mutex> lock(riderViewsMutex);
    riderFrame=frame.id;
    riderGeneration=frame.generation;
    riderDisplayTime=frame.display_time;
    riderViews=views;
}

// The script records simulation landmarks while this shared request exists.
// Capture one world pair after the rider has settled and looks down at the torso.
inline void arm_rider_image(Session& x,const std::wstring& directory) {
    const auto dir=gx_bike_settings::directory();
    recordRiderViews=false;
    if(dir.empty())return;
    const auto request=dir+L"\\capture-bike-rider-stereo.once";
    const auto separator=directory.find_last_of(L"/\\");
    const auto sessionMarker=directory.substr(0,separator)+L"\\capture-bike-rider-mounts.once";
    const bool perMount=GetFileAttributesW((dir+L"\\capture-bike-rider-mounts.once").c_str())!=INVALID_FILE_ATTRIBUTES
        || GetFileAttributesW(sessionMarker.c_str())!=INVALID_FILE_ATTRIBUTES;
    if(!perMount && GetFileAttributesW(request.c_str())==INVALID_FILE_ATTRIBUTES)return;
    recordRiderViews=true;
    x.log(perMount ? "BIKE rider stereo armed per mount" : "BIKE rider stereo armed");
    x.rider_image=[&x,request,directory,perMount,mount=uint64_t{},settledSince=uint64_t{},pair=uint64_t{},heldPair=false,done=false]
        (ID3D11Texture2D* image,unsigned eye) mutable {
        if(done)return;
        try {
            if(eye==0){
                pair=0;
                const auto now=GetTickCount64();
                const int current=seatSeated.load() && x.markerVehicle && now-x.markerTick<=150 ? x.markerVehicle : 0;
                if(!current || !x.viewModel)return;
                if(perMount && mount && capturedHeldMount.load()==mount && lastBikeMount.load()==mount)return;
                const auto report=current_bike_report();
                if(report.vehicle!=current || report.model!=x.viewModel || now-report.tick>150 || !report.mount)return;
                if(perMount && capturedHeldMount.load()==report.mount)return;
                heldPair=x.barHeld==3 && now-x.barChangedTick>=450;
                if(perMount && capturedRiderMount.load()==report.mount && !heldPair)return;
                if(report.mount!=mount){mount=report.mount;settledSince=now;}
                const auto vehicle=report.vehicle;
                const auto& q=x.rendered[0].pose.orientation;
                const auto forwardY=2*(q.w*q.x-q.y*q.z);
                const auto elapsed=now-settledSince;
                if(elapsed<700)return;
                // Prefer the fitted skin pose in a comparison run. Keep a baseline
                // picture if this rider cannot be fitted or is already moving.
                if(perMount && fittingRiderMount.load()==mount && fittedRiderMount.load()!=mount && elapsed<6000)return;
                if(perMount ? (forwardY>-.5f && elapsed<3500) : forwardY>-.30f)return;
                if(!perMount && GetFileAttributesW(request.c_str())==INVALID_FILE_ATTRIBUTES){done=true;recordRiderViews=false;return;}
                pair=x.frame;
                D3D11_TEXTURE2D_DESC shape{};image->GetDesc(&shape);
                std::ostringstream msg;
                msg<<std::setprecision(9)<<"BIKE rider stereo frame="<<pair<<" qpc="<<Perf147::now()
                   <<" vehicle="<<vehicle<<" model="<<std::hex<<x.viewModel<<std::dec<<" held="<<x.barHeld
                   <<" mount="<<mount<<" size="<<shape.Width<<'x'<<shape.Height;
                auto appendPose=[&](const GxPose& p){
                    msg<<p.x<<','<<p.y<<','<<p.z<<','<<p.qx<<','<<p.qy<<','<<p.qz<<','<<p.qw;
                };
                msg<<" seat=";appendPose(x.panelPlacements.vehicle);
                for(unsigned i=0;i<2;++i){
                    const auto& v=x.rendered[i];
                    msg<<" eye"<<i<<'=';appendPose(pod(pose(v.pose)));
                    msg<<" fov"<<i<<'='<<v.fov.angleLeft<<','<<v.fov.angleRight<<','<<v.fov.angleUp<<','<<v.fov.angleDown;
                    msg<<" bar"<<i<<'=';appendPose(x.barTargets[i]);
                }
                {
                    std::lock_guard<std::mutex> lock(riderViewsMutex);
                    if(pair==riderFrame && x.generation==riderGeneration && x.timing.predictedDisplayTime==riderDisplayTime){
                        for(unsigned i=0;i<2;++i){
                            msg<<" camera"<<i<<'=';
                            for(unsigned k=0;k<16;++k)msg<<(k?",":"")<<riderViews.camera[i][k];
                            msg<<" proj"<<i<<'=';
                            for(unsigned k=0;k<16;++k)msg<<(k?",":"")<<riderViews.projection[i][k];
                        }
                    }
                }
                x.log(msg.str());
            }
            if(!pair || pair!=x.frame)return;
            save_first_image(x,image,eye,directory,L"/bike-rider-"+std::to_wstring(pair));
            if(eye==1){
                x.log("BIKE rider stereo saved frame="+std::to_string(pair)+" mount="+std::to_string(mount));
                if(perMount){capturedRiderMount=mount;if(heldPair)capturedHeldMount=mount;return;}
                done=true;recordRiderViews=false;
                if(!DeleteFileW(request.c_str()))x.log("BIKE rider stereo request could not be cleared");
            }
        }catch(const std::exception& error){
            done=true;recordRiderViews=false;
            x.log(std::string("BIKE rider stereo failed ")+error.what());
        }
    };
}
}

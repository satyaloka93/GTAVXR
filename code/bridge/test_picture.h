#pragma once
#include "../shared/test_picture.h"
#include <fstream>

namespace native_xr {
inline gx_picture::Timer pictureTimer;
// Game-thread bone observations are collected only during the final second
// of a requested photo. Their distance is to the estimated 18 cm input ring.
struct CarPictureSample {
    int car=0,driveBy=0;
    float left=0,right=0;
    uint64_t tick=0;
};
inline std::mutex carPictureMutex;
inline CarPictureSample carPictureSample;
inline struct PictureContext { char text[384]{}; uint64_t tick=0; } pictureContext;
class TestPicture {
    uint64_t frame_=0,generation_=0;
    std::wstring label_,leftPath_;
    bool writing_=false,leftSaved_=false;
    ComPtr<ID3D11Texture2D> images_[2];
    std::string poseReceipt_;
    static std::string poseReceipt(const Session& x){
        std::ostringstream receipt;
        const auto now=GetTickCount64();
        {
            std::lock_guard<std::mutex> lock(carPictureMutex);
            if(pictureContext.tick && now-pictureContext.tick<=160)
                receipt<<" "<<pictureContext.text<<" context_age_ms="<<(now-pictureContext.tick);
            else receipt<<" context=unavailable";
        }
        if(x.bodyRelativeOnFoot && !seatSeated.load()){
            receipt<<" torso_cue="<<x.footHeading.inputSource()
                   <<" tracked_hands="<<x.footHeading.handMask()
                   <<" head_deg="<<x.footHeading.headDegrees()
                   <<" torso_deg="<<x.footHeading.torsoDegrees();
        }
        const int support=x.lastSupportHand;
        receipt<<" confirmed_support_hand="<<(support>=0 && now-x.supportSeen<=70
            ? (support==0 ? "left" : "right") : "unconfirmed");
        const auto fit=weaponFitHand.load();
        const unsigned hand=unsigned(fit&3);
        const bool fresh=fit && now>=(fit>>2) && now-(fit>>2)<85;
        receipt<<" compact_pose_hand="<<(fresh && hand==1 ? "left" : fresh && hand==2 ? "right" : "unconfirmed");
        if(x.carIdentity){
            receipt<<" car="<<x.carIdentity<<" wheel_held="<<x.carControls.held
                   <<" grip_degrees_L_R="<<x.gripClock[0]*57.2957795<<","<<x.gripClock[1]*57.2957795
                   <<" native_aim_press="<<x.carControls.aiming()<<" steering="<<x.carControls.steering;
            {
                std::lock_guard<std::mutex> lock(carMutex);
                receipt<<" wheel_travel_deg="<<carReport.travelDegrees
                       <<" direct_steer="<<(directCar==x.carIdentity && GetTickCount64()-directCarTick<=120);
            }
            std::lock_guard<std::mutex> lock(carPictureMutex);
            auto age=GetTickCount64()-carPictureSample.tick;
            if(carPictureSample.car==x.carIdentity && age<=160)
                receipt<<" gta_driveby="<<carPictureSample.driveBy<<" palm_to_estimated_rim_m="
                       <<carPictureSample.left<<","<<carPictureSample.right<<" sample_ms_ago="<<age;
        }else receipt<<" bike_model="<<std::hex<<x.viewModel<<std::dec<<" held="<<x.barHeld;
        return receipt.str();
    }
    void finish(bool saved) noexcept {
        if(!saved && leftSaved_)DeleteFileW(leftPath_.c_str());
        images_[0].Reset();images_[1].Reset();
        writing_=leftSaved_=false;
        pictureTimer.finish(saved);
    }
public:
    ~TestPicture(){if(writing_)finish(false);}
    void stage(Session& x,ID3D11Texture2D* source,unsigned eye) noexcept {
        if(!writing_ && !pictureTimer.pending())return;
        try{
            if(writing_ && (frame_!=x.frame || generation_!=x.generation)){
                finish(false);
                x.log("TEST_PICTURE incomplete stereo frame");
                return;
            }
            if(x.panel || x.scopePanel.active || x.theatre.active || x.theatre.discard)return;
            if(eye==0){
                if(!pictureTimer.claim(GetTickCount64()))return;
                writing_=true;frame_=x.frame;generation_=x.generation;
                poseReceipt_=poseReceipt(x)+" stage=final_world size="+std::to_string(x.width)+"x"+std::to_string(x.height)
                    +" filter="+gx_graphics::filterName(x.eyeChain.filter)+" sharpness_percent="+std::to_string(int(x.eyeChain.sharpness*100+.5f));
                label_=L"/test-picture-"+std::to_wstring(generation_)+L"-"+std::to_wstring(frame_);
                leftPath_=x.chainDataDir+label_+L"-L.bmp";
            }else if(!writing_)return;
            images_[eye]=stage_image(x,source,true);
        }catch(const std::exception& error){
            if(writing_)finish(false);
            try{x.log(std::string("TEST_PICTURE staging failed ")+error.what());}catch(...){}
        }
    }
    // Map only after both swapchain images have been released. Never save a mixed pair.
    void save(Session& x) noexcept {
        if(!writing_)return;
        try{
            demand(images_[0] && images_[1] && frame_==x.frame && generation_==x.generation,"SCREENSHOT_PAIR");
            save_staged_image(x,images_[0],leftPath_);
            leftSaved_=true;
            save_staged_image(x,images_[1],x.chainDataDir+label_+L"-R.bmp");
            finish(true);
            std::ostringstream receipt;
            receipt<<"TEST_PICTURE saved frame="<<frame_<<" generation="<<generation_<<poseReceipt_;
            const auto record=receipt.str();
            x.log(record);
            std::ofstream metadata((x.chainDataDir+label_+L".txt").c_str());
            metadata<<record<<"\n";
            metadata.close();
            if(!metadata)x.log("TEST_PICTURE metadata file write failed");
        }catch(const std::exception& error){
            if(writing_)finish(false);
            try{x.log(std::string("TEST_PICTURE failed ")+error.what());}catch(...){}
        }
    }
};
}

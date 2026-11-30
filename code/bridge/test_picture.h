#pragma once
#include "../shared/test_picture.h"

namespace native_xr {
inline gx_picture::Timer pictureTimer;
class TestPicture {
    uint64_t frame_=0,generation_=0;
    std::wstring label_,leftPath_;
    bool writing_=false,leftSaved_=false;
    void finish(bool saved) noexcept {
        if(!saved && leftSaved_)DeleteFileW(leftPath_.c_str());
        writing_=leftSaved_=false;
        pictureTimer.finish(saved);
    }
public:
    ~TestPicture(){if(writing_)finish(false);}
    void capture(Session& x,ID3D11Texture2D* source,unsigned eye) noexcept {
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
                label_=L"/test-picture-"+std::to_wstring(generation_)+L"-"+std::to_wstring(frame_);
                leftPath_=x.chainDataDir+label_+L"-L.bmp";
            }else if(!writing_)return;
            save_first_image(x,source,eye,x.chainDataDir,label_);
            if(eye==0){leftSaved_=true;return;}
            finish(true);
            std::ostringstream receipt;
            receipt<<"TEST_PICTURE saved frame="<<frame_<<" generation="<<generation_
                   <<" bike_model="<<std::hex<<x.viewModel<<std::dec<<" held="<<x.barHeld;
            x.log(receipt.str());
        }catch(const std::exception& error){
            if(writing_)finish(false);
            try{x.log(std::string("TEST_PICTURE failed ")+error.what());}catch(...){}
        }
    }
};
}

#ifndef _WIN32
#define _finite std::isfinite
#endif
#include "../mission_lens.h"
#include <cassert>
#include <limits>
int main(){
    gx_camera::VideoLens video;
    gx_camera::Lens lens;
    // Recorded terrace position, opening FOV, zoom samples and actual eye size.
    float sample[7]={-33.4707f,318.6031f,113.3355f,-1.6576f,0,-170.9825f,45};
    assert(!video.read(1,lens));
    double lastScale=0;unsigned place=0;
    for(float fov:{45.f,33.08422f,25.8924f,18.39173f,7.5f}){
        sample[6]=fov;
        assert(video.publish(sample,12) && video.read(23,lens));
        if(place)assert(lens.placement==place);
        place=lens.placement;
        auto request=lens.request(.1,1000);
        auto plan=gx_theatre::plan(request,3400,3464,.063);
        assert(plan.valid);
        GxViews out{};out.size=sizeof(out);
        gx_theatre::compose(request,plan,lens.vi.data(),out);
        for(int e=0;e<2;++e){
            assert(out.projection[e][5]>lastScale);
            double cotangent=out.projection[e][5]/(plan.uv[3]-plan.uv[1]);
            assert(std::abs(cotangent-1/std::tan(fov*std::acos(-1.)/360))<1e-6);
            for(int i=0;i<12;++i)assert(std::abs(out.camera[e][i]-lens.vi[i])<1e-6);
        }
        for(int i=0;i<3;++i)assert(std::abs((out.camera[0][12+i]+out.camera[1][12+i])*.5-sample[i])<1e-6);
        lastScale=out.projection[0][5];
        sample[3]+=3;sample[5]-=5;
        auto rot=shared086::native_angles(lens.vi,0);
        assert(std::abs(rot[0]-sample[3]+3)<1e-4);
        assert(std::abs(std::remainder(rot[2]-sample[5]-5,360.))<1e-4);
    }
    assert(!video.read(163,lens) && !video.wanted());
    assert(video.publish(sample,180) && video.read(185,lens) && lens.placement!=place);
    assert(!video.publish(nullptr,190) && !video.read(191,lens));
    sample[6]=0;assert(!video.publish(sample,192));
    sample[6]=45;sample[1]=std::numeric_limits<float>::quiet_NaN();
    assert(!video.publish(sample,195));
}

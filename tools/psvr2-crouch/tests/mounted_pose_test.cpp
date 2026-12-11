// Exercise the adapter's actual dispatcher, publication and restore paths without GTA.
#include "../native/bike_pose_105.cpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <limits>

namespace {
constexpr int count=19;
const std::array<short,count> tree={-1,0,1,2,2,4,5,2,7,8,1,10,11,1,13,14,3,6,9};
using Bones=std::array<Matrix,count>;
Bones stock{}, locals{}, expected{}, rendered{}, animated{};
alignas(16) unsigned char actor[0x1600]{}, drawable[0x40]{}, layout[0x40]{};
void* table[91]{};
int vehicle=0;
Skeleton skel{layout,nullptr,locals.data(),rendered.data(),count};
int calls=0;
bool lateAnimation=false;
int cycleFrame=-1;
void check(bool value,const char* message) {
    if (!value) { std::fprintf(stderr,"%s\n",message); std::exit(1); }
}
template<class T> void set(void* object,size_t offset,T value) {
    std::memcpy(static_cast<unsigned char*>(object)+offset,&value,sizeof(value));
}
void* noFragment(void*) { return nullptr; }
uintptr_t animate(void*,unsigned char pass) {
    ++calls;
    rendered=stock; // Simulate the native animation replacing every global.
    if (lateAnimation)
        for(int i=1;i<count;++i)
            XMStoreFloat4x4(&rendered[i],affine(stock[i])*XMMatrixRotationZ(.3f)*XMMatrixTranslation(.03f,0,.04f));
    if(cycleFrame>=0){
        const float phase=cycleFrame*.20f;
        float rise=cycleFrame<20 ? 0.f : .18f;
        for(int i=1;i<count;++i){
            float pedal=i>=10 && i<=15 ? std::sin(phase+(i>=13 ? XM_PI : 0))*.15f : 0;
            XMStoreFloat4x4(&rendered[i],affine(stock[i])*XMMatrixTranslation(0,pedal,rise+pedal*.6f));
        }
    }
    animated=rendered;
    return 0x1200+pass;
}
bool same(const Matrix& a,const Matrix& b) {
    for (int r=0;r<4;++r) for (int c=0;c<3;++c)
        if (!std::isfinite(a.m[r][c]) || std::abs(a.m[r][c]-b.m[r][c])>2e-5f) return false;
    return true;
}
void testFingerLatches() {
    constexpr int n=1+handBones;
    std::array<Matrix,n> palette;
    std::array<short,n> parents{};
    int joints[handBones];
    auto put=[&](int i,float x,float y,float z){
        XMStoreFloat4x4(&palette[i],XMMatrixTranslation(x,y,z));
    };
    put(0,0,0,0);
    for(int h=0;h<2;++h){
        int first=1+h*sideBones;
        float x=h ? .22f : -.22f;
        for(int j=0;j<sideBones;++j){
            joints[first-1+j]=first+j;
            parents[first+j]=short(j==0 ? 0 : j>=3 && (j-3)%3==0 ? first+2 : first+j-1);
        }
        put(first,x,0,.5f);put(first+1,x+(h ? .05f : -.05f),.12f,.26f);put(first+2,x,.25f,.35f);
        for(int f=0;f<5;++f){
            int j=first+3+3*f;float lateral=x+(f-2)*.013f;
            put(j,lateral,.33f,.35f);put(j+1,lateral,.355f,.34f);put(j+2,lateral,.35f,.316f);
        }
    }
    auto initial=palette;
    Skeleton sk{layout,nullptr,nullptr,palette.data(),n};
    HandRig rig;rig.count=n;rig.skeleton=&sk;rig.layout=layout;rig.ped=actor;
    check(handLayout(rig,joints,parents.data()),"finger chain binding failed");
    auto pos=[&](int i){return affine(palette[i]).r[3];};
    auto centre=[&](int wrist){
        int i=wrist+4;
        return .5f*(curlCenter(pos(i),pos(i+1),pos(i+2))+curlCenter(pos(i+3),pos(i+4),pos(i+5)));
    };
    // Left is already wrapped around the bar, right needs a substantial correction.
    XMStoreFloat3(&rig.bars[0],centre(3)+XMVectorSet(.004f,.007f,-.004f,0));
    XMStoreFloat3(&rig.bars[1],centre(3+sideBones)+XMVectorSet(-.10f,-.06f,.08f,0));
    static SavedPalette cache;
    check(applyHands(rig,&sk,cache) && !std::memcmp(initial.data(),palette.data(),sizeof(palette)),
          "no on-foot sample must leave the game's fingers alone");
    cache.restore(actor,&sk);
    auto drawnTip=[&](int distal){
        auto before=affine(initial[distal]);
        auto tip=before.r[3]+(before.r[3]-affine(initial[distal-1]).r[3])*.65f;
        return XMVector3TransformCoord(tip,XMMatrixInverse(nullptr,before)*affine(palette[distal]));
    };
    // Squeeze controls only the selected hand in the final draw. Verify the
    // points consumed by collision queries against that same rendered palette.
    rig.foot=true;
    rig.restoreTrackedWrists=true;rig.wristMask=3;
    const auto leftTarget=pos(3)+XMVectorSet(-.08f,.025f,-.03f,0);
    const auto rightTarget=pos(3+sideBones)+XMVectorSet(.035f,.03f,.08f,0);
    XMStoreFloat4x4(&rig.wristTargets[0],XMMatrixTranslationFromVector(leftTarget));
    XMStoreFloat4x4(&rig.wristTargets[1],XMMatrixTranslationFromVector(rightTarget));
    check(applyHands(rig,&sk,cache),"Stun Rod tracked wrists rejected");
    check(length3(pos(3)-leftTarget)<.001f && length3(pos(3+sideBones)-rightTarget)<.001f,
          "Stun Rod wrists did not follow independent controllers");
    cache.restore(actor,&sk);
    rig.wristMask=rig.wristOrientationMask=2;
    const auto movedRight=rightTarget+XMVectorSet(-.015f,-.03f,.03f,0);
    const auto turnedRight=XMMatrixRotationZ(.6f)*XMMatrixTranslationFromVector(movedRight);
    XMStoreFloat4x4(&rig.wristTargets[1],turnedRight);
    // The equipped rod can animate the wrist downward by 90 degrees.
    // The independent reference must replace that orientation on the first draw.
    XMStoreFloat4x4(&palette[3+sideBones],XMMatrixRotationX(-XM_PIDIV2)*XMMatrixTranslationFromVector(pos(3+sideBones)));
    check(applyHands(rig,&sk,cache),"Stun Rod remaining wrist rejected");
    check(same(palette[3],initial[3]) && length3(pos(3+sideBones)-movedRight)<.001f &&
          length3(affine(palette[3+sideBones]).r[0]-turnedRight.r[0])<.001f,
          "Stun Rod wrist did not rotate or tracking loss disturbed the other arm");
    cache.restore(actor,&sk);
    palette[3+sideBones]=initial[3+sideBones];
    rig.restoreTrackedWrists=false;rig.wristMask=rig.wristOrientationMask=0;
    check(!std::memcmp(initial.data(),palette.data(),sizeof(palette)),"Stun Rod fit survived release");
    std::puts("PASS Stun Rod independent wrist tracking, rotation, tracking loss and release");
    const GripSection receiver{-.026f,.026f,-.081f,.007f};
    check(receiver.intersects(-.04f,0,.08f,0),"finger link can cross a receiver with both endpoints outside");
    check(!receiver.intersects(-.04f,.012f,.08f,0),"palm-side sweep must stay below the receiver");
    for(float halfWidth:{.0185f,.0255f}){
        const GripSection skin{-halfWidth-.005f,halfWidth+.005f,-.068f,.005f};
        float x=.005f,y=.014f;
        for(float segment:{.034f,.024f,.018f}){
            float dx,dy;
            check(receiverLink(x,y,segment,skin,dx,dy),"no path around the receiver");
            check(!skin.intersects(x,y,dx,dy) && std::abs(std::hypot(dx,dy)-segment)<1e-5f,
                  "receiver link length or clearance");
            x+=dx;y+=dy;
        }
        check(std::abs(x-skin.x1)<.002f && y<-.012f,"fingertip floating away from receiver side");
    }
    for(int side=0;side<2;++side){
        int wrist=3+side*sideBones,primary=3+(1-side)*sideBones;
        auto goal=(pos(wrist)+pos(wrist+7))*.5f+XMVectorSet(side?-.045f:.045f,.012f,-.035f,0);
        rig.supportSide=side;rig.supportForward={0,1,0};rig.supportUp={0,0,1};
        XMStoreFloat3(&rig.supportPalm,goal-pos(primary));
        check(applyHands(rig,&sk,cache),"supported draw rejected");
        check(length3((pos(wrist)+pos(wrist+7))*.5f-goal)<.001f,"support palm missed the exterior target");
        for(int j=primary-2;j<primary+16;++j)check(same(palette[j],initial[j]),"support changed the primary arm");
        auto knuckles=XMVector3Normalize(pos(wrist+4)-pos(wrist+13));
        check(dot3(knuckles,XMVectorSet(0,0,1,0))>.99f,"support index below little finger");
        cache.restore(actor,&sk);
        check(!std::memcmp(initial.data(),palette.data(),sizeof(palette)),"support survived release");
        for(int model:{1,2,3}){
            rig.compactWeapon=model;
            rig.supportForward=model==1?XMFLOAT3{0,1,0}:XMFLOAT3{side?-1.f:1.f,0,0};
            rig.supportUp=model==1?XMFLOAT3{0,0,1}:XMFLOAT3{0,1,0};
            const auto axis=XMLoadFloat3(&rig.supportUp);
            const auto along=XMLoadFloat3(&rig.supportForward);
            const auto outward=XMVector3Cross(along,axis)*(side==0?-1.f:1.f);
            rig.supportShape=model==1 ? XMFLOAT3{.015f,.030f,0} : XMFLOAT3{.019f,0,.074f};
            auto centre=goal-outward*(model==1?.029f:.019f)+along*(model==1?.021f:.012f);
            XMStoreFloat3(&rig.supportPalm,centre-pos(primary));
            check(applyHands(rig,&sk,cache),"compact support draw failed");
            check(rig.compactLinks==15 && rig.compactIntrusions==0,"drawn finger link penetrated the measured grip section");
            for(int d=0;d<5;d++){
                int first=wrist+1+3*d;
                for(int k=1;k<=2;k++){
                    float before=length3(affine(initial[first+k]).r[3]-affine(initial[first+k-1]).r[3]);
                    check(std::abs(before-length3(pos(first+k)-pos(first+k-1)))<.0005f,"support length changed");
                }
            }
            for(int j=primary-2;j<primary+16;++j)check(same(palette[j],initial[j]),"compact pose changed primary");
            cache.restore(actor,&sk);rig.compactWeapon=0;
        }
    }
    {
        // The first-person aim pass can change the firing wrist after the script
        // samples the object. Use the saved relative gun frame at the new yaw.
        const int wrist=3,main=3+sideBones;
        rig.supportSide=0;rig.compactWeapon=2;rig.supportForward={1,0,0};rig.supportUp={0,1,0};
        const auto centre=(pos(wrist)+pos(wrist+7))*.5f+XMVectorSet(.018f,.025f,.039f,0);
        XMStoreFloat3(&rig.supportPalm,centre-pos(main));
        check(applyHands(rig,&sk,cache),"initial compact palm frame failed");
        const auto samplePalm=(pos(wrist)+pos(wrist+7))*.5f;
        cache.restore(actor,&sk);palette=initial;
        const auto pivot=pos(main);
        const auto twist=XMMatrixTranslationFromVector(-pivot)*XMMatrixRotationZ(.24f)*XMMatrixTranslationFromVector(pivot);
        for(int j=main;j<main+16;++j)XMStoreFloat4x4(&palette[j],affine(palette[j])*twist);
        const auto outward=XMVectorSet(0,0,-1,0);
        const auto expected=XMVector3TransformCoord(samplePalm,twist);
        check(applyHands(rig,&sk,cache) && rig.supportDraw==SupportDraw::Applied,"turned firing wrist did not retain support");
        check(length3((pos(wrist)+pos(wrist+7))*.5f-expected)<.001f,"second hand lost its gun-local placement on aim");
        cache.restore(actor,&sk);palette=initial;

        // A support hand near the thigh is over 45 cm from the contact point.
        // Keep this reachable gun within the measured arm span.
        const auto initialWrist=pos(wrist);
        put(wrist-1,-.26f,0,.24f);put(wrist,-.28f,.05f,.02f);
        const auto lower=pos(wrist)-initialWrist;
        for(int j=wrist+1;j<wrist+16;++j)
            XMStoreFloat4x4(&palette[j],affine(palette[j])*XMMatrixTranslationFromVector(lower));
        const auto goal=XMVectorSet(-.12f,.37f,.42f,1);
        const auto laidDown=(pos(wrist)+pos(wrist+7))*.5f;
        check(length3(laidDown-goal)>.45f,"reachable supported grip must reproduce the old palm-distance rejection");
        XMStoreFloat3(&rig.supportPalm,goal-pos(main)-outward*.019f+XMVectorSet(.012f,0,0,0));
        check(applyHands(rig,&sk,cache) && rig.supportDraw==SupportDraw::Applied,"reachable weapon rejected based on the old palm position");
        check(length3((pos(wrist)+pos(wrist+7))*.5f-goal)<.016f && rig.compactError<.001f,"reach solution missed the gun");
        cache.restore(actor,&sk);palette=initial;
    }
    // GTA may replace the active palette for an armed animation. A matching
    // layout and count preserve joint indices, but a different layout does not.
    auto replacementPalette=initial;
    Skeleton replacement{layout,nullptr,nullptr,replacementPalette.data(),n};
    rig.supportSide=0;rig.compactWeapon=1;rig.supportForward={0,1,0};rig.supportUp={0,0,1};
    auto replacementGoal=(pos(3)+pos(10))*.5f;
    XMStoreFloat3(&rig.supportPalm,replacementGoal-pos(3+sideBones));
    check(applyHands(rig,&replacement,cache) && rig.supportDraw==SupportDraw::Applied,
          "compact support discarded a live palette with the same joint layout");
    check(!std::memcmp(initial.data(),palette.data(),sizeof(palette)),"compact support edited the old palette");
    cache.restore(actor,&replacement);
    check(!std::memcmp(initial.data(),replacementPalette.data(),sizeof(replacementPalette)),
          "compact support survived release in the replacement palette");
    auto* goodLayout=replacement.layout;
    replacement.layout=nullptr;
    check(!applyHands(rig,&replacement,cache) && rig.supportDraw==SupportDraw::Skeleton,
          "compact support accepted a changed skeleton layout");
    replacement.layout=goodLayout;
    rig.skeleton=&sk;rig.compactWeapon=0;
    {
        // One first-person draw can use the original, another its independent IK
        // copy. They need the same grip policy against their own primary wrist.
        const int main=3+sideBones;
        const auto pivot=pos(main);
        const auto yaw=XMMatrixTranslationFromVector(-pivot)*XMMatrixRotationZ(.28f)*XMMatrixTranslationFromVector(pivot);
        auto copyStock=initial;
        for(int j=main;j<main+16;++j)XMStoreFloat4x4(&copyStock[j],affine(copyStock[j])*yaw);
        auto copyDraw=copyStock;
        Skeleton alternate{layout,nullptr,nullptr,copyDraw.data(),n};
        rig.supportSide=0;rig.compactWeapon=2;rig.supportForward={1,0,0};rig.supportUp={0,1,0};
        rig.supportShape={.019f,0,.074f};
        const auto centre=(pos(3)+pos(10))*.5f+XMVectorSet(.018f,.025f,.039f,0);
        XMStoreFloat3(&rig.supportPalm,centre-pivot);
        static SavedPalette copyCache;
        rig.compactPalettes=0;
        check(applyHands(rig,&sk,cache) && rig.supportDraw==SupportDraw::Applied,"primary compact palette was not prepared");
        rig.compactPalettes=1;
        const auto palm=(pos(3)+pos(10))*.5f;
        check(applyCompactCopy(rig,&alternate,copyCache) && rig.compactPalettes==3,"alternate compact palette was not prepared");
        const auto otherPalm=(affine(copyDraw[3]).r[3]+affine(copyDraw[10]).r[3])*.5f;
        check(length3(otherPalm-XMVector3TransformCoord(palm,yaw))<.001f,"alternate rig used the primary rig's old aim");
        for(int j=main;j<main+16;++j)check(same(copyDraw[j],copyStock[j]),"alternate fit changed the firing hand");
        auto localCopy=copyStock;
        for(int j=1;j<n;++j)
            XMStoreFloat4x4(&localCopy[j],affine(copyStock[j])*XMMatrixInverse(nullptr,affine(copyStock[parents[j]])));
        const auto localOriginal=localCopy;
        alternate.local=localCopy.data();
        static CompactLocalPose localFit;
        localFit.publish(&alternate,copyCache,parents.data());
        auto rebuilt=localCopy;
        for(int j=1;j<n;++j){
            XMStoreFloat4x4(&rebuilt[j],affine(localCopy[j])*affine(rebuilt[parents[j]]));
            check(same(rebuilt[j],copyDraw[j]),"animation rebuild discarded supported hand");
        }
        localFit.restore(actor,&alternate);
        check(!std::memcmp(localCopy.data(),localOriginal.data(),sizeof(localCopy)),"release left fitted locals");
        copyCache.restore(actor,&alternate);
        cache.restore(actor,&sk);
        check(!std::memcmp(copyDraw.data(),copyStock.data(),sizeof(copyDraw)) &&
              !std::memcmp(palette.data(),initial.data(),sizeof(palette)),"release failed to restore both palettes separately");
        rig.compactWeapon=0;
    }
    rig.supportSide=-1;
    for(unsigned mask:{1u,2u,3u,0u}){
        for(int h=0;h<2;h++)rig.squeeze[h]=(mask&(1u<<h))?1.f:0.f;
        check(applyHands(rig,&sk,cache),"on-foot draw was skipped");
        for(int h=0;h<2;h++){
            int wrist=3+h*sideBones;
            check(same(palette[wrist],initial[wrist]),"squeezing displaced the wrist");
            int lastMiddle=wrist+9;
            check(same(palette[lastMiddle],initial[lastMiddle])==!(mask&(1u<<h)),
                  "finger squeeze changed the wrong hand");
            auto tip=drawnTip(lastMiddle);
            auto distal=affine(initial[lastMiddle]).r[3];
            auto middle=affine(initial[lastMiddle-1]).r[3];
            auto openOffset=distal+(distal-middle)*.65f-pos(wrist);
            check(length3(openOffset-XMLoadFloat3(&rig.probeOffsets[h][2]))<.00001f,
                  "curl fed the corrected fingertip back into the next collision query");
            auto reported=XMLoadFloat3(&rig.drawOffsets[h][3]);
            check(length3(tip-pos(wrist)-reported)<.00001f,"collision readback missed the drawn fingertip");
        }
        cache.restore(actor,&sk);
        check(!std::memcmp(initial.data(),palette.data(),sizeof(palette)),"squeeze leaked into the next draw");
    }
    // Two parallel planes: one in the path of a closing finger, another in
    // the path of an open finger. Read the rendered joints after each solve.
    for(int h=0;h<2;h++){
        int wrist=3+h*sideBones,mid=wrist+7;
        auto clearance=[&](FXMVECTOR normal){
            auto tip=drawnTip(mid+2);
            return std::min({dot3(normal,pos(mid+1)-pos(wrist)),dot3(normal,pos(mid+2)-pos(wrist)),
                dot3(normal,tip-pos(wrist))});
        };
        for(int closing=0;closing<=1;closing++){
            rig.surfaceMask=0;rig.squeeze[h]=float(closing);
            check(applyHands(rig,&sk,cache),"free finger sample missing");
            auto reference=palette;
            const XMVECTOR directions[]={XMVectorSet(0,0,1,0),XMVectorSet(0,0,-1,0),
                XMVectorSet(0,1,0,0),XMVectorSet(0,-1,0,0)};
            float initialGaps[4];
            for(int n=0;n<4;n++)initialGaps[n]=clearance(directions[n]);
            cache.restore(actor,&sk);rig.squeeze[h]=float(1-closing);
            check(applyHands(rig,&sk,cache),"alternative finger pose missing");
            float blocked=0,clear=-1;
            XMVECTOR normal=XMVectorZero();
            for(int n=0;n<4;n++){
                float candidate=clearance(directions[n]);
                if(candidate-initialGaps[n]>clear-blocked){
                    blocked=initialGaps[n];clear=candidate;normal=directions[n];
                }
            }
            cache.restore(actor,&sk);
            check(clear>blocked+.007f,"plane fixture did not separate the two finger poses");
            int id=5*h+2;
            float plane=(clear+blocked)*.5f-.006f;
            XMStoreFloat4(&rig.planes[id],XMVectorSetW(normal,plane));
            rig.surfaceMask=1u<<id;rig.squeeze[h]=float(closing);
            check(applyHands(rig,&sk,cache),"single-digit contact draw missing");
            check(clearance(normal)>=plane+.004f,"finger remained inside a reachable contact plane");
            check(same(palette[wrist],initial[wrist]) && same(palette[mid+5],reference[mid+5]),
                  "finger contact displaced the wrist or an adjacent finger");
            cache.restore(actor,&sk);
            rig.fixedPlanes=1u<<id;
            rig.planes[id].w=plane+dot3(normal,pos(wrist));
            check(applyHands(rig,&sk,cache),"ped-local flat-contact draw missing");
            check(clearance(normal)>=plane+.004f,"fixed geometry used the wrong wrist origin");
            check(!same(palette[mid+2],reference[mid+2]),"contact never articulated the digit");
            check(same(palette[wrist],initial[wrist]),"finger-only contact displaced the wrist");
            rig.fixedPlanes=0;
            cache.restore(actor,&sk);
        }
        rig.squeeze[h]=0;rig.surfaceMask=0;
    }
    std::puts("PASS mirrored finger response against a plane with and without grip");
    rig.foot=false;
    std::puts("PASS independent on-foot grip, drawn fingertip readback and full release");
    rig.hasRest=true;
    Binding fitted;
    for(int h=0;h<2;++h){
        int wrist=3+h*sideBones;
        fitted.targets[3+h*3]=palette[wrist-2];
        fitted.targets[3+h*3]._42-=.025f;
        for(int d=0;d<15;++d){
            auto sample=affine(initial[wrist+1+d])*XMMatrixInverse(nullptr,affine(initial[wrist]));
            sample=sample*XMMatrixRotationX(.10f+.025f*d);
            XMStoreFloat4x4(&rig.rest[h*15+d],sample);
        }
    }
    for(unsigned mask:{0u,1u,3u,2u,0u}){
        rig.held=mask;
        check(applyHands(rig,&sk,cache,&fitted) && rig.measuredMask==mask,"per-hand render/readback");
        for(int h=0;h<2;++h){
            int wrist=3+h*sideBones;
            check(length3(pos(wrist-2)-affine(fitted.targets[3+h*3]).r[3])<.0001f,"shoulder detached");
            if(mask&(1u<<h)){
                float actual=length3(centre(wrist)-XMLoadFloat3(&rig.bars[h]));
                check(actual<.0201f && std::abs(actual-rig.error[h])<.0001f,"grasp missed its own bar");
                for(int j=wrist;j<wrist+16;++j){
                    auto shift=XMMatrixTranslationFromVector(pos(wrist)-affine(initial[wrist]).r[3]);
                    Matrix m;XMStoreFloat4x4(&m,affine(initial[j])*shift);
                    check(same(m,palette[j]),"held fingers lost their curl or orientation");
                    if(h==0)check(same(initial[j],palette[j]),"left hand pushed into an already seated grip");
                }
            }else{
                check(same(initial[wrist],palette[wrist]),"reachable host-tracked wrist changed");
                for(int d=0;d<15;++d){
                    Matrix m;XMStoreFloat4x4(&m,affine(rig.rest[h*15+d])*affine(initial[wrist]));
                    check(same(m,palette[wrist+1+d]),"released hand differs from on-foot pose");
                }
            }
        }
        cache.restore(actor,&sk);
        check(!std::memcmp(initial.data(),palette.data(),sizeof(palette)),"hand edits accumulated across frames");
    }
    rig.held=1;rig.weapon=true;rig.approachMask=2;rig.approachTick=GetTickCount64();
    check(applyHands(rig,&sk,cache,&fitted) && rig.measuredMask==1,"drive-by lost left grip");
    check(length3(pos(1+sideBones)-affine(fitted.targets[6]).r[3])<.0001f,"weapon shoulder lost fit");
    for(int j=3+sideBones;j<3+sideBones+16;++j)
        check(same(initial[j],palette[j]),"weapon wrist or fingers overridden during drive-by");
    cache.restore(actor,&sk);rig.weapon=false;rig.approachMask=0;
    std::puts("Drive-by preserved the fitted shoulder, left grip and all native weapon hand transforms.");
    // A grip axis intersecting the left palm must end below the knuckles,
    // even when its distance to the finger-circle center looks acceptable.
    rig.held=1;
    auto intersect=centre(3);intersect=XMVectorSetZ(intersect,XMVectorGetZ(pos(7)));
    XMStoreFloat3(&rig.bars[0],intersect);
    check(applyHands(rig,&sk,cache,&fitted),"intersecting left grip rejected");
    check(XMVectorGetZ(pos(7))-rig.bars[0].z>=.0179f,"left palm still intersects grip");
    cache.restore(actor,&sk);
    for(float debt:{.093f,.113f,.142f}){
        // Put the fitted shoulder one recorded miss beyond the arm's reach.
        auto natural=pos(3);
        float length=length3(pos(2)-pos(1))+length3(pos(3)-pos(2));
        auto start=natural-XMVectorSet(0,length+debt,0,0);
        XMStoreFloat4x4(&fitted.targets[3],XMMatrixTranslationFromVector(start));
        XMStoreFloat3(&rig.bars[0],centre(3));rig.held=1;
        check(applyHands(rig,&sk,cache,&fitted),"long held reach rejected");
        check(length3(pos(1)-start)<.0001f && rig.error[0]<.021f,"fitted shoulder or held grip drifted");
        for(int j=1;j<=2;++j){
            auto localChild=XMVector3TransformCoord(affine(initial[j+1]).r[3],XMMatrixInverse(nullptr,affine(initial[j])));
            check(length3(XMVector3TransformCoord(localChild,affine(palette[j]))-pos(j+1))<.0001f,"extended arm joint detached");
        }
        cache.restore(actor,&sk);
        rig.held=0;rig.approachMask=1;rig.approachTick=GetTickCount64();rig.approach[0]={0,-.045f,0};
        check(applyHands(rig,&sk,cache,&fitted),"approaching controller rejected");
        auto wanted=XMLoadFloat3(&rig.bars[0])+XMLoadFloat3(&rig.approach[0]);
        check(length3((pos(3)+pos(10))*.5f-wanted)<.0001f,"released palm stopped before the physical controller");
        cache.restore(actor,&sk);
        check(!std::memcmp(initial.data(),palette.data(),sizeof(palette)),"extended pose leaked after release");
    }
    // The car pose starts from GTA's animated grasp for each hand. Use the
    // same late dispatch as the game, including the saved-palette restore.
    unsigned char vehicleBytes[0x30]{},modelBytes[0x550]{};
    set(actor,0,table+0);set(actor,0x1468,uint32_t(1u<<30));set(actor,0x1570,vehicleBytes+0);
    set(vehicleBytes,0x20,modelBytes+0);
    for(float degrees:{5.f,80.f,360.f,1080.f,3.f,1081.f,NAN}){
        set(modelBytes,0x54c,degrees);
        float expected=degrees>=5.f && degrees<=1080.f ? degrees : 0;
        check(mountedWheelTravel(actor,vehicleBytes,table)==expected,"model steering travel bounds");
    }
    set(modelBytes,0x54c,200.f);
    check(!mountedWheelTravel(actor,drawable,table) && !mountedWheelTravel(actor,vehicleBytes,drawable),
          "stale mount or unsupported ped accepted");
    set(vehicleBytes,0x20,reinterpret_cast<void*>(1));
    check(!mountedWheelTravel(actor,vehicleBytes,table),"unreadable model pointer");
    check(!CarWheelTravel105(actor,vehicleBytes),"unrecognized host returned retail model data");
    std::puts("Model-specific wheel travel checked for valid, missing and stale sources.");
    hands=rig;hands.token=++generation;hands.bike=&vehicle;hands.held=0;
    handPed=actor;table[13]=reinterpret_cast<void*>(&noFragment);
    set(actor,0,table+0);set(actor,0x50,drawable+0);set(drawable,0x28,&sk);
    set(actor,0x1570,&vehicle);set(actor,0x1468,uint32_t(1u<<30));
    original=+[](void*,unsigned char)->uintptr_t{return 7;};
    auto left=centre(3),right=centre(3+sideBones);
    auto pivot=(left+right)*.5f-XMVectorSet(0,0,XMVectorGetX(right-left)*.5f/std::sqrt(3.f),0);
    auto shaft=XMVectorSet(0,-1,0,0);
    float ten=XMConvertToRadians(150.f),two=XMConvertToRadians(30.f);
    auto publish=[&](unsigned mask,float l,float r){
        check(CarHandsUpdate105(hands.token,mask,XMVectorGetX(pivot),XMVectorGetY(pivot),XMVectorGetZ(pivot),
                                0,-1,0,0,0,1,l,r)==1,"car clock publish");
        for(auto& began:hands.gripBegan)began=GetTickCount64()-30;
    };
    auto draw=[&](){check(afterMountedPose(actor,0)==7,"car dispatch");};
    auto untouched=[&](){return std::memcmp(palette.data(),initial.data(),sizeof(palette))==0;};
    // Observe the actual pre-render palette with the wheel and both palms in ped space.
    // Use a steering shaft facing the driver. Move only the rendered right hand.
    const auto savedPivot=pivot;
    pivot=XMVectorSet(0,.29f,.35f,1);
    publish(4,0,0);draw();
    float palms[6]{};uint64_t palmTick=0;
    check(CarFreePalms105(hands.token,palms,&palmTick)==3 && palmTick && untouched() &&
          std::abs(palms[0]+.22f)<.0001f && std::abs(palms[3]-.22f)<.0001f &&
          std::abs(palms[4])+std::abs(palms[5])<.0001f,"free palms did not use wheel-local render geometry");
    for(int j=3+sideBones;j<=2*sideBones;++j)palette[j]._42-=.30f;
    draw();
    check(CarFreePalms105(hands.token,palms,&palmTick)==3 && std::abs(palms[5]-.30f)<.0001f &&
          std::abs(palms[2])<.0001f,"retreating hand still reported contact at rim");
    publish(6,0,0);
    check(CarFreePalms105(hands.token,palms,&palmTick)==1,"held hand could authorize a new pickup");
    publish(4,0,0);
    check(CarFreePalms105(hands.token,palms,&palmTick)==1,"release reused the pinned hand");
    palette=initial;pivot=savedPivot;
    publish(3,ten,two);draw();
    check(untouched(),"ten and two altered authored pose");
    publish(0,0,0);draw();
    // Move hands to nine and three. Inspect every wrist and finger orientation.
    publish(3,XM_PI,0);draw();
    for(int h=0;h<2;++h){
        int base=1+h*sideBones;
        auto target=XMMatrixTranslationFromVector(-pivot)*XMMatrixRotationAxis(shaft,h ? -two : two)
                   *XMMatrixTranslationFromVector(pivot);
        for(int i=base+2;i<base+sideBones;++i){
            Matrix expected;XMStoreFloat4x4(&expected,affine(initial[i])*target);
            check(same(palette[i],expected),"clock misplaced wrist or distorted finger curl");
        }
        check(length3(pos(base)-affine(initial[base]).r[3])<.0001f,"car shoulder detached");
        for(int i=base;i<base+2;++i){
            auto localChild=XMVector3TransformCoord(affine(initial[i+1]).r[3],XMMatrixInverse(nullptr,affine(initial[i])));
            check(length3(XMVector3TransformCoord(localChild,affine(palette[i]))-pos(i+1))<.0001f,"car arm split");
        }
    }
    auto nineThree=palette;
    publish(3,-XM_PI,0);draw();
    check(!std::memcmp(nineThree.data(),palette.data(),sizeof(palette)),"equivalent clock recaptured while latched");
    constexpr float revision=.17f;
    publish(3,XM_PI,revision);draw();auto revised=palette;
    check(length3(centre(3+sideBones)-XMVector3TransformCoord(right,XMMatrixTranslationFromVector(-pivot)*XMMatrixRotationAxis(shaft,revision-two)*XMMatrixTranslationFromVector(pivot)))<.0001f &&
          same(revised[3],nineThree[3]) && !same(revised[3+sideBones],nineThree[3+sideBones]),
          "parked wheel geometry did not refine just the corrected side");
    publish(3,XM_PI,revision);draw();
    check(!std::memcmp(revised.data(),palette.data(),sizeof(palette)),"parked geometry correction accumulated");
    publish(2,0,0);draw();
    for(int i=1;i<=sideBones;++i)check(same(initial[i],palette[i]),"released car arm still corrected");
    publish(3,ten,0);draw();
    for(int i=1;i<=sideBones;++i)check(same(initial[i],palette[i]),"left re-grab failed to adopt new clock");
    for(int i=1+sideBones;i<n;++i)check(same(nineThree[i],palette[i]),"left re-grab altered right grasp");
    hands.tick=GetTickCount64()-201;draw();check(untouched(),"stale car publication rendered");
    publish(3,XM_PI,0);set(actor,0x1570,static_cast<void*>(nullptr));draw();
    check(untouched(),"wheel reach persisted after leaving car");
    set(actor,0x1570,&vehicle);
    // On a re-grab at lock, the current animated hand has already moved.
    publish(0,0,0);auto rotated=XMMatrixTranslationFromVector(-pivot)*XMMatrixRotationAxis(shaft,-.37f)
                                *XMMatrixTranslationFromVector(pivot);
    for(int i=1;i<n;++i)XMStoreFloat4x4(&palette[i],affine(initial[i])*rotated);
    auto atLock=palette;
    publish(2,0,two-.37f);draw();
    check(!std::memcmp(atLock.data(),palette.data(),sizeof(palette)),"turned-wheel re-grab used a neutral authored angle");
    // GTA changes its authored left grasp after the first entry frame.
    // Keep the same grip held while the left hand crosses the shaft.
    publish(0,0,0);palette=initial;
    auto cross=XMMatrixTranslationFromVector(-pivot)*XMMatrixRotationAxis(shaft,two-ten)
              *XMMatrixTranslationFromVector(pivot);
    for(int i=3;i<=sideBones;++i)XMStoreFloat4x4(&palette[i],affine(initial[i])*cross);
    publish(1,ten,0);draw();
    check(length3(centre(3)-left)<.001f,"entry placed the left grasp on the right rim");
    handSaved.restore(actor,&sk);palette=initial;draw();
    check(untouched(),"settled animation kept a stale entry correction");
    check(CarHandsUpdate105(hands.token+1,0,0,0,0,0,0,0,0,0,0,0,0)==0,"stale car token");
    BikeHandsEnd105(hands.token);palette=initial;
    std::puts("Car wheel clock replay passed for nine/three, ten/two, full-grasp rotation, re-grab and lease expiry.");
    std::puts("Recorded reach deficits passed for approach and latch with connected elbows and wrists.");
    std::puts("Hand replay passed: authored left clearance, displaced right target, tracked wrist and on-foot finger transforms.");

}
void load(const char* path,Bones& local,Bones& global) {
    std::ifstream in(path,std::ios::binary); int n=0;
    in.read(reinterpret_cast<char*>(&n),4);check(n==count,"fixture size");
    for(int i=0;i<count;++i) {
        int parent=0;in.read(reinterpret_cast<char*>(&parent),4);
        in.read(reinterpret_cast<char*>(&local[i]),64);in.read(reinterpret_cast<char*>(&global[i]),64);
        check(in.good() && parent==tree[i],"invalid pose recording");
    }
}
}

int main(int argc,char** argv) {
    testFingerLatches();
    {
        HandRig rig;rig.spine=1;rig.neck=2;rig.forward={0,1,0};rig.up={0,0,1};
        rig.leanMode=1;rig.parkedSince=GetTickCount64()-400;
        XMStoreFloat4x4(&rendered[1],XMMatrixTranslation(0,0,.62f));
        XMStoreFloat4x4(&rendered[2],XMMatrixTranslation(0,.1f,1.02f));
        XMMATRIX turn;check(!limitForwardLean(rig,skel,turn) && rig.haveParkedPitch,"measure parked torso");
        rig.leanMode=2;
        XMStoreFloat4x4(&rendered[2],XMMatrixTranslation(.05f,.30f,.90f));
        check(limitForwardLean(rig,skel,turn),"forward tuck ignored");
        auto fixed=XMVector3TransformCoord(affine(rendered[2]).r[3],turn)-affine(rendered[1]).r[3];
        check(std::abs(std::atan2(XMVectorGetY(fixed),XMVectorGetZ(fixed))-rig.parkedPitch-.035f)<.0001f &&
            std::abs(XMVectorGetX(fixed)-.05f)<.0001f,"tuck or side lean changed incorrectly");
        XMStoreFloat4x4(&rendered[2],XMMatrixTranslation(.05f,0,1.10f));
        check(!limitForwardLean(rig,skel,turn),"backward lean constrained");
        rig.leanMode=3;rig.haveCycleReference=false;
        rig.bars[0]={-.25f,.5f,1};rig.bars[1]={.25f,.5f,1};
        XMStoreFloat4x4(&rendered[1],XMMatrixTranslation(0,0,.62f));
        XMStoreFloat4x4(&rendered[2],XMMatrixTranslation(0,.10f,1.02f));
        check(!limitForwardLean(rig,skel,turn) && rig.haveCycleReference,"first seated bicycle frame lost");
        rig.leanMode=4;
        // Equal advances of both joints leave torso pitch exactly unchanged.
        for(float advance : {.04f,.12f,.17f}){
            XMStoreFloat4x4(&rendered[1],XMMatrixTranslation(.05f,advance,.70f));
            XMStoreFloat4x4(&rendered[2],XMMatrixTranslation(.05f,advance+.10f,1.10f));
            check(limitForwardLean(rig,skel,turn),"pedal stroke with moving hips escaped angle clamp");
            auto neck=XMVector3TransformCoord(affine(rendered[2]).r[3],turn);
            auto pivot=affine(rendered[1]).r[3];
            check(std::abs(XMVectorGetY(neck)-.112f)<.0001f && std::abs(XMVectorGetX(neck)-.05f)<.0001f &&
                  length3(XMVector3TransformCoord(pivot,turn)-pivot)<.0001f,"bicycle fore/aft cap or lumbar joint moved");
        }
        std::puts("PASS bicycle pedal excursion against handlebar reference with unchanged spine pitch");
        std::puts("PASS extra forward bike lean restrained relative to parked torso; side and rear movement preserved");
    }
    {
        const auto shoulder=XMVectorSet(-.20f,0,1.42f,0);
        const auto elbow=XMVectorSet(-.39f,.08f,1.22f,0);
        const auto wrist=XMVectorSet(-.20f,.29f,1.13f,0);
        const auto hip=XMVectorSet(-.12f,0,.94f,0);
        const auto knee=XMVectorSet(-.05f,.04f,.48f,0);
        const auto ankle=XMVectorSet(-.14f,.02f,.08f,0);
        auto inspect=[](FXMVECTOR root,FXMVECTOR joint,FXMVECTOR tip,XMVECTOR pole){
            XMMATRIX upper,lower;
            check(polishBend(root,joint,tip,pole,1,upper,lower),"outlier limb was skipped");
            const auto bend=XMVector3TransformCoord(joint,upper);
            check(length3(bend-joint)<.056f && dot3(bend-joint,pole)>0,"limb correction too large or reversed");
            check(length3(XMVector3TransformCoord(root,upper)-root)<1e-5f &&
                  length3(XMVector3TransformCoord(tip,lower)-tip)<1e-5f &&
                  length3(XMVector3TransformCoord(joint,lower)-bend)<1e-5f &&
                  std::abs(length3(bend-root)-length3(joint-root))<1e-5f &&
                  std::abs(length3(bend-tip)-length3(joint-tip))<1e-5f,"broken joint chain or moved endpoint");
            check(!polishBend(root,joint,tip,pole,0,upper,lower),"inactive pose edited");
        };
        inspect(shoulder,elbow,wrist,XMVectorSet(0,-.35f,-1,0));
        inspect(hip,knee,ankle,XMVectorSet(-.15f,1,0,0));
        const auto bow=XMVectorSet(-.24f,.035f,.48f,0);
        inspect(hip,bow,ankle,XMVectorSet(0,1,0,0));
        const auto start=XMVectorSet(-.20f,-.10f,1.34f,0);
        const auto target=XMVectorSet(-.26f,.26f,1.16f,0);
        const auto pole=XMVectorSet(0,-.30f,-1,0);
        XMMATRIX upper,lower;XMVECTOR end;
        check(bendArm(shoulder,elbow,wrist,start,target,upper,lower,false,end,true,&pole) &&
              length3(target-end)<1e-5f &&
              length3(XMVector3TransformCoord(elbow,upper)-XMVector3TransformCoord(elbow,lower))<1e-5f,
              "mounted bend moved the grasp or disconnected the arm");
        std::puts("PASS bounded elbow and knee corrections preserve limb lengths and planted endpoints");
    }
    if (argc==3) {
        Bones fittedLocal;
        load(argv[1],locals,stock); load(argv[2],fittedLocal,expected);
    } else {
        for(int i=0; i<count; ++i) {
            XMStoreFloat4x4(&locals[i],XMMatrixTranslation(.025f,.01f,i==0?0.f:.065f));
            XMMATRIX parent=tree[i]>=0?affine(stock[tree[i]]):XMMatrixIdentity();
            XMStoreFloat4x4(&stock[i],affine(locals[i])*parent);
            XMStoreFloat4x4(&expected[i],i==0 ? affine(stock[i]) :
                            affine(stock[i])*XMMatrixRotationX(.25f)*XMMatrixTranslation(0,-.1f,-.15f));
        }
    }
    rendered=stock;
    int joints[roots]; for(int i=0;i<roots;++i)joints[i]=i+1;
    Targets targets;for(int i=0;i<roots;++i)targets[i]=expected[joints[i]];
    auto originals=locals;
    stock[18]._14=std::numeric_limits<float>::quiet_NaN();
    table[13]=reinterpret_cast<void*>(&noFragment);table[90]=reinterpret_cast<void*>(&afterMountedPose);
    set(actor,0,table+0);set(actor,0x50,drawable+0);set(drawable,0x28,&skel);
    set(actor,0x1570,&vehicle);set(actor,0x1468,uint32_t(1u<<30));set(layout,0x38,tree.data());
    original=&animate;
    auto render=reinterpret_cast<PreRender>(table[90]);
    const auto token=beginMounted(actor,&vehicle,count,joints);
    check(token>0,"bind mounted actor");
    check(render(actor,9)==0x1209 && same(rendered[4],stock[4]),"baseline pose before first publish");
    check(BikePosePublishGrips105(token,targets.data(),0)==0,"first publication");
    for(int frame=0;frame<100;++frame) {
        check(render(actor,7)==0x1207,"original pre-render result");
        for(int i=0;i<count;++i)check(same(rendered[i],expected[i]),"fitted joint or descendant missed");
        check(std::isnan(rendered[18]._14),"opaque matrix lane changed");
        check(BikePosePublishGrips105(token,targets.data(),0)==frame+1,"one fitted pass per update");
    }
    check(!std::memcmp(originals.data(),locals.data(),sizeof(locals)),"original local animation changed");
    float shoulders[12];
    check(BikePoseShoulders105(token,shoulders)==100 && shoulders[2]==stock[4]._43 &&
          shoulders[5]==stock[7]._43 && shoulders[8]==rendered[4]._43 && shoulders[11]==rendered[7]._43,
          "pre-render readback did not report the applied pose");
    std::printf("left shoulder %.4f -> %.4f m; right %.4f -> %.4f m; all %d matrices matched over 100 updates\n",
                stock[4]._43,rendered[4]._43,stock[7]._43,rendered[7]._43,count);
    check(BikePosePublishGrips105(token+1,targets.data(),0)<0,"stale token accepted");
    lateAnimation=true;
    render(actor,2); // Animation moved the bones after the script generated its targets.
    for(int i=0;i<count;++i)check(same(rendered[i],expected[i]),"late native animation displaced the fitted target");
    const unsigned sequence[]={1,3,2,0};
    for(unsigned held:sequence){
        check(BikePosePublishGrips105(token,targets.data(),held)>=0,"grip publication failed");
        render(actor,2);
        for(int hand=0;hand<2;++hand){
            const int shoulder=4+hand*3, wrist=shoulder+2, finger=17+hand;
            if (!(held&(1u<<hand))){
                check(same(rendered[wrist],expected[wrist]) && same(rendered[finger],expected[finger]),"free hand lost its target");
                continue;
            }
            for(int bone:{wrist,finger})
                check(!std::memcmp(&rendered[bone],&animated[bone],sizeof(Matrix)),"held hand or finger changed");
            for(int bone=shoulder;bone<wrist;++bone){
                auto shift=XMMatrixInverse(nullptr,affine(animated[bone]))*affine(rendered[bone]);
                auto end=XMVector3TransformCoord(affine(animated[bone+1]).r[3],shift);
                check(length3(end-affine(rendered[bone+1]).r[3])<.0001f,"arm no longer joins elbow or wrist");
            }
        }
    }
    std::puts("Left, both, right and released: held wrists and fingers match native bytes, arm endpoints join within 0.1 mm");
    lateAnimation=false;
    int npc=0; auto total=binding.applications;
    render(&npc,0);check(binding.applications==total,"NPC received player pose");
    binding.published=GetTickCount64()-201;
    render(actor,1);check(same(rendered[4],stock[4]),"expired publication applied");
    BikePosePublishGrips105(token,targets.data(),0);
    set(actor,0x1570,static_cast<void*>(nullptr));
    render(actor,1);check(same(rendered[4],stock[4]),"dismounted rider changed");
    set(actor,0x1570,&vehicle);
    stock[5]._11=stock[5]._12=stock[5]._13=0;
    render(actor,1);check(same(rendered[4],stock[4]) && binding.applications==total,"partial update on singular root");
    BikePoseEnd105(token);
    check(BikePosePublishGrips105(token,targets.data(),0)<0 && calls==110,"released token or original call count");
    const auto cycle=beginMounted(actor,&vehicle,count,joints);
    for(float angle:{-.30f,.22f}){
        for(cycleFrame=0;cycleFrame<40;++cycleFrame){
            check(BikeCyclePublish105(cycle,0,angle,-.10f,1,0,0,0,.1f,.1f)>=0,"bicycle publish");
            render(actor,3);
            for(int i:{0,1,10,11,12,13,14,15})
                check(!std::memcmp(&animated[i],&rendered[i],sizeof(Matrix)),"bicycle touched native pelvis or crank animation");
            auto spine=affine(animated[2]).r[3];
            auto trunk=XMMatrixTranslationFromVector(-spine)*XMMatrixRotationX(angle)*XMMatrixTranslationFromVector(spine);
            for(int i:{2,4,7}){
                Matrix wanted;XMStoreFloat4x4(&wanted,affine(animated[i])*trunk);
                check(same(wanted,rendered[i]),"bicycle torso or shoulders missed live standing pose");
            }
            auto neck=affine(animated[3]).r[3];
            Matrix head;XMStoreFloat4x4(&head,affine(animated[16])*XMMatrixTranslationFromVector(-neck)*
                XMMatrixRotationX(-.1f)*XMMatrixTranslationFromVector(neck)*trunk);
            check(same(head,rendered[16]),"head missed live neck pivot");
            float points[12];check(BikeCycleRead105(cycle,points)==1 && points[8]==rendered[4]._43,"bicycle readback");
        }
    }
    BikePoseEnd105(cycle);
    render(actor,1);
    check(!std::memcmp(animated.data(),rendered.data(),sizeof(rendered)),"bicycle pose leaked after release");
    std::puts("Bicycle parked, pedaling and standing poses preserved the native lower body for both pitch directions.");
}

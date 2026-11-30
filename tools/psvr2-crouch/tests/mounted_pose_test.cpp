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
}

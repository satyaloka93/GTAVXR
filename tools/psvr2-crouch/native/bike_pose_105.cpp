// Mounted visual rider fit for the GTAVXR 1.0.5 SourceBaseline CPed pre-render pass.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <DirectXMath.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace {
using namespace DirectX;
using Matrix = XMFLOAT4X4;
constexpr int roots = 15, maxBones = 1024;
using Targets = std::array<Matrix,roots>;

template<class T> T field(const void* object, size_t offset) {
    T result;
    std::memcpy(&result, static_cast<const unsigned char*>(object) + offset, sizeof(T));
    return result;
}

// These are the fields read by the primary rebuild at 0x187f82c.
struct Skeleton {
    void* layout;
    void* transform;
    Matrix* local;
    Matrix* global;
    int count;
};
static_assert(offsetof(Skeleton,global)==0x18 && offsetof(Skeleton,count)==0x20 && sizeof(Matrix)==64);

Skeleton* primary(void* ped) {
    auto** table = field<void**>(ped,0);
    using GetFragment = void* (*)(void*);
    auto* fragment = reinterpret_cast<GetFragment>(table[13])(ped);
    if (fragment) {
        auto* cache = field<void*>(fragment,0x68);
        return cache && field<void*>(fragment,0x78) ? field<Skeleton*>(cache,0x178) : nullptr;
    }
    auto* drawable = field<void*>(ped,0x50);
    return drawable ? field<Skeleton*>(drawable,0x28) : nullptr;
}

bool mounted(void* ped, void* bike) {
    return (field<uint32_t>(ped,0x1468) & (1u<<30)) && field<void*>(ped,0x1570)==bike;
}
XMMATRIX affine(const Matrix& m) {
    XMMATRIX out = XMLoadFloat4x4(&m);
    for (int row=0; row<4; ++row) out.r[row]=XMVectorSetW(out.r[row],row==3 ? 1.f : 0.f);
    return out;
}
bool spatiallyFinite(const Matrix& m) {
    for (int row=0; row<4; ++row)
        for (int axis=0; axis<3; ++axis)
            if (!std::isfinite(m.m[row][axis])) return false;
    return true;
}

struct Binding {
    void* ped = nullptr;
    void* bike = nullptr;
    Skeleton* skeleton = nullptr;
    void* layout = nullptr;
    int count = 0;
    int joint[roots]{};
    unsigned held = 0;
    signed char group[maxBones]{};
    uint64_t token = 0, published = 0, applications = 0, appliedAt = 0;
    Targets targets{};
    std::array<XMFLOAT3,4> shoulders{}; // Left/right before, then left/right after.
};
struct SavedPalette {
    void* ped = nullptr;
    Skeleton* skeleton = nullptr;
    void* layout = nullptr;
    Matrix* palette = nullptr;
    int count = 0;
    std::array<Matrix,maxBones> before{}, after{};
    std::array<bool,maxBones> changed{};

    void restore(void* owner, Skeleton* live) {
        if (ped!=owner) return;
        if (live && live==skeleton && live->layout==layout && live->global==palette && live->count==count) {
            for (int i=0; i<count; ++i)
                if (changed[i] && !std::memcmp(&palette[i],&after[i],sizeof(Matrix))) palette[i]=before[i];
        }
        ped=nullptr;
    }
};

Binding binding;
SavedPalette saved;
uint64_t generation=0;
SRWLOCK guard=SRWLOCK_INIT;
struct Guard {
    Guard() { AcquireSRWLockExclusive(&guard); }
    ~Guard() { ReleaseSRWLockExclusive(&guard); }
};
std::atomic<void*> activePed{}, restorePed{};
using PreRender = uintptr_t (*)(void*,unsigned char);
PreRender original=nullptr;

bool bindGroups(Binding& b, const int* joints, const short* parents) {
    if (!parents || b.count<=0 || b.count>maxBones) return false;
    std::memset(b.group,-1,sizeof(b.group));
    for (int j=0; j<roots; ++j) {
        int bone=joints[j];
        if (bone<=0 || bone>=b.count || b.group[bone]>=0) return false;
        b.joint[j]=bone;
        b.group[bone]=static_cast<signed char>(j);
    }
    for (int i=0; i<b.count; ++i) {
        if (i==0) continue; // GTA copies the root directly, ignoring its parent field.
        int parent=parents[i];
        if (parent < -1 || parent>=i) return false;
        if (b.group[i]<0 && parent>=0) b.group[i]=b.group[parent];
    }
    return true;
}

float length3(FXMVECTOR v) { return XMVectorGetX(XMVector3Length(v)); }
float dot3(FXMVECTOR a, FXMVECTOR b) { return XMVectorGetX(XMVector3Dot(a,b)); }
XMVECTOR perpendicular(FXMVECTOR axis) {
    return XMVector3Normalize(XMVector3Cross(axis,std::abs(XMVectorGetZ(axis))<.8f ?
        XMVectorSet(0,0,1,0) : XMVectorSet(1,0,0,0)));
}
XMMATRIX moveSegment(FXMVECTOR from, FXMVECTOR to, FXMVECTOR start, FXMVECTOR end) {
    auto a=XMVector3Normalize(to-from), b=XMVector3Normalize(end-start);
    auto axis=XMVector3Cross(a,b);
    float cosine=std::clamp(dot3(a,b),-1.f,1.f);
    auto rotation=XMMatrixIdentity();
    if (length3(axis)>1e-6f) rotation=XMMatrixRotationAxis(axis,std::acos(cosine));
    else if (cosine<0) rotation=XMMatrixRotationAxis(perpendicular(a),XM_PI);
    return XMMatrixTranslationFromVector(-from)*rotation*XMMatrixTranslationFromVector(start);
}

// Extend only along the segment axis when the fixed torso cannot reach the bar.
XMMATRIX fitSegment(FXMVECTOR from,FXMVECTOR to,FXMVECTOR start,FXMVECTOR end){
    auto axis=XMVector3Normalize(to-from);
    float extra=length3(end-start)/length3(to-from)-1.f;
    auto scale=XMMatrixIdentity();
    for(int i=0;i<3;++i)scale.r[i]+=axis*(extra*XMVectorGetByIndex(axis,i));
    return XMMatrixTranslationFromVector(-from)*scale*XMMatrixTranslationFromVector(from)*moveSegment(from,to,start,end);
}

// Solve the two arm segments with either endpoint anchored.
bool bendArm(FXMVECTOR shoulder,FXMVECTOR elbow,FXMVECTOR wrist,XMVECTOR start,
             XMVECTOR target,XMMATRIX& upperChange,XMMATRIX& lowerChange,bool keepWrist,XMVECTOR& end,bool fitBoth=false) {
    float upper=length3(elbow-shoulder), lower=length3(wrist-elbow), reach=length3(target-start);
    if (!(upper>.05f && upper<.75f && lower>.05f && lower<.75f && reach>.001f)) return false;
    auto axis=(target-start)/reach;
    float d=std::clamp(reach,std::abs(upper-lower)+.0001f,upper+lower-.0001f);
    if(fitBoth && reach>upper+lower){
        end=target;
        auto bend=start+axis*(reach*upper/(upper+lower));
        upperChange=fitSegment(shoulder,elbow,start,bend);
        lowerChange=fitSegment(elbow,wrist,bend,end);
        return true;
    }
    if (keepWrist) start=target-axis*d;
    end=start+axis*d;
    auto oldAxis=XMVector3Normalize(wrist-shoulder);
    auto pole=elbow-shoulder-oldAxis*dot3(elbow-shoulder,oldAxis);
    pole-=axis*dot3(pole,axis);
    pole=length3(pole)>1e-5f ? XMVector3Normalize(pole) : perpendicular(axis);
    float along=(upper*upper-lower*lower+d*d)/(2*d);
    auto bend=start+axis*along+pole*std::sqrt(std::max(0.f,upper*upper-along*along));
    upperChange=moveSegment(shoulder,elbow,start,bend);
    lowerChange=moveSegment(elbow,wrist,bend,end);
    return true;
}

bool fitHeldArm(const Binding& b, const Skeleton& live, int arm, XMMATRIX* change) {
    auto point=[&](int j){return affine(live.global[b.joint[j]]).r[3];};
    auto shoulder=point(arm), elbow=point(arm+1), wrist=point(arm+2);
    auto start=affine(b.targets[arm]).r[3];
    XMVECTOR end;
    return bendArm(shoulder,elbow,wrist,start,wrist,change[arm],change[arm+1],true,end);
}

#include "bike_fingers_105.inl"

bool apply(Binding& b, Skeleton* live, SavedPalette& out,bool deferArms=false) {
    if (!live || live!=b.skeleton || live->layout!=b.layout || live->count!=b.count || !live->global) return false;
    XMMATRIX change[roots];
    for (int j=0; j<roots; ++j) {
        if ((deferArms && j>=3 && j<=8) || (j>=3 && j<=5 && (b.held&1)) || (j>=6 && j<=8 && (b.held&2))) continue;
        XMMATRIX from=affine(live->global[b.joint[j]]);
        float det=XMVectorGetX(XMMatrixDeterminant(from));
        if (!std::isfinite(det) || std::abs(det)<1e-7f) return false;
        change[j]=XMMatrixInverse(nullptr,from)*affine(b.targets[j]);
    }
    for (int hand=0;hand<2;++hand)
        if (!deferArms && (b.held & (1u<<hand)) && !fitHeldArm(b,*live,3+hand*3,change)) return false;
    // Prepare the whole pose before publishing any bones. Preserve opaque fourth lanes.
    for (int i=0; i<b.count; ++i) {
        int group=b.group[i];
        out.changed[i]=group>=0 && !(deferArms && group>=3 && group<=8) && !(group==5 && (b.held&1)) && !(group==8 && (b.held&2));
        if (!out.changed[i]) continue;
        const Matrix& src=live->global[i];
        Matrix& dst=out.after[i];
        XMStoreFloat4x4(&dst,affine(src)*change[group]);
        if (!spatiallyFinite(dst)) return false;
        for (int row=0; row<4; ++row) dst.m[row][3]=src.m[row][3];
        out.before[i]=src;
    }
    for (int i=0; i<b.count; ++i) if (out.changed[i]) live->global[i]=out.after[i];
    for (int hand=0; hand<2; ++hand) {
        const int bone=b.joint[hand==0 ? 3 : 6];
        const Matrix& before=deferArms ? live->global[bone] : out.before[bone];
        const Matrix& after=live->global[bone];
        b.shoulders[hand]={before._41,before._42,before._43};
        b.shoulders[2+hand]={after._41,after._42,after._43};
    }
    out.ped=b.ped; out.skeleton=live; out.layout=b.layout; out.palette=live->global; out.count=b.count;
    ++b.applications;
    b.appliedAt=GetTickCount64();
    return true;
}

uintptr_t afterMountedPose(void* ped,unsigned char pass) {
    if (restorePed.load(std::memory_order_acquire)==ped) {
        Guard lock;
        if(restorePed.load(std::memory_order_relaxed)==ped){
            auto* live=primary(ped);
            handSaved.restore(ped,live);
            saved.restore(ped,live);
            restorePed.store(nullptr,std::memory_order_release);
        }
    }
    const uintptr_t result=original(ped,pass);
    if (activePed.load(std::memory_order_acquire)==ped || handPed.load(std::memory_order_acquire)==ped) {
        Guard lock;
        const auto now=GetTickCount64();
        auto* live=primary(ped);
        bool useHands=hands.ped==ped && now-hands.tick<=200 && mounted(ped,hands.bike);
        bool useBody=binding.ped==ped && binding.published && now-binding.published<=200 && mounted(ped,binding.bike);
        bool combined=useBody && useHands && hands.skeleton==binding.skeleton && hands.bike==binding.bike;
        bool changed=useBody && apply(binding,live,saved,combined);
        if(useHands){
            if(applyHands(hands,live,handSaved,combined && changed ? &binding : nullptr)){
                if(combined && changed){
                    for(int h=0;h<2;++h){
                        const auto& m=live->global[hands.joint[h*sideBones]];
                        binding.shoulders[2+h]={m._41,m._42,m._43};
                    }
                }
                changed=true;
            }else{
                hands.measuredMask=0;hands.measuredAt=0;
                if(combined && changed){
                    saved.restore(ped,live);
                    changed=apply(binding,live,saved);
                }
            }
        }
        if (changed) restorePed.store(ped,std::memory_order_release);
    }
    return result;
}

// Only the confirmed CPed slot is replaced. Other virtuals and the original code remain intact.
bool install(void* ped) {
    auto* image=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    if (dos->e_magic!=IMAGE_DOS_SIGNATURE) return false;
    auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(image+dos->e_lfanew);
    if (nt->Signature!=IMAGE_NT_SIGNATURE || nt->FileHeader.TimeDateStamp!=0x6afd6b18 ||
        nt->OptionalHeader.SizeOfImage!=0x4290000) return false;
    auto** table=reinterpret_cast<void**>(image+0x21091b8);
    if (field<void**>(ped,0)!=table) return false;
    if (original) return table[90]==reinterpret_cast<void*>(&afterMountedPose);
    constexpr unsigned char thunk[]={0x48,0x8b,0xd1,0x48,0x81,0xc1,0x10,0x0f,0,0,0xe9,0xe9,0xd7,0xe7,0xff};
    void* stock=image+0x93246c;
    if (table[90]!=stock || std::memcmp(stock,thunk,sizeof(thunk))) return false;
    HMODULE keepAlive;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            reinterpret_cast<LPCWSTR>(&afterMountedPose),&keepAlive)) return false;
    DWORD protection,unused;
    if (!VirtualProtect(table+90,sizeof(void*),PAGE_READWRITE,&protection)) return false;
    original=reinterpret_cast<PreRender>(stock);
    auto* previous=InterlockedCompareExchangePointer(table+90,reinterpret_cast<void*>(&afterMountedPose),stock);
    VirtualProtect(table+90,sizeof(void*),protection,&unused);
    if (previous!=stock) original=nullptr;
    return previous==stock;
}
int64_t beginMounted(void* ped,void* bike,int count,const int* joints) {
    if (!mounted(ped,bike)) return -1;
    auto* live=primary(ped);
    if (!live || !live->layout || !live->local || !live->global || count!=live->count) return -2;
    Binding next;
    next.count=count;
    if (!bindGroups(next,joints,field<const short*>(live->layout,0x38))) return -3;
    next.ped=ped; next.bike=bike; next.skeleton=live; next.layout=live->layout;
    next.token=++generation;
    // A model switch can destroy the old rider before its next callback. Never
    // restore its saved matrices through the replacement actor's pointers.
    if (saved.ped && saved.ped!=ped) {
        saved.ped=nullptr;
        if (!handSaved.ped) restorePed.store(nullptr,std::memory_order_release);
    }
    binding=next;
    activePed.store(ped,std::memory_order_release);
    return static_cast<int64_t>(next.token);
}
}

extern "C" __declspec(dllexport) int64_t BikePoseBegin105(void* ped,void* bike,int count,const int* joints) {
    Guard lock;
    if (!ped || !bike || !joints || !install(ped)) return -1;
    return beginMounted(ped,bike,count,joints);
}

extern "C" __declspec(dllexport) int64_t BikePosePublishGrips105(uint64_t token,const Matrix* targets,unsigned held) {
    Guard lock;
    if (!token || token!=binding.token || !targets || held>3) return -1;
    for (int i=0;i<roots;++i) if (!spatiallyFinite(targets[i])) return -2;
    std::memcpy(binding.targets.data(),targets,sizeof(Targets));
    binding.held=held;
    binding.published=GetTickCount64();
    return static_cast<int64_t>(binding.applications);
}
extern "C" __declspec(dllexport) void BikePoseEnd105(uint64_t token) {
    Guard lock;
    if (!token || token!=binding.token) return;
    activePed.store(nullptr,std::memory_order_release);
    binding.token=0; binding.ped=nullptr; binding.published=0;
}
extern "C" __declspec(dllexport) int64_t BikePoseShoulders105(uint64_t token,float* xyz) {
    Guard lock;
    if (!token || token!=binding.token || !xyz) return -1;
    if (!binding.applications) return 0;
    if (GetTickCount64()-binding.appliedAt>200) return -2;
    static_assert(sizeof(binding.shoulders)==12*sizeof(float));
    std::memcpy(xyz,binding.shoulders.data(),sizeof(binding.shoulders));
    return static_cast<int64_t>(binding.applications);
}

extern "C" __declspec(dllexport) int64_t BikeHandsBegin105(void* ped,void* bike,const int* indices){
    Guard lock;
    if(!ped || !bike || !indices || !mounted(ped,bike) || !install(ped))return -1;
    auto* live=primary(ped);
    if(!live || !live->layout)return -1;
    HandRig next;next.count=live->count;
    if(!handLayout(next,indices,field<const short*>(live->layout,0x38)))return -1;
    next.ped=ped;next.bike=bike;next.skeleton=live;next.layout=live->layout;
    if(handSaved.ped && handSaved.ped!=ped){
        handSaved.ped=nullptr;
        if(!saved.ped)restorePed.store(nullptr,std::memory_order_release);
    }
    next.token=++generation;hands=next;handPed.store(ped,std::memory_order_release);
    return next.token;
}
extern "C" __declspec(dllexport) int BikeHandsRest105(uint64_t token,const Matrix* rest){
    Guard lock;
    if(!token || token!=hands.token || !rest)return 0;
    for(unsigned i=0;i<hands.rest.size();++i)if(!spatiallyFinite(rest[i]))return 0;
    std::copy_n(rest,hands.rest.size(),hands.rest.begin());
    hands.hasRest=true;return 1;
}
extern "C" __declspec(dllexport) void BikeHandsApproach105(uint64_t token,unsigned mask,
                                                            float lx,float ly,float lz,float rx,float ry,float rz){
    Guard lock;
    if(!token || token!=hands.token)return;
    hands.approachMask=mask & 3;hands.approachTick=GetTickCount64();
    hands.approach[0]={lx,ly,lz};hands.approach[1]={rx,ry,rz};
}
extern "C" __declspec(dllexport) float BikeHandsUpdateXYZ105(uint64_t token,unsigned held,
                                                            float lx,float ly,float lz,float rx,float ry,float rz){
    Guard lock;
    if(!token || token!=hands.token || held>3)return -1;
    auto now=GetTickCount64();
    bool fresh=hands.held==held && hands.measuredMask==held && now-hands.measuredAt<=150;
    hands.tick=now;hands.held=held;hands.bars[0]={lx,ly,lz};hands.bars[1]={rx,ry,rz};
    return fresh ? std::max(held&1 ? hands.error[0]:0.f,held&2 ? hands.error[1]:0.f) : -1.f;
}
extern "C" __declspec(dllexport) void BikeHandsEnd105(uint64_t token){
    Guard lock;
    if(token && token==hands.token){hands.ped=nullptr;hands.token=0;handPed.store(nullptr,std::memory_order_release);}
}

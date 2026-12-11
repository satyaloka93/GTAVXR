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
    bool cycle=false;
    float torsoPitch=0,neckPitch=0;
    XMFLOAT3 pitchAxis{},faceInNeck{};
    std::array<XMFLOAT3,2> cycleFaceNeck{};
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
             XMVECTOR target,XMMATRIX& upperChange,XMMATRIX& lowerChange,bool keepWrist,XMVECTOR& end,bool fitBoth=false,
             const XMVECTOR* ridingPole=nullptr) {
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
    if(ridingPole){
        // Carry the native bend with the change in reach. Merely projecting it
        // onto the new plane can turn it sideways when the reach swings across it.
        auto carry=moveSegment(XMVectorZero(),oldAxis,XMVectorZero(),axis);
        pole=XMVector3TransformNormal(pole,carry);
    }
    pole-=axis*dot3(pole,axis);
    const float poleLength=length3(pole);
    pole=poleLength>1e-5f ? pole/poleLength : perpendicular(axis);
    if(ridingPole){
        const auto wanted=*ridingPole-axis*dot3(*ridingPole,axis);
        if(length3(wanted)>.15f){
            const auto neutral=XMVector3Normalize(wanted);
            const float alignment=dot3(pole,neutral);
            // Preserve a sound native pose. Pull inverted or sideways bends
            // toward the bike's down/back plane before applying the grasp.
            const float amount=poleLength<.015f ? 1.f : std::clamp((.30f-alignment)*.85f,0.f,1.f);
            const auto blended=XMVectorLerp(pole,neutral,amount);
            if(length3(blended)>.1f)pole=XMVector3Normalize(blended);
        }
    }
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
    const auto preferred=XMVectorSet(0,-.30f,-1,0);
    return bendArm(shoulder,elbow,wrist,start,wrist,change[arm],change[arm+1],true,end,false,&preferred);
}

#include "bike_fingers_105.inl"

bool apply(Binding& b, Skeleton* live, SavedPalette& out,bool deferArms=false) {
    if (!live || live!=b.skeleton || live->layout!=b.layout || live->count!=b.count || !live->global) return false;
    XMMATRIX change[roots];
    if (b.cycle) {
        // Relative rotations about the current animation's pivots. A standing or
        // pedaling frame may have moved every joint since the script sampled it.
        auto axis=XMLoadFloat3(&b.pitchAxis);
        auto around=[&](int j,float angle) {
            auto pivot=affine(live->global[b.joint[j]]).r[3];
            return XMMatrixTranslationFromVector(-pivot)*XMMatrixRotationAxis(axis,angle)*XMMatrixTranslationFromVector(pivot);
        };
        change[1]=around(1,b.torsoPitch);
        change[2]=around(2,b.neckPitch)*change[1];
        for (int j=3;j<=8;++j) {
            change[j]=change[1];
            if(j==3 || j==6)
                XMStoreFloat4x4(&b.targets[j],affine(live->global[b.joint[j]])*change[1]);
        }
    } else for (int j=0; j<roots; ++j) {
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
        out.changed[i]=(b.cycle ? group>=1 && group<=8 : group>=0) && !(deferArms && group>=3 && group<=8) && !(group==5 && (b.held&1)) && !(group==8 && (b.held&2));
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
    if(b.cycle){
        auto neck=affine(live->global[b.joint[2]]);
        XMStoreFloat3(&b.cycleFaceNeck[0],XMVector3TransformCoord(XMLoadFloat3(&b.faceInNeck),neck));
        XMStoreFloat3(&b.cycleFaceNeck[1],neck.r[3]);
    }
    out.ped=b.ped; out.skeleton=live; out.layout=b.layout; out.palette=live->global; out.count=b.count;
    ++b.applications;
    b.appliedAt=GetTickCount64();
    return true;
}

// Some animation passes rebuild the global palette from the local pose. Keep
// the compact grip in both representations until the next native update.
struct CompactLocalPose {
    Skeleton* skeleton=nullptr;
    Matrix* local=nullptr;
    void* layout=nullptr;
    void* owner=nullptr;
    int count=0;
    std::array<Matrix,maxBones> before{},after{};
    std::array<bool,maxBones> changed{};
    void publish(Skeleton* live,const SavedPalette& globals,const short* parents){
        if(!live || !live->local || !parents || globals.skeleton!=live || !globals.ped)return;
        owner=globals.ped;skeleton=live;local=live->local;layout=live->layout;count=live->count;
        for(int i=0;i<count;++i){
            changed[i]=false;
            const int parent=parents[i];
            if(!globals.changed[i] || parent<0 || parent>=i)continue;
            const auto basis=affine(live->global[parent]);
            if(std::abs(XMVectorGetX(XMMatrixDeterminant(basis)))<1e-6f)continue;
            Matrix next;
            XMStoreFloat4x4(&next,affine(live->global[i])*XMMatrixInverse(nullptr,basis));
            if(!spatiallyFinite(next))continue;
            for(int r=0;r<4;++r)next.m[r][3]=local[i].m[r][3];
            before[i]=local[i];after[i]=next;local[i]=next;changed[i]=true;
        }
    }
    void restore(void* ped,Skeleton* live){
        if(owner!=ped)return;
        if(live && live==skeleton && live->layout==layout && live->local==local && live->count==count){
            for(int i=0;i<count;++i)
                if(changed[i] && !std::memcmp(local+i,&after[i],sizeof(Matrix)))local[i]=before[i];
        }
        owner=nullptr;
    }
};
CompactLocalPose compactPrimaryLocal,compactAlternateLocal;
SavedPalette compactCopySaved;
bool compactCopyLayoutVerified=false;

Skeleton* compactCopy(void* ped,Skeleton* live){
    if(!compactCopyLayoutVerified || !live)return nullptr;
    auto* copy=field<Skeleton*>(ped,0x1088);
    return copy && copy!=live && copy->layout==live->layout && copy->count==live->count &&
           copy->global && copy->global!=live->global ? copy : nullptr;
}

bool applyCompactCopy(HandRig& rig,Skeleton* copy,SavedPalette& palette){
    if(!copy || !rig.foot || !rig.compactWeapon || rig.supportSide<0)return false;
    // The first-person draw can skin from the IK copy made during the original
    // update. Solve against its own firing wrist and restore that palette apart.
    HandRig copyRig=rig;
    copyRig.compactDraw=0;
    if(!applyHands(copyRig,copy,palette) || !copyRig.compactDraw)return false;
    rig.compactPalettes|=2;
    if(!(rig.compactPalettes&1)){
        rig.compactDraw=copyRig.compactDraw;
        rig.compactError=copyRig.compactError;
        rig.compactIntrusions=copyRig.compactIntrusions;
        rig.compactLinks=copyRig.compactLinks;
        rig.supportDraw=copyRig.supportDraw;
    }
    return true;
}

uintptr_t afterMountedPose(void* ped,unsigned char pass) {
    if (restorePed.load(std::memory_order_acquire)==ped) {
        Guard lock;
        if(restorePed.load(std::memory_order_relaxed)==ped){
            auto* live=primary(ped);
            compactPrimaryLocal.restore(ped,live);
            if(compactCopySaved.ped==ped){
                auto* copy=compactCopy(ped,live);
                compactAlternateLocal.restore(ped,copy);
                compactCopySaved.restore(ped,copy);
            }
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
        bool useHands=hands.ped==ped && now-hands.tick<=150 && (hands.foot ? !(field<uint32_t>(ped,0x1468)&(1u<<30)) : mounted(ped,hands.bike));
        bool useBody=binding.ped==ped && binding.published && now-binding.published<=200 && mounted(ped,binding.bike);
        bool combined=useBody && useHands && hands.skeleton==binding.skeleton && hands.bike==binding.bike;
        bool changed=useBody && apply(binding,live,saved,combined);
        if(useHands){
            const bool compact=hands.foot && hands.compactWeapon && hands.supportSide>=0;
            if(compact){hands.compactPalettes=0;hands.compactDraw=0;}
            if(applyHands(hands,live,handSaved,combined && changed ? &binding : nullptr)){
                if(compact && hands.compactDraw)hands.compactPalettes|=1;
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
            if(hands.foot && hands.fixedPlanes && hands.supportSide<0 && !hands.restoreTrackedWrists && handSaved.ped==ped){
                const auto parents=field<const short*>(hands.layout,0x38);
                compactPrimaryLocal.publish(live,handSaved,parents);
                if(auto copy=compactCopy(ped,live)){
                    HandRig copyRig=hands;
                    if(applyHands(copyRig,copy,compactCopySaved) && copy->local!=live->local)
                        compactAlternateLocal.publish(copy,compactCopySaved,parents);
                }
            }
            if(compact){
                auto* copy=compactCopy(ped,live);
                if(applyCompactCopy(hands,copy,compactCopySaved))changed=true;
                const auto parents=field<const short*>(hands.layout,0x38);
                if(hands.compactPalettes&1)compactPrimaryLocal.publish(live,handSaved,parents);
                if((hands.compactPalettes&2) && copy->local!=live->local)
                    compactAlternateLocal.publish(copy,compactCopySaved,parents);
            }
        }
        if (changed) restorePed.store(ped,std::memory_order_release);
    }
    return result;
}

template<typename T> bool readField(const void* object,size_t offset,T& result){
    auto address=reinterpret_cast<uintptr_t>(object);
    if(!address || address>UINTPTR_MAX-offset)return false;
    SIZE_T bytes=0;
    return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address+offset),
                             &result,sizeof(result),&bytes) && bytes==sizeof(result);
}
unsigned char* sourceBaseline105(){
    auto* image=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS nt{};
    if(!readField(image,0,dos) || dos.e_magic!=IMAGE_DOS_SIGNATURE || dos.e_lfanew<0 ||
       !readField(image,static_cast<size_t>(dos.e_lfanew),nt) || nt.Signature!=IMAGE_NT_SIGNATURE ||
       nt.FileHeader.TimeDateStamp!=0x6afd6b18 || nt.OptionalHeader.SizeOfImage!=0x4290000)return nullptr;
    return image;
}
float mountedWheelTravel(void* ped,void* vehicle,void* expectedPedTable){
    void* table=nullptr;void* mountedVehicle=nullptr;void* model=nullptr;
    uint32_t flags=0;float degrees=0;
    if(!vehicle || !readField(ped,0,table) || table!=expectedPedTable ||
       !readField(ped,0x1468,flags) || !(flags&(1u<<30)) ||
       !readField(ped,0x1570,mountedVehicle) || mountedVehicle!=vehicle ||
       !readField(vehicle,0x20,model) || !readField(model,0x54c,degrees))return 0;
    return degrees>=5.f && degrees<=1080.f ? degrees : 0;
}

// Only the confirmed CPed slot is replaced. Other virtuals and the original code remain intact.
bool install(void* ped) {
    auto* image=sourceBaseline105();
    if(!image)return false;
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
    // The resolver's load distinguishes this verified layout from other builds.
    constexpr unsigned char resolverLoad[]={0x48,0x8b,0x83,0x88,0x10,0x00,0x00,0x48,0x85,0xc0};
    compactCopyLayoutVerified=previous==stock && !std::memcmp(image+0x6ae8a4,resolverLoad,sizeof(resolverLoad));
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
        if (!handSaved.ped && !compactCopySaved.ped) restorePed.store(nullptr,std::memory_order_release);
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
    binding.cycle=false;
    binding.held=held;
    binding.published=GetTickCount64();
    return static_cast<int64_t>(binding.applications);
}
extern "C" __declspec(dllexport) int64_t BikeCyclePublish105(uint64_t token,unsigned held,float torso,float neck,
    float ax,float ay,float az,float fx,float fy,float fz) {
    Guard lock;
    if(!token || token!=binding.token || held>3 || !(std::abs(torso)<=XM_PIDIV2 && std::abs(neck)<=XM_PIDIV2))return -1;
    XMFLOAT3 axis{ax,ay,az},face{fx,fy,fz};
    if(!(std::abs(length3(XMLoadFloat3(&axis))-1.f)<.001f && length3(XMLoadFloat3(&face))<1.f))return -1;
    binding.cycle=true;binding.pitchAxis=axis;binding.faceInNeck=face;
    binding.torsoPitch=torso;binding.neckPitch=neck;binding.held=held;
    binding.published=GetTickCount64();
    return static_cast<int64_t>(binding.applications);
}
extern "C" __declspec(dllexport) int BikeCycleRead105(uint64_t token,float* points) {
    Guard lock;
    if(!points || !token || token!=binding.token || !binding.cycle || !binding.applications ||
       GetTickCount64()-binding.appliedAt>150)return 0;
    std::memcpy(points,binding.cycleFaceNeck.data(),6*sizeof(float));
    std::memcpy(points+6,binding.shoulders.data()+2,6*sizeof(float));
    return 1;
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

static int64_t beginHandRig(void* ped,void* bike,const int* indices,bool foot){
    Guard lock;
    if(!ped || !indices || (foot ? (field<uint32_t>(ped,0x1468)&(1u<<30))!=0 : (!bike || !mounted(ped,bike))) || !install(ped))return -1;
    auto* live=primary(ped);
    if(!live || !live->layout)return -1;
    HandRig next;next.foot=foot;next.count=live->count;
    if(!handLayout(next,indices,field<const short*>(live->layout,0x38)))return -1;
    next.ped=ped;next.bike=bike;next.skeleton=live;next.layout=live->layout;
    if(compactCopySaved.ped && compactCopySaved.ped!=ped)compactCopySaved.ped=nullptr;
    if(handSaved.ped && handSaved.ped!=ped){
        handSaved.ped=nullptr;
        if(!saved.ped && !compactCopySaved.ped)restorePed.store(nullptr,std::memory_order_release);
    }
    next.token=++generation;hands=next;handPed.store(ped,std::memory_order_release);
    return next.token;
}
extern "C" __declspec(dllexport) int64_t BikeHandsBegin105(void* ped,void* bike,const int* indices){
    return beginHandRig(ped,bike,indices,false);
}
extern "C" __declspec(dllexport) int64_t FootHandsBegin105(void* ped,const int* indices){
    return beginHandRig(ped,nullptr,indices,true);
}
extern "C" __declspec(dllexport) int FootTrackedWrists105(uint64_t token,unsigned mask,const Matrix* wrists){
    Guard lock;
    if(!token || hands.token!=token || !hands.foot || !wrists)return 0;
    hands.restoreTrackedWrists=true;
    hands.tick=GetTickCount64();
    hands.wristMask=0;
    for(unsigned h=0;h<2;++h){
        const unsigned bit=1u<<h;
        if(!(mask&bit) || !spatiallyFinite(wrists[h]))continue;
        const auto frame=affine(wrists[h]);
        const float determinant=XMVectorGetX(XMMatrixDeterminant(frame));
        if(!(std::abs(determinant)>.9f && std::abs(determinant)<1.1f && length3(frame.r[3])<2.5f))continue;
        hands.wristTargets[h]=wrists[h];hands.wristMask|=bit;
    }
    hands.wristOrientationMask=(mask>>4)&hands.wristMask;
    return 1;
}
extern "C" __declspec(dllexport) void FootPoseLegs105(uint64_t token,const int* joints){
    Guard lock;
    if(!token || hands.token!=token || !hands.foot || !joints)return;
    auto parents=field<const short*>(hands.layout,0x38);
    auto descends=[&](int child,int ancestor){
        while(child>ancestor)child=parents[child];
        return child==ancestor;
    };
    for(int h=0;h<2;++h){
        const int thigh=joints[3*h],calf=joints[3*h+1],ankle=joints[3*h+2];
        if(thigh<=0 || calf<=thigh || ankle<=calf || ankle>=hands.count ||
           hands.group[thigh]!=-1 || hands.group[calf]!=-1 || hands.group[ankle]!=-1 ||
           !descends(calf,thigh) || !descends(ankle,calf))continue;
        const int slot=handBones+2*h;
        hands.legs[h]={thigh,calf,ankle};
        hands.group[thigh]=static_cast<signed char>(slot);
        for(int i=thigh+1;i<hands.count;++i){
            if(hands.group[i]!=-1 || parents[i]<thigh || i==ankle)continue;
            const int parent=hands.group[parents[i]];
            if(parent==slot || parent==slot+1)hands.group[i]=static_cast<signed char>(i==calf ? slot+1 : parent);
        }
    }
}
extern "C" __declspec(dllexport) void FootPosePolish105(uint64_t token,unsigned tracked,int idle){
    Guard lock;
    if(!token || hands.token!=token || !hands.foot)return;
    hands.trackedFootHands=tracked&3;
    hands.idleLegs=idle!=0;
}
static int setWeaponSupport(uint64_t token,int side,const XMFLOAT3* vectors,int compact){
    Guard lock;
    if(!token || hands.token!=token || !hands.foot || side<0 || side>1 || !vectors)return 0;
    auto offset=XMLoadFloat3(vectors),along=XMLoadFloat3(vectors+1),up=XMLoadFloat3(vectors+2);
    if(!(length3(offset)<.45f && length3(along)>.98f && length3(along)<1.02f &&
         length3(up)>.98f && length3(up)<1.02f && std::abs(dot3(up,along))<.025f))return 0;
    if(compact){
        const auto& s=vectors[3];
        if(!(s.x>.008f && s.x<.050f &&
             (compact==1 ? s.y>.018f && s.y<.060f : s.z>.030f && s.z<.160f)))return 0;
        hands.supportShape=s;
    }
    if(hands.compactWeapon!=compact || hands.supportSide!=side){
        hands.compactDraw=0;
        hands.compactPalettes=0;
        hands.supportDraw=SupportDraw::Awaiting;
    }
    hands.compactWeapon=compact;hands.supportSide=side;hands.supportPalm=vectors[0];hands.supportForward=vectors[1];hands.supportUp=vectors[2];
    hands.tick=GetTickCount64();return 1;
}
extern "C" __declspec(dllexport) int FootWeaponSupport105(uint64_t token,int side,const XMFLOAT3* vectors){
    return setWeaponSupport(token,side,vectors,0);
}
extern "C" __declspec(dllexport) int FootCompactWeapon105(uint64_t token,int side,int style,const XMFLOAT3* vectors){
    return setWeaponSupport(token,side,vectors,style==2?3:style==1?1:2);
}
extern "C" __declspec(dllexport) float FootCompactDrawError105(uint64_t token){
    Guard lock;
    if(!token || token!=hands.token || !hands.compactDraw || GetTickCount64()-hands.compactDraw>120)return -1.f;
    return hands.compactError;
}
extern "C" __declspec(dllexport) int FootCompactDrawState105(uint64_t token){
    Guard lock;
    return token && token==hands.token ? static_cast<int>(hands.supportDraw) : -1;
}
extern "C" __declspec(dllexport) int FootCompactDrawLinks105(uint64_t token){
    Guard lock;
    if(!token || token!=hands.token || !hands.compactDraw || GetTickCount64()-hands.compactDraw>120)return -1;
    return static_cast<int>((hands.compactIntrusions<<8)|hands.compactLinks);
}
extern "C" __declspec(dllexport) int FootCompactDrawPalettes105(uint64_t token){
    Guard lock;
    if(!token || token!=hands.token || !hands.compactDraw || GetTickCount64()-hands.compactDraw>120)return 0;
    return static_cast<int>(hands.compactPalettes);
}
extern "C" __declspec(dllexport) int FootHandsSurfaces105(uint64_t token,unsigned mask,const XMFLOAT4* planes){
    Guard lock;
    if(!token || hands.token!=token || !hands.foot || !planes)return 0;
    hands.surfaceMask=hands.fixedPlanes=0;
    for(unsigned i=0;i<10;i++)if(mask&(1u<<i)){
        const auto& p=planes[i];
        const float n=p.x*p.x+p.y*p.y+p.z*p.z;
        const bool fixed=(mask&(1u<<(16+i)))!=0;
        if(n>.98f && n<1.02f && std::abs(p.w)<(fixed?3.f:.45f)){
            if(fixed)hands.fixedPlanes|=1u<<i;
            hands.planes[i]=p;hands.surfaceMask|=1u<<i;
        }
    }
    return 1;
}
extern "C" __declspec(dllexport) int FootHandsSqueeze105(uint64_t token,float left,float right){
    Guard lock;
    if(!token || hands.token!=token || !hands.foot || !std::isfinite(left) || !std::isfinite(right))return 0;
    hands.supportSide=-1;hands.squeeze[0]=std::clamp(left,0.f,1.f);hands.squeeze[1]=std::clamp(right,0.f,1.f);
    hands.tick=GetTickCount64();return 1;
}
extern "C" __declspec(dllexport) void BikeHandsBindSpine105(uint64_t token,int spine,int neck,float parkedPitch){
    Guard lock;
    if(!token || token!=hands.token || spine<=0 || neck<=spine || neck>=hands.count || !hands.layout)return;
    auto parents=field<const short*>(hands.layout,0x38);
    int ancestor=neck;
    while(ancestor>spine)ancestor=parents[ancestor];
    if(ancestor!=spine)return;
    hands.spine=spine;hands.neck=neck;
    hands.haveParkedPitch=std::isfinite(parkedPitch);
    if(hands.haveParkedPitch)hands.parkedPitch=parkedPitch;
    hands.group[spine]=-2;
    for(int i=spine+1;i<hands.count;++i)
        if(hands.group[i]==-1 && parents[i]>=0 && hands.group[parents[i]]==-2)hands.group[i]=-2;
}
extern "C" __declspec(dllexport) unsigned BikeHandsArmSample105(uint64_t token,float* sample){
    Guard lock;
    if(!token || token!=hands.token || !sample || GetTickCount64()-hands.measuredAt>120)return 0;
    for(int h=0;h<2;++h){sample[2*h]=hands.heldBend[h];sample[2*h+1]=hands.heldFlare[h];}
    return hands.measuredMask;
}
extern "C" __declspec(dllexport) float BikeHandsParkedPitch105(uint64_t token){
    Guard lock;
    return token && token==hands.token && hands.haveParkedPitch ? hands.parkedPitch : NAN;
}
extern "C" __declspec(dllexport) void BikeHandsLean105(uint64_t token,int mode,float fx,float fy,float fz,float ux,float uy,float uz){
    Guard lock;
    if(!token || token!=hands.token)return;
    XMFLOAT3 forward{fx,fy,fz},up{ux,uy,uz};
    auto f=XMLoadFloat3(&forward),u=XMLoadFloat3(&up);
    if(!(std::abs(length3(f)-1)<.01f && std::abs(length3(u)-1)<.01f && std::abs(dot3(f,u))<.01f))mode=0;
    if((mode==1 || mode==3) && hands.leanMode!=mode)hands.parkedSince=GetTickCount64();
    if(!mode){hands.haveParkedPitch=false;hands.haveCycleReference=false;}
    hands.leanMode=mode;hands.forward=forward;hands.up=up;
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
extern "C" __declspec(dllexport) float BikeHandsUpdatePose105(uint64_t token,unsigned held,int weapon,
                                                            float lx,float ly,float lz,float rx,float ry,float rz){
    Guard lock;
    if(!token || token!=hands.token || held>3)return -1;
    auto now=GetTickCount64();
    bool fresh=hands.held==held && hands.measuredMask==held && now-hands.measuredAt<=150;
    hands.weapon=weapon!=0;
    hands.tick=now;hands.held=held;hands.bars[0]={lx,ly,lz};hands.bars[1]={rx,ry,rz};
    return fresh ? std::max(held&1 ? hands.error[0]:0.f,held&2 ? hands.error[1]:0.f) : -1.f;
}
extern "C" __declspec(dllexport) float BikeHandsUpdateXYZ105(uint64_t token,unsigned held,
                                                            float lx,float ly,float lz,float rx,float ry,float rz){
    return BikeHandsUpdatePose105(token,held,0,lx,ly,lz,rx,ry,rz);
}
// SourceBaseline's ordinary steeringwheel path reads the model-specific
// one-sided travel in degrees, then converts to radians at RVA 0x1892cb.
extern "C" __declspec(dllexport) float CarWheelTravel105(void* ped,void* vehicle){
    auto* image=sourceBaseline105();
    constexpr unsigned char modelRead[]={0x48,0x8b,0x4f,0x20,0xf3,0x0f,0x10,0xb1,0x4c,0x05,0x00,0x00};
    unsigned char code[sizeof(modelRead)]{};
    if(!image || !readField(image,0x1892bf,code) || std::memcmp(code,modelRead,sizeof(code)))return 0;
    return mountedWheelTravel(ped,vehicle,image+0x21091b8);
}
extern "C" __declspec(dllexport) int CarHandsUpdate105(uint64_t token,unsigned held,
        float px,float py,float pz,float ax,float ay,float az,float ux,float uy,float uz,
        float leftAngle,float rightAngle){
    Guard lock;
    if(!token || token!=hands.token)return 0;
    auto now=GetTickCount64();
    unsigned previous=hands.carWheel && now-hands.tick<=200 ? hands.held : 0;
    hands.carWheel=true;hands.tick=now;hands.held=0;
    hands.observePalms=false;
    const bool observe=(held&4)!=0;
    held&=~4u;
    hands.freePalmMask&=~(held^previous);
    if(!held && !observe)return 1;
    XMFLOAT3 pivot{px,py,pz},axis{ax,ay,az},approxUp{ux,uy,uz};
    auto normal=XMLoadFloat3(&axis),up=XMLoadFloat3(&approxUp);
    if(held>3 || !(length3(XMLoadFloat3(&pivot))<3.f && std::abs(length3(normal)-1.f)<.02f &&
        std::isfinite(leftAngle) && std::isfinite(rightAngle)))return 0;
    normal=XMVector3Normalize(normal);
    up-=normal*dot3(normal,up);
    if(!(length3(up)>.1f && length3(up)<1.1f))return 0;
    hands.observePalms=observe;hands.held=held;hands.wheelPivot=pivot;
    XMStoreFloat3(&hands.wheelAxis,normal);XMStoreFloat3(&hands.wheelUp,XMVector3Normalize(up));
    for(unsigned h=0;h<2;++h)if(held&(1u<<h)){
        if(!(previous&(1u<<h)))hands.gripBegan[h]=now;
        float clock=h ? rightAngle : leftAngle;
        // +pi and -pi are the same contact. Keep the previous representation
        // for sub-pixel changes to avoid numerical jitter at the clock seam.
        if(!(previous&(1u<<h)) || std::abs(std::remainder(clock-hands.requestedClock[h],XM_2PI))>.00001f)
            hands.requestedClock[h]=clock;
    }
    return 1;
}
extern "C" __declspec(dllexport) int CarFreePalms105(uint64_t token,float* points,uint64_t* tick){
    Guard lock;
    if(!token || hands.token!=token || !hands.observePalms || !points || !tick)return -1;
    *tick=hands.freePalmTick;
    std::copy_n(hands.freePalm,6,points);
    return int(hands.freePalmMask & ~hands.held);
}
extern "C" __declspec(dllexport) void BikeHandsEnd105(uint64_t token){
    Guard lock;
    if(token && token==hands.token){hands.ped=nullptr;hands.token=0;handPed.store(nullptr,std::memory_order_release);}
}

extern "C" __declspec(dllexport) int FootHandsDraw105(float* spans){
    Guard lock;
    if(!spans || !hands.token || !hands.foot || GetTickCount64()-hands.drawTick>120)return 0;
    std::copy_n(hands.drawSpan,2,spans);return 1;
}
extern "C" __declspec(dllexport) int FootHandsProbeOffsets105(float* out){
    Guard lock;
    if(!out || !hands.token || !hands.foot || GetTickCount64()-hands.drawTick>120)return 0;
    static_assert(sizeof(hands.probeOffsets)==30*sizeof(float));
    memcpy(out,hands.probeOffsets,sizeof(hands.probeOffsets));
    return 1;
}
extern "C" __declspec(dllexport) int FootHandsOffsets105(float* out){
    Guard lock;
    if(!out || !hands.token || !hands.foot || GetTickCount64()-hands.drawTick>120)return 0;
    static_assert(sizeof(hands.drawOffsets)==36*sizeof(float));
    memcpy(out,hands.drawOffsets,sizeof(hands.drawOffsets));
    return 1;
}

// Indices per side: shoulder, elbow, wrist, then five proximal-to-distal finger chains.
constexpr int sideBones=18, handBones=2*sideBones;
struct HandRig {
    void* ped=nullptr; void* bike=nullptr;
    Skeleton* skeleton=nullptr; void* layout=nullptr;
    uint64_t token=0,tick=0,measuredAt=0;
    int count=0, joint[handBones]{};
    signed char group[maxBones]{};
    unsigned held=0, measuredMask=0;
    XMFLOAT3 bars[2]{}, approach[2]{};
    unsigned approachMask=0;
    uint64_t approachTick=0;
    float error[2]{};
    bool hasRest=false;
    std::array<Matrix,30> rest{}; // on-foot finger matrices relative to their own wrist
};
HandRig hands;
SavedPalette handSaved;
std::atomic<void*> handPed{};

bool handLayout(HandRig& rig,const int* indices,const short* parents){
    if (!parents || rig.count<=0 || rig.count>maxBones) return false;
    std::fill_n(rig.group,rig.count,-1);
    for(int j=0;j<handBones;++j){
        int i=indices[j];
        if(i<=0 || i>=rig.count || rig.group[i]>=0) return false;
        rig.joint[j]=i;rig.group[i]=static_cast<signed char>(j);
    }
    for(int i=1;i<rig.count;++i){
        int p=parents[i];
        if(p < -1 || p>=i) return false;
        if(rig.group[i]<0 && p>=0) rig.group[i]=rig.group[p];
    }
    for(int j=0;j<handBones;++j){
        int slot=j%sideBones;
        if(!slot)continue;
        int owner=(slot>=3 && (slot-3)%3==0) ? j-slot+2 : j-1;
        int p=parents[rig.joint[j]];
        if(p<0 || rig.group[p]!=owner)return false;
    }
    return true;
}

// The centre of the curved middle/index finger is an estimate of the axis of a
// grip. Reject a nearly straight chain whose circumcentre is poorly conditioned.
XMVECTOR curlCenter(FXMVECTOR a,FXMVECTOR b,FXMVECTOR c){
    auto u=b-a,v=c-a,n=XMVector3Cross(u,v);
    float nn=dot3(n,n);
    if(nn>1e-10f){
        auto offset=(XMVector3Cross(v,n)*dot3(u,u)+XMVector3Cross(n,u)*dot3(v,v))/(2*nn);
        if(length3(offset)<.055f)return a+offset;
    }
    return (a+c)*.5f;
}
bool applyHands(HandRig& rig,Skeleton* live,SavedPalette& out,const Binding* body=nullptr){
    if(!live || live!=rig.skeleton || live->layout!=rig.layout || !live->global || live->count!=rig.count)return false;
    auto matrix=[&](int j){return affine(live->global[rig.joint[j]]);};
    auto pt=[&](int j){return matrix(j).r[3];};
    XMMATRIX transforms[handBones];
    bool edit[handBones]{};
    unsigned measured=0;
    for(int h=0;h<2;++h){
        int base=h*sideBones;
        auto wrist=pt(base+2),shoulder=pt(base),target=wrist,end=wrist;
        const bool held=(rig.held&(1u<<h))!=0;

        const auto start=body ? affine(body->targets[3+h*3]).r[3] : shoulder;
        bool pin=held;
        XMVECTOR correction=XMVectorZero();
        if(held){
            int k=base+6; // index, then middle
            auto centre=(curlCenter(pt(k),pt(k+1),pt(k+2))+curlCenter(pt(k+3),pt(k+4),pt(k+5)))*.5f;
            correction=XMVectorSetW(XMLoadFloat3(&rig.bars[h])-centre,0);
            float initialMiss=length3(correction);
            if(!std::isfinite(initialMiss))return false;
            // Let a well-seated authored hand keep its clearance. The curved
            // bones describe a grasp volume, not a surface that must coincide
            // exactly with the grip marker. Bound clearance by the finger size.
            float pocket=std::min(.020f,.5f*length3(pt(k+1)-pt(k)));
            if(initialMiss>pocket)target+=correction*((initialMiss-pocket)/initialMiss);
            // The bar is a cylinder under the palm. Keep its axis on the
            // palmar side of the metacarpal plane, including a pad allowance.
            // The marker has no radius; estimate this clearance from hand width.
            auto index=pt(k),little=pt(base+15);
            auto normal=XMVector3Cross(index-wrist,little-wrist);
            float area=length3(normal);
            if(area>.0001f){
                normal/=area;
                float inward=dot3((pt(k+2)-index+pt(k+5)-pt(k+3))*.5f,normal);
                if(std::abs(inward)>.006f){
                    if(inward<0)normal=-normal;
                    float depth=dot3(XMLoadFloat3(&rig.bars[h])-(index+(target-wrist)),normal);
                    float clearance=std::clamp(.35f*length3(little-index),.018f,.030f);
                    target-=normal*std::max(0.f,clearance-depth);
                }
            }
        }else if((rig.approachMask&(1u<<h)) && GetTickCount64()-rig.approachTick<=110){
            const auto offset=XMLoadFloat3(&rig.approach[h]);
            const float distance=length3(offset);
            if(distance<.40f){
                // Match the physical grip origin to the visible palm near the bar.
                // Use the released middle knuckle as actually drawn this frame.
                auto knuckle=rig.hasRest ? (affine(rig.rest[h*15+6])*matrix(base+2)).r[3] : pt(base+9);
                auto palm=(wrist+knuckle)*.5f;
                float t=std::clamp((.40f-distance)/.15f,0.f,1.f);
                auto wanted=wrist+XMVectorSetW(XMLoadFloat3(&rig.bars[h])+offset-palm,0);
                auto baseline=wrist;
                float length=length3(pt(base+1)-shoulder)+length3(wrist-pt(base+1));
                float reach=length3(wrist-start);
                if(reach>length)baseline=start+(wrist-start)*(length/reach);
                target=XMVectorLerp(baseline,wanted,t*t*(3-2*t));
                pin=true;
            }
        }
        if(body || length3(target-wrist)>.0001f){
            if(!bendArm(shoulder,pt(base+1),wrist,start,target,transforms[base],transforms[base+1],false,end,pin))
                return false;
            transforms[base+2]=XMMatrixTranslationFromVector(end-wrist);
            edit[base]=edit[base+1]=edit[base+2]=true;
        }else transforms[base+2]=XMMatrixIdentity();
        if(held)measured|=1u<<h;
        const auto finalWrist=matrix(base+2)*transforms[base+2];
        for(int d=0;d<15;++d){
            int j=base+3+d;
            if(!held && rig.hasRest){
                const auto src=matrix(j);
                if(std::abs(XMVectorGetX(XMMatrixDeterminant(src)))<1e-7f)continue;
                transforms[j]=XMMatrixInverse(nullptr,src)*affine(rig.rest[15*h+d])*finalWrist;
                edit[j]=true;
            }else{
                transforms[j]=transforms[base+2];edit[j]=edit[base+2];
            }
        }
    }
    for(int i=0;i<rig.count;++i){
        int g=rig.group[i];out.changed[i]=g>=0 && edit[g];
        if(!out.changed[i])continue;
        const auto& src=live->global[i];out.before[i]=src;
        auto& dst=out.after[i];XMStoreFloat4x4(&dst,affine(src)*transforms[g]);
        if(!spatiallyFinite(dst))return false;
        for(int r=0;r<4;++r)dst.m[r][3]=src.m[r][3];
    }
    for(int i=0;i<rig.count;++i)if(out.changed[i])live->global[i]=out.after[i];
    out.ped=rig.ped;out.skeleton=live;out.layout=live->layout;out.palette=live->global;out.count=rig.count;
    // Read the actual published finger matrices, including skin-space offsets.
    for(int h=0;h<2;++h)if(measured&(1u<<h)){
        int k=h*sideBones+6;
        auto centre=(curlCenter(pt(k),pt(k+1),pt(k+2))+curlCenter(pt(k+3),pt(k+4),pt(k+5)))*.5f;
        rig.error[h]=length3(XMLoadFloat3(&rig.bars[h])-centre);
    }
    rig.measuredMask=measured;rig.measuredAt=GetTickCount64();return true;
}

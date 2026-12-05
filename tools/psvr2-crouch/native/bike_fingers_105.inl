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
    bool carWheel=false,weapon=false;
    XMFLOAT3 wheelPivot{},wheelAxis{},wheelUp{};
    bool observePalms=false;
    unsigned freePalmMask=0;
    uint64_t freePalmTick=0;
    float freePalm[6]{};
    float requestedClock[2]{};
    uint64_t gripBegan[2]{};
    int spine=0,neck=0,leanMode=0;
    float parkedPitch=0,parkedNeckForward=0;
    bool haveCycleReference=false;
    uint64_t parkedSince=0;
    bool haveParkedPitch=false;
    XMFLOAT3 forward{},up{};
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
// Measure pitch in bike coordinates after GTA and the rider fit have posed the
// torso. Remove only the extra forward bend relative to this mount's parked pose.
bool limitForwardLean(HandRig& rig,const Skeleton& live,XMMATRIX& correction){
    if(!rig.spine || !rig.leanMode)return false;
    auto pivot=affine(live.global[rig.spine]).r[3];
    auto trunk=affine(live.global[rig.neck]).r[3]-pivot;
    auto f=XMLoadFloat3(&rig.forward),u=XMLoadFloat3(&rig.up);
    float rise=dot3(trunk,u),reach=dot3(trunk,f);
    if(!(rise>.04f && length3(trunk)<.8f))return false;
    float pitch=std::atan2(reach,rise);
    const bool cycle=rig.leanMode==3 || rig.leanMode==4;
    // Use both grip markers as a bike-frame landmark. A pedal stroke can
    // advance the whole spine without changing its angle relative to the hips.
    float neckForward=0;
    if(cycle){
        auto bars=(XMLoadFloat3(&rig.bars[0])+XMLoadFloat3(&rig.bars[1]))*.5f;
        neckForward=dot3(pivot+trunk-bars,f);
        if(!std::isfinite(neckForward))return false;
        if(rig.leanMode==3){
            if(!rig.haveCycleReference || GetTickCount64()-rig.parkedSince>=300){
                rig.parkedNeckForward=neckForward;rig.haveCycleReference=true;
                rig.parkedPitch=pitch;rig.haveParkedPitch=true;
            }
            return false;
        }
    }
    if(rig.leanMode==1){
        if(GetTickCount64()-rig.parkedSince>=300){rig.parkedPitch=pitch;rig.haveParkedPitch=true;}
        return false;
    }
    if(!rig.haveParkedPitch)return false;
    float undo=pitch-rig.parkedPitch-.035f;
    if(cycle && rig.haveCycleReference){
        const float excess=neckForward-rig.parkedNeckForward-.012f;
        if(excess>0){
            float targetReach=std::clamp((reach-excess)/std::hypot(rise,reach),-1.f,1.f);
            undo=std::max(undo,pitch-std::asin(targetReach));
        }
    }
    if(!(undo>0))return false;
    correction=XMMatrixTranslationFromVector(-pivot)*XMMatrixRotationAxis(XMVector3Cross(f,u),std::min(undo,1.05f))*
        XMMatrixTranslationFromVector(pivot);
    return true;
}
bool applyHands(HandRig& rig,Skeleton* live,SavedPalette& out,const Binding* body=nullptr){
    if(!live || live!=rig.skeleton || live->layout!=rig.layout || !live->global || live->count!=rig.count)return false;
    auto matrix=[&](int j){return affine(live->global[rig.joint[j]]);};
    auto pt=[&](int j){return matrix(j).r[3];};
    XMMATRIX transforms[handBones];
    bool edit[handBones]{};
    XMMATRIX trunk=XMMatrixIdentity();
    if(rig.observePalms){
        rig.freePalmMask=0;
        rig.freePalmTick=GetTickCount64();
        const auto pivot=XMLoadFloat3(&rig.wheelPivot),axis=XMLoadFloat3(&rig.wheelAxis);
        const auto up=XMLoadFloat3(&rig.wheelUp),right=XMVector3Cross(up,axis);
        for(unsigned h=0;h<2;++h){
            if(rig.held&(1u<<h))continue;
            const int base=h*sideBones;
            const auto wrist=pt(base+2),knuckle=pt(base+9);
            const float span=length3(knuckle-wrist);
            if(!(span>.015f && span<.18f))continue;
            const auto delta=(wrist+knuckle)*.5f-pivot;
            float* v=rig.freePalm+3*h;
            v[0]=dot3(delta,right);v[1]=dot3(delta,up);v[2]=dot3(delta,axis);
            if(std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]))rig.freePalmMask|=1u<<h;
        }
    }
    bool straighten=!rig.carWheel && limitForwardLean(rig,*live,trunk);
    unsigned measured=0;
    for(int h=0;h<2;++h){
        int base=h*sideBones;
        auto wrist=pt(base+2),shoulder=pt(base),target=wrist,end=wrist;
        const bool held=(rig.held&(1u<<h))!=0;

        if(rig.carWheel){
            // The original render pass just placed the fingers around this
            // model's animated rim. Slide that complete grasp along the rim.
            if(!held)continue;
            auto pivot=XMLoadFloat3(&rig.wheelPivot),normal=XMLoadFloat3(&rig.wheelAxis);
            // Re-evaluate the authored grasp after GTA animates it. Entry,
            // steering and re-grabs can all move it between render passes.
            if(GetTickCount64()-rig.gripBegan[h]<25)continue;
            int k=base+6;
            auto grasp=(curlCenter(pt(k),pt(k+1),pt(k+2))+curlCenter(pt(k+3),pt(k+4),pt(k+5)))*.5f;
            auto delta=grasp-pivot,up=XMLoadFloat3(&rig.wheelUp);
            float depth=dot3(delta,normal);
            float x=dot3(delta,XMVector3Cross(up,normal)),y=dot3(delta,up);
            float radius=std::hypot(x,y);
            if(!(radius>.065f && radius<.36f && std::abs(depth)<.14f))continue;
            const float offset=std::remainder(rig.requestedClock[h]-std::atan2(y,x),XM_2PI);
            if(std::abs(offset)<XMConvertToRadians(5.f))continue;
            auto spin=XMMatrixTranslationFromVector(-pivot)*XMMatrixRotationAxis(normal,offset)
                     *XMMatrixTranslationFromVector(pivot);
            target=XMVector3TransformCoord(wrist,spin);
            if(!bendArm(shoulder,pt(base+1),wrist,shoulder,target,
                        transforms[base],transforms[base+1],false,end,true))continue;
            auto hand=spin*XMMatrixTranslationFromVector(end-target);
            edit[base]=edit[base+1]=true;
            for(int j=base+2;j<base+sideBones;++j){transforms[j]=hand;edit[j]=true;}
            continue;
        }

        auto start=body ? affine(body->targets[3+h*3]).r[3] : shoulder;
        if(straighten)start=XMVector3TransformCoord(start,trunk);
        if(h==1 && rig.weapon){
            // Keep the host's gun transform and finger curl byte-for-byte. Join
            // the fitted shoulder to the live aiming wrist, including long reaches.
            if((body || straighten) && bendArm(shoulder,pt(base+1),wrist,start,wrist,
                      transforms[base],transforms[base+1],false,end,true))
                edit[base]=edit[base+1]=true;
            continue;
        }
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
        if(body || straighten || length3(target-wrist)>.0001f){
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
    if(rig.carWheel && !edit[0] && !edit[sideBones])return false;
    for(int i=0;i<rig.count;++i){
        int g=rig.group[i];out.changed[i]=g==-2 ? straighten : g>=0 && edit[g];
        if(!out.changed[i])continue;
        const auto& src=live->global[i];out.before[i]=src;
        auto& dst=out.after[i];XMStoreFloat4x4(&dst,affine(src)*(g==-2 ? trunk : transforms[g]));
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

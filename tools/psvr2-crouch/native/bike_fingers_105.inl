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
    bool carWheel=false,weapon=false,foot=false;
    int supportSide=-1,compactWeapon=0;
    XMFLOAT3 supportPalm{},supportForward{},supportUp{};
    uint64_t compactDraw=0;float compactError=0;
    unsigned surfaceMask=0; XMFLOAT4 planes[10]{};
    float squeeze[2]{},drawSpan[2]{}; XMFLOAT3 drawOffsets[2][6]{},probeOffsets[2][5]{};uint64_t drawTick=0;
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
    XMVECTOR compactGoal=XMVectorZero();bool compactSolved=false;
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
    XMVECTOR footTips[2][5];
    unsigned measured=0;
    for(int h=0;h<2;++h){
        int base=h*sideBones;
        auto wrist=pt(base+2),shoulder=pt(base),target=wrist,end=wrist;
        const bool held=(rig.held&(1u<<h))!=0;

        if(rig.supportSide>=0){
            if(h!=rig.supportSide)continue;
            // Build the basis from the drawn knuckles so different ped wrist bind axes
            // produce the same palm direction. Keep the current finger articulation.
            auto mid=pt(base+9),across=pt(base+6)-pt(base+15);
            auto palm=(wrist+mid)*.5f,along=mid-wrist;
            if(length3(along)<.025f || length3(across)<.022f)continue;
            along=XMVector3Normalize(along);
            across-=along*dot3(along,across);
            if(length3(across)<.012f)continue;
            across=XMVector3Normalize(across);
            auto forward=XMLoadFloat3(&rig.supportForward),up=XMLoadFloat3(&rig.supportUp);
            auto dest=pt((1-h)*sideBones+2)+XMLoadFloat3(&rig.supportPalm);
            const auto centre=dest;
            const auto outward=XMVector3Cross(forward,up)*(h==0?-1.f:1.f);
            float radius=rig.compactWeapon==1?.035f:.039f;
            if(rig.compactWeapon){
                if(rig.compactWeapon==1){
                    // The primary middle/ring/little fingers share the grip. Place the
                    // support palm outside their drawn knuckles, including skin thickness.
                    int primary=(1-h)*sideBones;
                    for(int j=9;j<18;++j){
                        float extent=dot3(pt(primary+j)-centre,outward);
                        if(extent>.0f && extent<.065f)radius=std::max(radius,extent+.012f);
                    }
                }
                dest=centre+outward*radius-forward*.026f;
            }
            if(length3(dest-palm)>.45f)continue;
            const XMMATRIX from(along,across,XMVector3Cross(along,across),XMVectorSet(0,0,0,1));
            const XMMATRIX to(forward,up,XMVector3Cross(forward,up),XMVectorSet(0,0,0,1));
            auto grasp=XMMatrixTranslationFromVector(-palm)*XMMatrixTranspose(from)*to*XMMatrixTranslationFromVector(dest);
            target=XMVector3TransformCoord(wrist,grasp);
            if(!bendArm(shoulder,pt(base+1),wrist,shoulder,target,transforms[base],transforms[base+1],false,end))continue;
            grasp*=XMMatrixTranslationFromVector(end-target);
            edit[base]=edit[base+1]=true;
            for(int j=base+2;j<base+sideBones;++j){transforms[j]=grasp;edit[j]=true;}
            if(rig.compactWeapon){
                compactGoal=dest;compactSolved=true;
                // Fit each phalanx on the rim in the final draw pose. Segment lengths
                // come from this skeleton. The thumb stays on the near side.
                for(int d=0;d<5;++d){
                    const int first=base+3+3*d;
                    auto anchor=XMVector3TransformCoord(pt(first),grasp);
                    for(int k=0;k<3;++k){
                        const int j=first+k;
                        auto p=XMVector3TransformCoord(pt(j),grasp);
                        auto q=XMVector3TransformCoord(k<2?pt(j+1):pt(j)+(pt(j)-pt(j-1))*.65f,grasp);
                        float len=length3(q-p);
                        if(!(len>.002f && len<.085f))break;
                        auto dir=q-p;
                        if(!d){
                            auto endpoint=anchor+dir;
                            dir+=outward*std::max(0.f,radius-dot3(endpoint-centre,outward));
                        }else{
                            auto radial=anchor-centre-up*dot3(anchor-centre,up);
                            const float dist=length3(radial);
                            if(dist<.003f)break;
                            radial/=dist;
                            auto tangent=XMVector3Cross(up,radial)*(h==0?-1.f:1.f);
                            const float cosine=std::clamp((dist*dist+radius*radius-len*len)/(2.f*dist*radius),-1.f,1.f);
                            auto goal=radial*(radius*cosine)+tangent*(radius*std::sqrt(std::max(0.f,1.f-cosine*cosine)));
                            dir=goal-radial*dist;
                        }
                        if(length3(dir)<.001f)break;
                        auto next=anchor+XMVector3Normalize(dir)*len;
                        transforms[j]=grasp*moveSegment(p,q,anchor,next);
                        anchor=next;
                    }
                }
            }
            continue;
        }
        if(rig.foot){
            for(int d=0;d<5;d++){
                int j=base+3+d*3;
                footTips[h][d]=pt(j+2)+(pt(j+2)-pt(j+1))*.65f;
                XMStoreFloat3(&rig.probeOffsets[h][d],footTips[h][d]-wrist);
            }
            auto across=pt(base+15)-pt(base+6);
            if(length3(across)<.025f)continue;
            auto fingerAxis=XMVector3Normalize(across)*(h==0 ? 1.f : -1.f);
            for(int digit=0;digit<5;++digit){
                const int id=h*5+digit,first=base+3+digit*3;
                const bool contact=(rig.surfaceMask&(1u<<id))!=0;
                if(!contact && (!digit || rig.squeeze[h]<.02f))continue;
                auto axis=fingerAxis;
                if(digit==0){
                    axis=XMVector3Cross(pt(first+2)-pt(first),pt(base+9)-pt(first));
                    if(length3(axis)<.0001f)continue;
                    axis=XMVector3Normalize(axis);
                }
                const auto proximal=pt(first),middle=pt(first+1),distal=pt(first+2);
                const auto tip=distal+(distal-middle)*.65f;
                const auto plane=XMLoadFloat4(&rig.planes[id]);
                const float requested=rig.squeeze[h]*(digit==1?.48f:digit==0?.55f:1.f);
                auto pose=[&](float curl,bool publish){
                    auto change=XMMatrixIdentity();
                    float gap=1.f;
                    for(int k=0;k<3;k++){
                        const auto pivot=k==0?proximal:k==1?middle:distal;
                        change=XMMatrixTranslationFromVector(-pivot)*XMMatrixRotationAxis(axis,curl*(k==0?.88f:k==1?1.05f:.62f))*
                            XMMatrixTranslationFromVector(pivot)*change;
                        if(publish){transforms[first+k]=change;edit[first+k]=true;}
                        if(contact){
                            auto endpoint=k==0?middle:k==1?distal:tip;
                            float clearance=dot3(plane,XMVector3TransformCoord(endpoint,change)-wrist)-rig.planes[id].w-.006f;
                            gap=std::min(gap,clearance);
                        }
                    }
                    return gap;
                };
                float chosen=requested;
                if(contact){
                    float gap=pose(requested,false);
                    if(gap<-.001f){
                        // Keep the closest legal pose to the tracked squeeze. If
                        // the base joint is already inside, minimize penetration.
                        float best=std::max(0.f,-gap);
                        for(int step=-4;step<=16;step++){
                            float trial=step/16.f;
                            float score=std::max(0.f,-pose(trial,false))+.0008f*std::abs(trial-requested);
                            if(score<best){best=score;chosen=trial;}
                        }
                    }
                }
                pose(chosen,true);
                footTips[h][digit]=XMVector3TransformCoord(tip,transforms[first+2]);
            }
            continue;
        }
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
    if(compactSolved){
        int base=sideBones*rig.supportSide;
        rig.compactError=length3((pt(base+2)+pt(base+9))*.5f-compactGoal);
        rig.compactDraw=GetTickCount64();
    }
    out.ped=rig.ped;out.skeleton=live;out.layout=live->layout;out.palette=live->global;out.count=rig.count;
    // Read the actual published finger matrices, including skin-space offsets.
    for(int h=0;h<2;++h)if(measured&(1u<<h)){
        int k=h*sideBones+6;
        auto centre=(curlCenter(pt(k),pt(k+1),pt(k+2))+curlCenter(pt(k+3),pt(k+4),pt(k+5)))*.5f;
        rig.error[h]=length3(XMLoadFloat3(&rig.bars[h])-centre);
    }
    if(rig.foot && rig.supportSide<0){
        rig.drawTick=GetTickCount64();
        for(int h=0;h<2;++h){
            int b=h*sideBones;float total=0;
            XMStoreFloat3(&rig.drawOffsets[h][0],pt(b+6)-pt(b+2));
            for(int d=0;d<5;d++){
                const auto delta=footTips[h][d]-pt(b+2);
                XMStoreFloat3(&rig.drawOffsets[h][1+d],delta);
                total+=length3(delta);
            }
            rig.drawSpan[h]=total/5;
        }
    }
    rig.measuredMask=measured;rig.measuredAt=GetTickCount64();return true;
}

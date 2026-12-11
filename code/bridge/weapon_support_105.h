#pragma once
#include "hand_context.h"
#include "input.h"
#include <windows.h>
#include <cstddef>
#include <cstring>

namespace gx_support105 {
// The gameplay publication is populated before the optional hand HUD is painted.
struct Snapshot {
    gx_hand_context::Candidate hands[2];
    gx_hand_context::Owner owners[2];
    uint64_t sequence, generation, tokens[2];
    unsigned epoch, mask;
};
static_assert(offsetof(Snapshot,owners)==0x1b0 && offsetof(Snapshot,mask)==0x1dc);

inline const Snapshot* locate(){
    auto base=reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));
    if(!base)return nullptr;
    auto dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE)return nullptr;
    auto pe=reinterpret_cast<const IMAGE_NT_HEADERS*>(base+dos->e_lfanew);
    if(pe->Signature!=IMAGE_NT_SIGNATURE || pe->FileHeader.TimeDateStamp!=0x6afd6b18 ||
       pe->OptionalHeader.SizeOfImage!=0x4290000)return nullptr;
    // The support producer loads this publication and claim() indexes owners within it.
    const unsigned char load[]={0x48,0x8d,0x0d,0xd9,0xd6,0x9f,0x02};
    const unsigned char owner[]={0x8b,0x94,0x81,0xb0,0x01,0x00,0x00};
    if(std::memcmp(base+0x13d760,load,sizeof(load)) || std::memcmp(base+0x1a88ca,owner,sizeof(owner)))return nullptr;
    return reinterpret_cast<const Snapshot*>(base+0x2b3ae40);
}

// Classify the Machine Pistol as a wrap in the same host function used by
// both acquisition and aim. Preserve the two native eligibility flags and
// two-handed exclusion. Other SMGs keep their fore-end solve.
inline bool adjustCompactAndReload(){
    if(!locate())return false;
    auto image=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    const unsigned char stockKind[]={0x48,0x85,0xc9,0x74,0x5b,0x44,0x8b,0x89,0xc8,0x8,0x0,0x0,0x41,0xb8,0x1,0x0,0x0,0x0,0x41,0x8b,0xc1,0xc1,0xe8,0x6,0x41,0x84,0xc0,0x75,0x12,0x8b,0x81,0xcc,0x8,0x0,0x0,0xc1,0xe8,0x8,0x41,0x84,0xc0,0x75,0x4,0x33,0xc0,0xeb,0x3,0x41,0x8b,0xc0,0x84,0xd2,0x74,0x2a,0x41,0xc1,0xe9,0xc,0x45,0x84,0xc8,0x75,0x21,0x84,0xc0,0x74,0x1d,0x81,0x79,0x5c,0x97,0xfa,0xd5,0x18,0x74,0x17,0x45,0x33,0xc0,0x81,0x79,0x5c,0xc5,0xa5,0xe9,0xc6,0x41,0x8d,0x40,0x2,0x44,0xf,0x44,0xc0,0xeb,0x3,0x45,0x33,0xc0,0x41,0x8b,0xc0,0xc3};
    const unsigned char newKind[]={0x48,0x85,0xc9,0x74,0x47,0x84,0xd2,0x74,0x43,0x8b,0x81,0xc8,0x8,0x0,0x0,0xa9,0x0,0x10,0x0,0x0,0x75,0x36,0xa8,0x40,0x75,0xc,0xf7,0x81,0xcc,0x8,0x0,0x0,0x0,0x1,0x0,0x0,0x74,0x26,0x8b,0x41,0x5c,0x3d,0x97,0xfa,0xd5,0x18,0x74,0x16,0x3d,0xc5,0xa5,0xe9,0xc6,0x75,0x15,0x81,0x79,0x10,0x50,0xa4,0x1a,0xdb,0x74,0x6,0xb8,0x2,0x0,0x0,0x0,0xc3,0xb8,0x1,0x0,0x0,0x0,0xc3,0x31,0xc0,0xc3};
    const unsigned char stockRadius[]={0xf2,0xf,0x10,0x3d,0x2b,0x5a,0xe5,0x1};
    const unsigned char newRadius[]={0xf2,0xf,0x10,0x3d,0x3b,0x5d,0xe5,0x1};
    auto kind=image+0x112db8, radius=image+0x1c532d;
    if(std::memcmp(kind,stockKind,sizeof(stockKind)) || std::memcmp(radius,stockRadius,sizeof(stockRadius)) ||
       *reinterpret_cast<const double*>(image+0x201b070)!=.075)return false;
    DWORD k,r,ignored;
    if(!VirtualProtect(kind,sizeof(newKind),PAGE_EXECUTE_READWRITE,&k))return false;
    if(!VirtualProtect(radius,sizeof(newRadius),PAGE_EXECUTE_READWRITE,&r)){
        VirtualProtect(kind,sizeof(newKind),k,&ignored);return false;
    }
    std::memcpy(kind,newKind,sizeof(newKind));std::memcpy(radius,newRadius,sizeof(newRadius));
    FlushInstructionCache(GetCurrentProcess(),kind,sizeof(newKind));FlushInstructionCache(GetCurrentProcess(),radius,sizeof(newRadius));
    VirtualProtect(kind,sizeof(newKind),k,&ignored);VirtualProtect(radius,sizeof(newRadius),r,&ignored);
    return true;
}

inline bool tightenBoltStops(){
    if(!locate())return false;
    auto base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    auto rear=base+0x1f34cc, down=base+0x1f358f;
    const unsigned char rearOp[]={0xf2,0x0f,0x59,0x05},downOp[]={0x66,0x0f,0x2f,0x0d};
    if(std::memcmp(rear,rearOp,4) || std::memcmp(down,downOp,4))return false;
    int oldRear,oldDown;
    std::memcpy(&oldRear,rear+4,4);std::memcpy(&oldDown,down+4,4);
    if(oldRear!=0x1e281cc || oldDown!=0x1e27ed1 ||
       *reinterpret_cast<const double*>(base+0x201b6b0)!=.90 ||
       *reinterpret_cast<const double*>(base+0x201b398)!=.15)return false;
    DWORD previous,ignored;
    const size_t length=size_t(down+8-rear);
    if(!VirtualProtect(rear,length,PAGE_EXECUTE_READWRITE,&previous))return false;
    const int rearDisp=0x201b6b0-0x1f34d4,downDisp=0x201b398-0x1f3597;
    std::memcpy(rear+4,&rearDisp,4);std::memcpy(down+4,&downDisp,4);
    FlushInstructionCache(GetCurrentProcess(),rear,length);
    VirtualProtect(rear,length,previous,&ignored);return true;
}

// Query and acquisition both use the published world-space positions of the two hands.
inline bool mainHandPickupOnce(){
    if(!locate())return false;
    #include "main_hand_pickup_105.inl"
    auto image=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    auto q=image+0x75030, a=image+0x1f1812, output=image+0x752d1;
    const size_t querySpan=size_t(output-q)+sizeof(outputStock);
    if(!std::memcmp(q,queryHands,sizeof(queryHands)) && !std::memcmp(a,acquireHands,sizeof(acquireHands)) && !std::memcmp(output,outputHands,sizeof(outputHands)))return true;
    if(std::memcmp(q,queryStock,sizeof(queryStock)) || std::memcmp(a,acquireStock,sizeof(acquireStock)) || std::memcmp(output,outputStock,sizeof(outputStock)))return false;
    DWORD pq,pa,unused;
    if(!VirtualProtect(q,querySpan,PAGE_EXECUTE_READWRITE,&pq))return false;
    if(!VirtualProtect(a,sizeof(acquireStock),PAGE_EXECUTE_READWRITE,&pa)){
        VirtualProtect(q,querySpan,pq,&unused);return false;
    }
    std::memcpy(q,queryHands,sizeof(queryHands));std::memcpy(a,acquireHands,sizeof(acquireHands));
    std::memcpy(output,outputHands,sizeof(outputHands));
    FlushInstructionCache(GetCurrentProcess(),q,querySpan);
    FlushInstructionCache(GetCurrentProcess(),a,sizeof(acquireHands));
    VirtualProtect(a,sizeof(acquireHands),pa,&unused);VirtualProtect(q,sizeof(queryHands),pq,&unused);
    return true;
}

inline bool phoneOwnsRight(const Snapshot* published,uint64_t sequence){
    if(!published || !sequence)return false;
    Snapshot copy{};SIZE_T bytes=0;
    return ReadProcessMemory(GetCurrentProcess(),published,&copy,sizeof(copy),&bytes) &&
        bytes==sizeof(copy) && copy.sequence && copy.sequence<=sequence &&
        sequence-copy.sequence<=2 && (copy.mask&2) && copy.owners[1]==gx_hand_context::PHONE;
}

inline int heldHand(const Snapshot& s,const GxInput& in,unsigned triggers,unsigned grips){
    if(!in.sequence || in.sequence<s.sequence || in.sequence-s.sequence>2 || s.mask!=3 ||
       (in.active_hands&3)!=3)return -1;
    for(unsigned h=0;h<2;++h){
        const auto& c=s.hands[h];
        if(s.owners[1-h]!=gx_hand_context::WEAPON || s.owners[h]!=gx_hand_context::SUPPORT ||
           c.action!=gx_hand_context::RELEASE_SUPPORT || c.targetId!=s.tokens[h] ||
           !gx_hand_context::ready(c,h,s.owners[h],s.sequence,s.epoch,s.generation,s.mask))continue;
        const bool grip=c.input==gx_hand_context::HAND_GRIP_RELEASE;
        if(((grip ? grips : triggers)&(1u<<h)) && (grip ? in.grip[h] : in.trigger[h])>=.2f)return int(h);
    }
    return -1;
}
inline int sample(const Snapshot* published,const GxInput& in,unsigned triggers,unsigned grips,bool* gripBinding=nullptr){
    if(gripBinding)*gripBinding=false;
    if(!published || (in.active_hands&3)!=3 || (in.trigger[0]<.2f && in.trigger[1]<.2f &&
       in.grip[0]<.2f && in.grip[1]<.2f))return -1;
    Snapshot copy{};SIZE_T copied=0;
    if(!ReadProcessMemory(GetCurrentProcess(),published,&copy,sizeof(copy),&copied) || copied!=sizeof(copy))return -1;
    const int held=heldHand(copy,in,triggers,grips);
    if(gripBinding && held>=0)*gripBinding=copy.hands[held].input==gx_hand_context::HAND_GRIP_RELEASE;
    return held;
}
}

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

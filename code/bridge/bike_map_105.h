#pragma once
#include <windows.h>
#include <cstddef>
#include <cstring>
#include "hands.h"

namespace gx_bike {
// In SourceBaseline 1.0.5 the HUD snapshot tests LocateHands.valid_mask
// to decide whether to capture fresh minimap pixels. Use the adjacent raw
// tracker mask for this one consumer. The arm writer keeps its original bit.
class MapHandMask105
{
    unsigned char* changed_=nullptr;
    static bool change(unsigned char* byte,unsigned char value) {
        DWORD protection=0,unused=0;
        if (!VirtualProtect(byte,1,PAGE_EXECUTE_READWRITE,&protection)) return false;
        *byte=value;
        FlushInstructionCache(GetCurrentProcess(),byte,1);
        VirtualProtect(byte,1,protection,&unused);
        return true;
    }
public:
    bool enable() {
        static_assert(offsetof(GxHandTargets,reserved)==offsetof(GxHandTargets,valid_mask)+4);
        auto* image=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
        if (!image) return false;
        auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
        if (dos->e_magic!=IMAGE_DOS_SIGNATURE) return false;
        auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(image+dos->e_lfanew);
        if (nt->Signature!=IMAGE_NT_SIGNATURE || nt->FileHeader.TimeDateStamp!=0x6afd6b18 ||
            nt->OptionalHeader.SizeOfImage!=0x4290000) return false;
        // Verify the original HUD instruction and its branch to the tracking-loss path.
        const unsigned char original[]={0x84,0x1d,0x9b,0x82,0x98,0x02,0x74,0x13};
        auto* test=image+0x13a857;
        if (std::memcmp(test,original,sizeof(original)) || !change(test+2,0x9f)) return false;
        changed_=test+2;
        return true;
    }
    ~MapHandMask105() {
        if (changed_ && *changed_==0x9f) change(changed_,0x9b);
    }
};
}

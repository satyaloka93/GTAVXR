#pragma once
#include <windows.h>
#include <cstring>

namespace menyoo_vr {
// GTAVXR 1.0.5 calls the cloud layer transition from the Trainer's script
// tick. With no active view the runtime's lookup can yield 1, which passes
// the original null check and faults when reading camera height at +0x108.
// Treat that slot like a missing view. Keep the normal altitude test for
// active views and leave the weather data and the view stack untouched.
inline bool installCloudViewGuard105() {
    auto* base = reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    if (!base) return false;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.TimeDateStamp != 0x6afd6b18 ||
        nt->OptionalHeader.SizeOfImage != 0x4290000) return false;
    static const unsigned char lookup[] = {
        0x48,0x63,0x05,0x69,0xb0,0x8e,0x01, 0x48,0x8d,0x0d,0x5e,0xb0,0x8e,0x01,
        0x48,0x8b,0x0c,0xc1
    };
    static const unsigned char height[] = {
        0x32, 0xf3,0x0f,0x5c,0x0d,0x31,0xb1,0xde,0x00,
        0xf3,0x0f,0x10,0x81,0x08,0x01,0x00,0x00
    };
    auto* start = base + 0x11d8e9c;
    auto* check = start + sizeof(lookup);
    // Same branch target and length. A real view with low dword zero
    // conservatively skips this one height test as well.
    static const unsigned char original[] = {0x48,0x85,0xc9,0x74}; // test rcx,rcx / jz
    static const unsigned char guarded[]  = {0x83,0xf9,0x01,0x76}; // cmp ecx,1 / jbe
    if (std::memcmp(start,lookup,sizeof(lookup)) ||
        std::memcmp(check+sizeof(original),height,sizeof(height))) return false;
    if (!std::memcmp(check,guarded,sizeof(guarded))) return true;
    if (std::memcmp(check,original,sizeof(original))) return false;
    DWORD prior = 0, ignored = 0;
    if (!VirtualProtect(check,sizeof(guarded),PAGE_EXECUTE_READWRITE,&prior)) return false;
    std::memcpy(check,guarded,sizeof(guarded));
    const BOOL flushed = FlushInstructionCache(GetCurrentProcess(),check,sizeof(guarded));
    return VirtualProtect(check,sizeof(guarded),prior,&ignored) && flushed;
}
}

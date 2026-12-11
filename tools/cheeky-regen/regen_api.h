#pragma once
#include <d3d12.h>
#include <cstdint>

namespace cheeky_regen {
inline constexpr uint32_t foveatedSide = 192;
inline constexpr uint32_t fullEyeSide = 320;
struct Stats {
    uint32_t inputSide;
    uint32_t completed;
    float gpuMs;
};
using Create = void* (__cdecl*)(ID3D12Device*, ID3D12CommandQueue*, const wchar_t*);
using Process = int (__cdecl*)(void*, ID3D12Resource*, uint32_t, float, float, Stats*);
using Ready = bool (__cdecl*)(void*);
using Destroy = void (__cdecl*)(void*);
using LastError = const char* (__cdecl*)();
}

#ifdef REGEN_EXPORTS
extern "C" __declspec(dllexport) void* CheekyRegenCreate1(ID3D12Device*, ID3D12CommandQueue*, const wchar_t*);
extern "C" __declspec(dllexport) int CheekyRegenProcess1(void*, ID3D12Resource*, uint32_t, float, float, cheeky_regen::Stats*);
extern "C" __declspec(dllexport) bool CheekyRegenReady1(void*);
extern "C" __declspec(dllexport) void CheekyRegenDestroy1(void*);
extern "C" __declspec(dllexport) const char* CheekyRegenLastError1();
#else
extern "C" __declspec(dllimport) void* CheekyRegenCreate1(ID3D12Device*, ID3D12CommandQueue*, const wchar_t*);
extern "C" __declspec(dllimport) int CheekyRegenProcess1(void*, ID3D12Resource*, uint32_t, float, float, cheeky_regen::Stats*);
extern "C" __declspec(dllimport) bool CheekyRegenReady1(void*);
extern "C" __declspec(dllimport) void CheekyRegenDestroy1(void*);
extern "C" __declspec(dllimport) const char* CheekyRegenLastError1();
#endif

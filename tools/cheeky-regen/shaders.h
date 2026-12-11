#pragma once

inline constexpr char regenShader[] = R"(
Texture2D<float4> Scene : register(t0);
SamplerState LinearClamp : register(s0);
RWByteAddressBuffer Input : register(u0);
RWByteAddressBuffer Output : register(u1);
RWTexture2D<float4> Eye : register(u2);

cbuffer Region : register(b0) {
    float2 Origin;
    float2 Extent;
    uint2 EyeSize;
    uint Side;
    uint Foveated;
};

float3 inputPixel(uint pixel) {
    const float2 uv = (float2(pixel % Side, pixel / Side) + 0.5) / Side;
    return 2.0 * saturate(Scene.SampleLevel(LinearClamp, Origin + uv * Extent, 0).rgb) - 1.0;
}

[numthreads(128, 1, 1)]
void Pack(uint3 id : SV_DispatchThreadID) {
    const uint plane = Side * Side;
    const uint pixel = id.x * 2;
    if (pixel >= plane) return;
    const float3 a = inputPixel(pixel);
    const float3 b = inputPixel(pixel + 1);
    [unroll] for (uint c = 0; c < 3; ++c)
        Input.Store(2 * (c * plane + pixel), f32tof16(a[c]) | (f32tof16(b[c]) << 16));
}

float3 residual(int2 xy) {
    const uint plane = Side * Side;
    const int2 clamped = clamp(xy, 0, int(Side) - 1);
    const uint pixel = uint(clamped.y) * Side + uint(clamped.x);
    const uint shift = (pixel & 1) * 16;
    float3 change = 0;
    [unroll] for (uint c = 0; c < 3; ++c) {
        const uint address = 2 * (c * plane + (pixel & ~1));
        change[c] = 0.5 * (f16tof32((Output.Load(address) >> shift) & 65535) -
                           f16tof32((Input.Load(address) >> shift) & 65535));
    }
    return change;
}

[numthreads(8, 8, 1)]
void Composite(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= EyeSize)) return;
    const float2 uv = ((float2(id.xy) + 0.5) / EyeSize - Origin) / Extent;
    const float radius = length(2.0 * (uv - 0.5));
    const float mask = Foveated ? 1.0 - smoothstep(0.28, 0.50, radius) : 1.0;
    if (mask <= 0.0) return;
    const float2 pos = uv * Side - 0.5;
    const int2 xy = int2(floor(pos));
    const float2 f = frac(pos);
    const float3 top = lerp(residual(xy), residual(xy + int2(1, 0)), f.x);
    const float3 bottom = lerp(residual(xy + int2(0, 1)), residual(xy + int2(1, 1)), f.x);
    const float4 base = Eye[id.xy];
    const float3 edit = lerp(top, bottom, f.y);
    if (any(isnan(edit)) || any(isinf(edit))) return;
    Eye[id.xy] = float4(max(base.rgb + 0.42 * mask * edit, 0.0), base.a);
}
)";

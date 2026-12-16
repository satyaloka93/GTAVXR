// A world-space rectangle. Perspective interpolation in the right camera
// carries homogeneous left-camera coordinates across the same physical plane.
cbuffer Plane : register(b0) {
    float4 leftClip[4];
    float4 rightClip[4];
    float4 depthAB; // eye depth = B / (depth + A), reverse Z
    float4 crop;    // left image UV -> cropped texture UV
    float4 depthUV; // render jitter in normalized coordinates for each eye
    float4 options; // depth available, edge margin, unused, unused
};
struct Varying {
    float4 position : SV_Position;
    float4 l : TEXCOORD0;
    float4 r : TEXCOORD1;
};
Varying BoardVS(uint i : SV_VertexID) {
    Varying o;
    o.position = o.r = rightClip[i];
    o.l = leftClip[i];
    return o;
}
Texture2D<float4> source : register(t0);
Texture2D<float> dl : register(t1);
Texture2D<float> dr : register(t2);
SamplerState bilinear : register(s0);
SamplerState nearest : register(s1);
float4 BoardPS(Varying v) : SV_Target {
    if (v.l.w <= 0 || v.r.w <= 0) discard;
    float2 l = 0.5 + float2(.5,-.5) * v.l.xy / v.l.w;
    float2 r = 0.5 + float2(.5,-.5) * v.r.xy / v.r.w;
    float2 uv = l * crop.xy + crop.zw;
    if (any(l < options.y) || any(l > 1-options.y) || any(uv < 0) || any(uv > 1)) discard;
    if (options.x > 0) {
        float a = dl.SampleLevel(nearest,l+depthUV.xy,0);
        float b = dr.SampleLevel(nearest,r+depthUV.zw,0);
        float2 delta = depthAB.yw / max(float2(a,b) + depthAB.xz, 1e-7) - float2(v.l.w,v.r.w);
        // A nearer object in either view must never be painted onto or through.
        // Allow for a small separation between the movie and the physical backing.
        if (any(delta < -.035) || any(delta > .18)) discard;
    }
    return float4(source.SampleLevel(bilinear,uv,0).rgb,1);
}

 
// Compiled offline with the Windows SDK fxc (tools/buildneural/build_chain_shaders.ps1); the bridge embeds only the bytes.
// Matrices use the default column_major packing, which reads the bridge's column-major float[16] (v' = M * v) unchanged.

cbuffer Capture : register(b0)
{
    float4x4 RelFromClip;      // camera-relative guides of this eye (eye_chain.h GxEyeGuides), without jitter
    float4x4 PrevClipFromRel;  // the previous pair of the same eye at the same origin
    float2 Size;               // render pixels
    float2 Jitter;             // measured image shift of this pair's jitter, render pixels, +x right, +y down
    uint Reset;                // 1 = no history: zero motion
    float NearZeroMetres;      // > 0: pixels nearer than this are treated as attached to the camera (see NearMode)
    uint NearMode;             // 0: zero motion; 1: reproject them at infinity (camera rotation only) - a windscreen,
                               //    which writes depth, then carries the motion of the world seen through it
    uint CapturePad;
};
Texture2D<float4> EyeColor : register(t0);
Texture2D<float> EyeDepth : register(t1);
RWTexture2D<float4> ColorOut : register(u0);
RWTexture2D<float> DepthOut : register(u1);
RWTexture2D<float2> MotionOut : register(u2);

// Colour BGRA8 -> RGBA16F (display-encoded, alpha 1), reverse-Z depth -> R32F, camera motion RG16F in render pixels:
 
[numthreads(8, 8, 1)] void CsCapture(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= (uint)Size.x || id.y >= (uint)Size.y)
        return;
    ColorOut[id.xy] = float4(EyeColor[id.xy].rgb, 1);
    const float d = EyeDepth[id.xy];
    DepthOut[id.xy] = d;
    float2 motion = 0;
    if (!Reset)
    {
        const float2 u = float2(id.xy) + 0.5 - Jitter;
        const float2 ndc = float2(u.x / Size.x * 2 - 1, 1 - u.y / Size.y * 2);
        float4 rel = mul(RelFromClip, float4(ndc, d, 1));   // homogeneous: the far plane / sky stays a direction
        const bool attached = NearZeroMetres > 0 && abs(rel.w) > 1e-20 && dot(rel.xyz / rel.w, rel.xyz / rel.w) < NearZeroMetres * NearZeroMetres;
        if (attached && NearMode == 1)
            rel = mul(RelFromClip, float4(ndc, 0, 1));      // reverse-Z far plane: a direction, rotation-only reprojection
        const float4 prev = mul(PrevClipFromRel, rel);
        if ((!attached || NearMode == 1) && abs(prev.w) > 1e-20)
        {
            const float2 p = prev.xy / prev.w;
            motion = float2((p.x + 1) * 0.5 * Size.x, (1 - p.y) * 0.5 * Size.y) - u;
        }
    }
    MotionOut[id.xy] = motion;
}

cbuffer Blit : register(b0)
{
    float4 SrcRect;    // x, y, width, height in source pixels
    float2 SrcSize;    // source texture size
    float2 DstOrigin;  // viewport top-left in the target (SV_Position includes it)
    float2 DstSize;    // viewport size
    uint Flags;        // bit0 bilinear (else exact Load), bit1 linearize (sRGB target view of display-encoded data), bit2 opaque
    float Sharpness;
};
Texture2D<float4> Source : register(t0);
SamplerState Linear : register(s0);

float4 VsFull(uint id : SV_VertexID) : SV_Position
{
    const float2 uv = float2((id << 1) & 2, id & 2);
    return float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
}
float3 ToLinear(float3 c)
{
    return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}
// Five-tap sharpen-only CAS, evaluated in linear light. Fade the kernel to identity at zero.
float3 Neighbor(float2 pixel)
{
    float2 q = clamp(pixel, SrcRect.xy + 0.5, SrcRect.xy + SrcRect.zw - 0.5);
    return ToLinear(saturate(Source.SampleLevel(Linear, q / SrcSize, 0).rgb));
}
float4 ReadBlit(float4 p)
{
    const float2 local = p.xy - DstOrigin;
    float4 c;
    if (Flags & 1)
        c = Source.SampleLevel(Linear, (SrcRect.xy + local / DstSize * SrcRect.zw) / SrcSize, 0);
    else
        c = Source.Load(int3(int2(local) + int2(SrcRect.xy), 0));
    return c;
}
float4 PsBlit(float4 p : SV_Position) : SV_Target
{
    float4 c = ReadBlit(p);
    if (Flags & 2)
        c.rgb = ToLinear(saturate(c.rgb));
    if (Flags & 4)
        c.a = 1;
    return c;
}
float4 PsCas(float4 p : SV_Position) : SV_Target
{
    const float2 local = p.xy - DstOrigin;
    float4 c = ReadBlit(p);
    float3 n, s, w, e;
    if (Flags & 1)
    {
        float2 pixel = SrcRect.xy + local / DstSize * SrcRect.zw;
        n = Neighbor(pixel + float2(0,-1)); s = Neighbor(pixel + float2(0,1));
        w = Neighbor(pixel + float2(-1,0)); e = Neighbor(pixel + float2(1,0));
    }
    else
    {
        // A reconstructed eye maps one texel to one output pixel. Respect cropped source rectangles.
        int2 first = int2(SrcRect.xy), last = first + int2(SrcRect.zw) - 1;
        int2 at = first + int2(local);
        n = ToLinear(saturate(Source.Load(int3(at.x, max(first.y, at.y-1), 0)).rgb));
        s = ToLinear(saturate(Source.Load(int3(at.x, min(last.y, at.y+1), 0)).rgb));
        w = ToLinear(saturate(Source.Load(int3(max(first.x, at.x-1), at.y, 0)).rgb));
        e = ToLinear(saturate(Source.Load(int3(min(last.x, at.x+1), at.y, 0)).rgb));
    }
    float3 center = ToLinear(saturate(c.rgb));
    float3 lo = min(center, min(min(n,s),min(w,e)));
    float3 hi = max(center, max(max(n,s),max(w,e)));
    // Ramp smoothly from bypass, then use the full adaptive kernel through the upper half.
    float3 weight = -saturate(2*Sharpness) * sqrt(saturate(min(lo, 1-hi) / max(hi, 1e-5))) / lerp(8,5,Sharpness);
    float3 rgb = saturate((center + weight * (n+s+w+e)) / (1+4*weight));
    c.rgb = (Flags & 2) ? rgb : (rgb <= 0.0031308 ? rgb*12.92 : 1.055*pow(rgb,1.0/2.4)-0.055);
    if (Flags & 4)
        c.a = 1;
    return c;
}

// Wide samples between adjacent texels. Limit luma gain near noise and high-contrast edges.
float lum(float3 x) {return dot(x,float3(.2126,.7152,.0722));}
float tap(float2 pixel) {
    float2 q=clamp(pixel,SrcRect.xy+.5,SrcRect.xy+SrcRect.zw-.5);
    return lum(saturate(Source.SampleLevel(Linear,q/SrcSize,0).rgb));
}
float4 PsWide(float4 p:SV_Position):SV_Target{
    float4 c=ReadBlit(p);
    float2 pt=SrcRect.xy+(p.xy-DstOrigin)*SrcRect.zw/DstSize;
    float n=tap(pt+float2(0,-1.5)),s=tap(pt+float2(0,1.5)),e=tap(pt+float2(1.5,0)),w=tap(pt+float2(-1.5,0));
    float3 color=saturate(c.rgb);
    float y=lum(color);
    float lo=min(y,min(min(n,s),min(e,w)));
    float hi=max(y,max(max(n,s),max(e,w)));
    float contrast=hi-lo;
    float smoothMask=smoothstep(1.0/255.0,7.0/255.0,contrast);
    float detail=y-.25*(n+s+e+w);
    float gain=Sharpness*2.25;
    float limit=Sharpness*min(24.0/255.0,0.72*contrast);
    float boost=clamp(gain*detail*smoothMask,-limit,limit);
    float room=0.32*limit;
    boost=clamp(boost,lo-y-room,hi-y+room);
    c.rgb=saturate(color+boost);
    if (Flags&2) c.rgb=ToLinear(c.rgb);
    if (Flags&4) c.a=1;
    return c;
}

// Combine two scales locally so detail survives resampling in the headset.
// Bound against the inner taps so an edge in the outer ring can't light up a flat area.
float4 PsWidePlus(float4 p : SV_Position) : SV_Target
{
    float4 c = ReadBlit(p);
    float2 pt = SrcRect.xy + (p.xy - DstOrigin) * SrcRect.zw / DstSize;
    float n = tap(pt + float2(0,-1.5)), s = tap(pt + float2(0,1.5));
    float w = tap(pt + float2(-1.5,0)), e = tap(pt + float2(1.5,0));
    float outer = .25 * (tap(pt + float2(0,-3.5)) + tap(pt + float2(0,3.5))
                       + tap(pt + float2(-3.5,0)) + tap(pt + float2(3.5,0)));
    float3 color = saturate(c.rgb);
    float y = lum(color);
    float lo = min(y, min(min(n,s), min(e,w)));
    float hi = max(y, max(max(n,s), max(e,w)));
    float contrast = hi - lo;
    float mask = smoothstep(2.0/255.0, 11.0/255.0, contrast);
    float detail = 1.5 * (y - .25 * (n+s+e+w)) + 2.5 * (y - outer);
    float limit = min(36.0/255.0, .95 * contrast);
    float room = min(6.0/255.0, .27 * limit);
    float boost = clamp(detail * mask, -limit, limit);
    c.rgb = saturate(color + Sharpness * clamp(boost, lo-y-room, hi-y+room));
    if (Flags & 2) c.rgb = ToLinear(c.rgb);
    if (Flags & 4) c.a = 1;
    return c;
}

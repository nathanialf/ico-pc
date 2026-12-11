// tween_warp.hlsl: the stub picture between ticks (port/render/rd_tween_warp.c;
// ICO_RD_TWEEN_WARP=stub, a pricing unit off by default).  Drawn by blit_vs
// over all of SCENE (g_uvRect the whole target, so uv is SCENE's 0..1): each
// pixel reads the depth the tick's first picture left at its own place (t2,
// nearest), takes (uv, depth, 1) through the copy's matrix (rows 0, 1 and 3
// of rd_tween_warp_matrix in g_param, g_scale and g_aux0) to the copy's
// place, and samples the copy's colour there (t1, bilinear, clamped).  A
// point with no place in front of the copy's camera (w <= 0) reads the copy
// where the pixel is.
#include "common.hlsli"

struct WarpVSOut {
    float4 pos : SV_Position;
    VK_LOC(0) float2 uv : TEXCOORD0;
};

Texture2D<float4> g_heldColor : ICO_REG(t1, 2);
SamplerState g_heldSampler : ICO_REG(s1, 2);
Texture2D<float> g_heldDepth : ICO_REG(t2, 2);

float4 tween_warp_ps(WarpVSOut i) : SV_Target0
{
    uint w, h;
    g_heldDepth.GetDimensions(w, h);
    int2 p = int2(floor(saturate(i.uv) * float2(w, h)));
    p = min(p, int2(int(w) - 1, int(h) - 1));
    const float d = g_heldDepth.Load(int3(p, 0));
    const float4 q = float4(i.uv, d, 1.0);
    const float sx = dot(g_param, q);
    const float sy = dot(g_scale, q);
    const float sw = dot(asfloat(g_aux0), q);
    const float2 uv = sw > 0.0 ? float2(sx, sy) / sw : i.uv;
    return g_heldColor.SampleLevel(g_heldSampler, uv, 0.0);
}

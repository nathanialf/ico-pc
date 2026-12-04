// aura_lerp.hlsl: the aura's moved paste, FEED128 over SCENE in SCENE's open
// pass by the As blend, by a module of its own (port/render/rd_aura_lerp.c
// says what, why and why exact; docs/port/RENDER_PERF.md, "The aura's moved
// paste by its own entry").
//
// staticBlur.c pasteFeedBackAreaToFB: FEED128 over the whole of SCENE,
// MODULATE with TCC by RGBAQ (64, 64, 64, 128), the GS's bilinear (TEX1
// 0x60), CLAMP on both axes (CLAMP 5), LERP As.  Moved to the shadow break
// (port/render/rd_aura_move.c) the fx plan draws it through fx_frame_ps with
// FXF_AS_FACTOR: (Cs a') >> 7 premultiplied and a' / 128 as the factor, a'
// = min(As, 128), the pipeline adding Cd (1 - a').  fx_frame_ps is the
// frame's general pixel module (every staticBlur form, five loops); on the
// Pixel 4 XL (Adreno 640) that full-target draw priced about 37 ms a picture
// when it read any texture, a 1 x 1 one included, and about 9 ms when it
// read none, where the rc bench's probe draw with one bilinear tap over the
// same target in a pass of its own priced about 1 ms.
//
// fx_aura_lerp_ps computes the same output with the reference's statements
// for the sample point (fx_pixel_gs, fx_sprite_su, fx_sprite_sv: fx_sprite_
// ps's first lines as functions), the four taps of the GS's bilinear at the
// addresses fx_axis gives under CLAMP with no crop (clamp(c, 0, min(lsz,
// asz) - 1): fx_axis's two clamps in one), gs_bilerp, MODULATE with TCC
// (fx_tfx's TFX 0 branch) and fx_sprite_out's FXF_AS_FACTOR return; no
// loop, no branch but the coverage's discard.  The CPU takes a draw only
// where that is the reference's path (rd__aura_lerp_why): the flags exactly
// TEXTURED, TCC, LINEAR, CLAMP_S, CLAMP_T and AS_FACTOR (TFX 0, no blend in
// the shader, no destination read, DATE, FBA, above-1x kernel or other
// form), an RGBA32 source (TEXA leaves it as it is), no alpha test, no Full
// pixel crop on the source, no above-1x steps, the texture's sizes at least
// one texel.
#include "fx_sprite.hlsl"

float4 fx_aura_lerp_ps(float4 pos : SV_Position) : SV_Target0
{
    int2 gp, gb;
    fx_pixel_gs(pos.xy, gp, gb); // fx_sprite_ps's X, Y and coverage cell
    const int x0 = int(g_param.x), y0 = int(g_param.y), x1 = int(g_param.z), y1 = int(g_param.w);
    // the coverage as one test (HLSL 2021's || would branch at each operand)
    if (any(bool4(gb.x < x0, gb.x >= x1, gb.y < y0, gb.y >= y1))) {
        discard;
    }
    // fx_sprite_texel's LINEAR branch: the taps' corner and fractions
    const int uu = fx_sprite_su(gp.x) - 8, vv = fx_sprite_sv(gp.y) - 8;
    // fx_axis under CLAMP with no crop: clamp(clamp(c, 0, lsz - 1), 0, asz -
    // 1) = clamp(c, 0, min(lsz, asz) - 1) (lsz, asz >= 1: the CPU's gate)
    const int nx = min(int(g_aux1.z), int(g_tex.z)) - 1;
    const int ny = min(int(g_aux1.w), int(g_tex.w)) - 1;
    const int xa = clamp(uu >> 4, 0, nx), xb = clamp((uu >> 4) + 1, 0, nx);
    const int ya = clamp(vv >> 4, 0, ny), yb = clamp((vv >> 4) + 1, 0, ny);
    // fx_texel_at's loads (TEXA leaves RGBA32 as it is) and the GS bilinear
    const uint4 t = gs_bilerp(fx_load(g_texture, int2(xa, ya)), fx_load(g_texture, int2(xb, ya)),
                              fx_load(g_texture, int2(xa, yb)), fx_load(g_texture, int2(xb, yb)),
                              uint(uu & 15), uint(vv & 15));
    // fx_tfx: MODULATE with TCC
    const uint3 rgb = min((t.rgb * g_col.rgb) >> 7, uint3(255, 255, 255));
    const uint a = min(min((t.a * g_col.a) >> 7, 255u), 128u);
    // fx_sprite_out's FXF_AS_FACTOR: (Cs a') >> 7 and the factor a' / 128
    return float4(float3((rgb * a) >> 7) * (1.0 / 255.0), float(a) * (1.0 / 128.0));
}

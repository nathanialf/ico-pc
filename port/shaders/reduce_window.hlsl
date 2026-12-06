// reduce_window.hlsl: the reduction drawn straight into the window's image
// (port/render/rd_reduce_window.c; docs/port/RENDER_PERF_4.md "The reduction
// into the window"), behind blit_vs, in the present's own pass in place of
// its box blit of DISPLAY.
//
// Where only the present reads DISPLAY before DISPLAY is written again, the
// reduction's pass on DISPLAY is not drawn (rd_present_scene.c's owed
// DISPLAY) and the present draws, at each pixel of its box, the texel the
// reduction would have stored at the DISPLAY texel the box blit reads there:
// the box blit is one texel a pixel, nearest, so that texel is an integer
// map of the image's pixel (the turn of a pre-rotated swapchain undone, the
// box's place and the source crop, the mirror), and the reduction's texel is
// SCENE's at a whole offset from it, clamped to SCENE as its CLAMP holds it
// (blit_scene_ps's Load form, which draws an owed DISPLAY on demand).  The
// map is one integer affine of the pixel: SCENE texel q = (dot(p, g_param.xy),
// dot(p, g_param.zw)) + g_scale.xy for the pixel p = floor(SV_Position.xy),
// every coefficient a whole number (rd__rwin_map).  The texel's arithmetic is
// the reduction's float form (reduce_float.hlsli, the same statements as
// reduce_float_fades_ps: the fades fold's steps, then MODULATE with TCC by
// the flat tint g_col; no step and the tint 0x80 the identity).  The fades
// fold's words: g_aux0 the steps, g_aux1.x the count and rounding, g_aux1.y
// the alphas, g_aux1.z the bars' rows, tested on the SCENE row before the clamp
// as reduce_float_fades_ps tests its q.y.
// Single output, no blend: the box blit's own output (its texture function
// the identity), RGBA as DISPLAY would have held it.
#include "blit.hlsl"
#include "reduce_float.hlsli"

float4 reduce_window_ps(BlitVSOut i) : SV_Target0
{
    uint w, h;
    g_texture.GetDimensions(w, h);
    const float2 p = floor(i.pos.xy);
    const float2 m = float2(dot(p, g_param.xy), dot(p, g_param.zw)) + g_scale.xy;
    const int2 q = clamp(int2(m), int2(0, 0), int2(int(max(w, 1u)) - 1, int(max(h, 1u)) - 1));
    float4 t = rf_bytes(g_texture.Load(int3(q, 0)));
    t = rf_fold(t, m.y, g_aux0, g_aux1.x, g_aux1.y, g_aux1.z);
    const float4 c = rf_modulate(t, float4(g_col));
    return c * (1.0 / 255.0);
}

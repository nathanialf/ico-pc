// fx_sprite.hlsl: one GS sprite in the GS integer arithmetic: staticBlur.c's
// passes, RD_POST_MOTION_BLUR .. RD_POST_EYE_BLUR
// (port/render/rd_blur.c says what is modelled).
//
//   fx_rect_vs   fullscreen triangle at the sprite's depth (no vertex input;
//                the scissor and fx_sprite_ps's coverage test bound it)
//   fx_sprite_ps the sprite: coverage, UV, texel (nearest or the GS bilinear
//                with TEXA before filtering), TFX, alpha test, DATE, blend;
//                no hardware blending, the result written as k / 255
//   fx_sprite_u_ps (ICO_UINT_SRC=1) the same reading t1 and t2 through
//                their RGBA8_UINT views (RHI_ASPECT_UINT): the texel k
//                itself, where fx_sprite_ps converts k / 255 back with
//                floor(x * 255 + 0.5), which gives k for every k; so the
//                two write the same bytes (rd_replay.c doBlurSpriteDraw
//                picks it when both textures have the view)
//   fx_frame_ps  (ICO_FX_FRAME=1) fx_sprite_ps with the frame-size forms
//                port/render/rd_fx_plan.c draws the open pass's sprites
//                with, each an identity of fx_sprite_ps's bytes:
//                FXF_ALPHA_ONLY  the texel's alpha alone, RGB 0: set only
//                                for MODULATE with RGBAQ's RGB 0 and no
//                                blend, where (t * 0) >> 7 is 0 and the
//                                blend leaves Cs (the glow's mask)
//                FXF_OUT_PREMUL  the ALPHA register's (A - B) C >> 7 with
//                                Cd's term 0, its magnitude at most 255,
//                                for a pipeline that adds Cd (ONE, ONE) or
//                                takes it from Cd (reverse subtract): set
//                                only for the four forms A, B in {Cs, 0},
//                                C in {As, FIX}, D Cd, COLCLAMP 1, no PABE
//                                (the paste's Cs + Cd); and for the motion
//                                blur's LERP FIX (B Cd read as 0: (Cs FIX)
//                                >> 7) under a pipeline adding Cd (1 - FIX
//                                / 128) (port/render/rd_mblur_pass.c)
//                FXF_GLOW_MASK   the glow's reduction WORK2 -> WORK0 with
//                                SCENE as t1: each WORK2 texel it loads
//                                computed as the mask's sprite stored it
//                                over the fill (fx_glow_texel; port/render/
//                                rd_glow_fold.c), so WORK2 is neither drawn
//                                nor read
//   fx_local_ps  (ICO_FX_DST_LOCAL=1) fx_sprite_ps reading the destination
//                inside the open pass by local read: t1 the bound target
//                as an input attachment (SubpassLoad: the fragment's own
//                texel as the pass holds it after the by-region barrier
//                rd_fx_plan.c records before the draw, the value the
//                snapshot's Load returns: fx_rect_vs draws one triangle,
//                so no other fragment of the sprite wrote it), t2 the
//                texture (rd's layoutLocal); never a self-sampling sprite.
//                Its DXIL reads t1 as a texture (never used: D3D12 has no
//                local read)
//   fx_aura_rows_ps, fx_aura_sum_ps  the aura's SCENE -> FEED128 read
//                above 1x in two passes, the same bytes as fx_sprite_ps
//                (port/render/rd_aura_box.c; the comment above them): the
//                box's rows into ROWBOX (RGBA16_UINT), then FEED128's draw
//                summing them (the ICO_UINT_SRC build, t1 ROWBOX)
//
// Bindings: t1 the texture (UNORM8, read with Load; its UINT view in
// fx_sprite_u_ps), t2 the destination as it was before the sprite (a copy
// of the bound target; with FXF_DST only; in fx_sprite_u_ps t1 again when
// unused), s1 unused; fx_local_ps as above.
// DrawCB:
//   g_col    RGBAQ 0..255
//   g_mode   x FXF_* flags, y TEXA mode | TEXFMT << 8,
//            z ATST | ATE << 8 | AFAIL << 16, w AREF
//   g_blend  x ALPHA register, y FIX, z COLCLAMP, w the sprite's GS Z
//   g_uvRect u0 v0 u1 v1, 12.4 texels (integers held as floats)
//   g_tex    xy the TEX0 size (2^TW, 2^TH), zw the size of t1
//   g_param  x0 y0 x1 y1, 12.4 window coordinates (integers held as floats)
//   g_scale  xy t1 texels per GS texel (a scaled target's scale; 1
//            for images and in Original), z t1's Full pixel crop: its
//            left-out texels over its width (common.hlsli), else 0,
//            w with FXF_ABOVE1X the steps (t1 texels per bound texel, in
//            1/32) step32x * 4096 + step32y (rd_replay.c doBlurSpriteDraw),
//            else 0
//   g_aux0   with FXF_FOLD (fx_sprite_ps, fx_sprite_u_ps; LINEAR at scale 1)
//            the fades fold's steps (fx_fold4), g_blend.xyz its other
//            words; else unused
//   g_aux1   x, y the UV divides' 1 / (x1 - x0), 1 / (y1 - y0), floats
//            correctly rounded on the CPU (asfloat; gs_div_trunc_rcp), z, w
//            fx_texel's REPEAT and CLAMP size: max(1, round(g_tex.xy *
//            g_scale.xy)) as integers (rd_replay.c blurAux1)
// FrameCB: g_origin.xy the XYOFFSET of the bound target (GS pixels, + 0.5 y
// with the half-line offset), g_z.x the GS Z scale of its depth, g_z.yz the
// bound target's texels per GS pixel (1 in Original). The target is as wide
// as the native frame in GS pixels, so the scale is the resolution's alone,
// the same both ways (y == z) but under the Window resolution, whose box
// keeps the PS2's 7:6 pixel shape (rd_present.c rd__apply_display); the
// two are read apart for that.
//
// Scaled targets: a texel stands for the GS pixel coordinate its centre falls on, (pos / s - 0.5)
// in 12.4, and the texture coordinates address t1 at its own scale (UV
// times g_scale), so every sum below is the GS's at scale 1 (bit-exact) and
// the same picture at finer sampling elsewhere.
//
// Above 1x (FXF_ABOVE1X: a target source with a scaled target involved, an
// axis stepping over more than 2 t1 texels a texel or, bilinear, under
// half of one): the texel is resampled about the same GS sample point
// (U, V in t1's 12.4) by common.hlsli's kernels, an area box for a
// decimation, the cubic B-spline for a magnification, each tap fetched as
// fx_texel fetches (wrap, clamp, TEXA), then TFX, the tests and the blend
// as below, all in integers.  The flag is never set at scale 1.
#include "common.hlsli"

#define FXF_TEXTURED 1u
#define FXF_TFX_SHIFT 1u
#define FXF_TCC 8u
#define FXF_LINEAR 16u
#define FXF_CLAMP_S 32u
#define FXF_CLAMP_T 64u
#define FXF_ABE 128u
#define FXF_PABE 256u
#define FXF_FBA 512u
#define FXF_DATE 1024u
#define FXF_DATM 2048u
#define FXF_DST 4096u
#define FXF_ABOVE1X 8192u
#define FXF_ALPHA_ONLY 16384u
#define FXF_OUT_PREMUL 32768u
#define FXF_FOLD 65536u
#define FXF_GLOW_MASK 131072u
#define FXF_GLOW_KEPT 262144u
#define FXF_AS_FACTOR 524288u

#define AFAIL_KEEP 0u
#define AFAIL_FB_ONLY 1u
#define AFAIL_ZB_ONLY 2u
#define AFAIL_RGB_ONLY 3u

float4 fx_rect_vs(uint id : SV_VertexID) : SV_Position
{
    float4 pos;
    float2 t;
    fullscreen_triangle(id, pos, t);
    pos.z = gs_z_to_depth(g_blend.w, g_z.x);
    return pos;
}

#ifdef ICO_UINT_SRC
// fx_sprite_u_ps: the integer texel through the RGBA8_UINT view
Texture2D<uint4> g_texture : ICO_REG(t1, 2);
SamplerState g_sampler : ICO_REG(s1, 2);
Texture2D<uint4> g_dest : ICO_REG(t2, 2);

uint4 fx_load(Texture2D<uint4> t, int2 c)
{
    return t.Load(int3(c, 0));
}
#elif defined(ICO_FX_DST_LOCAL)
// fx_local_ps: rd's layoutLocal (t1 the input attachment, t2 the texture)
Texture2D<float4> g_texture : ICO_REG(t2, 2);
#ifdef __spirv__
[[vk::input_attachment_index(0)]] SubpassInput<float4> g_destIn : ICO_REG(t1, 2);
#define FX_DST_LOCAL_READ 1
#else
Texture2D<float4> g_dest : ICO_REG(t1, 2);
#endif

uint4 fx_load(Texture2D<float4> t, int2 c)
{
    return uint4(floor(t.Load(int3(c, 0)) * 255.0 + 0.5));
}
#else
Texture2D<float4> g_texture : ICO_REG(t1, 2);
SamplerState g_sampler : ICO_REG(s1, 2);
Texture2D<float4> g_dest : ICO_REG(t2, 2);

#ifdef ICO_FX_NOLOAD
// fx_frame_noload_ps (ICO_FX_FRAME=1 ICO_FX_NOLOAD=1; the rc bench's row
// alone, port/render/rd_aura_cost.h RD_AC_NOLOAD): fx_frame_ps with no
// texture read, each texel its coordinates masked by g_aux0's words, which
// the row's draw leaves 0: every address computed as fx_frame_ps computes
// it, every texel 0 (priced: the picture changes)
uint4 fx_load(Texture2D<float4> t, int2 c)
{
    return uint4(uint2(c) & g_aux0.xy, uint2(c) & g_aux0.zw);
}
#else
uint4 fx_load(Texture2D<float4> t, int2 c)
{
    return uint4(floor(t.Load(int3(c, 0)) * 255.0 + 0.5));
}
#endif
#endif

#if defined(ICO_FX_NOLOAD) && (!defined(ICO_FX_FRAME) || defined(ICO_FX_PASTE) ||                  \
                               defined(ICO_FX_MASK))
#error "fx_frame_noload_ps is fx_frame_ps's build (ICO_FX_FRAME=1) with no texture read"
#endif

#if defined(ICO_FX_FRAME) && (defined(ICO_UINT_SRC) || defined(ICO_FX_DST_LOCAL))
#error "fx_frame_ps is the UNORM build with its textures in t1, t2"
#endif

// fx_paste_ps (ICO_FX_FRAME=1 ICO_FX_PASTE=1): fx_frame_ps for the glow's
// paste alone (WORK3 into SCENE through the premultiplied add,
// port/render/rd_paste_spec.c), the same functions called in the same order
// with the words the paste can never change held as constants, so the
// branches it never takes and their loads are not in the module:
//   FX_FLAGS        TEXTURED and OUT_PREMUL set; ABOVE1X, ALPHA_ONLY,
//                   GLOW_MASK, FOLD, ABE, PABE, DATE, DATM, DST clear; the
//                   paste's own bits (TFX, TCC, LINEAR, CLAMP_S, CLAMP_T,
//                   FBA) read from g_mode.x as fx_frame_ps reads them
//   FX_TEXA_WORD    TEXFMT RGBA32 (TEXA leaves the texel as it is,
//                   gs_texa_expand)
//   FX_ATEST_WORD   no alpha test
//   fx_src_scale    1 on both axes, fx_src_crop16 0 (a work buffer: t1 at
//                   scale 1, no Full pixel crop)
// The CPU draws through it only a sprite whose DrawCB holds exactly those
// values (rd_paste_spec.c rd__paste_spec_take), so every value it computes
// is fx_frame_ps's; a start-up self-test compares the two draws byte for
// byte on the device (rd__paste_spec_selftest).  The other builds read the
// words as before.
#if defined(ICO_FX_PASTE) && !defined(ICO_FX_FRAME)
#error "fx_paste_ps is fx_frame_ps's build (ICO_FX_FRAME=1) for the glow's paste"
#endif
// fx_reduce_ps (ICO_FX_REDUCE=1): fx_sprite_ps for the reduction alone
// (list 12's textured sprite, SCENE into DISPLAY, at scale 1: the Original
// preset at 1x; port/render/rd_reduce_spec.c), the same functions called in
// the same order with the words the reduction can never change held as
// constants, so the above-1x kernel's loops, the destination read, DATE,
// the blend and the alpha test are not in the module:
//   FX_FLAGS        TEXTURED set; ABOVE1X, ABE, PABE, DATE, DATM, DST clear;
//                   the reduction's own bits (TFX, TCC, LINEAR, CLAMP_S,
//                   CLAMP_T, FBA, FOLD: the fades fold's steps on the
//                   bilinear's taps) read from g_mode.x as fx_sprite_ps
//                   reads them
//   FX_TEXA_WORD    TEXFMT RGBA32 (SCENE's colour: TEXA leaves it as it is)
//   FX_ATEST_WORD   no alpha test
//   fx_src_scale    1 on both axes, fx_src_crop16 0 (SCENE at scale 1, no
//                   Full pixel crop)
// The CPU draws through it only a reduction whose DrawCB holds exactly those
// values (rd_reduce_spec.c rd__reduce_spec_why); a start-up self-test
// compares the two draws byte for byte on the device
// (rd__reduce_spec_selftest).  The other builds read the words as before.
#if defined(ICO_FX_REDUCE) && (defined(ICO_FX_FRAME) || defined(ICO_UINT_SRC) ||                \
                               defined(ICO_FX_DST_LOCAL))
#error "fx_reduce_ps is fx_sprite_ps's default build (UNORM, no frame-size forms)"
#endif
// fx_mblur_ps (ICO_FX_MBLUR=1): fx_sprite_ps for the motion blur alone
// (staticBlur.c MotionBlur: DISPLAY's LERP FIX into SCENE, drawn from the
// target's snapshot where the pass cannot read its own colour;
// port/render/rd_mblur_spec.c), the same functions called in the same order
// with the words the motion blur can never change held as constants, so
// the above-1x kernel's loops, the fades fold, DATE and the alpha test are
// not in the module:
//   FX_FLAGS        TEXTURED, ABE and DST set; ABOVE1X, DATE, DATM, FOLD
//                   clear; the sprite's own bits (TFX, TCC, LINEAR, CLAMP_S,
//                   CLAMP_T, PABE, FBA) read from g_mode.x as fx_sprite_ps
//                   reads them
//   FX_TEXA_WORD    read from g_mode.y (DISPLAY is read as PSMCT24: TEXA
//                   gives its alpha)
//   FX_ATEST_WORD   no alpha test
//   fx_src_scale, fx_src_crop16, the blend's register, FIX and COLCLAMP
//                   read as fx_sprite_ps reads them (DISPLAY at the scene's
//                   scale above 1x, twice its rows at full height)
// The CPU draws through it only a motion blur whose DrawCB holds exactly
// those values (rd_mblur_spec.c rd__mblur_spec_why); a start-up self-test
// compares the two draws byte for byte on the device
// (rd__mblur_spec_selftest).  The other builds read the words as before.
// fx_local_mblur_ps (ICO_FX_MBLUR=1 ICO_FX_DST_LOCAL=1): fx_mblur_ps's
// constants on fx_local_ps (the destination by SubpassLoad of the input
// attachment, rd's layoutLocal: t1 the attachment, t2 the texture), for the
// motion blur drawn in the open pass where the device has the local read
// (port/render/rd_mblur_local.c, behind its start-up self-test against
// fx_local_ps): the same functions in the same order, the words the motion
// blur never changes held as constants.  No GLSL (an input attachment).
#if defined(ICO_FX_MBLUR) && (defined(ICO_FX_FRAME) || defined(ICO_UINT_SRC) ||                 \
                              defined(ICO_FX_REDUCE))
#error "fx_mblur_ps is fx_sprite_ps's default build (UNORM, no frame-size forms)"
#endif
// fx_const_ps (ICO_FX_CONST=1): fx_sprite_ps for the constant fold alone
// (port/render/rd_fx_plan.c fxConstantDraw, fxAuraSplit, fxAuraSplitSnap:
// an untextured sprite drawn without its blend and destination read, the
// colour mask A alone: the aura's paste over the rows proven alpha 0,
// cleanUpFB's two sprites; port/render/rd_const_spec.c), the same functions
// called in the same order with the words such a sprite can never change
// held as constants, so the texture's path, the destination read, DATE, the
// blend and the alpha test are not in the module:
//   FX_FLAGS        TEXTURED, ABE, DST and DATE clear (every other flag is
//                   read only inside those paths); FBA read from g_mode.x as
//                   fx_sprite_ps reads it
//   FX_TEXA_WORD    unread (no texel)
//   FX_ATEST_WORD   no alpha test (the CPU also takes ATE with ATST ALWAYS,
//                   whose gs_alpha_pass is true for every alpha)
// What is left: the coverage test against the rect, then RGBAQ with FBA's
// bit, as k / 255.  The CPU draws through it only a sprite whose DrawCB
// holds exactly those values (rd_const_spec.c rd__const_spec_why); a
// start-up self-test compares the two draws byte for byte on the device
// (rd__const_spec_selftest).  The other builds read the words as before.
#if defined(ICO_FX_CONST) && (defined(ICO_FX_FRAME) || defined(ICO_UINT_SRC) ||                 \
                              defined(ICO_FX_DST_LOCAL) || defined(ICO_FX_REDUCE))
#error "fx_const_ps is fx_sprite_ps's default build (UNORM, no frame-size forms)"
#endif
// fx_mask_ps (ICO_FX_FRAME=1 ICO_FX_MASK=1): fx_frame_ps for the glow's
// mask alone (makeMaskPatternToWork2: SCENE's alpha into WORK2, MODULATE
// with RGBAQ's RGB 0 and no blend, drawn by port/render/rd_fx_plan.c's alpha
// alone, FXF_ALPHA_ONLY, at SCENE's own scale: WORK2 has SCENE's size, scale
// and crop; port/render/rd_mask_spec.c), the same functions called in the
// same order with the words the mask can never change held as constants, so
// the kernels' paths (fx_sprite_texel, the above-1x box and B-spline, the
// glow fold's fx_glow_texel), the texture function, the destination read,
// DATE and the blend are not in the module:
//   FX_FLAGS        TEXTURED and ALPHA_ONLY set; ABOVE1X, ABE, DATE, DATM,
//                   DST, OUT_PREMUL, FOLD, GLOW_MASK, GLOW_KEPT, AS_FACTOR
//                   clear; the sprite's own bits (TFX, TCC, LINEAR,
//                   CLAMP_S, CLAMP_T, PABE, FBA) read from g_mode.x as
//                   fx_frame_ps reads them
//   FX_TEXA_WORD, FX_ATEST_WORD, fx_src_scale, fx_src_crop16  read as
//                   fx_frame_ps reads them
// What is left: the coverage test against the rect, U and V, the alpha of
// fx_alpha_only, fx_sprite_out's alpha test and FBA.  The CPU draws through
// it only a sprite whose DrawCB holds exactly those flags
// (rd_mask_spec.c rd__mask_spec_why); a start-up self-test compares the two
// draws byte for byte on the device (rd__mask_spec_selftest).  The other
// builds read the words as before.
#if defined(ICO_FX_MASK) && (!defined(ICO_FX_FRAME) || defined(ICO_FX_PASTE))
#error "fx_mask_ps is fx_frame_ps's build (ICO_FX_FRAME=1) for the glow's mask, not the paste's"
#endif
// fx_plain_ps (ICO_FX_PLAIN=1): fx_sprite_ps for a sprite that neither
// blends nor reads its destination (the glow's WORK2 into WORK0 above 1x
// by the area box, the eye blur's first sprite, the aura's FEED128 copy;
// port/render/rd_fx_plain.c), the same functions called in the same order
// with the words such a sprite can never change held as constants, so the
// destination read, the GS blend's arithmetic, DATE and the fades fold are
// not in the module:
//   FX_FLAGS        ABE, DST, DATE, DATM, FOLD clear; TEXTURED, TFX, TCC,
//                   LINEAR, CLAMP_S, CLAMP_T, PABE, FBA and ABOVE1X read from
//                   g_mode.x as fx_sprite_ps reads them
//   FX_TEXA_WORD, FX_ATEST_WORD, fx_src_scale, fx_src_crop16  read as
//                   fx_sprite_ps reads them
// The CPU draws through it only a sprite whose DrawCB holds exactly those
// values (rd_fx_plain.c rd__fx_plain_why); a start-up self-test compares the
// two draws byte for byte on the device (rd__fx_plain_selftest).
#if defined(ICO_FX_PLAIN) && (defined(ICO_FX_FRAME) || defined(ICO_UINT_SRC) ||                 \
                              defined(ICO_FX_DST_LOCAL) || defined(ICO_FX_REDUCE) ||             \
                              defined(ICO_FX_MBLUR) || defined(ICO_FX_CONST))
#error "fx_plain_ps is fx_sprite_ps's default build (UNORM, no frame-size forms)"
#endif
// fx_blend_ps (ICO_FX_BLEND=1): fx_sprite_ps for a sprite that blends over
// its destination read from the snapshot (the aura's paste drawn whole
// into SCENE where its source is not proven alpha 0, the aura's AURA_WORK
// into WORK0, the glow's and the eye blur's blended WORK sprites;
// port/render/rd_fx_blend.c), the same functions called in the same order
// with the words such a sprite can never change held as constants, so the
// unblended paths, DATE and the fades fold are not in the module:
//   FX_FLAGS        ABE and DST set; DATE, DATM, FOLD clear; TEXTURED, TFX,
//                   TCC, LINEAR, CLAMP_S, CLAMP_T, PABE, FBA and ABOVE1X
//                   read from g_mode.x as fx_sprite_ps reads them
//   FX_TEXA_WORD, FX_ATEST_WORD, fx_src_scale, fx_src_crop16, the blend's
//                   register, FIX and COLCLAMP  read as fx_sprite_ps reads
//                   them
// The CPU draws through it only a sprite whose DrawCB holds exactly those
// values (rd_fx_blend.c rd__fx_blend_why); a start-up self-test compares the
// two draws byte for byte on the device (rd__fx_blend_selftest).
#if defined(ICO_FX_BLEND) && (defined(ICO_FX_FRAME) || defined(ICO_UINT_SRC) ||                 \
                              defined(ICO_FX_DST_LOCAL) || defined(ICO_FX_REDUCE) ||             \
                              defined(ICO_FX_MBLUR) || defined(ICO_FX_CONST) ||                  \
                              defined(ICO_FX_PLAIN))
#error "fx_blend_ps is fx_sprite_ps's default build (UNORM, no frame-size forms)"
#endif
// fx_box9x13_ps (ICO_FX_BOX=1): fx_plain_ps for a sprite drawn by the area
// box above 1x on both axes from an RGBA32 source whose window of 9 x 13
// taps lies where the addressing is the identity (the glow's WORK2 into
// WORK0 at the Pixel 4 XL's 3.75 x 3.214: steps 240 x 360 in 32nds;
// port/render/rd_fx_box.c draws it over the fragments whose taps all lie
// inside the source and its TEX0 size, the rest by fx_plain_ps): the same
// functions in the same order, its texel the box over box_fixed.hlsli's
// window (every Load at an immediate offset from one base texel, the rows
// written out), TEXTURED and ABOVE1X held set, TEXA held RGBA32 (left
// out), the other words as fx_plain_ps reads them.  One form a module: no
// run-time arm of another form.  A start-up self-test compares it with
// fx_plain_ps byte for byte on the device (rd__fx_box_selftest).
#if defined(ICO_FX_BOX) && (defined(ICO_FX_FRAME) || defined(ICO_UINT_SRC) ||                   \
                            defined(ICO_FX_DST_LOCAL) || defined(ICO_FX_REDUCE) ||               \
                            defined(ICO_FX_MBLUR) || defined(ICO_FX_CONST) ||                    \
                            defined(ICO_FX_PLAIN) || defined(ICO_FX_BLEND))
#error "fx_box9x13_ps is fx_sprite_ps's default build (UNORM, no frame-size forms)"
#endif
#ifdef ICO_FX_PASTE
#define FX_PASTE_FIXED (FXF_TEXTURED | FXF_OUT_PREMUL)
#define FX_PASTE_FREE                                                                              \
    ((3u << FXF_TFX_SHIFT) | FXF_TCC | FXF_LINEAR | FXF_CLAMP_S | FXF_CLAMP_T | FXF_FBA)
#define FX_FLAGS ((g_mode.x & FX_PASTE_FREE) | FX_PASTE_FIXED)
#define FX_TEXA_WORD (TEXFMT_RGBA32 << 8)
#define FX_ATEST_WORD 0u
#elif defined(ICO_FX_MASK)
#define FX_MASK_FIXED (FXF_TEXTURED | FXF_ALPHA_ONLY)
#define FX_MASK_FREE                                                                               \
    ((3u << FXF_TFX_SHIFT) | FXF_TCC | FXF_LINEAR | FXF_CLAMP_S | FXF_CLAMP_T | FXF_PABE |         \
     FXF_FBA)
#define FX_FLAGS ((g_mode.x & FX_MASK_FREE) | FX_MASK_FIXED)
#define FX_TEXA_WORD g_mode.y
#define FX_ATEST_WORD g_mode.z
#elif defined(ICO_FX_REDUCE)
#define FX_REDUCE_FREE                                                                             \
    ((3u << FXF_TFX_SHIFT) | FXF_TCC | FXF_LINEAR | FXF_CLAMP_S | FXF_CLAMP_T | FXF_FBA |        \
     FXF_FOLD)
#define FX_FLAGS ((g_mode.x & FX_REDUCE_FREE) | FXF_TEXTURED)
#define FX_TEXA_WORD (TEXFMT_RGBA32 << 8)
#define FX_ATEST_WORD 0u
#elif defined(ICO_FX_MBLUR)
#define FX_MBLUR_FIXED (FXF_TEXTURED | FXF_ABE | FXF_DST)
#define FX_MBLUR_FREE                                                                              \
    ((3u << FXF_TFX_SHIFT) | FXF_TCC | FXF_LINEAR | FXF_CLAMP_S | FXF_CLAMP_T | FXF_PABE |         \
     FXF_FBA)
#define FX_FLAGS ((g_mode.x & FX_MBLUR_FREE) | FX_MBLUR_FIXED)
#define FX_TEXA_WORD g_mode.y
#define FX_ATEST_WORD 0u
#elif defined(ICO_FX_BOX)
#define FX_BOX_FREE                                                                                \
    ((3u << FXF_TFX_SHIFT) | FXF_TCC | FXF_LINEAR | FXF_CLAMP_S | FXF_CLAMP_T | FXF_PABE | FXF_FBA)
#define FX_FLAGS ((g_mode.x & FX_BOX_FREE) | FXF_TEXTURED | FXF_ABOVE1X)
#define FX_TEXA_WORD (TEXFMT_RGBA32 << 8)
#define FX_ATEST_WORD g_mode.z
#elif defined(ICO_FX_PLAIN)
#define FX_PLAIN_FREE                                                                              \
    (FXF_TEXTURED | (3u << FXF_TFX_SHIFT) | FXF_TCC | FXF_LINEAR | FXF_CLAMP_S | FXF_CLAMP_T |     \
     FXF_PABE | FXF_FBA | FXF_ABOVE1X)
#define FX_FLAGS (g_mode.x & FX_PLAIN_FREE)
#define FX_TEXA_WORD g_mode.y
#define FX_ATEST_WORD g_mode.z
#elif defined(ICO_FX_BLEND)
#define FX_BLEND_FIXED (FXF_ABE | FXF_DST)
#define FX_BLEND_FREE                                                                              \
    (FXF_TEXTURED | (3u << FXF_TFX_SHIFT) | FXF_TCC | FXF_LINEAR | FXF_CLAMP_S | FXF_CLAMP_T |     \
     FXF_PABE | FXF_FBA | FXF_ABOVE1X)
#define FX_FLAGS ((g_mode.x & FX_BLEND_FREE) | FX_BLEND_FIXED)
#define FX_TEXA_WORD g_mode.y
#define FX_ATEST_WORD g_mode.z
#elif defined(ICO_FX_CONST)
#define FX_FLAGS (g_mode.x & FXF_FBA)
#define FX_TEXA_WORD (TEXFMT_RGBA32 << 8)
#define FX_ATEST_WORD 0u
#else
#define FX_FLAGS g_mode.x
#define FX_TEXA_WORD g_mode.y
#define FX_ATEST_WORD g_mode.z
#endif

// The destination at the fragment's texel px, 0..255: the snapshot's, or
// the open pass's own by local read (fx_local_ps)
uint4 fx_dest(int2 px)
{
#ifdef FX_DST_LOCAL_READ
    return uint4(floor(g_destIn.SubpassLoad() * 255.0 + 0.5));
#else
    return fx_load(g_dest, px);
#endif
}

// t1 texels per GS texel, 1 when unset.
float2 fx_src_scale()
{
#if defined(ICO_FX_PASTE) || defined(ICO_FX_REDUCE)
    return float2(1.0, 1.0); // a work buffer, SCENE at 1x (the CPU's condition)
#else
    return float2(g_scale.x > 0.0 ? g_scale.x : 1.0, g_scale.y > 0.0 ? g_scale.y : 1.0);
#endif
}

// t1's Full pixel crop in 1/16 texels: the texels of the GS frame left out
// at its left (g_scale.z times its width), 0 on every other texture
int fx_src_crop16()
{
#if defined(ICO_FX_PASTE) || defined(ICO_FX_REDUCE)
    return 0; // no crop on a work buffer or SCENE at 1x (the CPU's condition)
#else
    return g_scale.z != 0.0 ? int(round(g_scale.z * g_tex.z * 16.0)) : 0;
#endif
}

// fx_texel's addressing on one axis, which the other axis does not change:
// CLAMP (clampAxis) or REPEAT on the TEX0 size lsz (max(1, round(g_tex.xy
// * fx_src_scale())), per draw: g_aux1.zw), then clamped to the asz texels
// of the texture that backs it.  k: a Full pixel crop's whole texels (the
// x axis; 0 on y): c is in the crop's texels, the wrap and the clamp in the
// frame's (the crop's texels added back).  REPEAT: lsz is 2^TW x 2^TH at
// scale 1 and at an integer scale that is a power of two (gs_wrap_repeat's
// mask), any size otherwise.
int fx_axis(int c, bool clampAxis, int lsz, int asz, int k)
{
    c += k;
    c = clampAxis ? clamp(c, 0, lsz - 1) : gs_wrap_repeat(c, lsz);
    return clamp(c - k, 0, asz - 1);
}

int fx_axis_x(int c, uint flags)
{
    return fx_axis(c, (flags & FXF_CLAMP_S) != 0u, int(g_aux1.z), int(g_tex.z),
                   fx_src_crop16() >> 4);
}

int fx_axis_y(int c, uint flags)
{
    return fx_axis(c, (flags & FXF_CLAMP_T) != 0u, int(g_aux1.w), int(g_tex.w), 0);
}

// The texel at addressed coordinates (fx_axis_x, fx_axis_y), after TEXA
uint4 fx_texel_at(int x, int y)
{
    return gs_texa_expand(fx_load(g_texture, int2(x, y)), FX_TEXA_WORD & 0xFFu, FX_TEXA_WORD >> 8);
}

#if !defined(ICO_FX_FRAME) && !defined(ICO_FX_DST_LOCAL)
// FXF_FOLD (the reduction at scale 1, LINEAR, port/render/rd_fades_fold.c;
// never in fx_frame_ps or fx_local_ps): the fades fold's steps applied to
// the bilinear's four taps a, b (row y0) and c, d (row y1) before the
// filter, as the sprites drawn into SCENE would have left them (gs_fold:
// the steps in g_aux0, the count and bar steps in g_blend.x, the alphas in
// g_blend.y, the bars' rows in g_blend.z; the reduction does not blend), so
// every tap the filter weighs is the texel the two passes read.  TEXA
// leaves SCENE's RGBA32 texels as they are.  No loop: in play one step runs
// (rd__fades_fold_thin leaves out those that change nothing), and the four
// texels' part of a step is a multiply-add and a shift a channel
// (gs_fold_mad), with a factor of 0 on a row it does not cover.
void fx_fold_step(uint s, uint i, uint al, bool bar0, bool bar1, inout uint4 a, inout uint4 b,
                  inout uint4 c, inout uint4 d)
{
    const bool band = ((g_blend.x >> (4u + i)) & 1u) != 0u;
    const bool on0 = !band || bar0, on1 = !band || bar1;
    const int r = (g_blend.x & 8u) != 0u ? 64 : 0;
    const int k = int(s >> 24), k0 = on0 ? k : 0, k1 = on1 ? k : 0;
    const int3 cs = int3(int(s & 255u), int((s >> 8) & 255u), int((s >> 16) & 255u));
    const int3 add0 = cs * k0 + r, add1 = cs * k1 + r;
    const int keep0 = 128 - k0, keep1 = 128 - k1;
    a = uint4(gs_fold_mad(a.r, keep0, add0.r), gs_fold_mad(a.g, keep0, add0.g),
              gs_fold_mad(a.b, keep0, add0.b), on0 ? al : a.a);
    b = uint4(gs_fold_mad(b.r, keep0, add0.r), gs_fold_mad(b.g, keep0, add0.g),
              gs_fold_mad(b.b, keep0, add0.b), on0 ? al : b.a);
    c = uint4(gs_fold_mad(c.r, keep1, add1.r), gs_fold_mad(c.g, keep1, add1.g),
              gs_fold_mad(c.b, keep1, add1.b), on1 ? al : c.a);
    d = uint4(gs_fold_mad(d.r, keep1, add1.r), gs_fold_mad(d.g, keep1, add1.g),
              gs_fold_mad(d.b, keep1, add1.b), on1 ? al : d.a);
}

void fx_fold4(inout uint4 a, inout uint4 b, inout uint4 c, inout uint4 d, int y0, int y1)
{
    const uint n = g_blend.x & 7u, alphas = g_blend.y, bars = g_blend.z;
    const int top = int(bars & 0xFFFFu), bottom = int(bars >> 16);
    const bool bar0 = y0 < top || y0 >= bottom, bar1 = y1 < top || y1 >= bottom;
    [branch] if (n > 0u) {
        fx_fold_step(g_aux0.x, 0u, alphas & 255u, bar0, bar1, a, b, c, d);
    }
    [branch] if (n > 1u) {
        fx_fold_step(g_aux0.y, 1u, (alphas >> 8) & 255u, bar0, bar1, a, b, c, d);
        [branch] if (n > 2u) {
            fx_fold_step(g_aux0.z, 2u, (alphas >> 16) & 255u, bar0, bar1, a, b, c, d);
            [branch] if (n > 3u) {
                fx_fold_step(g_aux0.w, 3u, alphas >> 24, bar0, bar1, a, b, c, d);
            }
        }
    }
}
#endif

// One texel at integer texel coordinates: addressed (fx_axis_x,
// fx_axis_y), then TEXA.
uint4 fx_texel(int2 c, uint flags)
{
    return fx_texel_at(fx_axis_x(c.x, flags), fx_axis_y(c.y, flags));
}

#ifdef ICO_FX_MB_FORMS
#if !defined(ICO_FX_MBLUR) || defined(ICO_FX_DST_LOCAL)
#error "fx_mblur_forms_ps is fx_mblur_ps's build (ICO_FX_MBLUR=1, no local read)"
#endif
#define FX_MB_FORMS 1
#endif
#ifdef FX_MB_FORMS
// fx_mblur_forms_ps (ICO_FX_MBLUR=1 ICO_FX_MB_FORMS=1): fx_mblur_ps with the
// motion blur's forms (port/render/rd_mblur_forms.c, rd_mblur_forms.h
// RD_MBF_*; docs/port/RENDER_PERF_2.md, "The motion blur's forms"), chosen by
// DrawCB g_aux0.x, which fx_mblur_ps reads for nothing else (FXF_FOLD is held
// clear); fx_mblur_ps itself is built without them.  With g_aux0.x 0 every
// statement is fx_mblur_ps's.
//   MB_FORM_DIRECT  the GS bilinear's four taps addressed directly where
//                   both columns and both rows are inside the texture and
//                   inside the TEX0 size (fx_mb_inside): fx_axis is then the
//                   identity (no wrap's modulo, no clamp), the same texels
//   MB_FORM_TWO     with DIRECT, each of the two rows by one hardware
//                   bilinear tap at the row's centre, the GS's across step
//                   taken from it (fx_mb_row), the down step in integers:
//                   the same integers where the filter returns the row's
//                   lerp to better than 1/32 of a level (its start-up
//                   self-test holds it byte for byte)
//   MB_FORM_ONE     with DIRECT, the four taps by one hardware bilinear tap
//                   (fx_mb_one): within a level of the GS's truncating
//                   bilerp (rd_mblur_forms.h says why), priced by the rc
//                   bench
//   MB_FORM_NO_DST  the rc bench's priced row: the snapshot not loaded (Cd 0)
//   MB_FORM_NO_TEX  the rc bench's priced row: DISPLAY not read (RGBAQ as Cs)
#define MB_FORM_DIRECT 1u
#define MB_FORM_TWO 2u
#define MB_FORM_ONE 4u
#define MB_FORM_NO_DST 8u
#define MB_FORM_NO_TEX 16u
// One form alone (ICO_FX_MB_FORM, rd_mblur_forms.c's own entries:
// fx_mblur_direct_ps 1, fx_mblur_two_ps 3, fx_mblur_one_ps 5): the word a
// constant, so the other forms' arms and the rc bench's NO_DST and NO_TEX
// fold away and the module holds that form alone; without it
// (fx_mblur_forms_ps, the bench's rows) the word is DrawCB g_aux0.x.
#ifdef ICO_FX_MB_FORM
#define FX_MB_WORD ((uint)(ICO_FX_MB_FORM))
#else
#define FX_MB_WORD g_aux0.x
#endif

// columns (or rows) c and c + 1 inside the TEX0 size lsz and the texture's
// asz, with a Full pixel crop's k whole texels (fx_axis's operands): there
// fx_axis(c) is c and fx_axis(c + 1) is c + 1 under CLAMP and REPEAT alike
bool fx_mb_inside(int c, int lsz, int asz, int k)
{
    return c >= 0 && c + k >= 0 && c + 1 + k < lsz && c + 1 < asz;
}

// the filter's value at the normalised p, 0..255 a channel, floored after
// adding b levels
uint4 fx_mb_tap(float2 p, float b)
{
    const float4 m = g_texture.SampleLevel(g_sampler, p, 0.0);
    return uint4(max(floor(saturate(m) * 255.0 + b), float4(0.0, 0.0, 0.0, 0.0)));
}

// row y's GS across step a + (((b - a) fu) >> 4) from one hardware tap at
// x + 0.5 + fu / 16: the exact lerp is a + (b - a) fu / 16, whose fraction
// is a whole number of sixteenths, so the floor after 1/32 of a level is
// the GS's (an arithmetic shift floors) wherever the filter is within 1/32
uint4 fx_mb_row(int x, int y, uint fu)
{
    const float2 p = (float2(float(x), float(y)) + 0.5 + float2(float(fu) * 0.0625, 0.0)) /
                     float2(g_tex.z, g_tex.w);
    return fx_mb_tap(p, 1.0 / 32.0);
}

// the GS's bilinear at (x + fu / 16, y + fv / 16) by one hardware tap: the
// GS truncates each step, so its value is in (r - 2, r] of the exact r; the
// floor of r - 0.375 is within a level of it (the across and down steps'
// floors alone where one fraction is 0: the floor after 1/32 of a level)
uint4 fx_mb_one(int x, int y, uint fu, uint fv)
{
    const float2 p = (float2(float(x), float(y)) + 0.5 +
                      float2(float(fu), float(fv)) * 0.0625) /
                     float2(g_tex.z, g_tex.w);
    return fx_mb_tap(p, fu == 0u || fv == 0u ? 1.0 / 32.0 : -0.375);
}
#endif

#ifdef ICO_FX_FRAME
// fx_texel_at's alpha alone: TEXA reads RGB only for a 24- or 16-bit source
// (gs_texa_expand returns an RGBA32 texel as it is)
uint fx_texel_alpha(int x, int y)
{
    const float4 t = g_texture.Load(int3(x, y, 0));
    const uint fmt = g_mode.y >> 8;
    [branch] if (fmt == TEXFMT_RGBA32) {
        return uint(floor(t.a * 255.0 + 0.5));
    }
    const uint4 u = uint4(floor(t * 255.0 + 0.5));
    return gs_texa_alpha(u.r, u.g, u.b, u.a, g_mode.y & 0xFFu, fmt);
}

// gs_bilerp's step on one channel: a + (((b - a) f) >> 4)
int fx_lerp16(int a, int b, uint f)
{
    return a + (((b - a) * int(f)) >> 4);
}

// FXF_OUT_PREMUL: per colour channel |((A - B) C) >> 7| of the ALPHA register
// reg with Cd's term 0 (A, B in {Cs, 0}: the CPU's condition), at most 255:
// the add's (A Cs, B 0) is >= 0, the subtract's (A 0, B Cs) <= 0, an
// arithmetic shift as the GS's, so the pipeline's Cd + it (ONE, ONE) or
// Cd - it (reverse subtract), clamped to 0..255 by the UNORM target, is
// the GS's clamped ((A - B) C >> 7) + Cd
uint3 fx_premul(uint4 cs, uint reg, uint fix)
{
    const int c = gs_blend_factor((reg >> 4) & 3u, int(cs.a), 0, int(fix));
    const int3 s = int3(cs.rgb);
    int3 v;
    v.r = ((gs_blend_term(reg & 3u, s.r, 0) - gs_blend_term((reg >> 2) & 3u, s.r, 0)) * c) >> 7;
    v.g = ((gs_blend_term(reg & 3u, s.g, 0) - gs_blend_term((reg >> 2) & 3u, s.g, 0)) * c) >> 7;
    v.b = ((gs_blend_term(reg & 3u, s.b, 0) - gs_blend_term((reg >> 2) & 3u, s.b, 0)) * c) >> 7;
    return uint3(min(abs(v), int3(255, 255, 255)));
}
#endif

// One row of the above-1x kernel (FXF_ABOVE1X): R' = (16 R + Dx / 2) / Dx,
// R the sum over the axis ax's taps i (fx_axis_x of ax.first + i) of the
// texel at that column of the addressed row y (fx_texel_at: TEXA) times its
// weight, in the order i = 0, 1, ...; Dx = dx, the weights' sum.  At most
// 4080 a channel (R <= 255 Dx).  The operations of fx_sprite_texel's inner
// loop and its row's rounding for row j, there fx_texel(int2(ax.first + i,
// ay.first + j)) = fx_texel_at(fx_axis_x(ax.first + i), fx_axis_y(ay.first
// + j)), here y = that fx_axis_y: fx_aura_rows_ps's texel (the aura's
// two-pass form, port/render/rd_aura_box.c)
uint4 fx_kernel_row(GsAxis ax, uint dx, int y, uint flags)
{
    uint4 row = uint4(0u, 0u, 0u, 0u);
    const int nx = min(ax.count, GS_RS_TAPS_MAX);
    [loop] for (int i = 0; i < nx; i++) {
        row += fx_texel_at(fx_axis_x(ax.first + i, flags), y) * gs_resample_weight(ax, i);
    }
    return (row * 16u + dx / 2u) / dx;
}

// The sprite's texel at (su, sv), t1's 12.4 texels: above 1x the step's
// kernel (FXF_ABOVE1X, g_scale.w), else the GS's bilinear (FXF_LINEAR) or
// nearest texel, each tap addressed by fx_texel's rules and TEXA'd before
// filtering.  The kernel is separable with a rounding between its axes:
// per row j the row's R' (fx_kernel_row's), then t = (sum(wy R') + 8 Dy) /
// (16 Dy) over j = 0, 1, ... (sum(wy R') <= 24576 x 4080: within 32 bits)
#ifdef ICO_FX_BOX
// the texel GS_BOX_LOAD reads at offset (DX, DY) from the window's base
#define GS_BOX_LOAD(DX, DY) uint4(floor(g_texture.Load(int3(base, 0), int2(DX, DY)) * 255.0 + 0.5))
#include "box_fixed.hlsli"
// fx_sprite_texel's ABOVE1X branch with both axes the box (the CPU's gate:
// both steps above GS_RS_BOX_MIN32, the counts within the window) over the
// 9 x 13 window: the same integers (box_fixed.hlsli)
uint4 fx_sprite_texel(int su, int sv, uint flags)
{
    const uint steps = uint(g_scale.w);
    const GsAxis ax = gs_resample_axis(su, int(steps >> 12), false);
    const GsAxis ay = gs_resample_axis(sv, int(steps & 4095u), false);
    const uint divx = gs_resample_div(ax), divy = gs_resample_div(ay);
    const int lox = gs_rs_box_lo(ax.c16, ax.step32), hix = lox + min(ax.step32, GS_RS_BOX_MAX32);
    const int loy = gs_rs_box_lo(ay.c16, ay.step32), hiy = loy + min(ay.step32, GS_RS_BOX_MAX32);
    const int firstY = ay.first;
    uint wx[GS_BOX_9X13_NX];
    [unroll] for (int k = 0; k < GS_BOX_9X13_NX; k++) {
        wx[k] = uint(gs_box_w(lox, hix, ax.first + k));
    }
    const int2 base = int2(ax.first + GS_BOX_9X13_BX, firstY + GS_BOX_9X13_BY);
    uint4 sum = uint4(0u, 0u, 0u, 0u);
    GS_BOX_WINDOW_9X13
    return (sum + 8u * divy) / (16u * divy);
}
#else
uint4 fx_sprite_texel(int su, int sv, uint flags)
{
    uint4 t;
    if ((flags & FXF_ABOVE1X) != 0u) {
        const uint steps = uint(g_scale.w);
        const bool lin = (flags & FXF_LINEAR) != 0u;
        const GsAxis ax = gs_resample_axis(su, int(steps >> 12), lin);
        const GsAxis ay = gs_resample_axis(sv, int(steps & 4095u), lin);
        const uint dx = gs_resample_div(ax), dy = gs_resample_div(ay);
        uint4 sum = uint4(0u, 0u, 0u, 0u);
        const int nx = min(ax.count, GS_RS_TAPS_MAX), ny = min(ay.count, GS_RS_TAPS_MAX);
        [loop] for (int j = 0; j < ny; j++) {
            uint4 row = uint4(0u, 0u, 0u, 0u);
            [loop] for (int i = 0; i < nx; i++) {
                row += fx_texel(int2(ax.first + i, ay.first + j), flags) *
                       gs_resample_weight(ax, i);
            }
            sum += ((row * 16u + dx / 2u) / dx) * gs_resample_weight(ay, j);
        }
        t = (sum + 8u * dy) / (16u * dy);
    } else if ((flags & FXF_LINEAR) != 0u) {
        // the four taps' addressing per axis: each column and row once
        const int uu = su - 8, vv = sv - 8;
#ifdef FX_MB_FORMS
        const uint form = FX_MB_WORD;
        [branch] if ((form & MB_FORM_DIRECT) != 0u &&
                     fx_mb_inside(uu >> 4, int(g_aux1.z), int(g_tex.z), fx_src_crop16() >> 4) &&
                     fx_mb_inside(vv >> 4, int(g_aux1.w), int(g_tex.w), 0)) {
            // MB_FORM_*: every tap inside, fx_axis the identity
            const int cx = uu >> 4, cy = vv >> 4;
            const uint fu = uint(uu & 15), fv = uint(vv & 15);
            [branch] if ((form & MB_FORM_ONE) != 0u) {
                return gs_texa_expand(fx_mb_one(cx, cy, fu, fv), FX_TEXA_WORD & 0xFFu,
                                      FX_TEXA_WORD >> 8);
            }
            [branch] if ((form & MB_FORM_TWO) != 0u) {
                const int4 top = int4(fx_mb_row(cx, cy, fu));
                int4 bot = top;
                [branch] if (fv != 0u) {
                    bot = int4(fx_mb_row(cx, cy + 1, fu));
                }
                return gs_texa_expand(uint4(top + (((bot - top) * int(fv)) >> 4)),
                                      FX_TEXA_WORD & 0xFFu, FX_TEXA_WORD >> 8);
            }
            return gs_bilerp(fx_texel_at(cx, cy), fx_texel_at(cx + 1, cy),
                             fx_texel_at(cx, cy + 1), fx_texel_at(cx + 1, cy + 1), fu, fv);
        }
#endif
        const int x0 = fx_axis_x(uu >> 4, flags), x1 = fx_axis_x((uu >> 4) + 1, flags);
        const int y0 = fx_axis_y(vv >> 4, flags), y1 = fx_axis_y((vv >> 4) + 1, flags);
        const uint fu = uint(uu & 15), fv = uint(vv & 15);
        uint4 a = fx_texel_at(x0, y0);
        uint4 b = fx_texel_at(x1, y0);
        uint4 c = fx_texel_at(x0, y1);
        uint4 d = fx_texel_at(x1, y1);
#if !defined(ICO_FX_FRAME) && !defined(ICO_FX_DST_LOCAL)
        [branch] if ((flags & FXF_FOLD) != 0u) {
            fx_fold4(a, b, c, d, y0, y1);
        }
#endif
        t = gs_bilerp(a, b, c, d, fu, fv);
    } else {
        t = fx_texel(int2(su >> 4, sv >> 4), flags);
    }
    return t;
}
#endif

// The texture function (TFX, TCC) of texel t with RGBAQ col
uint4 fx_tfx(uint4 t, uint4 col, uint flags)
{
    const uint tfx = (flags >> FXF_TFX_SHIFT) & 3u;
    const bool tcc = (flags & FXF_TCC) != 0u;
    uint4 o;
    if (tfx == 1u) {
        o.rgb = t.rgb;
        o.a = tcc ? t.a : col.a;
    } else {
        o.rgb = min((t.rgb * col.rgb) >> 7, uint3(255, 255, 255));
        if (tfx >= 2u) {
            o.rgb = min(o.rgb + col.aaa, uint3(255, 255, 255));
        }
        if (!tcc) {
            o.a = col.a;
        } else if (tfx == 0u) {
            o.a = min((t.a * col.a) >> 7, 255u);
        } else if (tfx == 2u) {
            o.a = min(t.a + col.a, 255u);
        } else {
            o.a = t.a;
        }
    }
    return o;
}

#ifdef ICO_FX_FRAME
// FXF_ALPHA_ONLY below 1x (the kernels' path takes the whole texel): the
// sprite's alpha where MODULATE's RGB is (t * 0) >> 7 = 0: (t.a a) >> 7
// with TCC, the texel's alpha by the GS's bilinear (FXF_LINEAR, gs_bilerp
// on that channel) or nearest; RGBAQ's a without
uint fx_alpha_only(int su, int sv, uint a, uint flags)
{
    if ((flags & FXF_TCC) == 0u) {
        return a;
    }
    uint ta;
    if ((flags & FXF_LINEAR) != 0u) {
        const int uu = su - 8, vv = sv - 8;
        const int x0 = fx_axis_x(uu >> 4, flags), x1 = fx_axis_x((uu >> 4) + 1, flags);
        const int y0 = fx_axis_y(vv >> 4, flags), y1 = fx_axis_y((vv >> 4) + 1, flags);
        const uint fu = uint(uu & 15), fv = uint(vv & 15);
        const int top = fx_lerp16(int(fx_texel_alpha(x0, y0)), int(fx_texel_alpha(x1, y0)), fu);
        const int bot = fx_lerp16(int(fx_texel_alpha(x0, y1)), int(fx_texel_alpha(x1, y1)), fu);
        ta = uint(fx_lerp16(top, bot, fv));
    } else {
        ta = fx_texel_alpha(fx_axis_x(su >> 4, flags), fx_axis_y(sv >> 4, flags));
    }
    return min((ta * a) >> 7, 255u);
}
#endif

#ifdef ICO_FX_FRAME
// The glow's reduction WORK2 -> WORK0 with its mask folded in
// (FXF_GLOW_MASK; port/render/rd_glow_fold.c, docs/port/RENDER_POST.md):
// drawn with SCENE as t1, every WORK2 texel the reduction's kernel loads
// is computed where it loads it, as makeMaskPatternToWork2's sprite
// (fx_frame_ps, FXF_ALPHA_ONLY) stored it over fillWork2's fill.  Every
// value is the one the two draws compute, by the same operations on the
// same operands: the mask's fragment at the texel (its SV_Position, the
// texel's centre) through fx_sprite_ps's first lines, U and V, the alpha
// of fx_alpha_only, fx_sprite_out's alpha test and FBA, then the
// reduction's own kernel (fx_sprite_texel's: the above-1x box or B-spline,
// the GS bilinear or nearest; integer sums in the same order), TFX and
// tail.  Only the RGBA8 store and load between the draws is left out: the
// mask wrote k / 255, the reduction read floor(x * 255 + 0.5), which is k
// for every k (fx_load).  The taps are loaded in one loop each (one copy
// of the mask in the module).
//
// WORK2 has SCENE's size, scale and crop and the mask SCENE's TEX0 size
// (the CPU's conditions), so fx_src_scale (the mask pass's g_z.yz and the
// mask's g_scale.xy), fx_src_crop16, g_tex.zw and g_aux1.zw are the
// mask's own.  The rest is in DrawCB words the reduction does not read:
//   g_aux0   x the fill, R | G << 8 | B << 16 | A << 24 (FBA's MSB in A;
//            unused with FXF_GLOW_KEPT, where t2 is WORK2 as drawn before
//            the mask: the fill and the sun's fans, whose texels the mask
//            keeps are loaded as the reduction would have loaded them);
//            y the mask's rect x0 | x1 << 16, z y0 | y1 << 16 (12.4);
//            w WORK2's XYOFFSET in sixteenths, x | y << 16 (the mask
//            pass's g_origin times 16: whole numbers)
//   g_blend  x u0 - x0 | (v0 - y0) << 16, signed 16-bit: the mask's UV span
//            is its rect's, d, and gs_div_trunc_rcp(n d, d, 1 / d) is n, so
//            U(X) = u0 + (X - x0); y RGBAQ's A | AREF << 8 | ATST << 16 |
//            ATE << 20 | AFAIL << 24 (KEEP, FB_ONLY or ZB_ONLY); z the
//            mask's flags (TCC, LINEAR, CLAMP_S, CLAMP_T, FBA)
//   g_tex    x the mask pass's g_vpo.z (WORK2's Full pixel crop, else 0);
//            y 0.5, the pixel centre's half, read from the DrawCB so that
//            no compiler folds it with the 0.5 fx_sprite_ps takes off after
//            it: the sums are the mask's own, in its order

// fx_alpha_only's value with its taps in one loop: (t.a a) >> 7 with TCC,
// t.a the GS bilinear (FXF_LINEAR) or nearest texel's alpha
uint fx_glow_alpha(int su, int sv, uint a, uint flags)
{
    if ((flags & FXF_TCC) == 0u) {
        return a;
    }
    const bool lin = (flags & FXF_LINEAR) != 0u;
    const int uu = lin ? su - 8 : su, vv = lin ? sv - 8 : sv;
    const int x0 = fx_axis_x(uu >> 4, flags), x1 = fx_axis_x((uu >> 4) + 1, flags);
    const int y0 = fx_axis_y(vv >> 4, flags), y1 = fx_axis_y((vv >> 4) + 1, flags);
    int t0 = 0, t1 = 0, t2 = 0, t3 = 0;
    const uint n = lin ? 4u : 1u;
    [loop] for (uint k = 0u; k < n; k++) {
        const int v = int(fx_texel_alpha((k & 1u) != 0u ? x1 : x0, (k & 2u) != 0u ? y1 : y0));
        t0 = k == 0u ? v : t0;
        t1 = k == 1u ? v : t1;
        t2 = k == 2u ? v : t2;
        t3 = k == 3u ? v : t3;
    }
    uint ta = uint(t0);
    if (lin) {
        const uint fu = uint(uu & 15), fv = uint(vv & 15);
        const int top = fx_lerp16(t0, t1, fu);
        const int bot = fx_lerp16(t2, t3, fu);
        ta = uint(fx_lerp16(top, bot, fv));
    }
    return min((ta * a) >> 7, 255u);
}

// WORK2's texel c before the mask: the fill's colour, or with
// FXF_GLOW_KEPT WORK2 itself (t2, bound as the destination's slot: the fill
// and the sun's fans drawn as ever, read where the mask keeps the texel)
uint4 fx_glow_kept(int2 c)
{
    [branch] if ((g_mode.x & FXF_GLOW_KEPT) != 0u) {
        return fx_load(g_dest, c);
    }
    const uint fill = g_aux0.x;
    return uint4(fill & 255u, (fill >> 8) & 255u, (fill >> 16) & 255u, fill >> 24);
}

// WORK2's texel c (in its texels) as the mask left it
uint4 fx_glow_mask(int2 c)
{
    // fx_sprite_ps's first lines at the mask's fragment of the texel, in
    // WORK2's FrameCB (ts its scale, the vpo.z its crop's)
    const float2 ts = fx_src_scale();
    const float2 pos = float2(c) + g_tex.yy;
    const float2 fp = pos + float2(g_tex.x, 0.0);
    float2 fb = fp - 0.5, fc = fp;
    [branch] if (ts.x != 1.0 || ts.y != 1.0) {
        fb = fb / ts;
        fc = fc / ts;
    }
    const int2 gb = int2(floor(fb)) * 16;
    const int2 gp = int2(floor((fc - 0.5) * 16.0 + 0.5));
    const int ox = int(g_aux0.w & 0xFFFFu), oy = int(g_aux0.w >> 16);
    const int x0 = int(g_aux0.y & 0xFFFFu), x1 = int(g_aux0.y >> 16);
    const int y0 = int(g_aux0.z & 0xFFFFu), y1 = int(g_aux0.z >> 16);
    if (ox + gb.x < x0 || ox + gb.x >= x1 || oy + gb.y < y0 || oy + gb.y >= y1) {
        return fx_glow_kept(c); // outside the sprite: the texel as it was
    }
    // U(X) = u0 + (X - x0) with X = ox + gp.x; the UV in t1's texels, 12.4
    const int du = asint(g_blend.x << 16) >> 16, dv = asint(g_blend.x) >> 16;
    const float2 ss = fx_src_scale();
    const int su = int(round(float(ox + gp.x + du) * ss.x)) - fx_src_crop16();
    const int sv = int(round(float(oy + gp.y + dv) * ss.y));
    const uint t = g_blend.y, mflags = g_blend.z;
    const uint a = fx_glow_alpha(su, sv, t & 255u, mflags);
    // fx_sprite_out's alpha test: AFAIL KEEP and ZB_ONLY write nothing,
    // FB_ONLY the colour
    if (((t >> 20) & 1u) != 0u && !gs_alpha_pass((t >> 16) & 15u, (t >> 8) & 255u, a)) {
        const uint afail = (t >> 24) & 3u;
        if (afail == AFAIL_KEEP || afail == AFAIL_ZB_ONLY) {
            return fx_glow_kept(c);
        }
    }
    return uint4(0u, 0u, 0u, a | ((mflags & FXF_FBA) != 0u ? 0x80u : 0u));
}

// fx_sprite_texel over WORK2's texels from fx_glow_mask (after TEXA, as
// fx_texel_at): the above-1x kernel (FXF_ABOVE1X), the GS bilinear
// (FXF_LINEAR) or the nearest texel, each tap addressed by fx_texel's
// rules; the kernels' integer arithmetic as fx_sprite_texel's, the taps
// in one loop
uint4 fx_glow_texel(int su, int sv, uint flags)
{
    const bool a1x = (flags & FXF_ABOVE1X) != 0u, lin = (flags & FXF_LINEAR) != 0u;
    const uint steps = uint(g_scale.w);
    const GsAxis ax = gs_resample_axis(su, a1x ? int(steps >> 12) : 32, lin);
    const GsAxis ay = gs_resample_axis(sv, a1x ? int(steps & 4095u) : 32, lin);
    const uint dx = a1x ? gs_resample_div(ax) : 1u, dy = a1x ? gs_resample_div(ay) : 1u;
    const int uu = lin ? su - 8 : su, vv = lin ? sv - 8 : sv;
    const int x0 = fx_axis_x(uu >> 4, flags), x1 = fx_axis_x((uu >> 4) + 1, flags);
    const int y0 = fx_axis_y(vv >> 4, flags), y1 = fx_axis_y((vv >> 4) + 1, flags);
    const int nx = a1x ? min(ax.count, GS_RS_TAPS_MAX) : (lin ? 2 : 1);
    const int ny = a1x ? min(ay.count, GS_RS_TAPS_MAX) : (lin ? 2 : 1);
    uint4 sum = uint4(0u, 0u, 0u, 0u);
    uint4 a = sum, b = sum, c = sum, d = sum;
    [loop] for (int j = 0; j < ny; j++) {
        uint4 row = uint4(0u, 0u, 0u, 0u);
        const int ty = a1x ? fx_axis_y(ay.first + j, flags) : (j != 0 ? y1 : y0);
        [loop] for (int i = 0; i < nx; i++) {
            const int tx = a1x ? fx_axis_x(ax.first + i, flags) : (i != 0 ? x1 : x0);
            const uint4 v =
                gs_texa_expand(fx_glow_mask(int2(tx, ty)), g_mode.y & 0xFFu, g_mode.y >> 8);
            if (a1x) {
                row += v * gs_resample_weight(ax, i);
            } else {
                const int k = j * 2 + i;
                a = k == 0 ? v : a;
                b = k == 1 ? v : b;
                c = k == 2 ? v : c;
                d = k == 3 ? v : d;
            }
        }
        if (a1x) {
            sum += ((row * 16u + dx / 2u) / dx) * gs_resample_weight(ay, j);
        }
    }
    if (a1x) {
        return (sum + 8u * dy) / (16u * dy);
    }
    return lin ? gs_bilerp(a, b, c, d, uint(uu & 15), uint(vv & 15)) : a;
}
#endif

// fx_sprite_ps's first lines as functions, for the aura's two passes
// below (fx_sprite_ps keeps them inline, so its code is as it was): the
// same operations on the same operands.
//
// The GS coordinates of the bound target's texel at pos (SV_Position.xy),
// with the target's XYOFFSET (g_origin): gp the GS window coordinate of
// the texel's centre, 12.4 (px * 16 at scale 1: the UV's X, Y), gb its GS
// pixel's, 16 times a whole pixel (on a scaled target the texel's s x s
// block, for the coverage).  Each axis's values come from that axis's
// coordinate alone: the operations are per component, and the divides by
// the scale ts, skipped only where both axes are at 1, return their
// dividend on an axis at 1 (a divide by exactly 1.0)
void fx_pixel_gs(float2 pos, out int2 gp, out int2 gb)
{
    const float2 ts = float2(g_z.y > 0.0 ? g_z.y : 1.0, g_z.z > 0.0 ? g_z.z : 1.0);
    // the texel in the frame's texels: a Full pixel target's left-out
    // texels added (g_vpo.z, 0 on every other target)
    const float2 fp = pos + float2(g_vpo.z, 0.0);
    // fp / ts: four divides by a per-draw value, skipped at scale 1, where
    // a divide by exactly 1.0 returns its dividend (the reciprocal of 1.0
    // is 1.0 and x * 1.0 is x)
    float2 fb = fp - 0.5, fc = fp;
    [branch] if (ts.x != 1.0 || ts.y != 1.0) {
        fb = fb / ts;
        fc = fc / ts;
    }
    const int2 b = int2(floor(fb)) * 16;
    const int2 c = int2(floor((fc - 0.5) * 16.0 + 0.5));
    const int ox = int(round(g_origin.x * 16.0)), oy = int(round(g_origin.y * 16.0));
    gp = int2(ox + c.x, oy + c.y);
    gb = int2(ox + b.x, oy + b.y);
}

// The GS's U(X) = u0 + (X - x0) (u1 - u0) / (x1 - x0), truncated, without
// the integer divide or a float one (gs_div_trunc_rcp: the operands'
// bounds, the reciprocals the CPU rounded), in t1's own texels, 12.4 (u at
// scale 1; a Full pixel crop's left-out texels taken off): su
int fx_sprite_su(int X)
{
    const int x0 = int(g_param.x), x1 = int(g_param.z);
    const int u0 = int(g_uvRect.x), u1 = int(g_uvRect.z);
    const int u = u0 + gs_div_trunc_rcp((X - x0) * (u1 - u0), x1 - x0, asfloat(g_aux1.x));
    return int(round(float(u) * fx_src_scale().x)) - fx_src_crop16();
}

// fx_sprite_su's V(Y): sv
int fx_sprite_sv(int Y)
{
    const int y0 = int(g_param.y), y1 = int(g_param.w);
    const int v0 = int(g_uvRect.y), v1 = int(g_uvRect.w);
    const int v = v0 + gs_div_trunc_rcp((Y - y0) * (v1 - v0), y1 - y0, asfloat(g_aux1.y));
    return int(round(float(v) * fx_src_scale().y));
}

// fx_sprite_ps after the texture function (its own tail, and the aura's
// sum's), at the fragment's texel px: the
// alpha test, DATE, the blend, FBA, the destination alpha kept, as k / 255
float4 fx_sprite_out(uint4 col, int2 px, uint flags)
{
    // alpha test
    bool keepDestAlpha = false;
    const bool ate = ((FX_ATEST_WORD >> 8) & 1u) != 0u;
    if (ate && !gs_alpha_pass(g_mode.z & 0xFFu, g_mode.w, col.a)) {
        const uint afail = (g_mode.z >> 16) & 3u;
        if (afail == AFAIL_KEEP || afail == AFAIL_ZB_ONLY) {
            discard;
        }
        keepDestAlpha = afail == AFAIL_RGB_ONLY;
    }

    uint4 dst = uint4(0, 0, 0, 0);
#ifdef FX_MB_FORMS
    if ((flags & FXF_DST) != 0u && (FX_MB_WORD & MB_FORM_NO_DST) == 0u) {
#else
    if ((flags & FXF_DST) != 0u) {
#endif
        dst = fx_dest(px);
    }
    if ((flags & FXF_DATE) != 0u) {
        const bool msb = (dst.a & 0x80u) != 0u;
        if (msb != ((flags & FXF_DATM) != 0u)) {
            discard;
        }
    }

    uint4 res = col;
    const bool pabeOff = (flags & FXF_PABE) != 0u && (col.a & 0x80u) == 0u;
#ifdef ICO_FX_FRAME
    if ((flags & FXF_OUT_PREMUL) != 0u) {
        res.rgb = fx_premul(col, g_blend.x, g_blend.y); // the pipeline adds or takes Cd
    } else
#endif
    if ((flags & FXF_ABE) != 0u && !pabeOff) {
        res.rgb = gs_blend_int(col, dst, g_blend.x, g_blend.y, g_blend.z).rgb;
    }
    res.a = col.a | ((flags & FXF_FBA) != 0u ? 0x80u : 0u);
    if (keepDestAlpha) {
        res.a = dst.a;
    }
#ifdef ICO_FX_FRAME
    // FXF_AS_FACTOR (rd_aura_move.c): the aura's paste in SCENE's open pass,
    // the source term premultiplied as the GS floors it, (Cs a') >> 7 with
    // a' = min(As, 128), and c0.a the factor a' / 128: the pipeline adds
    // Cd (1 - c0.a) (ONE / ONE_MINUS_SRC_ALPHA) and stores the alpha through
    // the constant's 128/255 as As / 255 (rd_onepass.h); the CPU sets it
    // with no blend, DST, FBA or alpha test
    if ((flags & FXF_AS_FACTOR) != 0u) {
        const uint a = min(col.a, 128u);
        return float4(float3((col.rgb * a) >> 7) * (1.0 / 255.0), float(a) * (1.0 / 128.0));
    }
#endif
    return float4(res) * (1.0 / 255.0);
}

float4 fx_sprite_ps(float4 pos : SV_Position) : SV_Target0
{
    const uint flags = FX_FLAGS; // g_mode.x (fx_paste_ps: its constant bits, above)
    const int2 px = int2(pos.xy);
    // the pixel's GS window coordinate, 12.4: px * 16 at scale 1.  On a
    // scaled target the texel's GS pixel (its s x s block) for the coverage,
    // and the GS position of its own centre for the UV
    const float2 ts = float2(g_z.y > 0.0 ? g_z.y : 1.0, g_z.z > 0.0 ? g_z.z : 1.0);
    // the texel in the frame's texels: a Full pixel target's left-out
    // texels added (g_vpo.z, 0 on every other target)
    const float2 fp = pos.xy + float2(g_vpo.z, 0.0);
    // fp / ts: four divides by a per-draw value, skipped at scale 1, where
    // a divide by exactly 1.0 returns its dividend (the reciprocal of 1.0
    // is 1.0 and x * 1.0 is x)
    float2 fb = fp - 0.5, fc = fp;
    [branch] if (ts.x != 1.0 || ts.y != 1.0) {
        fb = fb / ts;
        fc = fc / ts;
    }
    const int2 gb = int2(floor(fb)) * 16;
    const int2 gp = int2(floor((fc - 0.5) * 16.0 + 0.5));
    const int ox = int(round(g_origin.x * 16.0)), oy = int(round(g_origin.y * 16.0));
    const int X = ox + gp.x;
    const int Y = oy + gp.y;
    const int x0 = int(g_param.x), y0 = int(g_param.y), x1 = int(g_param.z), y1 = int(g_param.w);
    if (ox + gb.x < x0 || ox + gb.x >= x1 || oy + gb.y < y0 || oy + gb.y >= y1) {
        discard;
    }

    uint4 col = g_col;
    if ((flags & FXF_TEXTURED) != 0u) {
        const int u0 = int(g_uvRect.x), v0 = int(g_uvRect.y);
        const int u1 = int(g_uvRect.z), v1 = int(g_uvRect.w);
        // the GS's U(X) = u0 + (X - x0) (u1 - u0) / (x1 - x0), truncated,
        // without the integer divide or a float one (gs_div_trunc_rcp: the
        // operands' bounds, the reciprocals the CPU rounded)
        const int u = u0 + gs_div_trunc_rcp((X - x0) * (u1 - u0), x1 - x0, asfloat(g_aux1.x));
        const int v = v0 + gs_div_trunc_rcp((Y - y0) * (v1 - v0), y1 - y0, asfloat(g_aux1.y));
        // the UV in t1's own texels, 12.4 (u, v at scale 1)
        const float2 ss = fx_src_scale();
        const int su = int(round(float(u) * ss.x)) - fx_src_crop16();
        const int sv = int(round(float(v) * ss.y));
#ifdef ICO_FX_FRAME
        if ((flags & (FXF_ALPHA_ONLY | FXF_ABOVE1X)) == FXF_ALPHA_ONLY) {
            col = uint4(0u, 0u, 0u, fx_alpha_only(su, sv, col.a, flags));
        } else if ((flags & FXF_GLOW_MASK) != 0u) {
            col = fx_tfx(fx_glow_texel(su, sv, flags), col, flags); // the glow's mask folded
        } else
#endif
#ifdef FX_MB_FORMS
        if ((FX_MB_WORD & MB_FORM_NO_TEX) == 0u) // the rc bench's row: RGBAQ as Cs
#endif
        {
            col = fx_tfx(fx_sprite_texel(su, sv, flags), col, flags);
        }
    }
    return fx_sprite_out(col, px, flags);
}

// The aura's feedback read in two passes (port/render/rd_aura_box.c;
// docs/port/WORK_BUFFERS.md, "The aura's feedback read"): the one sprite
// copyCurrentFBToFeedBackArea draws above 1x, SCENE through the area box
// into FEED128 (FXF_TEXTURED, FXF_ABOVE1X; no destination read, no DATE),
// split along fx_sprite_texel's own seam, the rounding between the axes.
//   fx_aura_rows_ps (the default build) into ROWBOX, RGBA16_UINT, one texel
//     a (FEED128 column c, SCENE row y), y every row of SCENE (0 .. its
//     height - 1, the range of fx_axis_y): fx_kernel_row's R' for the
//     column's own x taps (gs_resample_axis of fx_sprite_su(X), X the GS
//     coordinate of FEED128's texel c: the same DrawCB, and a FrameCB of
//     the same origin.x, scale 1 and no crop as FEED128's, so the same X,
//     su, axis and Dx) on row y.  R' <= 4080: the target holds it.
//     Columns outside the sprite's rect are discarded (never read).
//   fx_aura_sum_ps (the UINT build: t1 ROWBOX, read as integers) FEED128's
//     own draw: the coverage and V as fx_sprite_ps, then for j = 0, 1, ...
//     sum += ROWBOX(c, fx_axis_y(ay.first + j)) wy(j), t = (sum + 8 Dy) /
//     (16 Dy), and fx_tfx and fx_sprite_out as fx_sprite_ps.
// Every R' fx_sprite_texel adds for FEED128's texel (c, r) is the one
// ROWBOX holds at (c, its addressed row), added in the same order with the
// same weights: the same integers, so the same bytes.
#if !defined(ICO_UINT_SRC) && !defined(ICO_FX_DST_LOCAL) && !defined(ICO_FX_FRAME)
uint4 fx_aura_rows_ps(float4 pos : SV_Position) : SV_Target0
{
    const uint flags = g_mode.x;
    int2 gp, gb;
    fx_pixel_gs(pos.xy, gp, gb); // x: FEED128's column; y unused
    const int x0 = int(g_param.x), x1 = int(g_param.z);
    if (gb.x < x0 || gb.x >= x1) {
        discard;
    }
    const uint steps = uint(g_scale.w);
    const GsAxis ax =
        gs_resample_axis(fx_sprite_su(gp.x), int(steps >> 12), (flags & FXF_LINEAR) != 0u);
    return fx_kernel_row(ax, gs_resample_div(ax), int(pos.y), flags);
}
#endif

#ifdef ICO_UINT_SRC
float4 fx_aura_sum_ps(float4 pos : SV_Position) : SV_Target0
{
    const uint flags = g_mode.x;
    const int2 px = int2(pos.xy);
    int2 gp, gb;
    fx_pixel_gs(pos.xy, gp, gb);
    const int x0 = int(g_param.x), y0 = int(g_param.y), x1 = int(g_param.z), y1 = int(g_param.w);
    if (gb.x < x0 || gb.x >= x1 || gb.y < y0 || gb.y >= y1) {
        discard;
    }
    const uint steps = uint(g_scale.w);
    const GsAxis ay =
        gs_resample_axis(fx_sprite_sv(gp.y), int(steps & 4095u), (flags & FXF_LINEAR) != 0u);
    const uint dy = gs_resample_div(ay);
    uint4 sum = uint4(0u, 0u, 0u, 0u);
    const int ny = min(ay.count, GS_RS_TAPS_MAX);
    [loop] for (int j = 0; j < ny; j++) {
        sum += fx_load(g_texture, int2(px.x, fx_axis_y(ay.first + j, flags))) *
               gs_resample_weight(ay, j);
    }
    const uint4 t = (sum + 8u * dy) / (16u * dy);
    return fx_sprite_out(fx_tfx(t, g_col, flags), px, flags);
}
#endif

// fx_blur2_ps: a pair of the blur's passes (staticBlur.c blur(n): pass 1
// WORK0 -> WORK1 with the rect shrunk, pass 2 WORK1 -> WORK0 with the UVs
// shrunk) drawn as one pass into WORK0 (rd_replay_tiler.c rd__replay_blur_fold, the
// profile's blurFold). For a pixel of pass 2 it computes what fx_sprite_ps
// computes, where each of its four WORK1 taps is not loaded but computed:
// pass 1's sprite at that WORK1 texel (its UV from its rect, the four WORK0
// taps, gs_bilerp, the texture function with pass 1's colour, FBA), then
// TEXA as pass 2's fetch applies it. The integers are the two passes', in
// their order: the same bytes. The replay folds a pair only where that
// holds by construction: scale 1 and no crop on both targets (the same
// size, the same origin), both passes textured from the other target,
// LINEAR, CLAMP, no blend, no alpha test, no DATE, no destination read, the
// colour mask whole, no depth, the same flags, TEXA, TEX0 size and origin;
// every WORK1 tap pass 2 weighs (a weight above 0) inside the texels that
// hold pass 1's bytes: those it covers, and on a frame wider than 512 GS
// pixels the columns 0 .. cx0 - 1 left of its rect, which the glow's edge
// strip (rd_blur_border.c glowEdge) draws after it as its column cx0, so
// a tap there is pass 1's pixel at cx0; and the next pair's pass 1 leaving
// its bytes in the same texels or more, so the pair drawn as two passes
// after it leaves WORK1 as the chain did. The two textures may differ in
// size (WORK1 is 256 x 256, WORK0 256 x 128 at 4:3): each fetch clamps on
// its own.
// Bindings: t1 WORK0 as it was before the pair (its snapshot), t2 unused.
// DrawCB: pass 2's fields as fx_sprite_ps reads them (g_param its rect,
// g_uvRect its UVs, g_col its colour, g_aux1 its reciprocals and fx_texel's
// TEX0 size, the same for both, g_tex.zw WORK1's size), g_mode.w (AREF in
// fx_sprite_ps; no alpha test here) pass 1's first drawn WORK1 column cx0,
// and pass 1's:
//   g_aux0   x x0 | y0 << 16, y x1 | y1 << 16 (its rect, 12.4),
//            z u0 | v0 << 16, w u1 | v1 << 16 (its UVs, 12.4)
//   g_scale  xy WORK0's size (its texture, t1: the clamp of its fetch),
//            z R + 256 G, w B + 256 A of its colour (integers held as
//            floats; at scale 1 without a crop fx_sprite_ps reads neither)
#ifndef ICO_UINT_SRC
// fx_texel's addressing at scale 1 without a crop on a texture of asz
// texels (g_scale holds pass 1's here)
int2 fx2_addr(int2 c, uint flags, int2 asz)
{
    const int2 lsz = int2(g_aux1.zw);
    c.x = (flags & FXF_CLAMP_S) != 0u ? clamp(c.x, 0, lsz.x - 1) : gs_wrap_repeat(c.x, lsz.x);
    c.y = (flags & FXF_CLAMP_T) != 0u ? clamp(c.y, 0, lsz.y - 1) : gs_wrap_repeat(c.y, lsz.y);
    return clamp(c, int2(0, 0), asz - 1);
}

// pass 1's fetch of WORK0 (t1, g_scale.xy texels)
uint4 fx2_texel(int2 c, uint flags)
{
    const uint4 t = fx_load(g_texture, fx2_addr(c, flags, int2(g_scale.xy)));
    return gs_texa_expand(t, g_mode.y & 0xFFu, g_mode.y >> 8);
}

// fx_sprite_ps's texture function
uint4 fx2_tfx(uint4 t, uint4 col, uint flags)
{
    const uint tfx = (flags >> FXF_TFX_SHIFT) & 3u;
    const bool tcc = (flags & FXF_TCC) != 0u;
    uint4 o;
    if (tfx == 1u) {
        o.rgb = t.rgb;
        o.a = tcc ? t.a : col.a;
    } else {
        o.rgb = min((t.rgb * col.rgb) >> 7, uint3(255, 255, 255));
        if (tfx >= 2u) {
            o.rgb = min(o.rgb + col.aaa, uint3(255, 255, 255));
        }
        if (!tcc) {
            o.a = col.a;
        } else if (tfx == 0u) {
            o.a = min((t.a * col.a) >> 7, 255u);
        } else if (tfx == 2u) {
            o.a = min(t.a + col.a, 255u);
        } else {
            o.a = t.a;
        }
    }
    return o;
}

// pass 1's pixel at WORK1 texel c (its GS window coordinate o + 16 c at
// scale 1), as WORK1 would hold it: fx_sprite_ps's arithmetic with pass
// 1's rect, UVs and colour (the UV divides exact, gs_div_trunc: the same
// truncated quotients as the reciprocal form), TEXA as pass 2's fetch
// applies it to the stored texel
uint4 fx2_pass1(int2 c, int2 o, uint flags)
{
    const int x0 = int(g_aux0.x & 0xFFFFu), y0 = int(g_aux0.x >> 16);
    const int x1 = int(g_aux0.y & 0xFFFFu), y1 = int(g_aux0.y >> 16);
    const int u0 = int(g_aux0.z & 0xFFFFu), v0 = int(g_aux0.z >> 16);
    const int u1 = int(g_aux0.w & 0xFFFFu), v1 = int(g_aux0.w >> 16);
    const int X = o.x + c.x * 16;
    const int Y = o.y + c.y * 16;
    const int u = u0 + gs_div_trunc((X - x0) * (u1 - u0), x1 - x0);
    const int v = v0 + gs_div_trunc((Y - y0) * (v1 - v0), y1 - y0);
    const int uu = u - 8, vv = v - 8;
    const int2 i0 = int2(uu >> 4, vv >> 4);
    const uint fu = uint(uu & 15), fv = uint(vv & 15);
    const uint4 a = fx2_texel(i0, flags);
    const uint4 b = fx2_texel(i0 + int2(1, 0), flags);
    const uint4 cc = fx2_texel(i0 + int2(0, 1), flags);
    const uint4 d = fx2_texel(i0 + int2(1, 1), flags);
    const uint rg = uint(g_scale.z), ba = uint(g_scale.w);
    const uint4 col = uint4(rg & 255u, rg >> 8, ba & 255u, ba >> 8);
    uint4 res = fx2_tfx(gs_bilerp(a, b, cc, d, fu, fv), col, flags);
    res.a = res.a | ((flags & FXF_FBA) != 0u ? 0x80u : 0u);
    return gs_texa_expand(res, g_mode.y & 0xFFu, g_mode.y >> 8);
}

float4 fx_blur2_ps(float4 pos : SV_Position) : SV_Target0
{
    const uint flags = g_mode.x;
    // pass 2's pixel as fx_sprite_ps has it (scale 1: ts is 1, g_vpo.z 0)
    const float2 ts = float2(g_z.y > 0.0 ? g_z.y : 1.0, g_z.z > 0.0 ? g_z.z : 1.0);
    const float2 fp = pos.xy + float2(g_vpo.z, 0.0);
    float2 fb = fp - 0.5, fc = fp;
    [branch] if (ts.x != 1.0 || ts.y != 1.0) {
        fb = fb / ts;
        fc = fc / ts;
    }
    const int2 gb = int2(floor(fb)) * 16;
    const int2 gp = int2(floor((fc - 0.5) * 16.0 + 0.5));
    const int ox = int(round(g_origin.x * 16.0)), oy = int(round(g_origin.y * 16.0));
    const int X = ox + gp.x;
    const int Y = oy + gp.y;
    const int x0 = int(g_param.x), y0 = int(g_param.y), x1 = int(g_param.z), y1 = int(g_param.w);
    if (ox + gb.x < x0 || ox + gb.x >= x1 || oy + gb.y < y0 || oy + gb.y >= y1) {
        discard;
    }
    const int u0 = int(g_uvRect.x), v0 = int(g_uvRect.y);
    const int u1 = int(g_uvRect.z), v1 = int(g_uvRect.w);
    const int u = u0 + gs_div_trunc_rcp((X - x0) * (u1 - u0), x1 - x0, asfloat(g_aux1.x));
    const int v = v0 + gs_div_trunc_rcp((Y - y0) * (v1 - v0), y1 - y0, asfloat(g_aux1.y));
    // LINEAR (the fold's condition), at scale 1: su = u, sv = v
    const int uu = u - 8, vv = v - 8;
    const int2 i0 = int2(uu >> 4, vv >> 4);
    const uint fu = uint(uu & 15), fv = uint(vv & 15);
    // pass 2's fetch of WORK1 (g_tex.zw texels), each texel pass 1's pixel;
    // a column left of pass 1's first (cx0, g_mode.w) its pixel at cx0, as
    // the glow's edge strip draws it (a weight of 0 there without the strip)
    const int2 o = int2(ox, oy), w1 = int2(g_tex.zw);
    const int2 lo = int2(int(g_mode.w), 0);
    const uint4 a = fx2_pass1(max(fx2_addr(i0, flags, w1), lo), o, flags);
    const uint4 b = fx2_pass1(max(fx2_addr(i0 + int2(1, 0), flags, w1), lo), o, flags);
    const uint4 c = fx2_pass1(max(fx2_addr(i0 + int2(0, 1), flags, w1), lo), o, flags);
    const uint4 d = fx2_pass1(max(fx2_addr(i0 + int2(1, 1), flags, w1), lo), o, flags);
    uint4 res = fx2_tfx(gs_bilerp(a, b, c, d, fu, fv), g_col, flags);
    res.a = res.a | ((flags & FXF_FBA) != 0u ? 0x80u : 0u);
    return float4(res) * (1.0 / 255.0);
}

// fx_blur4_ps: two blur pairs (A, then B: four passes) drawn as one pass into
// WORK0 (rd_replay_tiler.c, the lamps' RD_LAMPS_FOLD4). For a pixel of pair
// B's pass 2 it computes what fx_blur2_ps computes for pair B, where each of
// pass 1B's four WORK0 taps is not loaded but computed: pair A's pass 2 at
// that WORK0 texel, from pair A's pass 1 at its four WORK1 taps, from WORK0
// as it was before pair A (t1, the snapshot). Every texel is the same
// integers fx_blur2_ps's functions give, in the passes' order; the windows
// only choose which texels to evaluate, each once: G1, pass 1A's texels
// over the WORK1 range pass 2A's taps reach (at most FX4_W1 a side), and
// G2, pass 2A's texels over the WORK0 range pass 1B's taps reach (at most
// FX4_W2 a side), both proved by the CPU over every pixel the pass covers
// (rd_lamps.c rd__lamps_fold4_axis; the pair refused otherwise). A WORK0
// texel pass 2A does not cover holds the snapshot's texel, as without the
// fold. The replay folds two pairs only where each pair folds as
// fx_blur2_ps's (rd_replay_tiler.c) and the pairs differ in no more than
// pass 1A's x0, x1 and y1 and pass 2A's u0, u1 and v1 (the chain's shrink):
// pass 1A's y0, UVs and colour are pass 1B's, pass 2A's rect, v0 and colour
// pass 2B's (so its reciprocals, g_aux1.xy).
// DrawCB: fx_blur2_ps's for pair B, and pair A's six values and its first
// drawn WORK1 column in g_blend (no blend in a fold):
//   x  x0 | x1 << 16 (pass 1A's rect, 12.4)
//   y  y1 | u0 << 16 (pass 1A's rect, pass 2A's UVs, 12.4)
//   z  u1 | v1 << 16 (pass 2A's UVs, 12.4)
//   w  pass 1A's first drawn WORK1 column (its glow edge strip's, as g_mode.w)
#define FX4_W1 6
#define FX4_W2 4

uint fx4_pack(uint4 c)
{
    return c.r | (c.g << 8) | (c.b << 16) | (c.a << 24);
}

uint4 fx4_unpack(uint p)
{
    return uint4(p & 255u, (p >> 8) & 255u, (p >> 16) & 255u, p >> 24);
}

// a pass's U (or V) at the 12.4 window coordinate X: t0 + (X - a0) (t1 -
// t0) / (a1 - a0) truncated, the exact divide (pass 1, as fx2_pass1) or the
// reciprocal form (pass 2, as fx_blur2_ps with g_aux1's reciprocal)
int fx4_u1(int X, int a0, int a1, int t0, int t1)
{
    return t0 + gs_div_trunc((X - a0) * (t1 - t0), a1 - a0);
}

int fx4_u2(int X, int a0, int a1, int t0, int t1, float rd)
{
    return t0 + gs_div_trunc_rcp((X - a0) * (t1 - t0), a1 - a0, rd);
}

// pass 1's colour (g_scale.zw: R + 256 G, B + 256 A)
uint4 fx4_col1()
{
    const uint rg = uint(g_scale.z), ba = uint(g_scale.w);
    return uint4(rg & 255u, rg >> 8, ba & 255u, ba >> 8);
}

// a pass's texel from its four taps (gs_bilerp, the texture function, FBA)
uint4 fx4_texel(uint4 a, uint4 b, uint4 c, uint4 d, uint fu, uint fv, uint4 col, uint flags)
{
    uint4 res = fx2_tfx(gs_bilerp(a, b, c, d, fu, fv), col, flags);
    res.a = res.a | ((flags & FXF_FBA) != 0u ? 0x80u : 0u);
    return res;
}

uint4 fx4_texa(uint4 t)
{
    return gs_texa_expand(t, g_mode.y & 0xFFu, g_mode.y >> 8);
}

float4 fx_blur4_ps(float4 pos : SV_Position) : SV_Target0
{
    const uint flags = g_mode.x;
    // pass 2B's pixel as fx_blur2_ps has it
    const float2 ts = float2(g_z.y > 0.0 ? g_z.y : 1.0, g_z.z > 0.0 ? g_z.z : 1.0);
    const float2 fp = pos.xy + float2(g_vpo.z, 0.0);
    float2 fb = fp - 0.5, fc = fp;
    [branch] if (ts.x != 1.0 || ts.y != 1.0) {
        fb = fb / ts;
        fc = fc / ts;
    }
    const int2 gb = int2(floor(fb)) * 16;
    const int2 gp = int2(floor((fc - 0.5) * 16.0 + 0.5));
    const int ox = int(round(g_origin.x * 16.0)), oy = int(round(g_origin.y * 16.0));
    const int X = ox + gp.x;
    const int Y = oy + gp.y;
    // pass 2's rect (both pairs'), its reciprocals
    const int x0 = int(g_param.x), y0 = int(g_param.y), x1 = int(g_param.z), y1 = int(g_param.w);
    if (ox + gb.x < x0 || ox + gb.x >= x1 || oy + gb.y < y0 || oy + gb.y >= y1) {
        discard;
    }
    const float rx = asfloat(g_aux1.x), ry = asfloat(g_aux1.y);
    const int u = fx4_u2(X, x0, x1, int(g_uvRect.x), int(g_uvRect.z), rx);
    const int v = fx4_u2(Y, y0, y1, int(g_uvRect.y), int(g_uvRect.w), ry);
    const int2 i0 = int2(u - 8, v - 8) >> 4;
    const uint fu = uint((u - 8) & 15), fv = uint((v - 8) & 15);
    const int2 o = int2(ox, oy), w1 = int2(g_tex.zw), w0 = int2(g_scale.xy);
    const int2 loB = int2(int(g_mode.w), 0), loA = int2(int(g_blend.w), 0);
    // pass 2B's WORK1 taps (as fx_blur2_ps), each pass 1B's texel
    const int2 jA = max(fx2_addr(i0, flags, w1), loB);
    const int2 jB = max(fx2_addr(i0 + int2(1, 1), flags, w1), loB);
    // pass 1B (g_aux0) and pass 1A (g_blend.xy, the rest pass 1B's)
    const int bx0 = int(g_aux0.x & 0xFFFFu), by0 = int(g_aux0.x >> 16);
    const int bx1 = int(g_aux0.y & 0xFFFFu), by1 = int(g_aux0.y >> 16);
    const int pu0 = int(g_aux0.z & 0xFFFFu), pv0 = int(g_aux0.z >> 16);
    const int pu1 = int(g_aux0.w & 0xFFFFu), pv1 = int(g_aux0.w >> 16);
    const int ax0 = int(g_blend.x & 0xFFFFu), ax1 = int(g_blend.x >> 16);
    const int ay1 = int(g_blend.y & 0xFFFFu);
    // pass 2A's UVs (g_blend.yz, v0 pass 2B's)
    const int au0 = int(g_blend.y >> 16), au1 = int(g_blend.z & 0xFFFFu);
    const int av0 = int(g_uvRect.y), av1 = int(g_blend.z >> 16);
    const uint4 col1 = fx4_col1();
    // pass 1B's WORK0 tap rows and columns at pass 2B's two WORK1 columns
    // and rows
    const int kx0 = (fx4_u1(o.x + 16 * jA.x, bx0, bx1, pu0, pu1) - 8) >> 4;
    const int kx1 = (fx4_u1(o.x + 16 * jB.x, bx0, bx1, pu0, pu1) - 8) >> 4;
    const int ky0 = (fx4_u1(o.y + 16 * jA.y, by0, by1, pv0, pv1) - 8) >> 4;
    const int ky1 = (fx4_u1(o.y + 16 * jB.y, by0, by1, pv0, pv1) - 8) >> 4;
    // G2's range: the WORK0 texels those taps read, clamped as pass 1B's
    // fetch clamps (CLAMP: monotonic)
    const int2 g2lo = fx2_addr(int2(min(kx0, kx1), min(ky0, ky1)), flags, w0);
    const int2 g2hi = fx2_addr(int2(max(kx0, kx1) + 1, max(ky0, ky1) + 1), flags, w0);
    // G1's range: pass 2A's WORK1 taps at G2's texels
    int2 g1lo = int2(2147483647, 2147483647), g1hi = int2(-2147483647, -2147483647);
    int mx[FX4_W2], my[FX4_W2];
    uint fx[FX4_W2], fy[FX4_W2];
    [unroll] for (int i = 0; i < FX4_W2; i++) {
        const int tx = min(g2lo.x + i, g2hi.x), ty = min(g2lo.y + i, g2hi.y);
        const int ua = fx4_u2(o.x + 16 * tx, x0, x1, au0, au1, rx);
        const int va = fx4_u2(o.y + 16 * ty, y0, y1, av0, av1, ry);
        mx[i] = (ua - 8) >> 4;
        my[i] = (va - 8) >> 4;
        fx[i] = uint((ua - 8) & 15);
        fy[i] = uint((va - 8) & 15);
        const int2 m0 = max(fx2_addr(int2(mx[i], my[i]), flags, w1), loA);
        const int2 m1 = max(fx2_addr(int2(mx[i], my[i]) + int2(1, 1), flags, w1), loA);
        g1lo = min(g1lo, m0);
        g1hi = max(g1hi, m1);
    }
    // G1: pass 1A's texels from the snapshot, packed
    uint g1[FX4_W1][FX4_W1];
    [loop] for (int gy = 0; gy < FX4_W1; gy++) {
        [loop] for (int gx = 0; gx < FX4_W1; gx++) {
            g1[gy][gx] = 0u;
            const int cx = g1lo.x + gx, cy = g1lo.y + gy;
            [branch] if (cx <= g1hi.x && cy <= g1hi.y) {
                const int ua = fx4_u1(o.x + 16 * cx, ax0, ax1, pu0, pu1);
                const int va = fx4_u1(o.y + 16 * cy, by0, ay1, pv0, pv1);
                const int2 c0 = int2(ua - 8, va - 8) >> 4;
                const uint gu = uint((ua - 8) & 15), gv = uint((va - 8) & 15);
                g1[gy][gx] = fx4_pack(fx4_texel(fx2_texel(c0, flags),
                                                fx2_texel(c0 + int2(1, 0), flags),
                                                fx2_texel(c0 + int2(0, 1), flags),
                                                fx2_texel(c0 + int2(1, 1), flags), gu, gv, col1,
                                                flags));
            }
        }
    }
    // G2: pass 2A's texels (WORK0 as pair A leaves it, before TEXA), the
    // snapshot's where pass 2A does not draw
    uint g2[FX4_W2][FX4_W2];
    [loop] for (int hy = 0; hy < FX4_W2; hy++) {
        [loop] for (int hx = 0; hx < FX4_W2; hx++) {
            g2[hy][hx] = 0u;
            const int tx = g2lo.x + hx, ty = g2lo.y + hy;
            [branch] if (tx <= g2hi.x && ty <= g2hi.y) {
                const int gx = ox + 16 * tx, gy = oy + 16 * ty;
                [branch] if (gx < x0 || gx >= x1 || gy < y0 || gy >= y1) {
                    g2[hy][hx] = fx4_pack(fx_load(g_texture, int2(tx, ty)));
                } else {
                    const int2 m0 = max(fx2_addr(int2(mx[hx], my[hy]), flags, w1), loA) - g1lo;
                    const int2 m1 =
                        max(fx2_addr(int2(mx[hx], my[hy]) + int2(1, 1), flags, w1), loA) - g1lo;
                    g2[hy][hx] = fx4_pack(fx4_texel(fx4_texa(fx4_unpack(g1[m0.y][m0.x])),
                                                    fx4_texa(fx4_unpack(g1[m0.y][m1.x])),
                                                    fx4_texa(fx4_unpack(g1[m1.y][m0.x])),
                                                    fx4_texa(fx4_unpack(g1[m1.y][m1.x])), fx[hx],
                                                    fy[hy], g_col, flags));
                }
            }
        }
    }
    // pass 1B's texels at pass 2B's four taps, from G2 (TEXA as its fetch
    // applies it), then TEXA as pass 2B's fetch applies it
    uint4 p1[4];
    [loop] for (int k = 0; k < 4; k++) {
        const int2 j = int2((k & 1) != 0 ? jB.x : jA.x, (k & 2) != 0 ? jB.y : jA.y);
        const int ub = fx4_u1(o.x + 16 * j.x, bx0, bx1, pu0, pu1);
        const int vb = fx4_u1(o.y + 16 * j.y, by0, by1, pv0, pv1);
        const int2 c0 = int2(ub - 8, vb - 8) >> 4;
        const uint gu = uint((ub - 8) & 15), gv = uint((vb - 8) & 15);
        const int2 n0 = fx2_addr(c0, flags, w0) - g2lo;
        const int2 n1 = fx2_addr(c0 + int2(1, 1), flags, w0) - g2lo;
        p1[k] = fx4_texa(fx4_texel(fx4_texa(fx4_unpack(g2[n0.y][n0.x])),
                                   fx4_texa(fx4_unpack(g2[n0.y][n1.x])),
                                   fx4_texa(fx4_unpack(g2[n1.y][n0.x])),
                                   fx4_texa(fx4_unpack(g2[n1.y][n1.x])), gu, gv, col1, flags));
    }
    const uint4 res = fx4_texel(p1[0], p1[1], p1[2], p1[3], fu, fv, g_col, flags);
    return float4(res) * (1.0 / 255.0);
}
#endif

#if !defined(ICO_UINT_SRC) && !defined(ICO_FX_DST_LOCAL) && !defined(ICO_FX_FRAME)
// fx_acc_ps, fx_acc_resolve_ps: Motion blur: Smooth (port/render/rd_blur_smooth.c),
// drawn with blit_vs over a texture of SCENE's texture size, each texel read by Load
// at its own position (no filter, no UV), the values 0..255:
//   fx_acc_ps          the accumulator's step into the pair's other RGBA16F texture:
//                      t1 (g_texture) the accumulator A, t2 (g_dest) SCENE just
//                      before the motion blur's sprite; S + a' (A - S) with
//                      a' = g_param.x (FIX' / 128), S alone at a' 0 (the trail
//                      starting again: A is not read)
//   fx_acc_resolve_ps  t1 the accumulator rounded into the RGBA8 target the sprite
//                      reads, alpha 255 (the sprite reads TA0 through the RGB24 view)
float4 fx_acc_ps(float4 pos : SV_Position) : SV_Target0
{
    const int3 p = int3(int2(pos.xy), 0);
    const float4 s = floor(g_dest.Load(p) * 255.0 + 0.5);
    const float a = g_param.x;
    [branch] if (a <= 0.0) {
        return s;
    }
    const float3 acc = g_texture.Load(p).rgb;
    return float4(s.rgb + a * (acc - s.rgb), s.a);
}

float4 fx_acc_resolve_ps(float4 pos : SV_Position) : SV_Target0
{
    const float3 acc = g_texture.Load(int3(int2(pos.xy), 0)).rgb;
    return float4(floor(clamp(acc, 0.0, 255.0) + 0.5) * (1.0 / 255.0), 1.0);
}
#endif

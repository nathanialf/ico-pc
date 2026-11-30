/* shader_consts.h: the C side of the byte layouts common.hlsli declares.
 * rd_core fills these; the static asserts pin each offset to the HLSL
 * cbuffer packing (every member is a 16-byte register or a 64-byte matrix,
 * so there is no packing ambiguity). Change this file and common.hlsli
 * together. The constants mirrored from an .hlsli (ICO_DF_*:
 * common.hlsli; ICO_TEXFMT_*: gs_math.hlsli; ICO_VU_*: vu_common.hlsli;
 * ICO_SHEET_*: sheet_text.hlsli) hold the same values as their HLSL twins;
 * ICO_SHEET_* and ICO_TEXFMT_* are static-asserted (port/render/test/
 * sheet_ref.c, port/shaders/test/gs_math_test.c). */
#ifndef PORT_SHADERS_SHADER_CONSTS_H
#define PORT_SHADERS_SHADER_CONSTS_H

#include <stddef.h>
#include <stdint.h>

/* FrameCB: group 0, slot 0 (register b0, space0). */
typedef struct IcoFrameCB {
    float view[16]; /* column-major, element [column * 4 + row] */
    float proj[16];
    float viewProj[16];
    float cameraPos[4]; /* xyz eye, w = 1 on a camera cut tick */
    float clip[4];      /* near, far, zoom, aspect */
    float target[4];    /* w, h of the bound target in GS pixels, 1/w, 1/h */
    float origin[4];    /* xy GS window coordinate of the target's top-left, zw added after */

    /* The native frame (common.hlsli g_frame): frame[0] the region
     * scale, 512 / W on a target as wide as the native frame W, exactly 1
     * on every other target and at 4:3 (rd_replay.c rd__frame_group_ex; no
     * shader reads it).  frame[1], frame[2] the drawing camera's picture,
     * its half-width and half-height in GS pixels about (2048, 2048): 256 by
     * half the native height for the frame's camera, a reflection camera's
     * own (RdCamera.pictureW/H); the VU programs' rule for a triangle the
     * region test drops reads them (vu_common.hlsli vu_picture_half).
     * frame[3] the exact viewport's half texel (0.5, or 0 for the MSAA
     * epoch's expanded sprites).  No position is transformed.
     * vp: the exact viewport (common.hlsli g_vp, gs_px_to_ndc): 2 / its
     * width and height in texels (a power of two centred on the target),
     * the target's texels per GS pixel; all 0 when the viewport is the
     * target (the plain mapping). */
    float frame[4];
    float vp[4];

    /* x = 1 / 2^24 (PSMZ24 scale); yz the bound target's texels per GS
     * pixel (1 in Original); w = 1: the VU programs output unquantised X, Y
     * (only the developer switch ICO_RD_VU_OFFGRID; Enhanced, a scaled
     * target) */
    float z[4];
    float misc[4]; /* x frame counter, y preset, zw the target's share of the exact
                    * viewport (common.hlsli fullscreen_triangle; 0: all of it) */
    /* xy: the exact viewport's centre lies this far (0 or 0.5 texel) before
     * the target's: its origin is kept on a whole texel for an odd-sized
     * target (common.hlsli g_vpo); z the texels of the GS frame a Full
     * pixel target leaves out at its left, else 0; w reserved (0) */
    float vpo[4];
    /* xy: the sub-pixel jitter in texels a jittered frame's scene-class
     * passes take (port/render/rd_jitter.c), already added to vpo's xy; the
     * pixel side subtracts it (common.hlsli g_jitter); 0 in every other
     * frame group; zw reserved (0) */
    float jitter[4];
} IcoFrameCB;

/* DrawCB: group 1, slot 1 (register b1, space1). */
typedef struct IcoDrawCB {
    uint32_t col[4];   /* RGBA 0..255 */
    uint32_t mode[4];  /* flags, texa | texfmt << 8, atst | ate << 8 | split << 16, aref */
    uint32_t blend[4]; /* ALPHA register, FIX, COLCLAMP, TEX1's mipmap fields with
                        * ICO_DF_GS_LOD (rd_state.h rd_tex1_lod), else 0 */
    float uvRect[4];   /* u0, v0, u1, v1 in texels */
    float tex[4];      /* w, h of t1 in texels, 1/w, 1/h */
    float param[4];    /* kind specific (blit_tone_ps, blit_depth_tone_ps: the
                        * colour adjustment's brightness, contrast, saturation,
                        * gamma factors, rd__tone_params; tone.hlsli) */
    float scale[4];    /* xy t1 texels per GS texel (1, or a scaled target's
                        * scale); z with t1 a Full pixel crop of the frame:
                        * the left-out share of t1's width, ox / tw, in the
                        * draws and the blur sprite (rd_replay.c fillDrawCB,
                        * doBlurSpriteDraw; common.hlsli gs_uv_norm), the
                        * left-out texels, ox, in the shadow reduce blit
                        * (shadowReduce; blit.hlsl box_reduce_ps); else 0;
                        * w reserved (0) */
    /* Two spare blocks.  aux0: fx_blur2_ps's pass 1 of a folded blur pair
     * (rd_replay_tiler.c rd__replay_blur_fold; the draw's other fields are pass 2's), its
     * 12.4 rect and UVs as 16-bit pairs: x x0 | y0 << 16, y x1 | y1 << 16,
     * z u0 | v0 << 16, w u1 | v1 << 16 (its colour in scale.zw, R + 256 G
     * and B + 256 A); aux1: the GS divide's reciprocals and the per-draw
     * texel sizes (fx_sprite.hlsl).  The reduction's sprite with the fades
     * fold (port/render/rd_fades_fold.c): aux0 the fold's four steps, in
     * fx_sprite_ps (FXF_FOLD) with the fold's other words in blend.xyz
     * (no blend there), in sprite_ps (ICO_DF_FOLD) in aux1.xyz.  The
     * present's turn into a pre-rotated swapchain (port/render/
     * rd_prerotate.c): aux1.w the quarter turns clockwise blit_vs reads its
     * source at (blit.hlsl).  The fog after the crack fill in its own pass
     * (fog_crack_ps, port/render/rd_fog_one.c): aux0 the crack's reach, share
     * and mode, aux1.x bit 0 its self-test's sabotage (fog_lut.hlsl).  Zero
     * in every other draw. */
    uint32_t aux0[4];
    uint32_t aux1[4];
} IcoDrawCB;

/* crt.hlsl's CrtCB, group 1, slot 1 (register b1, space1),
 * bound in DrawCB's place through the draw layout (rd_replay.c
 * dynamicGroup, port/render/rd_crt.c); the two are the same size (the
 * static assert below).
 * All in pixels of the box or of the virtual source (the PS2 picture's
 * grid, 512 wide at 4:3) unless said. */
typedef struct IcoCrtCB {
    float src[4];  /* the virtual source: w, h, 1 / w, 1 / h */
    float box[4];  /* the box: w, h, x, y in output pixels */
    float beam[4]; /* scanline strength, beam width min, max (lines, FWHM), gap columns a
                    * source pixel */
    float mask[4]; /* type (RdCrtMask: 0 none, 1 grille, 2 slot, 3 dots), strength (1 - the
                    * leak), fade (rd__crt_mask_fade), halation */
    float glow[4]; /* bloom, curvature x, curvature y, corner radius (of the box height) */
    float tone[4]; /* vignette, gamma in, gamma out, strength */
    float pass[4]; /* x mirror, y unused (the slot's row gain is per pixel: crt.hlsl
                    * rowGainOf), zw 1 / the blurred target's size */
    /* [0..3] the colour adjustment's factors (crt.hlsl c_toneAdj:
     * brightness, contrast, saturation, gamma; rd__tone_params), [4] 1 with
     * it on (c_toneOn.x; rd__tone_active), [5..7] 0; also keeps the slot's
     * size with IcoDrawCB (its aux blocks) */
    float pad[8];
} IcoCrtCB;

/* FsrCB (fsr1.hlsl): group 1, slot 1, DrawCB's register and size, so the
 * FSR 1.0 passes run under the post pipelines' layouts behind blit_vs, which
 * reads this block as DrawCB (its aux1.w, the quarter turns, is pad[11]: 0).
 * The constants of AMD's FsrEasuConOffset and FsrRcasCon as their uint bit
 * patterns (port/render/rd_fsr1.c computes them on the CPU). */
typedef struct IcoFsrCB {
    uint32_t con0[4]; /* EASU: the output pixel to the input's position (scale, offset) */
    uint32_t con1[4]; /* EASU: the input's texel size, the first gather's offset */
    uint32_t con2[4]; /* EASU: the second and third gathers' offsets */
    uint32_t con3[4]; /* EASU: the fourth gather's offset, zw 0 */
    uint32_t rcas[4]; /* RCAS: x the sharpness (2^-stops) as a float, y the same as two halves */
    uint32_t last[4]; /* x, y: the RCAS input's last column and row (its loads clamp there) */
    uint32_t pad[12];
} IcoFsrCB;

/* DrawCB.mode[0] flags (DF_* in common.hlsli). */
enum {
    ICO_DF_TEXTURED = 1,
    ICO_DF_DECAL = 2,
    ICO_DF_TCC_RGBA = 4,
    ICO_DF_FBA = 8,
    ICO_DF_PABE = 16,
    ICO_DF_FIX_FACTOR = 32,
    ICO_DF_PREMUL = 64,
    ICO_DF_DATE = 128,     /* destination alpha test against t2 (the DATE snapshot) */
    ICO_DF_DATM = 256,     /* with DF_DATE: pass where the MSB is 1 (else where it is 0) */
    ICO_DF_AA1_FULL = 512, /* sprite_aa1_ps: PRIM.ABE 0, the coverage alpha replaces every alpha */
    /* the sampler state sprite_texa_ps and vu_texa_ps filter
     * by (gs_texa_texture in common.hlsli); set only for those entries,
     * and the CLAMP bits for a nearest draw at the GS's level
     * (ICO_DF_NEAREST with ICO_DF_GS_LOD) */
    ICO_DF_TEXA_MAG_LINEAR = 1024,
    ICO_DF_TEXA_MIN_LINEAR = 2048,
    ICO_DF_TEXA_CLAMP_S = 4096,
    ICO_DF_TEXA_CLAMP_T = 8192,
    ICO_DF_TEXA_MIN_SAMPLED = 16384, /* minified pixels: the bound (Enhanced, mipmapped) sampler */
    /* the pipeline blends Cs + Cd * c1 (src ONE, dst SRC1: Cd*FIX + Cs): a
     * PABE pixel left unblended outputs c1 = 0 */
    ICO_DF_C1_DST = 32768,
    /* the two-pass blend without dual-source blending (the
     * *_nodual entries; rd_pipeline.c rd__expand_no_dual): the colour pass
     * writes the blend factor into c0.a, the alpha pass the stored alpha */
    ICO_DF_NODUAL_FACTOR = 65536,
    ICO_DF_NODUAL_ALPHA_PASS = 131072,
    /* the texture has its GS mipmap levels: sample at the GS's level from
     * Q and TEX1's fields in DrawCB.blend[3] (common.hlsli gs_lod) */
    ICO_DF_GS_LOD = 262144,
    /* bit 23 (past the write mask's 19..22): a VU draw with a clip plane
     * (VuCB vu_batch.zw, rd_chain.h) discards the pixels past it */
    ICO_DF_PLANE = 8388608,
    /* both of the draw's filters nearest: common.hlsli gs_sample reads the
     * texel the GS takes (gs_nearest_uv; with ICO_DF_GS_LOD
     * gs_sample_lod_nearest, wrapped by ICO_DF_TEXA_CLAMP_S/T) */
    ICO_DF_NEAREST = 16777216
};

/* DrawCB.mode[0] bits 19..22 on a destination-read pass (the *_dstrov and
 * *_dstatt entries, port/render/rd_dst_read.c): the channels the pass
 * writes, R G B A = bits 19..22 (FRAME.FBMSK by whole channels, the key's
 * colorMask).  The storage path writes the target itself, so the shader
 * applies the mask (common.hlsli gs_dst_out). */
#define ICO_DF_WMASK_SHIFT 19u

/* DrawCB.mode[0] bit 25 (common.hlsli DF_ABOVE1X): a bilinear draw of
 * sprite_ps, sprite_aa1_ps or sprite_stq_ps sampling a target whose scale is
 * not the bound target's (rd_replay.c fillDrawCB), resampled by the step
 * (sprite.hlsl sprite_above1x), the wrap in ICO_DF_TEXA_CLAMP_S/T. */
enum { ICO_DF_ABOVE1X = 33554432 };

/* DrawCB.mode[0] bit 31 (common.hlsli DF_A1X_PAIRS): with ICO_DF_ABOVE1X,
 * the area box's x axis fetched by pairs of whole-weight taps, one bilinear
 * tap at their shared edge (sprite.hlsl sprite_above1x; port/render/
 * rd_aa0_pairs.c: the softening's SCENE into AA0 where its gate is on).  A
 * define: the value does not fit an int enum constant. */
#define ICO_DF_A1X_PAIRS 2147483648u

/* DrawCB.mode[0] bit 26 (common.hlsli DF_GS_BILINEAR_GRID): a draw with
 * ICO_DF_GS_LOD in the Original preset whose texture takes no TEXA per
 * texel (rd_pipeline.c rd__gs_filter_int, rd__texa_per_texel): gs_sample
 * filters with the sampler on the GS's 12.4 grid, one level or two
 * blended in 256ths (gs_sample_gs_bilinear; rd_replay.c fillDrawCB). */
enum { ICO_DF_GS_BILINEAR_GRID = 67108864 };

/* DrawCB.mode[0] bits 27 and 28 (common.hlsli DF_AA1_MSB_SET,
 * DF_AA1_MSB_CLEAR): sprite_aa1_ps keeps only the fragments whose written
 * alpha (As with FBA's MSB) has its MSB set, or only those whose MSB is
 * clear: the two draws of a PRIM.AA1 primitive under DATE
 * (port/render/rd_replay_aa1.inc aa1DateDraw).  Neither: every fragment. */
enum { ICO_DF_AA1_MSB_SET = 134217728, ICO_DF_AA1_MSB_CLEAR = 268435456 };

/* DrawCB.mode[0] bit 29 (common.hlsli DF_FOLD): the reduction's hardware
 * sprite above 1x applies the fades fold (port/render/rd_fades_fold.c) to
 * the texel it samples: DrawCB.aux0 the steps, aux1.x the count and the bar
 * steps, aux1.y their alphas, aux1.z the bars' texel rows (sprite.hlsl
 * sprite_fold). */
enum { ICO_DF_FOLD = 536870912 };

/* DrawCB.mode[0] bit 30 (common.hlsli DF_DATE_DST): with ICO_DF_DATE, the
 * *_dstatt entries test DATE against the alpha they read from the colour
 * attachment (common.hlsli GS_DATE_SNAP), each fragment after the earlier
 * primitives' writes in rasterization order, not against the R8 snapshot:
 * GS state as shader data (port/render/rd_uber.c). */
enum { ICO_DF_DATE_DST = 1073741824 };

/* DrawCB.mode[1] bits 8..: TEXFMT_* in gs_math.hlsli. */
enum { ICO_TEXFMT_RGBA32 = 0, ICO_TEXFMT_RGB24 = 1, ICO_TEXFMT_RGBA16 = 2 };

/* font_sheet_ps's constants, SHEET_* in
 * sheet_text.hlsli (the same values; port/render/test/sheet_ref.c
 * static-asserts each pair).  rd.h rd_create_texture_sheet says what they do.
 * The style reaches the shader in DrawCB.param: the rim's weight (0 off,
 * 64 full), rimLevel, fillLevel, dither (rd_replay.c, from RdTexRec.sheet).
 * At 1x the renderer computes the same texels on the CPU instead
 * (rd_tex.c rd__sheet_bake_rect, into an RGBA8 texture font_sheet_baked_ps
 * reads), with the same constants. */
/* The rim is a weighted dilation: the largest coverage within ICO_SHEET_RX
 * texels across and ICO_SHEET_RY down, each scaled by WX[|dx|] * WY[|dy|]
 * (per mille).  The values are the outline the user picked in v0.11.1 on
 * the Menu Outline Lab (a page drawing the menus' words in candidate looks
 * beside the title screen's lettering): a solid dark band four texels
 * across (the fifth at 90) and two field lines down, then 700 350 100,
 * that fades out quickly like the lettering at the foot of the title
 * screen.  Until v0.11.1 the tables were the sheets' survey (the English
 * sheets' mean rim alpha at each distance, WX 1000 760 610 540 500 390 330,
 * WY 1000 770 440 360 270: a soft halo; the comment above kSheetInk in
 * port/ui/menu_font.c keeps the survey).  The reach stays 6 x 4: the
 * strips' margins, the pages' gaps and the shader's unrolled loops derive
 * from it. */
#define ICO_SHEET_RX 6 /* rim: texels across */
#define ICO_SHEET_RY 4 /* rim: texels (field lines) down */
#define ICO_SHEET_WX_0 1000
#define ICO_SHEET_WX_1 1000
#define ICO_SHEET_WX_2 1000
#define ICO_SHEET_WX_3 1000
#define ICO_SHEET_WX_4 90
#define ICO_SHEET_WX_5 0
#define ICO_SHEET_WX_6 0
#define ICO_SHEET_WY_0 1000
#define ICO_SHEET_WY_1 1000
#define ICO_SHEET_WY_2 700
#define ICO_SHEET_WY_3 350
#define ICO_SHEET_WY_4 100
/* opacity and rim-to-fill levels: the sheets' white takes three steps
   between none and full (five levels); eight (the v0.10 fit's: the smaller
   blurred difference against the sheets on every language, median 8.7 ..
   9.4 where five give 9.0 .. 9.5) is also the v0.11.1 pick's */
#define ICO_SHEET_LEVELS 8
/* the 4x4 Bayer matrix, row y in one constant, column x in nibble x */
#define ICO_SHEET_BAYER_ROW0 0xA280
#define ICO_SHEET_BAYER_ROW1 0x6E4C
#define ICO_SHEET_BAYER_ROW2 0x91B3
#define ICO_SHEET_BAYER_ROW3 0x5D7F
#define ICO_SHEET_T_OFF 16 /* the threshold (32nds) with dither off: rounding */
/* alpha from which a texel is quantised at ICO_SHEET_T_OFF, undithered: the
   rim's dark band is solid, its faint fringe dithers (sheet_text.hlsli) */
#define ICO_SHEET_SOLID_ABOVE 32
/* A strip rasterised at s strip texels a sheet texel across and down (the
 * scene's or the output's scale, port/ui/menu_font.c), 1..ICO_SHEET_SCALE_MAX:
 * the letters are the strip's texels, the rim is the 1x rim of the sheet
 * texels' mean coverage magnified s times (rd.h rd_sheet_rim computes it
 * into the texture's bottom half), the Bayer cell is s x s strip texels
 * (one sheet texel), the levels are the same.  The scale reaches the
 * shader in DrawCB.param.w above the dither bit: dither | (s - 1) << 1
 * (rd_replay.c sheetParam), so s = 1 leaves the dither word as it is. */
#define ICO_SHEET_SCALE_MAX 4
/* A 1x sheet's baked texture (rd_tex.c rd__sheet_bake_rect,
 * font_sheet_baked_ps): the page's texels with an apron of ICO_SHEET_BAKE_AX
 * texels left and right and ICO_SHEET_BAKE_AY above and below, so it is
 * (w + 2 AX) x (h + 2 AY).  The apron holds the texels font_sheet_ps
 * rebuilds outside the page (no coverage, the rim of the ink near the
 * edge); one texel past the rim's reach every texel outside is the same
 * (no coverage, no rim), so a read clamped to the apron is the shader's
 * texel at any position. */
#define ICO_SHEET_BAKE_AX (ICO_SHEET_RX + 1)
#define ICO_SHEET_BAKE_AY (ICO_SHEET_RY + 1)

/* Vertex of sprite.hlsl and font.hlsl: 20 bytes.
 *   loc 0 RHI_VTX_U16x2_UINT, loc 1 RHI_VTX_U32x1, loc 2 RHI_VTX_U8x4_UINT,
 *   loc 3 RHI_VTX_F32x2 */
typedef struct IcoSpriteVertex {
    uint16_t x, y;   /* GS 12.4 window coordinates */
    uint32_t z;      /* GS Z */
    uint8_t rgba[4]; /* alpha 0x80 = 1.0 */
    float u, v;      /* texels of t1 */
} IcoSpriteVertex;

/* The vertex of sprite_aa1_*_vs, 40 bytes: IcoSpriteVertex and
 *   loc 4 RHI_VTX_F32x1      cov: 0..1 on the geometry rd_replay_aa1.inc
 *                            adds along an antialiased edge (interpolated,
 *                            it is the pixel's coverage), ICO_AA1_INTERIOR
 *                            on a triangle's own vertices
 * and, the same on all six vertices of a triangle's edge (flat), what
 * sprite_aa1_ps clips the edge's pixels with (rd_replay_aa1.inc aa1Wedge):
 *   loc 5 RHI_VTX_U16x2_UINT v0x, v0y: the triangle's first vertex in the
 *                            GS's order by y (PCSX2's), 12.4
 *   loc 6 RHI_VTX_U32x1      d1: its second vertex less the first, x in the
 *                            low 16 bits and y in the high, two's complement
 *   loc 7 RHI_VTX_U32x1      d2: its third less the first, the same way
 *   loc 8 RHI_VTX_U32x1      flags: ICO_AA1_EDGE .. ICO_AA1_CLIP below
 * A line's vertices and a triangle's own have flags 0 (no clip). */
typedef struct IcoSpriteAa1Vertex {
    IcoSpriteVertex v;
    float cov;
    uint16_t v0x, v0y;
    uint32_t d1, d2;
    uint32_t flags;
} IcoSpriteAa1Vertex;

#define ICO_AA1_INTERIOR 2.0f

/* IcoSpriteAa1Vertex.flags (sprite.hlsl AA1_*, the same values) */
#define ICO_AA1_EDGE 3u   /* the edge: 0 v0-v1, 1 v0-v2, 2 v1-v2 (the sorted vertices) */
#define ICO_AA1_CW 4u     /* the sorted triangle is clockwise: the edge functions negated */
#define ICO_AA1_TL0 8u    /* the top-left bias (1) of edge v0-v1's function */
#define ICO_AA1_TL1 16u   /* of edge v2-v0's */
#define ICO_AA1_TL2 32u   /* of edge v1-v2's */
#define ICO_AA1_CLIP 128u /* the clip is on */
/* the largest extent in x or y (12.4) of a triangle whose edges are
 * clipped: sprite_aa1_ps's edge functions then stay inside 32 bits (two
 * products of at most this by this + 16, plus the bias) */
#define ICO_AA1_CLIP_EXTENT 0x7FEF

/* Perspective-correct STQ: the vertex of sprite_stq_*_vs, 24 bytes: IcoSpriteVertex and, at loc 4
 * (RHI_VTX_F32x1), the GS Q.  u and v are S and T in texels of t1 (S times
 * the texture size, the UV offset added times Q), not divided: the shader
 * interpolates (u, v, q) in screen space and sprite_stq_ps divides per
 * pixel, as the GS does. */
typedef struct IcoSpriteStqVertex {
    IcoSpriteVertex v;
    float q;
} IcoSpriteStqVertex;

/* The vertex of sprite_plane_*_vs and sprite_stq_plane_*_vs, 120 bytes
 * (docs/port/RENDER.md, "Screen planes"): a screen-prim triangle's vertex (q 1 for a prim
 * without STQ) and its triangle's planes, the same on its three vertices
 * (rd_screen_planes.c): the colour at the triangle's first corner and its
 * change per GS pixel across and down (loc 5..7), S, T and Q there (S and
 * T in texels of t1, times Q) and their changes (loc 8..10, xyz), the first
 * corner's GS x and y in s0[3] and sx[3], 1 in sy[3].  sprite.hlsl
 * sprite_plane_attrs evaluates them per pixel, the same at every frame
 * width. */
typedef struct IcoSpritePlaneVertex {
    IcoSpriteStqVertex s;
    float c0[4], cx[4], cy[4];
    float s0[4], sx[4], sy[4];
} IcoSpritePlaneVertex;

_Static_assert(sizeof(IcoSpritePlaneVertex) == 120, "IcoSpritePlaneVertex size");

_Static_assert(offsetof(IcoFrameCB, view) == 0, "view");

_Static_assert(offsetof(IcoFrameCB, proj) == 64, "proj");

_Static_assert(offsetof(IcoFrameCB, viewProj) == 128, "viewProj");

_Static_assert(offsetof(IcoFrameCB, cameraPos) == 192, "cameraPos");

_Static_assert(offsetof(IcoFrameCB, clip) == 208, "clip");

_Static_assert(offsetof(IcoFrameCB, target) == 224, "target");

_Static_assert(offsetof(IcoFrameCB, origin) == 240, "origin");

_Static_assert(offsetof(IcoFrameCB, frame) == 256, "frame");

_Static_assert(offsetof(IcoFrameCB, vp) == 272, "vp");

_Static_assert(offsetof(IcoFrameCB, z) == 288, "z");

_Static_assert(offsetof(IcoFrameCB, misc) == 304, "misc");

_Static_assert(offsetof(IcoFrameCB, vpo) == 320, "vpo");

_Static_assert(offsetof(IcoFrameCB, jitter) == 336, "jitter");

_Static_assert(sizeof(IcoFrameCB) == 352, "FrameCB size");

_Static_assert(offsetof(IcoDrawCB, mode) == 16, "mode");

_Static_assert(offsetof(IcoDrawCB, blend) == 32, "blend");

_Static_assert(offsetof(IcoDrawCB, uvRect) == 48, "uvRect");

_Static_assert(offsetof(IcoDrawCB, tex) == 64, "tex");

_Static_assert(offsetof(IcoDrawCB, param) == 80, "param");

_Static_assert(offsetof(IcoDrawCB, scale) == 96, "scale");

_Static_assert(sizeof(IcoDrawCB) == 144, "DrawCB size");

_Static_assert(sizeof(IcoCrtCB) == sizeof(IcoDrawCB), "CrtCB shares DrawCB's slot and size");

_Static_assert(offsetof(IcoCrtCB, pass) == 96, "CrtCB pass");

_Static_assert(sizeof(IcoFsrCB) == sizeof(IcoDrawCB), "FsrCB shares DrawCB's slot and size");

_Static_assert(offsetof(IcoFsrCB, con1) == 16, "FsrCB con1");

_Static_assert(offsetof(IcoFsrCB, con2) == 32, "FsrCB con2");

_Static_assert(offsetof(IcoFsrCB, con3) == 48, "FsrCB con3");

_Static_assert(offsetof(IcoFsrCB, rcas) == 64, "FsrCB rcas");

_Static_assert(offsetof(IcoFsrCB, last) == 80, "FsrCB last");

_Static_assert(offsetof(IcoSpriteVertex, z) == 4, "vertex z");

_Static_assert(offsetof(IcoSpriteVertex, rgba) == 8, "vertex rgba");

_Static_assert(offsetof(IcoSpriteVertex, u) == 12, "vertex uv");

_Static_assert(sizeof(IcoSpriteVertex) == 20, "vertex size");
_Static_assert(offsetof(IcoSpriteAa1Vertex, cov) == 20, "AA1 vertex coverage");
_Static_assert(offsetof(IcoSpriteAa1Vertex, v0x) == 24, "AA1 vertex v0");
_Static_assert(offsetof(IcoSpriteAa1Vertex, d1) == 28, "AA1 vertex d1");
_Static_assert(offsetof(IcoSpriteAa1Vertex, d2) == 32, "AA1 vertex d2");
_Static_assert(offsetof(IcoSpriteAa1Vertex, flags) == 36, "AA1 vertex flags");
_Static_assert(sizeof(IcoSpriteAa1Vertex) == 40, "AA1 vertex size");
_Static_assert(offsetof(IcoSpriteStqVertex, q) == 20, "STQ vertex q");
_Static_assert(sizeof(IcoSpriteStqVertex) == 24, "STQ vertex size");

/* ---------------------------------------------------------------- VU1
 * The VU1 program shaders (vu_common.hlsli). Group 1: t0 = the vertex
 * stream (float4 quadwords as the VIF unpacked them), b2 = IcoVuCB,
 * b3 = IcoVuBoneCB (the cluster's bones; every mesh program's card bits). */

/* VuCB: group 1, slot 2 (register b2, space1). 832 bytes.
 *   mem    VU1 data memory 0..35 as the program reads it: 0..15 the common
 *          block (RdVuCommon), 16..27 the per-object matrices, 28..35 the
 *          light matrices (vu_common.hlsli lists what each program keeps
 *          there; register-only uploads go to the same slots)
 *   draw   qword of the first batch in the stream, qwords per vertex,
 *          ICO_VU_* flags, vertices per batch (0 = one batch)
 *   batch  qwords before each batch's vertices (GIF tag 1; mesh: tag and
 *          colour 2, 3 with the VIF qword of a Mesh3D buffer), qwords after
 *          them (a Mesh3D buffer's MSCNT: 1), the clip plane's code and its
 *          offset's float bits (0, 0: none; rd_chain.h, static prelit and lit
 *          meshes)
 *   strip  the region rule's card test (vu_common.hlsli vu_strip_card):
 *          the first kick the card bits cover, 1 when the rule has the card
 *          test (0: none, the PS2's rule), the kicks the bits cover (0:
 *          none, no strip of the draw is a card), the bits' first qword in
 *          IcoVuBoneCB (rd_replay_vu.c doVuDraw from the payload's RdVuCards,
 *          rd_mesh.h)
 *   ticks  under ICO_VU_TICKS: the two ticks' cameras of a picture blended
 *          between them, as the matrices R = S_tick St^-1 (columns; 0..3
 *          the tick before's, 4..7 this tick's) that take a vertex's
 *          position h = St M pos through the blended camera St to the one
 *          each tick's camera gave (rd_interp.c, RdFrame.tickCams;
 *          vu_common.hlsli vu_region_rule); unused without the flag
 *   mark   the triangles' marks (ICO_VU_MARK_*, vu_common.hlsli
 *          vu_kick_marks): the first qword of the draw's mark bytes after
 *          vu_draw.x (the stream's vertex count times its qwords a vertex),
 *          the marks every triangle of the draw carries (a grid of two
 *          strips or more: ICO_VU_MARK_JOINED), the mark bytes' qwords (0:
 *          none, the draw's mesh has no marked triangle), 0
 *   rec    the vertex pre-pass (rd_replay_vu.c rd__vu_prepass; vu_common.hlsli
 *          vu_rec_vertex, vu_pre_out): the draw's first record texel less
 *          its first vertex (wrapping), the texels of a record plane, the
 *          pre-pass draw's first vertex, the triangle stage's program rule
 *          (its clip mode, ICO_VU_TRI_*)
 *   lo, hi the triangle stage: the program's region test bounds (the
 *          cluster's VU memory 0 and 1, the others 0 and (4094, 4094, 0,
 *          16777214)) */
typedef struct IcoVuCB {
    float mem[36][4];
    uint32_t draw[4];
    uint32_t batch[4];
    uint32_t strip[4];
    float ticks[8][4];
    uint32_t mark[4];
    uint32_t rec[4];
    float lo[4];
    float hi[4];
    /* The per-triangle record stage (rd_replay_vu.c; vu_common.hlsli
     * vu_tri): x, y, z the record texel of kick 0's slot A, B and C (C
     * 0xFFFFFFFF: no tick slots), w the tick a tick-stage draw tests */
    uint32_t tri[4];
} IcoVuCB;

/* VuBoneCB: group 1, slot 3 (register b3, space1): VU memory 16..255, the
 * cluster bone matrices at VU address bone * 4 + 16; from qword
 * IcoVuCB.strip[3] the card bits (two a kick, rd_mesh.h RdVuCards).
 * 3840 bytes. */
typedef struct IcoVuBoneCB {
    float bone[240][4];
} IcoVuBoneCB;

/* IcoVuCB.draw[2] (VU_* in vu_common.hlsli). */
enum {
    ICO_VU_CLIP_REGION = 0,  /* region test: a failing triangle whose clipped extent
                              * reaches the camera's picture (FrameCB frame[1], [2]) is dropped,
                              * one wholly beside it GPU-clipped at the native frustum; every
                              * one GPU-clipped under ICO_VU_BEHIND_EYE; under
                              * ICO_VU_EXTENDED one in front of the eye is GPU-clipped unless
                              * it belongs to a card (vu_common.hlsli vu_region_rule) */
    ICO_VU_CLIP_NONE = 1,    /* normal_c code 34: no test, X/Y wrap to 16 bits */
    ICO_VU_CLIP_SCISSOR = 2, /* code 36: clip-space flags, trivial reject, GPU clipping */
    ICO_VU_CLIP_MASK = 3,
    ICO_VU_PROBE = 16,       /* tests: one value per pixel of a 16-wide RGBA8_UINT target */
    ICO_VU_CUT_ONLY = 32,    /* scissor: only the triangles SCISSOR_COMMON draws (first draw) */
    ICO_VU_KICK_ONLY = 64,   /* scissor: only the triangles the strip kicks (second draw) */
    ICO_VU_EXTENDED = 128,   /* region test: the picture is not the PS2's out of the box (the
                             * Enhanced preset, wider than 4:3 or scaled up; rd_replay.c
                             * vuExtended) */
    ICO_VU_BEHIND_EYE = 256, /* region test and particle window: a failing triangle or
                               * sprite is GPU-clipped, not dropped, in either preset
                               * (photo mode's free camera, RdCamera.freeCamera) */
    ICO_VU_TICKS = 512,      /* region test: the draw is seen through a camera blended
                              * between two ticks' (IcoVuCB.ticks): a triangle the rule
                              * drops is drawn, clipped, when the rule draws it at either
                              * tick's camera (vu_common.hlsli vu_region_rule) */
    ICO_VU_JUN26 = 1024,     /* the running disc is the June 2001 demo: its cluster, mesh,
                              * normal_c and normal_l programs are the draw's (vu_common.hlsli
                              * g_vuVariant 1; port/render/vu1_ref/vu1_ref.h VU1_VARIANT_JUN26).
                              * Set by rd_replay_vu.c from ico_region; the shaders do not read
                              * it yet */
    ICO_VU_FUSED = 2048,     /* scissor, with ICO_VU_KICK_ONLY: the kick draw of a fused pair,
                              * drawn under its cut draw's pipeline (PRIM.ABE on), its
                              * triangles' pixels written unblended (the merge builds set
                              * VuVSOut.r.w, vu_ps writes Cs as a PABE pixel; rd_replay_vu.c
                              * vuFuseVerdict, docs/port/VU1_PROGRAMS.md "The fused scissor
                              * pair") */
    ICO_VU_MIRROR = 4096,    /* region test: the matrix h is made with turns the eye's side
                              * over (the 3x3 determinant of its x, y and w rows over the x, y
                              * and z columns below 0: a reflection camera, a mirrored model;
                              * rd_replay_vu.c vuSource), so a triangle's facing on screen is
                              * read the other way (vu_common.hlsli vu_front_facing) */
    ICO_VU_NO_BESIDE = 8192, /* region test: no side bands, a triangle the rule drops stays
                              * dropped as on the PS2 (VU_RULE_CLIP_BESIDE off): a frame not
                              * wider than 4:3, a draw without facing (a grid, a mesh without
                              * winding marks: RdMeshRec.facingFrom), a pass whose pixel
                              * shader writes depth before it runs (the exact blend's _dstrov
                              * builds), ICO_RD_VU_BESIDE=0 */
    ICO_VU_CAMERA = 16384,   /* region test and particle window: the camera rule ([dev]
                              * region_rule = camera, the default; rd_replay_vu.c vuSource): a
                              * triangle the PS2's rule drops is drawn, GPU-clipped over the
                              * whole frame, when it faces the eye (one facing away keeps the
                              * drop), no card test, a sprite outside its x/y window drawn
                              * whole, in every preset and state (vu_common.hlsli
                              * vu_drop_fate) */
    ICO_VU_TWO_SIDED = 32768 /* with ICO_VU_CAMERA: a draw without facing data whose surfaces
                              * are open (a grid): its drops drawn whatever way they face */
};

/* The rule stage's lattice word (IcoVuCB.tri[3] of the zero build's draw,
 * vu_tri.hlsl vu_tri_zero with ICO_VU_ZERO=1; port/render/rd_vu_zero.h): a
 * corner's place in sixteenths of a texel of the bound target is
 * U = GS X (12.4) * sx + kx, V = GS Y * sy + ky, and the target's sample
 * points (its texel centres) are where U and V are both multiples of 16.
 *   bits 0..3   kx (the lattice's offset, 0..15)
 *   bits 4..7   ky
 *   bits 8..11  sx (texels per GS pixel, 1..15)
 *   bits 12..15 sy
 *   bit 16      1 (the word is never 0 when the test is asked for)
 * The triangle is grown by ICO_VU_ZERO_GROW sixteenths of a texel each way
 * before it is tested (the GPU's sub-pixel snap, at least 4 bits on every
 * API, moves a corner by under 1/16 texel; the float steps of the exact
 * viewport by under 2^-12) and at most ICO_VU_ZERO_SPAN sample points a
 * side are tested (a larger box is kept untested). */
#define ICO_VU_ZERO_ON (1u << 16)
#define ICO_VU_ZERO_GROW 2
#define ICO_VU_ZERO_SPAN 4

/* The native frame's constants (port/include/ico_frame.h ICO_FRAME_BASE_W,
 * ICO_FRAME_K_MAX, ICO_FRAME_W_MAX), for the shaders' side: the 4:3 width
 * the projection and the 2D layer are sized by, the widest frame as a
 * multiple of it, and its width in GS pixels.  rd_present_test
 * static-asserts they equal the header's. */
#define ICO_SH_FRAME_BASE_W 512
#define ICO_SH_FRAME_K_MAX 5
#define ICO_SH_FRAME_W_MAX 2560

/* The index value of an indexed VU draw: kick * 4 + corner (corner 0..2 =
 * vertex kick - 2 + corner); vertexOffset must be 0.  The values are dense:
 * a draw's span is about four times its mesh's vertices, far below the
 * 2^24 - 1 every Vulkan device takes (maxDrawIndexedIndexValue without
 * fullDrawIndexUint32).  Three mark bits used to ride in bits 28..30 of
 * the values the device drew, spans near 2^30, which a Mali GPU sizes a
 * draw's vertex storage by (issue 95); the marks are bytes in the stream
 * (ICO_VU_MARK_*). */
#define ICO_VU_INDEX(kick, corner) ((uint32_t)(kick) * 4u + (uint32_t)(corner))
/* The marks of a triangle k-2, k-1, k: one byte a kick k after the mesh's
 * vertices in the stream the draw binds (rd_mesh.c RdMeshRec.kickMark,
 * four a 32-bit word, sixteen a qword; IcoVuCB.mark says where), read by
 * vu_common.hlsli vu_kick_marks; a grid's JOINED is the draw's
 * (IcoVuCB.mark[1]).
 *   ICO_VU_MARK_JOINED  a triangle of a joined strip (one that shares a
 *                       vertex position with another strip of its mesh,
 *                       not its double-sided copy; rd_mesh.c
 *                       markJoinedStrips; prelit, lit and skinned meshes,
 *                       and every triangle of a grid of two strips or
 *                       more): not a card, so the region rule draws its
 *                       failing triangles clipped outside the out-of-the-box
 *                       state
 *   ICO_VU_MARK_HIDE    the content table (port/render/rd_content_hide.c,
 *                       rd_mesh.c markContentHidden): a triangle of a
 *                       listed artist trick, drawn nowhere
 *   ICO_VU_MARK_LATER   a triangle that overlaps an earlier triangle of its
 *                       mesh in the same plane (static prelit and lit
 *                       meshes; rd_mesh.c markLaterOverlaps), which
 *                       vu_later_out draws in front of it
 *   ICO_VU_MARK_FLIP    the triangle's corners k-2, k-1, k wind against its
 *                       front: its face, cross(b - a, c - a), points away
 *                       from the sum of its three normals (the EE's table
 *                       from the p2o strip records, every program: Packet.c,
 *                       RdVuMeshDesc.facing; else a lit or skinned stream's
 *                       own normals: rd_mesh.c markWinding), so its facing
 *                       on screen is the sign of the area of k-2, k-1, k,
 *                       reversed where the mark is set (vu_common.hlsli
 *                       vu_front_facing: the region rule's side bands,
 *                       docs/port/VU1_PROGRAMS.md "The winding mark").
 *                       Static prelit, lit and skinned meshes; a morph
 *                       keeps the creation's
 * A byte a kick holds eight; four are used. */
#define ICO_VU_MARK_JOINED 1u
#define ICO_VU_MARK_HIDE 2u
#define ICO_VU_MARK_LATER 4u
#define ICO_VU_MARK_FLIP 8u
#define ICO_VU_MARKS_PER_QW 16u
/* The kick and corner bits of an index value: what an older dump could
 * carry besides them were the three old mark bits (28..30), which its
 * lists never held (rd_dump.c writes RdMeshRec.index, the
 * unmarked list); the load masks and logs any it meets */
#define ICO_VU_INDEX_MASK 0x0FFFFFFFu
/* kick * 4 + corner below 2^28: the meshes rd_mesh.c marks have fewer
 * vertices */
#define ICO_VU_INDEX_KICK_LIMIT (1u << 26)
#define ICO_VU_PROBE_FIELDS 16
/* The vertex pre-pass's record (docs/port/RENDER.md, "The vertex
 * pre-pass"; vu_common.hlsli VU_REC_*): ICO_VU_REC_W texels a row of its
 * targets, ICO_VU_REC_PLANES planes of RGBA32_UINT, a texel a vertex in
 * each (ICO_VU_REC_BYTES a vertex) */
#define ICO_VU_REC_SHIFT 10u
#define ICO_VU_REC_W (1u << ICO_VU_REC_SHIFT)
#define ICO_VU_REC_PLANES 3u
#define ICO_VU_REC_BYTES (ICO_VU_REC_PLANES * 16u)
/* IcoVuCB.rec[3], the triangle stage's program rule (vu_common.hlsli
 * VU_TRI_*), above the clip mode the program uses (ICO_VU_CLIP_MASK):
 * the chain clip plane and the later mark (normal_c, normal_l), the
 * content table's HIDE mark tested (normal_c, normal_l) */
#define ICO_VU_TRI_CHAIN 4u
#define ICO_VU_TRI_HIDE 8u

_Static_assert(offsetof(IcoVuCB, mem) == 0, "vu mem");

_Static_assert(offsetof(IcoVuCB, draw) == 576, "vu draw");

_Static_assert(offsetof(IcoVuCB, batch) == 592, "vu batch");
_Static_assert(offsetof(IcoVuCB, strip) == 608, "vu strip");

_Static_assert(offsetof(IcoVuCB, ticks) == 624, "vu ticks");
_Static_assert(offsetof(IcoVuCB, mark) == 752, "vu mark");
_Static_assert(offsetof(IcoVuCB, rec) == 768, "vu rec");
_Static_assert(offsetof(IcoVuCB, lo) == 784, "vu lo");
_Static_assert(offsetof(IcoVuCB, hi) == 800, "vu hi");
_Static_assert(sizeof(IcoVuCB) == 832, "VuCB size");

_Static_assert(sizeof(IcoVuBoneCB) == 3840, "VuBoneCB size");

#endif

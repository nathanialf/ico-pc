// box_fixed.hlsli: the area box above 1x (common.hlsli GS_RS_BOX) over a
// window of taps of a fixed size at immediate offsets from one base texel,
// the rows written out: no loop, no branch and no address arithmetic
// between the loads (each Load an OpImageFetch with ConstOffset; DXC's
// SPIR-V needs the offsets as literals, not unrolled loop counters).  For
// any lean entry that reduces a scaled target to a smaller one by the box
// on both axes (fx_sprite.hlsl fx_box9x13_ps: the glow's WORK2 into WORK0;
// the softening's SCENE into AA0 can include it for its own entries).
//
// The window's taps past an axis's count weigh 0 (gs_box_w is 0 outside
// [lo, hi)), so with every tap of the window read at its own texel (no
// addressing changes it: the caller draws only fragments whose window lies
// where the addressing is the identity) the sum, each row's rounding R' =
// (16 R + Dx / 2) / Dx and the column's t = (sum(wy R') + 8 Dy) / (16 Dy)
// are the loops' own integers: the same bytes as fx_sprite_texel's.
//
// The includer defines, before each use:
//   GS_BOX_LOAD(DX, DY)  the texel at offset (DX, DY) from its base, a uint4
//                        0..255 after TEXA (an RGBA32 source: as it is)
// and has in scope: uint4 sum (the column's), uint wx[N] (the x weights of
// the window's taps 0 .. N - 1), uint divx (Dx), int loy, hiy (the y box in
// 32nds) and int firstY (the window's first row's texel).  Offsets stay in
// Vulkan's guaranteed -8 .. 7.
#ifndef BOX_FIXED_HLSLI
#define BOX_FIXED_HLSLI

#define GS_BOX_TAP(DX, DY, K) row += GS_BOX_LOAD(DX, DY) * wx[K];
// row J of the window ends: its R' times its y weight
#define GS_BOX_ROW_END(J)                                                                          \
    sum += ((row * 16u + divx / 2u) / divx) * uint(gs_box_w(loy, hiy, firstY + J));

// a row of 9 taps (offsets -4 .. 4 across), at y offset DY, window row J
#define GS_BOX_ROW9(DY, J)                                                                         \
    {                                                                                              \
        uint4 row = uint4(0u, 0u, 0u, 0u);                                                         \
        GS_BOX_TAP(-4, DY, 0) GS_BOX_TAP(-3, DY, 1) GS_BOX_TAP(-2, DY, 2)                          \
        GS_BOX_TAP(-1, DY, 3) GS_BOX_TAP(0, DY, 4) GS_BOX_TAP(1, DY, 5) GS_BOX_TAP(2, DY, 6)       \
        GS_BOX_TAP(3, DY, 7) GS_BOX_TAP(4, DY, 8) GS_BOX_ROW_END(J)                                \
    }

// 9 x 13 taps (steps up to 257 x 385 in 32nds: the Pixel 4 XL's glow,
// WORK2 at 3.75 x 3.214 into WORK0, 240 x 360): the base the window's
// (4, 6)th texel, offsets -4 .. 4 by -6 .. 6
#define GS_BOX_WINDOW_9X13                                                                         \
    GS_BOX_ROW9(-6, 0) GS_BOX_ROW9(-5, 1) GS_BOX_ROW9(-4, 2) GS_BOX_ROW9(-3, 3)                    \
    GS_BOX_ROW9(-2, 4) GS_BOX_ROW9(-1, 5) GS_BOX_ROW9(0, 6) GS_BOX_ROW9(1, 7)                      \
    GS_BOX_ROW9(2, 8) GS_BOX_ROW9(3, 9) GS_BOX_ROW9(4, 10) GS_BOX_ROW9(5, 11)                      \
    GS_BOX_ROW9(6, 12)
#define GS_BOX_9X13_NX 9
#define GS_BOX_9X13_NY 13
#define GS_BOX_9X13_BX 4
#define GS_BOX_9X13_BY 6

#endif

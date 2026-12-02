/* rd_snap_tile.h: the shadow composites over the live tiles on DATE's
 * snapshot path (port/render/rd_snap_tile.c; docs/port/RENDER_POST.md "The
 * shadow tiles on the snapshot path").
 *
 * What.  On a device where DATE takes the R8 snapshot (the Adreno, Mali and
 * Apple classes; RdProfile.dateStencil off), the shadow's three composites
 * are full-target sprites over the volumes' box (rd_shadow_box.c), and on the
 * frames where the volumes sweep the picture the box is the whole target
 * while the shadow that lands covers a few hundredths of it (SHADOW8's model
 * over the rc47 dumps: dark-835 3 %, room3-shot 17 %, lamps-volume-629 16 %
 * of the picture passing a composite's alpha test, the box 100 %).  Every
 * fragment of the box runs the composite's entry (the snapshot's load, the
 * level's sample, the alpha test's discard).  Here the composite's pass
 * (SCENE with its depth and stencil attached) first writes 0 into the
 * stencil's bit 7 over the target (RD_STENCIL_TILE_CLEAR7, date_clear_ps:
 * no output), then 1 under one quad for each live texel of the composite's
 * level's tile mask (rd_shadow_tile.c's masks, shadow_tile_mask_ps, copied
 * into a vertex buffer: snap_tile_quad_vs, one instance a mask texel, a dead
 * texel's quad without area; RD_STENCIL_TILE_LIVE7), and the composite's
 * passes test bit 7 (RD_STENCIL_TILE_TEST7) through an entry with early
 * fragment tests (snap_tile_comp_ps: sprite_straight_date_gt_ps's statements
 * under [earlydepthstencil]), so the fragments outside the live tiles are
 * dropped before the entry runs.
 *
 * Exact.  A pixel outside every live quad: its UV under the composite's map
 * (rd__shadow_tile_affine, the map shadow_tile_mark_ps reads) lies in a dead
 * mask block, the quads being that map's inverse over each live block one
 * level texel and two target texels wider each side (a clamped axis's edge
 * blocks reaching every UV past the level's edge, a repeated axis's copies
 * each drawn); rd_shadow_tile.c's proof then holds: every level texel the
 * composite's bilinear taps can read there holds alpha 0, As is 0, the
 * composite's alpha test fails and AFAIL KEEP writes nothing, so the
 * stencil's cull writes the same nothing.  A pixel under a live quad (bit 7
 * 1, by this composite's quads or an earlier composite's in the same pass):
 * the composite's own geometry, interpolation and statements, the depth and
 * stencil tests early instead of late, which no write of the composite (no
 * Z write, no stencil write) can tell apart.  Bit 7 is read by TEST7 alone
 * and written by CLEAR7 and LIVE7 alone; bits 0-6 are neither (the count's
 * six and DATE's stencil bit, which the snapshot path does not take).  So
 * every target is the same bytes.
 *
 * Where.  Vulkan with DATE by the snapshot, the composite's pass with SCENE's
 * single-sampled depth and stencil attached and writable (not a pass the DATE
 * cut began without the depth, not the MSAA epoch), one sprite, a mask of
 * its level this replay (the masks drawn before the composites' pass: the
 * first composite of a replay draws them all).  On in a release candidate
 * where its start-up self-test passed (RD_SNAP_TILE_DEFAULT), off in a
 * release and after a lost start (ICO_LOSS_ROW).  ICO_RD_SNAP_TILE=0|1|
 * sabotage (tests only: no setting, no config key); the rc bench's row
 * draws the composites whole (rd__snap_tile_force).
 *
 * The self-test (rd__snap_tile_selftest, rd_start_checks.c
 * RD_CHECK_SNAP_TILE, appended last): rd_shadow_tile.c's frame (a ground
 * whose top half's alpha MSB is set, one volume's count, SHADOW0 from it,
 * one composite under DATE DATM 0 from SHADOW0, a later DATE DATM 1 sprite)
 * at SCENE's size, the DATE cut held off so the composite's pass keeps the
 * depth; its pipelines named by a gathering replay and made first; replayed
 * with the tiles off and on, MSAA held off; SCENE read back whole and
 * compared byte for byte; the on replay must have drawn the composite over
 * the live tiles of a mask with dead texels.  Sabotage: the quads drawn half
 * the mask away from their blocks (live texels' pixels culled: the bytes
 * differ, the self-test refuses). */
#ifndef ICO_RD_SNAP_TILE_H
#define ICO_RD_SNAP_TILE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct Replay;
struct DrawSetup;

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_SNAP_TILE_DEFAULT                                                                       \
    0 /* off: on the Adreno 640 it cost 4 to 31 ms a picture (rc62: its row -3.9 to -30.9), 68 thousand instanced quads a composite */
#else
#define RD_SNAP_TILE_DEFAULT 0
#endif

#define RD_SNAP_TILE_COMP_NAME "snap_tile_comp_ps"
#define RD_SNAP_TILE_QUAD_NAME "snap_tile_quad_vs"
/* the copies of a repeated axis one composite may reach, each axis */
#define RD_SNAP_TILE_COPIES 4
/* the quad's margins: level texels about its block, target texels about the
 * span (snap_tile.hlsl takes the same) */
#define RD_SNAP_TILE_TEX_PAD 1
#define RD_SNAP_TILE_PIX_PAD 2

/* why a composite on the snapshot path was drawn whole (the 10 s line,
 * --stats) */
enum {
    RD_SNT_WHY_NONE = 0, /* over the live tiles */
    RD_SNT_WHY_OFF,      /* ICO_RD_SNAP_TILE=0, a release's default, the loss ladder, the bench */
    RD_SNT_WHY_BACKEND,  /* not Vulkan */
    RD_SNT_WHY_TEST,     /* its self-test has not passed */
    RD_SNT_WHY_MASK,     /* no mask of its level this replay (a pass open, not made, its wrap) */
    RD_SNT_WHY_FORM,     /* not one sprite, a degenerate map, too many copies */
    RD_SNT_WHY_DEPTH,    /* its pass without SCENE's writable single-sampled depth and stencil */
    RD_SNT_WHY_PIPE,     /* its quads' or clear's pipeline, or the mask's buffer, not made */
    RD_SNT_WHY_COUNT
};

const char *rd__snap_tile_why_text(int why);
/* the gate, pure: asked, Vulkan, the self-test (0 not run, 1 passed, 2 not) */
int rd__snap_tile_why(int asked, int vulkan, int test);
/* ICO_RD_SNAP_TILE's word: -1 none, 0, 1, 2 sabotage (NULL: the
 * environment's, read once) */
int rd__snap_tile_env(const char *env);
bool rd__snap_tile_asked(void);
bool rd__snap_tile_on(void);
/* the rc bench's variant: -1 none, 0 off, 1 on */
void rd__snap_tile_force(int v);
/* 0 not run, 1 passed, 2 failed or not run with a reason; *words its words */
int rd__snap_tile_test_state(const char **words);

/* The quads' span on one axis (snap_tile_quad_vs's arithmetic in C, for
 * the tests): the target pixel edges [*p0, *p1) a quad of mask block b
 * covers under the map u = x a + c (x the pixel's centre), the block's
 * level texels [b B, min((b + 1) B, size)) at copy offset base, widened by
 * RD_SNAP_TILE_TEX_PAD texels (a clamped axis's first and last blocks
 * reaching every UV past the level's edge), then by RD_SNAP_TILE_PIX_PAD
 * pixels, clamped to [-4, tsize + 4]; false when a is 0 */
bool rd__snap_tile_span(float a, float c, uint32_t b, uint32_t B, uint32_t blocks, uint32_t size,
                        float base, bool repeat, uint32_t tsize, float *p0, float *p1);
/* the copies [*k0, *k1] of a repeated axis of size the map u = x a + c
 * reaches over target pixels [0, tsize] (one level texel and a block more
 * each side); false past RD_SNAP_TILE_COPIES */
bool rd__snap_tile_copies(float a, float c, uint32_t size, uint32_t B, uint32_t tsize, int *k0,
                          int *k1);

/* rd_replay.c doScreen after rd__shadow_tile_prepare: a boxed composite on
 * the snapshot path drawn over the live tiles (the masks drawn and copied
 * first, once a replay): ds->snapTile, r->snapTileNow */
void rd__snap_tile_prepare(struct Replay *r, struct DrawSetup *ds, const RdScreenVtx *v,
                           uint32_t n);
/* rd_replay.c bindDrawEx, its pass begun: bit 7 cleared (once a pass) and
 * set under this composite's live quads; false: drawn whole */
bool rd__snap_tile_take(struct Replay *r, const struct DrawSetup *ds);
/* rd_replay.c expandPasses: a composite's pass as drawn over the live
 * tiles (the stencil test of bit 7; a key without the depth unchanged) */
void rd__snap_tile_test_key(RdPipeKeyInt *k);
/* rd_sprite_straight.c rd__sstr_turn: the composite's straight-line key
 * over the live tiles turned to its early twin where made */
void rd__snap_tile_comp_turn(RdPipeKeyInt *k);

/* rd_start_checks.c RD_CHECK_SNAP_TILE: true when passed or not asked */
bool rd__snap_tile_selftest(void);
/* one frame of the self-test (the tests: variant 0 a shadow in a corner, 1
 * shadows at the frame's edges, 2 no shadow); words its verdict */
bool rd__snap_tile_selftest_variant(int variant, char *words, size_t size);
/* rd_shadow_tile.c rd__shadow_tile_shutdown: the buffers and modules let
 * go, the verdict forgotten (the next renderer runs its own) */
void rd__snap_tile_shutdown(void);

/* the lines: the 10 s block's (rd_lamps.c), the --stats words */
void rd__snap_tile_line(void);
void rd__snap_tile_text(char *out, size_t size);
/* the run's counts (the tests): composites over the live tiles, drawn
 * whole, the quads' instances drawn */
void rd__snap_tile_counts(uint64_t *taken, uint64_t *kept, uint64_t *instances);

#ifdef __cplusplus
}
#endif

#endif

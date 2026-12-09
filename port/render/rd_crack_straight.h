/* rd_crack_straight.h: the crack fill's inside by straight-line entries of
 * its own, one a reach (port/render/rd_crack_straight.c;
 * port/shaders/crack_straight.hlsl; docs/port/RENDER_PERF_2.md,
 * "Straight-line entries").
 *
 * Why.  On the Pixel 4 XL (Adreno 640, Enhanced, SCENE 3042 x 1440) the
 * forms that won were larger but lost their loops and branches; the crack
 * fill (1 x SCENE a picture, its whole effect 2.9 to 5.4 ms on rc40's play
 * frames) runs crack_fill_ps there: 154 conditional branches (U 25, P 67, D
 * 62), 318 blocks, 29 fetches none at a constant offset, five at a
 * coordinate from a load, counted from the pinned DXC's SPIR-V.  The phone
 * takes the general shader at every scale it runs: a reach of 2 x 2 in play
 * (3.75 x 3.214) and 3 x 2 on the frames 512 GS pixels wide (the logo and
 * the title, 5.938 x 2.512: "crack fill: the general shader (crack_fill_ps)
 * (scale 5.938x2.512, reach 3x2 texels)"), since crack_fill1_ps takes only
 * a reach of at most 1; its two-gather early test runs at 2 x 2 only.
 *
 * What.  Two entries (crack_straight.hlsl), each crack_at for one reach with
 * every depth read a Load at a constant offset, the loops unrolled, every
 * test a select: one branch left, the early leave (no texel in front of the
 * texel near enough on either axis: its own snapshot texel at once), which
 * measured as a win on the phone (off: +1.7 to +2.9 ms):
 *   crack_straight_22_ps  the reach 2 x 2 (5 blocks, 1 branch, 15 fetches,
 *                         13 at a constant offset)
 *   crack_straight_32_ps  the reach 3 x 2 (5 blocks, 1 branch, 19 fetches,
 *                         17 at a constant offset)
 * The gate (rd__crack_straight_why): the fill's own key (crack_fill_ps's,
 * no depth attachment, one sample), the DrawCB's reach the entry's, the
 * texel at its own column (DrawCB.param.w 0: not a held fill's border
 * block), the mode COPY with EARLY (the swap; KEEP_A read in the entry,
 * GATHER the same verdict).  The entry draws the texels R + 1 or more from
 * every edge on each axis of reach R (rd__crack_straight_inside: every tap
 * of crack_at inside the depth, where crack_depth is the Load itself) under
 * a scissor; crack_fill_ps draws the rest under scissors in the same pass.
 *
 * Exact.  A start-up self-test (rd__crack_straight_selftest, run at the end
 * of the fill's own, rd__crack_swap_selftest) makes the modules (nothing of
 * them exists on the device before it), then draws the fill three times
 * into one target over a depth of near blocks, a farther surface and holes
 * (runs of every length up to the reach and past it): crack_fill_ps whole,
 * the split, crack_fill_ps whole again; per entry three modes (the phone's
 * COPY KEEP_A EARLY GATHER, COPY EARLY, COPY KEEP_A EARLY) at the reaches of
 * the Pixel 4 XL's scales (3.75 x 3.214: 2 x 2; 5.938 x 2.512: 3 x 2); every
 * byte compared; the inside must hold texels.  Default on (exact) on every
 * backend whose shader table holds the modules; off for a start after a lost
 * one (ICO_LOSS_ROW).  ICO_RD_CRACK_STRAIGHT=0|1|sabotage (the tests'
 * switch, no config key): sabotage draws the split's inside with KEEP_A the
 * other way, so the test must refuse. */
#ifndef PORT_RENDER_RD_CRACK_STRAIGHT_H
#define PORT_RENDER_RD_CRACK_STRAIGHT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

#ifndef RD_CRACK_STRAIGHT_DEFAULT
#define RD_CRACK_STRAIGHT_DEFAULT 1
#endif

enum { RD_CRS_22 = 0, RD_CRS_32, RD_CRS_COUNT };

#define RD_CRS_22_NAME "crack_straight_22_ps"
#define RD_CRS_32_NAME "crack_straight_32_ps"

/* crack_fill_ps's mode bits the gate reads (blit.hlsl, rd_crack_fill.c) */
#define RD_CRS_MODE_COPY 1u
#define RD_CRS_MODE_KEEP_A 2u
#define RD_CRS_MODE_EARLY 4u

/* why a fill crack_fill_ps drew was not split (the 10 s line, --stats) */
enum {
    RD_CRS_WHY_NONE = 0, /* its inside drawn by a straight-line entry */
    RD_CRS_WHY_OFF,    /* ICO_RD_CRACK_STRAIGHT=0, the default 0, the bench's variant, the ladder */
    RD_CRS_WHY_TEST,   /* its self-test has not passed (or its module is not in the table) */
    RD_CRS_WHY_KEY,    /* not the fill's own key (a depth attachment, a multisampled pass) */
    RD_CRS_WHY_MODE,   /* not COPY with EARLY (the snapshot copied, the early leave off) */
    RD_CRS_WHY_REACH,  /* no entry for the draw's reach */
    RD_CRS_WHY_OFFSET, /* a held fill's border block (the test at another column) */
    RD_CRS_WHY_INSIDE, /* no texel R + 1 from every edge inside the scissor */
    RD_CRS_WHY_PIPE,   /* its pipeline not made */
    RD_CRS_WHY_COUNT
};

const char *rd__crack_straight_why_text(int why);
const char *rd__crack_straight_entry_name(int e);
/* the slot of entry e (RD_FS_CRACK_STRAIGHT_22, RD_FS_CRACK_STRAIGHT_32) */
int rd__crack_straight_fs(int e);
/* the entry name of a slot of this file, else NULL (rd_pipeline.c keyFsName) */
const char *rd__crack_straight_fs_name(int fs);

/* ICO_RD_CRACK_STRAIGHT: -1 unset, 0, 1, 2 sabotage; env NULL reads the
 * environment, else parses env */
int rd__crack_straight_env(const char *env);

/* the entry for a reach of rx x ry texels, -1 none; its reach */
int rd__crack_straight_of(uint32_t rx, uint32_t ry);
void rd__crack_straight_reach(int e, uint32_t *rx, uint32_t *ry);

/* the gate on the key and the DrawCB, pure: RD_CRS_WHY_NONE with *e set */
int rd__crack_straight_why(const RdPipeKeyInt *k, const struct IcoDrawCB *cb, int *e);

/* the texels entry e draws of a w x h target inside the scissor sc: R + 1
 * or more from every edge on each axis; false when none.  Pure. */
bool rd__crack_straight_inside(int e, uint32_t w, uint32_t h, RhiRect sc, RhiRect *in);

/* rd_crack_fill.c fullscreenAt, in place of its draw: the pipeline of key k
 * set and frame, draw and g bound, the scissor sc set over a w x h target.
 * Where a straight-line entry takes the fill, the rest drawn by the bound
 * pipeline under scissors, the inside by the entry, sc set again, true;
 * else nothing drawn, false (the caller draws as before).  Only the fills
 * of crack_fill_ps are counted. */
bool rd__crack_straight_draw(RhiCommandList cl, const RdPipeKeyInt *k, const struct IcoDrawCB *cb,
                             uint32_t w, uint32_t h, RhiRect sc, RdUniform frame, RdUniform draw,
                             RhiBindGroup g);

/* the twins of crack_fill_ps's keys in out[0, n0), where on */
uint32_t rd__crack_straight_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);

/* entry e in force: asked, its module made, its self-test passed */
bool rd__crack_straight_on(int e);
/* the bench's switch for both entries: 0 off, 1 on (behind the self-test),
 * -1 back to the environment's and the default */
void rd__crack_straight_force(int v);

/* rd_crack_fill.c: init (nothing on the device), the self-test (the modules
 * made there), the 10 s line, shutdown */
void rd__crack_straight_init(void);
bool rd__crack_straight_selftest(void);
void rd__crack_straight_line(void);
void rd__crack_straight_shutdown(void);
/* 0 not run, 1 passed, 2 failed or not run with a reason; the words */
int rd__crack_straight_test_state(const char **words);

/* the run's: fills split, seen (drawn by crack_fill_ps), the texels by the
 * entries and beside them, the last reason one was not split */
void rd__crack_straight_counts(uint64_t *taken, uint64_t *seen, uint64_t *inTexels,
                               uint64_t *restTexels, int *lastWhy);
/* the tool's --stats line: "crack straight on|off (self-test WORDS): T of S
 * split (22: A, 32: B), I texels by the entries, R beside them by
 * crack_fill_ps[; last kept whole: WHY]" */
void rd__crack_straight_text(char *out, size_t size);

/* a module made again from its OpenGL ES text with its constant-offset
 * fetches written as texelFetch(P + offset) (RHI_TEXT_FIX_FETCH), put in
 * *slot, the pipelines of fs made again with it, the old module destroyed;
 * false where not OpenGL ES or not made (the old one kept): the self-tests'
 * retry where they failed with the texts as written */
bool rd__refetch_module(const char *name, RhiShader *slot, uint8_t fs);

#ifdef __cplusplus
}
#endif

#endif

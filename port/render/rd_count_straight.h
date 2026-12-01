/* rd_count_straight.h: the shadow count in one draw by a fixed window of
 * stencil gathers (port/render/rd_count_straight.c; port/shaders/
 * shadow_count_straight.hlsl; docs/port/WORK_BUFFERS.md, "The shadow count by
 * a fixed window").
 *
 * What list 3 draws on the Pixel 4 XL (the rc47 frames, the log's start-up
 * lines, rd_shadow_one.c): the volumes by date_clear_ps in SCENE's open pass,
 * the count at the GS size (816 x 448) by shadow_count_ps over the volumes'
 * box, the three levels at the PS2's sizes and the three composites over
 * theirs by sprite_straight_tex_ps and sprite_straight_date_gt_ps (one
 * SPIR-V block each, no loop).  The count's entry is the list's one module
 * with loops: two over the box's rows and columns (3.73 x 3.21 stencil
 * texels a GS pixel there, its gathers two rows at a time), a branch a
 * texel (m != 0) and one more a run of equal m: 3,553 SPIR-V words, 100
 * blocks, 42 conditional branches.  Its pass measured -1.65 to -3.45 ms on
 * the frames whose volumes' box is most of the picture (the rc47 bench's
 * "list 3: the shadow count's pass not drawn" on the title's dark picture
 * and the first room) against about 0 on the frames whose box is small.
 *
 * What.  shadow_count_straight3_ps .. shadow_count_straight6_ps: the same
 * pass, DrawCB, FrameCB, bindings and target as shadow_count_ps; the sum over
 * a fixed N x N window from the box's first texel (N at least floor(f) + 2 on
 * both axes, f the scale), the stencil by (N + 1) / 2 squared gathers at
 * constant offsets, each term's weight its overlap inside the box and +0.0
 * past it, each term's table texel loaded: one block, no branch.
 *
 * Exact (the shader's header): the same terms in the same order, each extra
 * term +0.0, which leaves the sum as it is.  The start-up self-test replays
 * the shadow count's own band frame on SCENE at its size and scale three
 * times (shadow_count_ps, the window, shadow_count_ps) and compares the
 * count byte for byte.
 *
 * Defaults: on in a release candidate (ICO_RC_TOOLS) behind its self-test,
 * off in a release (no device-table column); off for a start after a lost
 * one (ICO_LOSS_ROW).  ICO_RD_COUNT_STRAIGHT=0|1|sabotage (the tests' word,
 * no config key); sabotage draws the self-test's window arm with the box's
 * rows a sixteenth taller, so it must refuse.  The rc bench's row draws the
 * count the other way (rd_bench.c RD_BENCH_S_COUNT_STRAIGHT). */
#ifndef PORT_RENDER_RD_COUNT_STRAIGHT_H
#define PORT_RENDER_RD_COUNT_STRAIGHT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_COUNT_STRAIGHT_DEFAULT 1
#else
#define RD_COUNT_STRAIGHT_DEFAULT 0
#endif

/* the windows: 3 to 6 texels a side */
#define RD_CST_MIN 3
#define RD_CST_MAX 6
#define RD_CST_ENTRIES (RD_CST_MAX - RD_CST_MIN + 1)

/* why a count kept shadow_count_ps (the 10 s line, --stats) */
enum {
    RD_CST_WHY_NONE = 0, /* by the window */
    RD_CST_WHY_OFF,      /* off, the bench, the self-test failed or not run */
    RD_CST_WHY_SCALE,    /* a scale no window holds (5 or more texels a GS pixel) */
    RD_CST_WHY_FORM,     /* the loads in force, or the stencil not in the view's red channel */
    RD_CST_WHY_PIPE,     /* the entry's pipeline missing */
    RD_CST_WHY_COUNT
};

const char *rd__count_straight_why_text(int why);

/* pure: the window (3 to 6) that holds every box of fx x fy texels, 0 none */
int rd__count_straight_window(float fx, float fy);
/* pure: the gate over the count's DrawCB (rd__shadow_reduce_cb's words, the
   stencil channel in mode[0], the loads in mode[1]); RD_CST_WHY_NONE with
   *n the window, else the reason */
int rd__count_straight_why(const struct IcoDrawCB *cb, int *n);

/* ICO_RD_COUNT_STRAIGHT: -1 unset, 0, 1, 2 sabotage */
int rd__count_straight_env(void);
bool rd__count_straight_asked(void);
/* asked (or the bench's variant) and the self-test passed */
bool rd__count_straight_on(void);
/* the bench: 0 off, 1 on (behind the self-test), -1 back */
void rd__count_straight_force(int v);
int rd__count_straight_test_state(const char **words);

/* the entries' slots and names (rd_pipeline.c keyFsName) */
const char *rd__count_straight_fs_name(uint32_t fs);

/* rd_shadow_one.c, the count's draw at its GS size: *key and *pipe
   (shadow_count_ps's) turned to the window's entry where the gate takes cb
   and its pipeline is made; cb may be changed (the self-test's sabotage
   arm); counted either way */
void rd__count_straight_pick(struct IcoDrawCB *cb, RdPipeKeyInt *key, RhiPipeline *pipe);

void rd__count_straight_init(void);
void rd__count_straight_shutdown(void);
/* rd_start_checks.c RD_CHECK_COUNT_STRAIGHT: its modules made and drawn there */
bool rd__count_straight_selftest(void);

void rd__count_straight_line(void);
/* --stats (rd_replay_tool.c) */
void rd__count_straight_text(char *out, size_t size);
void rd__count_straight_counts(uint64_t *taken, uint64_t *kept);

#ifdef __cplusplus
}
#endif

#endif

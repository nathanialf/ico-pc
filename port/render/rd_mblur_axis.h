/* rd_mblur_axis.h: the motion blur's inside with its texel's sample point
 * read from a table the CPU proves (port/render/rd_mblur_axis.c;
 * port/shaders/mblur_axis.hlsl; docs/port/RENDER_PERF_2.md, "The motion
 * blur's axis table").
 *
 * Why.  On the Pixel 4 XL (Adreno 640, Enhanced, SCENE 3040 x 1440) the
 * motion blur's one full-target draw costs 3.5 to 4.5 ms on every fixed
 * frame of the rc bench (the row "the motion blur's draw not drawn, its swap kept",
 * 12 of 12 agreeing; "the motion blur off" the same, so the swap is free),
 * where the adreno probes price a full-target draw with one point load or one
 * bilinear tap at 0 to 1.4 ms.  The rows that change the draw's fetches
 * (three gathers for four loads, one load for four, no DISPLAY read) move
 * it by less than the noise; its arithmetic is the rest.  fx_mblur_lean_ps
 * (rd_post_lean.c) took the GS bilinear and the blend into floats; about
 * half its body is left in the texel's position: a divide by the target's
 * scale, floors, rounds, gs_div_trunc_rcp's integer multiply and remainder
 * step on each axis, the source's scale and crop.
 *
 * What.  Each axis of that position depends on its own coordinate alone
 * (the sprite is a rectangle): the sample point's c.x (sixteenths of a
 * DISPLAY texel, less 8) is a function of the column, c.y of the row.
 * rd__mblur_axis_table computes both over the inside the straight-line
 * entry takes, from the DrawCB and the bound FrameCB, every float step held
 * a margin away from its rounding edge (else the table is refused), and the
 * replay uploads it at the next picture's start into AXIS, an RGBA8 texture
 * of 4096 x 2 (row 0 by column, row 1 by row; low byte R, high byte G).
 * fx_mblur_axis_ps reads the two and computes fx_mblur_lean_ps's float
 * bilinear and lerp on them: no divide, no integer multiply, no round.  Its
 * group is rd's group of three textures (layoutTex3: t1 DISPLAY, t2 the
 * snapshot, t3 AXIS).  The gate: fx_mblur_lean_ps's (rd__post_lean_why:
 * the straight-line entry's own, RGBAQ 128 128 128 128, FIX at most 128),
 * the table proven, every value below 65536 and every index below 4096.
 * A draw whose table is not yet in AXIS (the first picture with these words)
 * keeps the inside's entry for that picture; the table goes up with the next
 * picture's uploads (rd__mblur_axis_upload), outside every pass.
 *
 * Exact.  The table's integers are the ones fx_mblur_ps computes at every
 * texel of the inside: each float step's error bound (the divide's 2.5 ulp,
 * one ulp each for the subtraction, the product and the add) is below the
 * distance to the floor's edge that the CPU requires, the rounds of exact
 * products are RoundEven's (nearbyint), the other products are required a
 * 128th away from a half, the division is C's truncation (gs_div_trunc_rcp
 * proves itself equal to it over the operands the CPU admits).  A start-up
 * self-test (its own check, RD_CHECK_MBLUR_AXIS, the last of the start)
 * makes the module and AXIS, then draws the motion blur three times into
 * one random destination (fx_mblur_ps whole; the split, fx_mblur_axis_ps
 * over the inside with the table, fx_mblur_ps beside it; fx_mblur_ps whole
 * again) at SCENE's own size with DISPLAY's when both are made, at the
 * play's 3040 x 1440 for the GS's 816 x 448 and at 2x, three DrawCB forms
 * each, and compares every byte.  On in a release candidate (ICO_RC_TOOLS),
 * off in a release; off for a start after a lost one (ICO_LOSS_ROW).
 * ICO_RD_MBLUR_AXIS=0|1|sabotage (the tests' word, no config key):
 * sabotage moves the self-test's table one DISPLAY texel along x, so it
 * must refuse.  The rc bench's row draws the inside by the entry it
 * replaces instead (rd_bench.c RD_BENCH_S_MBLUR_AXIS). */
#ifndef PORT_RENDER_RD_MBLUR_AXIS_H
#define PORT_RENDER_RD_MBLUR_AXIS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_fx_straight.h" /* RdFxsView */
#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

#ifndef RD_MBLUR_AXIS_DEFAULT
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_MBLUR_AXIS_DEFAULT 1
#else
#define RD_MBLUR_AXIS_DEFAULT 0
#endif
#endif

#define RD_MBA_NAME "fx_mblur_axis_ps"
/* AXIS: 4096 texels by 2 rows, RGBA8 */
#define RD_MBA_W 4096u

/* why an inside the straight-line unit took kept its entry (the 10 s line,
 * --stats) */
enum {
    RD_MBA_WHY_NONE = 0, /* the inside drawn by fx_mblur_axis_ps */
    RD_MBA_WHY_OFF,      /* ICO_RD_MBLUR_AXIS=0, a release's default, the bench, the ladder */
    RD_MBA_WHY_TEST,     /* its self-test has not passed (or no module, no AXIS) */
    RD_MBA_WHY_GATE,     /* fx_mblur_lean_ps's gate refused the DrawCB */
    RD_MBA_WHY_FRAME,    /* the bound FrameCB not seen made */
    RD_MBA_WHY_PROOF,    /* a float step within its margin of a rounding edge, an operand
                            outside the division's proof */
    RD_MBA_WHY_SIZE,     /* an index at 4096 or more, a value outside 0..65535 */
    RD_MBA_WHY_WAIT,     /* the table goes up with the next picture's uploads */
    RD_MBA_WHY_SOURCE,   /* the source texture not noted, or no group of three textures */
    RD_MBA_WHY_PIPE,     /* its pipeline not made */
    RD_MBA_WHY_COUNT
};

const char *rd__mblur_axis_why_text(int why);

/* ICO_RD_MBLUR_AXIS: -1 unset, 0, 1, 2 sabotage; env NULL reads the
 * environment, else parses env */
int rd__mblur_axis_env(const char *env);

/* ------------------------------------------------------------- pure parts */

/* One axis of the texel's sample point, as fx_mblur_ps computes it: the GS
 * position origin 16 rounded plus floor(((p + 0.5 + vpo) / ts - 0.5) 16 +
 * 0.5); U = t0 + (X - p0) (t1 - t0) / (p1 - p0) truncated; RoundEven(U s)
 * less crop16 less 8 */
typedef struct RdMbaAxis {
    float origin, ts, vpo;
    int32_t p0, p1, t0, t1;
    float s;
    int32_t crop16;
} RdMbaAxis;

/* c of destination texel p on axis a; false when a step is not proven (the
 * float steps' margins, the division's operands) */
bool rd__mblur_axis_c(const RdMbaAxis *a, uint32_t p, int32_t *c);
/* fx_mblur_ps's crop16, round(scale.z tex.z 16); false when not proven */
bool rd__mblur_axis_crop16(float scaleZ, float texZ, int32_t *crop16);
/* the two axes of a DrawCB and a FrameCB's view; false when the crop is not
 * proven */
bool rd__mblur_axis_axes(const struct IcoDrawCB *cb, const RdFxsView *v, RdMbaAxis *x,
                         RdMbaAxis *y);
/* the table of the inside in (RD_MBA_W x 2 RGBA8 texels into out, the rest
 * 0): RD_MBA_WHY_NONE, or PROOF / SIZE with the axis (0 x, 1 y) and the
 * texel in *axis, *at.  shiftX moves every c.x (the self-test's sabotage) */
int rd__mblur_axis_table(const struct IcoDrawCB *cb, const RdFxsView *v, RhiRect in, int32_t shiftX,
                         uint8_t *out, int *axis, int32_t *at);

/* ------------------------------------------------------------ the replay */

/* rd_replay.c doBlurSpriteDraw: the texture the motion blur's draw reads
 * (t1), before rd__fx_straight_draw */
void rd__mblur_axis_note_src(RhiTexture src);
/* rd_fx_straight.c, where its motion blur entry takes the inside (in): kb,
 * pb and *gIn the inside's key, pipeline and group.  Where the unit is on,
 * the gate takes cb and the table of these words is in AXIS, they become
 * fx_mblur_axis_ps's and its group of three textures, true; else they are
 * left (a new table noted for the next picture's uploads) and false.  Every
 * call counted (seen) */
bool rd__mblur_axis_pick(const struct IcoDrawCB *cb, const RdFxsView *v, RhiRect in,
                         const RdTargetRec *tc, RdPipeKeyInt *kb, RhiPipeline *pb,
                         RhiBindGroup *gIn);
/* rd_upload.c, with the picture's other uploads outside every pass: the
 * table noted by the last pick copied into AXIS */
void rd__mblur_axis_upload(void);
/* the ring bytes that upload takes (rd_upload.c rd__estimate_ring), 0 none waiting */
uint64_t rd__mblur_axis_ring_bytes(void);

/* the twins of fx_straight_mblur_ps's keys in out[0, n0), where on */
uint32_t rd__mblur_axis_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);
/* the entry a slot of this file names, NULL none */
const char *rd__mblur_axis_fs_name(int fs);

bool rd__mblur_axis_on(void);
/* the bench's switch: 0 off, 1 on (behind the self-test), -1 back to the
 * environment's and the default */
void rd__mblur_axis_force(int v);

/* rd_lamps.c: init (nothing on the device), the 10 s line, shutdown;
 * rd_fog_path.c: the self-test (its own check, the module and AXIS made
 * there) */
void rd__mblur_axis_init(void);
bool rd__mblur_axis_selftest(void);
void rd__mblur_axis_line(void);
void rd__mblur_axis_shutdown(void);
/* 0 not run, 1 passed, 2 failed or not run with a reason; the words */
int rd__mblur_axis_test_state(const char **words);

/* the tool's --stats line: "mblur axis on|off (self-test WORDS): T of S by
 * fx_mblur_axis_ps, I texels, U tables up[; last kept: WHY]" */
void rd__mblur_axis_text(char *out, size_t size);

#ifdef __cplusplus
}
#endif

#endif

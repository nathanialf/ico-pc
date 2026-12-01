/* rd_post_lean.h: the glow's paste and the motion blur by lean entries over
 * the inside their straight-line entries draw (port/render/rd_post_lean.c;
 * port/shaders/post_lean.hlsl; docs/port/RENDER_PERF_2.md, "The paste's and
 * the motion blur's lean entries").
 *
 * Why.  On the opening's lamp and dark pictures on the Pixel 4 XL (Adreno
 * 640, Enhanced, SCENE 3042 x 1440) list 7 adds 12.5 to 15.7 ms (rc50's
 * staircase); the rc47 rows split it into the glow's reduction (4.35 to
 * 4.5), its paste (3.1 to 4.0), the motion blur's draw (3.6 to 4.2) and
 * cleanUpFB's two constant sprites (0.6 to 1.2).  The paste and the motion
 * blur are the two draws over the whole picture, both straight-line already
 * (fx_paste_straight_ps 1,738 SPIR-V words, fx_straight_mblur_ps 2,145); the
 * rc48 probes price one full-target draw with one load in a pass of its own
 * at 0.9 to 1.6 ms, so what each costs beyond that is its texel's
 * arithmetic: the GS bilinear in 32-bit integers, MODULATE, the paste's
 * premultiplied add, the motion blur's PABE, COLCLAMP and alpha.
 *
 * What.  Every paste and every motion blur of the committed fixtures, and
 * the phone's on these pictures, draws with RGBAQ 128 128 128 128 (the paste
 * with FIX 128, the motion blur with FIX 24, 32 or 36), where MODULATE, the
 * premultiplied add, PABE and COLCLAMP are the identity and the motion
 * blur's alpha is 128 (post_lean.hlsl's header proves each).  Two entries
 * keep the texel's position statements and compute the GS bilinear and the
 * blend's lerp in floats, exact because every value is an integer or a
 * sixteenth (a 128th) within 255:
 *   fx_paste_lean_ps  1,470 words in place of fx_paste_straight_ps's 1,738
 *   fx_mblur_lean_ps  1,735 words in place of fx_straight_mblur_ps's 2,145
 * The gate (rd__post_lean_why): the straight-line entry's own gate, RGBAQ
 * 128 128 128 128, and the paste's FIX 128 with FBA off, the motion blur's
 * FIX at most 128.  The straight-line unit draws the split as before
 * (rd_glow_straight.c, rd_fx_straight.c: the inside under a scissor, the
 * replaced entry beside it); this unit only swaps the inside's pipeline
 * (rd__post_lean_pick), so the texels drawn are the same.
 *
 * Exact.  A start-up self-test (rd__post_lean_selftest, its own check after
 * the pause menu's in the lamps' list) makes the modules, then per entry
 * draws the sprite three times into one random destination (the replaced
 * spec entry whole, the split with the lean entry inside, the spec entry
 * whole again) at the Pixel 4 XL's 3.75 x 3.214 and at 2x, three DrawCB
 * forms the gate admits each, and compares every byte; the inside must
 * hold texels.  On in a release candidate (ICO_RC_TOOLS), off in a release;
 * off for a start after a lost one (ICO_LOSS_ROW).  ICO_RD_POST_LEAN=0|1|
 * sabotage (the tests' word, no config key): sabotage moves the inside's U
 * by one source texel, so it must refuse.  The rc bench's rows draw each
 * entry's inside by its straight-line entry instead (rd_bench.c
 * RD_BENCH_S_PL_PASTE, RD_BENCH_S_PL_MBLUR). */
#ifndef PORT_RENDER_RD_POST_LEAN_H
#define PORT_RENDER_RD_POST_LEAN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

#ifndef RD_POST_LEAN_DEFAULT
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_POST_LEAN_DEFAULT 1
#else
#define RD_POST_LEAN_DEFAULT 0
#endif
#endif

enum { RD_PL_PASTE = 0, RD_PL_MBLUR, RD_PL_COUNT };

#define RD_PL_PASTE_NAME "fx_paste_lean_ps"
#define RD_PL_MBLUR_NAME "fx_mblur_lean_ps"

/* why an inside the straight-line entry took kept it (the 10 s line, --stats) */
enum {
    RD_PL_WHY_NONE = 0, /* the inside drawn by the lean entry */
    RD_PL_WHY_OFF,  /* ICO_RD_POST_LEAN=0, a release's default, the bench's variant, the ladder */
    RD_PL_WHY_TEST, /* its self-test has not passed (or its module is not in the table) */
    RD_PL_WHY_STRAIGHT, /* the straight-line entry's own gate refused it (not reached: counted
                           only for the tests' pure calls) */
    RD_PL_WHY_COLOR,    /* RGBAQ not 128 128 128 128 */
    RD_PL_WHY_FIX,      /* the paste's FIX not 128, the motion blur's above 128 */
    RD_PL_WHY_FBA,      /* the paste's FBA on */
    RD_PL_WHY_PIPE,     /* its pipeline not made */
    RD_PL_WHY_COUNT
};

const char *rd__post_lean_why_text(int why);
const char *rd__post_lean_entry_name(int e);
/* the slot of entry e (RD_FS_PL_PASTE, RD_FS_PL_MBLUR), and the entry a
   slot of this file names (NULL none) */
int rd__post_lean_fs(int e);
const char *rd__post_lean_fs_name(int fs);
/* the lean entry of a straight-line entry's slot (RD_FS_GLS_PASTE,
   RD_FS_FX_STRAIGHT_MBLUR), -1 none; pure */
int rd__post_lean_entry_of(int fs);

/* ICO_RD_POST_LEAN: -1 unset, 0, 1, 2 sabotage; env NULL reads the
 * environment, else parses env */
int rd__post_lean_env(const char *env);

/* the DrawCB against entry e's case, the straight-line entry's own gate
   included; pure */
int rd__post_lean_why(int e, const struct IcoDrawCB *cb);

/* rd_glow_straight.c and rd_fx_straight.c, where their entry takes the
 * inside (insideTexels of it): kb, pb the straight-line entry's key and
 * pipeline.  Where entry e is on and its gate takes cb, kb and pb become the
 * lean entry's and true; else they are left and false.  Every call counted
 * (seen). */
bool rd__post_lean_pick(int e, const struct IcoDrawCB *cb, uint64_t insideTexels, RdPipeKeyInt *kb,
                        RhiPipeline *pb);

/* the twins of the straight-line entries' keys in out[0, n0), where on */
uint32_t rd__post_lean_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);

bool rd__post_lean_on(int e);
/* the bench's switch for entry e: 0 off, 1 on (behind the self-test), -1
   back to the environment's and the default */
void rd__post_lean_force(int e, int v);

void rd__post_lean_init(void);
bool rd__post_lean_selftest(void);
void rd__post_lean_line(void);
void rd__post_lean_shutdown(void);
/* 0 not run, 1 passed, 2 failed or not run with a reason; the words */
int rd__post_lean_test_state(int e, const char **words);

/* the tool's --stats line of entry e: "post lean paste|mblur on|off
 * (self-test WORDS): T of S lean, I texels by NAME[; last kept: WHY]" */
void rd__post_lean_text(int e, char *out, size_t size);

#ifdef __cplusplus
}
#endif

#endif

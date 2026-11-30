/* rd_soft_hw.h: the screen softening's composite drawn by the lean sprite
 * entry, sprite_reduce_ps (port/render/rd_soft_hw.c; docs/port/RENDER_POST.md,
 * "The softening's composite by the lean sprite entry").
 *
 * gsb_antiAlias's second half (rd_post.c postAaComposite, list 10) draws AA1
 * and then AA0 (work buffers at the PS2's size, scale 1) over the whole of
 * SCENE, each a LERP FIX sprite (FIX the room's antiLevel, PABE 0, Z ALWAYS
 * without a write), through sprite_ps, the screen family's one module,
 * which holds DATE, the above-1x kernel's loops and the GS's levels besides
 * this path.  On the Pixel 4 XL at 3042 x 1440 the composite's SCENE pass
 * is 16 to 20 ms a picture for its two whole-target draws (8.76 Mpx: about
 * 2 ns a fragment), the largest part of the softening's 30 to 63 ms.
 *
 * sprite_reduce_ps (sprite.hlsl ICO_SPRITE_REDUCE, rd_reduce_hw.c makes it
 * and its _nodual twin) is sprite_ps with the code of DATE, the above-1x
 * kernel and the GS's levels left out, every other word read at run time.
 * A work buffer onto a scaled SCENE takes none of those (rd_fx_plan.c
 * rd__sprite_above1x: never a work buffer; the AA targets have no levels;
 * TEST 0x30000 has no DATE), so for the composite's DrawCB each value it
 * computes is sprite_ps's.  The blend stays where the screen planner puts
 * it (fixed-function: dual-source, the two-pass blend's pair without it, or
 * the one-pass constant-factor form, rd_onepass.c), the twin changing only
 * the fragment module of each pass: so it takes the _nodual build on a
 * device without dual-source blending and makes no class worse.
 *
 * Exact: the gate (rd__soft_hw_key_ok, rd__soft_hw_flags_why: pure) takes
 * only sprite_ps's keys of the composite's form (any fixed-function blend,
 * no depth or one with Z ALWAYS and no write, the colour mask whole or,
 * with gs.nodual 1, the two-pass blend's pair: the colour pass's RGB and
 * the alpha pass's A, rd_pipeline.c rd__expand_no_dual; RGBA8,
 * single-sampled, no DATE or stencil) and DrawCBs without the held flags
 * (rd_reduce_hw.h RD_REDUCE_HW_HELD).  Both passes of the pair end in
 * gs_dual_out on the same words in sprite_ps_nodual and
 * sprite_reduce_ps_nodual, so each pass's twin writes its pass's bytes.
 * A note waits for its bind keyed by the command that drew it
 * (g_rdStoreOrd) and its key: a screen run binds after later commands
 * were noted, and the pair binds its two keys in turn (rd_replay.c
 * flushScreenRun, g_rdDrawOwner).  A start-up self-test
 * (rd__soft_hw_selftest) draws the composite both ways from random sources
 * at scale 1 over random scaled destinations, through the planner's passes
 * for the LERP FIX state on this device, and compares every byte: the
 * Pixel 4 XL's 3042 x 1440 from AA0's 408 x 256, 2x and the owner's Pixel's
 * 2366 x 1080, each with five DrawCB forms.  Any difference keeps sprite_ps.
 *
 * Where: every backend and class where sprite_reduce_ps is made and both
 * its own self-test and this one pass; the composite alone (the replay's
 * pass is the softening's, SCENE its target, AA0 or AA1 its texture); off
 * for a start after a lost one (ICO_LOSS_ROW).
 *
 * ICO_RD_SOFT_HW=0|1 (the tests' switch, no config key): 0 off, 1 on
 * whatever RD_SOFT_HW_DEFAULT; =sabotage: the self-test's twin arm given
 * FBA in its first band, so it must refuse. */
#ifndef PORT_RENDER_RD_SOFT_HW_H
#define PORT_RENDER_RD_SOFT_HW_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;
struct Replay;

#ifndef RD_SOFT_HW_DEFAULT
#define RD_SOFT_HW_DEFAULT 1
#endif

/* why a composite kept sprite_ps (the 10 s line, --stats) */
enum {
    RD_SOFT_HW_WHY_NONE = 0, /* drawn by sprite_reduce_ps */
    RD_SOFT_HW_WHY_OFF,      /* ICO_RD_SOFT_HW=0, the default 0, the loss ladder, the bench */
    RD_SOFT_HW_WHY_MODULE,   /* no sprite_reduce_ps module (rd_reduce_hw.c) */
    RD_SOFT_HW_WHY_TEST,     /* this self-test or the module's own failed or has not run */
    RD_SOFT_HW_WHY_KEY,      /* not a key of the composite's form */
    RD_SOFT_HW_WHY_FLAGS,    /* a flag whose code the module leaves out */
    RD_SOFT_HW_WHY_PIPE,     /* its pipeline not made */
    RD_SOFT_HW_WHY_DRAW,     /* noted, but its bind never came (another path drew it) */
    RD_SOFT_HW_WHY_COUNT
};

const char *rd__soft_hw_why_text(int why);
int rd__soft_hw_env(const char *env);

/* the gate, pure */
bool rd__soft_hw_key_ok(const RdPipeKeyInt *key);
int rd__soft_hw_flags_why(uint32_t mode0);
/* whether a note of command ord is the bind's: inside a screen run's draw
 * (owner = g_rdDrawOwner, the opener's ordinal + 1) a command from the
 * opener's up to the one being replayed (cur = g_rdStoreOrd, which noted
 * the next run's draw before the flush), outside one the command itself */
bool rd__soft_hw_run_holds(uint32_t ord, uint32_t owner, uint32_t cur);

/* the start-up set: the twin (rd_reduce_hw.h rd__reduce_hw_twin) of every
 * key in out[0, n0) of the composite's form and of the passes the two-pass
 * blend makes of each, where the module is made */
uint32_t rd__soft_hw_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);

/* rd_pixel_plan.c rd__fill_draw_cb_extra: a draw of the softening's
 * composite (the replay's pass the softening's, SCENE its target, AA0 or
 * AA1 its texture) counted and noted where the gate takes it */
void rd__soft_hw_note(const struct Replay *r, const RdPipeKeyInt *key, const struct IcoDrawCB *cb);
/* rd_pipeline.c rd__set_pipeline: the noted key's bind turned to the twin */
RhiPipeline rd__soft_hw_turn(RhiPipeline p, const RdPipeKeyInt *k);

bool rd__soft_hw_on(void);
void rd__soft_hw_force(int v);

void rd__soft_hw_init(void);
bool rd__soft_hw_selftest(void);
int rd__soft_hw_test_state(const char **words);

void rd__soft_hw_line(void);
void rd__soft_hw_counts(uint64_t *taken, uint64_t *seen, int *lastWhy);
void rd__soft_hw_replay(uint32_t *taken, uint32_t *seen);

#ifdef __cplusplus
}
#endif

#endif

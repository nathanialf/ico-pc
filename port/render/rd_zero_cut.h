/* rd_zero_cut.h: lists 4-6's additive and subtractive VU work that adds
 * nothing to SCENE's colour left undrawn where SCENE's alpha is written
 * again before anything reads it (docs/port/RENDER_PERF_2.md, "Lists 4-6's
 * zero work not drawn").
 *
 * Why.  With the motion blur and the softening off (the owner's yardstick
 * of 2026-12-02) lists 4-6 add +14.8 ms on stage 45's worst picture, +12.5
 * and +15.0 on stage 42's two, +9.5 on stage 40's.  A model of those frames
 * at the GS's 816x448 (build-host VOL9/py/cover9.py) puts stage 45's step
 * on two PARTICLES draws of 50 sprites each (CsAs + Cd, alpha 1..9, a 64 x
 * 64 puff of a 256 x 256 texture): 9.6 targets covered, 9.2 passing the
 * depth test, 1.2 changing SCENE's colour; 14 sprites add nothing at all
 * and the rest only near their centre.  Stage 40's has 39 meshes at FIX 0
 * (Cs FIX + Cd with FIX 0: nothing added anywhere), 1.9 targets covered,
 * 0.8 passing.  The early twins' row (rd_vu_early.h) measured about 0 on
 * all these frames: the texels that fail the depth test are not the cost,
 * the texels drawn are.  Every one of these draws writes As into SCENE's
 * alpha (FBMSK 0), and on every frame of the set that alpha is written
 * whole again before any read (the aura's paste of list 8, cleanUpFB's
 * sprite of list 7: rd_alpha_drop.c's rule over the frame's commands), so
 * a texel whose RGB term is 0 changes nothing that is ever seen.
 *
 * What.  Where the proof holds for a list 4-6 VU command on SCENE (the
 * store plan's scan, after rd_alpha_drop's: every command after it, the
 * state as the walk has it, by rd_adrop_effect; a read of SCENE's alpha, its
 * top bit, the fog, a pass window or the replay's end before an overwrite
 * refuses) and its state adds a term (ABE, Cs FIX + Cd, Cd - Cs FIX, Cs As +
 * Cd or Cd - Cs As; no PABE, no DATE, the Z write off):
 *   - a MESH at FIX 0 (Cs FIX + Cd, Cd - Cs FIX) is not drawn (its term
 *     min((Cs 0) >> 7, 255) is 0 at every texel);
 *   - a PARTICLES command (vu_particle.hlsl) on a plain RGBA32 image
 *     (MODULATE, no GS levels, no pack replacement, no alpha boost) has
 *     each sprite's term bounded over the texels its UV rectangle reaches
 *     (the 2 x 2 bilinear footprints' maxima, one texel more on each side,
 *     at the sprite's grey and alpha): a sprite with no footprint that can
 *     add a level is not drawn; the others are drawn in at most
 *     RD_ZC_RUNS runs of consecutive sprites (vertex ranges of the same
 *     draw: the same vertex shader, the same sprite indices), each under
 *     the scissor of its sprites' live boxes (the live footprints mapped
 *     onto the sprite's screen rectangle, two GS pixels more on each side,
 *     inside the draw's own scissor); the runs chosen to keep the fewest
 *     covered texels.  A sprite drawn smaller than a texel a pixel by the
 *     texture's generated levels (more than half a texel a target pixel)
 *     keeps its whole rectangle.  Nothing of the drawn sprites changes: the
 *     same vertices, the same interpolation; only the scissor bounds them.
 * Exact: the texels left out add 0 to R, G and B, and the alpha they would
 * have written is overwritten before any read.  It adds no pass, no
 * pipeline, no instancing, no vertex: at most RD_ZC_RUNS - 1 draws more for
 * a particle command it cuts (none for one whose live sprites are one run).
 *
 * Where the sprite check costs more than it saves it is left out, stage by
 * stage, timed on the player's own pictures (rd_zc_judge.h); the FIX 0 meshes
 * stay with the unit.
 *
 * Default: on, in a release too (RD_ZERO_CUT_DEFAULT), held until its
 * start-up self-test passes (RD_CHECK_ZERO_CUT: a frame of a FIX 0 mesh, a
 * particle command of 24 sprites of a puff with alphas from 0 to 23 and
 * cleanUpFB's alpha sprite after them, drawn without / with / without the
 * unit, every texel compared; "not run" where nothing reached it, never
 * "failed"); off in a release; off for a start after a lost one
 * (ICO_LOSS_ROW).  ICO_RD_ZERO_CUT=0|1|held|sabotage (the tests' switch, no
 * config key; 0 and 1 also end the timing in play): sabotage shrinks every live box by twelve GS pixels (live texels
 * cut: the self-test must refuse).  The rc bench's row draws every such
 * command whole (rd__zc_force 0). */
#ifndef PORT_RENDER_RD_ZERO_CUT_H
#define PORT_RENDER_RD_ZERO_CUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef RD_ZERO_CUT_DEFAULT
#define RD_ZERO_CUT_DEFAULT                                                                        \
    1 /* on in a release too (behind its start-up self-test): rc66 on the
                                 Pixel 4 XL, its row +3.0 to +4.4 ms on the stage 45 and 40 frames */
#endif

#define RD_ZC_RUNS 4      /* a particle command's runs at most */
#define RD_ZC_SPRITES 256 /* sprites a command the runs are chosen over (more: one run) */
#define RD_ZC_MAX 512     /* candidates a replay's proof holds */
#define RD_ZC_PAD 2       /* GS pixels around a live box */
#define RD_ZC_SABOTAGE_PAD (-12)

/* ------------------------------------------------------------ the pure part */

/* what a candidate's state is (rd_zc_state_kind) */
enum {
    RD_ZC_KIND_NONE = 0,
    RD_ZC_KIND_MESH0,  /* a MESH at FIX 0 under Cs FIX + Cd or Cd - Cs FIX */
    RD_ZC_KIND_SPRITES /* a PARTICLES command under a term blend */
};

/* the kind of command c (its type) under state st, RD_ZC_KIND_NONE where it
   adds a term the unit does not bound or writes something besides SCENE's
   colour and alpha (no ABE, LERP, PABE, DATE, the Z write on) */
int rd_zc_state_kind(uint8_t type, const RdDrawState *d);

/* the term rule of a sprite: blend (RdBlend), FIX, TCC (RdTcc) */
typedef struct RdZcRule {
    uint8_t blend, fix, tcc;
} RdZcRule;

/* whether a sample whose R, G, B are at most mtc and A at most mta adds a
   level under vertex colour (grey, grey, grey, alpha): MODULATE's Cs =
   min((T C) >> 7, 255), As likewise (TCC RGBA; the vertex alpha with RGB),
   the term min((Cs F) >> 7, 255) with F = As or FIX */
bool rd_zc_live(const RdZcRule *r, uint32_t mtc, uint32_t mta, uint32_t grey, uint32_t alpha);

/* an RGBA8 image as the sprite samples it (wrap: RdWrap) */
typedef struct RdZcImage {
    const uint8_t *px;
    uint32_t w, h;
    uint8_t wrapS, wrapT;
} RdZcImage;

/* the footprint origins (i0..i1 x j0..j1, texel units unwrapped) of t
   whose 2 x 2 maxima can add a level: their box in out[4] (i0, j0, i1, j1);
   false where none can (the sprite adds nothing) */
bool rd_zc_live_box(const RdZcImage *t, const RdZcRule *r, uint32_t grey, uint32_t alpha,
                    int32_t i0, int32_t j0, int32_t i1, int32_t j1, int32_t out[4]);

/* a sprite as vu_particle.hlsl draws it: its corners (ftoi4, 1/16 GS
   pixels), its ST at corner 0 and corner 1, its grey and alpha */
typedef struct RdZcSprite {
    int32_t c0x, c0y, c1x, c1y;
    float s0, t0, s1, t1;
    uint8_t grey, alpha;
} RdZcSprite;

enum { RD_ZC_DEAD = 0, RD_ZC_LIVE, RD_ZC_WHOLE };

/* sprite s's window rectangle (GS pixels from the window's origin ox, oy,
   inclusive, RD_ZC_PAD more on each side) in rect, and its live box in
   box: RD_ZC_DEAD (nothing added: box unset), RD_ZC_LIVE (box inside
   rect), RD_ZC_WHOLE (box = rect: no cut); minified: the sprite reaches
   more than half a texel a target pixel on a texture with generated
   levels (the box is then the rectangle; the dead test over the whole
   image); pad: RD_ZC_PAD, or the sabotage's */
int rd_zc_sprite_cut(const RdZcImage *t, const RdZcRule *r, const RdZcSprite *s, bool minified,
                     int32_t ox, int32_t oy, int32_t pad, int32_t rect[4], int32_t box[4]);

/* the runs: n sprites, rect[k] each one's rectangle, box[k] its live box,
   live[k] 0 for a sprite not drawn; at most maxRuns runs of consecutive
   sprites from a live one to a live one, each with the union of its live
   sprites' boxes, chosen to keep the fewest texels of the sprites' rects
   inside their run's box (a run costs a target's 1/256 more, so a split
   pays for itself); returns their count (0: nothing live) */
typedef struct RdZcRun {
    uint32_t first, count; /* sprites */
    int32_t box[4];        /* GS pixels from the window's origin, inclusive */
} RdZcRun;

/* the areas rd_zc_runs worked out since the start (its work: a sprite's rect
   against a run's box) */
uint64_t rd__zc_runs_areas(void);
uint32_t rd_zc_runs(const int32_t (*rect)[4], const int32_t (*box)[4], const uint8_t *live,
                    uint32_t n, uint32_t maxRuns, uint32_t runCost, RdZcRun *out);

/* ICO_RD_ZERO_CUT's words: -1 unset, 0, 1, 2 sabotage, 3 held (env NULL
   reads the environment) */
int rd_zc_env(const char *env);

/* ------------------------------------------------ the renderer's part */

struct RdFrame;

/* rd_lamps.c: the run's state (nothing made) */
void rd__zc_init(void);
/* the proof over a replay's commands (rd_store_plan.c, after
   rd__adrop_scan_*): list l */
void rd__zc_scan_begin(const struct RdFrame *f);
void rd__zc_scan_cmd(const struct RdFrame *f, const RdCmd *c, const RdStateBlock *st, bool state,
                     uint32_t ord, int l);
void rd__zc_scan_end(void);
/* rd_replay_vu.c doVuDraw, command c under st at the store ordinal
   g_rdStoreOrd: true where it is not drawn at all (a FIX 0 mesh; a particle
   command none of whose sprites adds anything) */
bool rd__zc_skip(const struct RdFrame *f, const RdCmd *c, const RdStateBlock *st,
                 const float (*mem)[4], const RdTargetRec *tc);
/* rd_replay_vu.c's particle draw: its runs where the unit cuts it (true;
   *n of them), false where it is drawn whole as before (rd__zc_skip
   decided the command just before and keeps its runs) */
bool rd__zc_runs_of(const RdCmd *c, RdZcRun *runs, uint32_t *n);
/* the start-up self-test (RD_CHECK_ZERO_CUT): false where it ran and did
   not pass */
bool rd__zc_selftest(void);
bool rd__zc_on(void);
/* the sprite check is timed in play (rd_zc_judge.h): the unit on by its own
   self-test, not by the tests' switch, nor drawn whole by the bench */
bool rd__zc_judged(void);
int rd__zc_test_state(void); /* -1 not run, 0 failed or not run, 1 passed */
/* the rc bench's row: 0 every command drawn whole, -1 back */
void rd__zc_force(int v);
/* f holds a list 4-6 VU command on SCENE the unit may take (the row is
   offered for such a frame) */
bool rd__zc_frame_has(const struct RdFrame *f);
/* the 10 s line and --stats' words */
void rd__zc_line(void);
int rd__zc_stats_text(char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif

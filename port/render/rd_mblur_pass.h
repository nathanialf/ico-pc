/* rd_mblur_pass.h: the motion blur drawn inside SCENE's open pass by a
 * constant-factor fixed-function blend (port/render/rd_mblur_pass.c;
 * docs/port/RENDER_PERF.md, "The motion blur inside SCENE's pass").
 *
 * Why.  staticBlur.c MotionBlur (list 7) draws DISPLAY over SCENE with one
 * sprite, ALPHA LERP FIX: Cv = ((Cs - Cd) FIX >> 7) + Cd, Cs the DISPLAY
 * texel, Cd SCENE.  Where the pass cannot read its own colour (no local
 * read: every Adreno, the Mali class) the sprite reads SCENE from a swap
 * (rd_replay.c blurSwapTarget): SCENE's pass ends, the sprite draws the
 * whole target in a pass of its own, and lists 8 on begin SCENE again: one
 * full-target pass and one end and begin of SCENE a picture (the Pixel 4
 * XL's "again" break, about 33 MB at 3042 x 1440).
 *
 * What.  The blend's factor is one constant, FIX / 128, so the fixed-function
 * blender can do it without reading anything in the shader: fx_frame_ps
 * writes the source term premultiplied, (Cs FIX) >> 7 as the GS floors it
 * (RD_FXF_OUT_PREMUL with Cd's term 0; and As, FBA), with the blend and
 * the destination read taken off its flags, and the pipeline adds
 * Cd (1 - k), k the blend constant FIX / 128 (key.gs.nodual's
 * RD_NODUAL_CONSTLERP: the factors ONE / ONE_MINUS_CONSTANT; alpha ONE /
 * ZERO, the GS writing As).  No dual-source blending, no local read: the
 * same on every device.  The intent: the sprite draws in the open pass on
 * SCENE, which goes on to list 8.  It does not on any committed frame: its
 * key has no depth (Z ALWAYS, no write: rd__blur_key binds none), and the
 * open pass on SCENE at list 7 binds SCENE's depth, so bindDrawEx
 * (rd_replay.c: the pass's depth must be the draw's) ends it and the sprite
 * draws in a pass of SCENE's colour alone, as the swap's did, and list 8
 * begins SCENE again: the same passes (rd_mblur_pass_ab: 44, 46 and 53 both
 * ways on lavapipe at the Pixel 4 XL's setting; the phone's log gave the
 * draw a pass of its own).  Only an open pass on SCENE without its depth
 * would take it.  (The first form, Cs k + Cd (1 - k) by
 * CONSTANT / ONE_MINUS_CONSTANT, failed its self-test on lavapipe by 2
 * levels: an 8-bit blender holds k at 8 bits and rounds each product, so
 * Cs 250, Cd 5, FIX 36 gave 71 + 4 = 75 where the GS gives 73.  The source
 * term from the shader is an exact level, so only Cd's term is rounded.)
 *
 * Not exact.  The GS floors ((Cs - Cd) FIX >> 7, an arithmetic shift):
 * the form takes Cs's term at the GS's floor and the blender rounds Cd's
 * term to the nearest level, so a pixel may be one level either side of
 * the GS's (rd__mblur_pass_hw, the unit test's table of blender models:
 * the constant exact, at 10, 12 or 16 bits with half or single floats,
 * and the 8-bit fixed-point blender lavapipe has, matched to its measured
 * texel above).  An 8-bit constant with half-float arithmetic reaches 2
 * at FIX 60 and 67: that mix is left out of the table, and a device's own
 * blender is checked by the self-test at FIX 36 alone.
 * No FIX but 0 and 128 is exact.  The form is held to a gate:
 *   per picture  every channel within RD_MP_GATE_LEVELS (1) of the GS's;
 *   steady state DISPLAY feeds the next picture's motion blur (its Cs), so
 *                an error goes round: e' <= ceil(e FIX / 128) + 1 through
 *                the reduction and the bilinear, which are averages (an
 *                integer shift of their inputs shifts their outputs by
 *                the same; no tint above 128), so e stays within
 *                ceil(128 / (128 - FIX)): 2 levels for FIX <= 64
 *                (rd__mblur_pass_drift_bound; the unit test runs the loop
 *                300 pictures on the CPU, the A/B 300 pictures on the
 *                device with the tool's --repeat).  FIX above
 *                RD_MP_FIX_MAX (64) keeps the swap (the bound grows to 8 at
 *                112); the committed frames' motion blurs are FIX 24, 32
 *                and 36 (build-host evidence mblurscan.py).
 *
 * Where: a device without the local read (with it fx_local_ps draws the
 * motion blur in the open pass exactly: rd_fx_plan.c's local form, first),
 * the fixed-function blend of the colour (not GS state as shader data, not
 * the exact blend the player opted into, no MSAA epoch), fx_frame_ps in
 * the shader table, the motion blur's own state: LERP FIX with FIX 1 to
 * RD_MP_FIX_MAX, no PABE, no DATE, no alpha test, RGBA8 SCENE.
 *
 * Start-up self-test (rd__mblur_pass_selftest): a frame of its own on
 * SCENE at its size (cells into DISPLAY, other cells into SCENE, list 7's
 * motion blur at FIX 36) replayed off and on, SCENE read at 256 texels: on
 * must draw the motion blur by the blend and every channel within the
 * gate, on SCENE and on the shown picture after a later effect (each
 * texel through the reduction's tint RD_MP_SHOWN_TINT both ways, the GS's
 * MODULATE).  ICO_RD_MBLUR_PASS=sabotage draws Cs not premultiplied (Cs +
 * Cd (1 - k)), so the cells' contrast shows it and it must refuse.
 *
 * The gate does not hold on the shown picture.  The form's error is +1
 * where the source is above the destination (a trail is), one-sided, and
 * the effects after it (the glow's bright pass, the aura, the softening,
 * the reduction's tint up to 156/128 on the A/B's fixtures) scale it: the
 * host A/B (rd_mblur_pass_ab on lavapipe) measured the presented picture of
 * fx-cards-189 and fx-lightning-0300 outside the gate, up to 2 levels at
 * the Pixel 4 XL's setting and 3 and 4 after 300 pictures at 1x, with
 * their bounds recorded on the fixtures' lines of
 * test/fixtures/lists/mblur_pass.txt (outside:...), which the A/B holds
 * them to: the reason this is off by default.  The self-test's shown case
 * refuses it for that reason on every blender whose +1 reaches its cells,
 * so no device-table row may turn it on; the rc bench's priced row still
 * draws it where SCENE alone held the gate (rd__mblur_pass_bench_ok), and
 * ICO_RD_MBLUR_PASS=bench draws it so for the A/B.
 *
 * Defaults: off everywhere.  On the Pixel 4 XL (Adreno 640, no local read)
 * the rc bench priced this form 42.8 ms slower a picture than the swap it
 * replaces (one frame, 127.6 against 84.5 ms), and the log measured its
 * draw in a pass of its own, SCENE loaded and stored (1.0 passes, 16.7 MB
 * each way): it did not land in an open pass there.  A release reads the
 * device table's MBLUR_PASS choice, which no row sets; a release candidate
 * (ICO_RC_TOOLS) runs the self-test where nothing turned it off, so the
 * bench's priced row can draw it the other way (rd_bench.c); off for a
 * start after a lost one (ICO_LOSS_ROW).  ICO_RD_MBLUR_PASS=0|1|sabotage|
 * bench (the tests' word, no config key) over all of them.
 *
 * With SOFTFOLD's softening in the reduction: that fold reads SCENE after
 * list 10 and writes DISPLAY in the end pass; this draws list 7 inside pass
 * B from DISPLAY as the last picture left it.  In one picture: pass B
 * (lists 3 to 8 on SCENE, this sprite among them), then the end pass
 * (softening, reduction into DISPLAY), whose DISPLAY the next picture's
 * sprite reads.  Neither draws the other's work. */
#ifndef PORT_RENDER_RD_MBLUR_PASS_H
#define PORT_RENDER_RD_MBLUR_PASS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* a release candidate's build: the self-test run where the path is not
   asked, for the bench's priced row; the path itself off by default there
   too (it priced slower than the swap on the Adreno 640) */
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_MBLUR_PASS_BENCH 1
#else
#define RD_MBLUR_PASS_BENCH 0
#endif

/* key.gs.nodual's bit for the constant-factor blend (rd_state.h nodual:
   bits 0-3 are the two-pass blend's; this one is used alone, on
   fx_frame_ps, which has no *_nodual twin) */
#define RD_NODUAL_CONSTLERP 16u

/* the gate (the A/B reads these from this header) */
#define RD_MP_GATE_LEVELS 1u  /* a picture: every channel within this of the GS's */
#define RD_MP_DRIFT_LEVELS 2u /* the steady state at FIX <= RD_MP_FIX_MAX */
#define RD_MP_FIX_MAX 64u
/* the self-test's later effect: the reduction's tint, the largest the
   A/B's fixtures carry (HOSTFIX2: up to 156/128), applied to SCENE's
   measured texels as the GS's MODULATE does */
#define RD_MP_SHOWN_TINT 156u

/* why a motion blur kept the swap (the 10 s line, --stats) */
enum {
    RD_MP_WHY_DRAWN = 0, /* drawn by the constant blend (rd_mblur_pass.h: its own pass) */
    RD_MP_WHY_OFF,       /* off: the word, the default, the loss ladder, the bench */
    RD_MP_WHY_TEST,      /* its self-test has not passed */
    RD_MP_WHY_FIX,       /* FIX above RD_MP_FIX_MAX (or 0) */
    RD_MP_WHY_STATE,     /* not LERP FIX, PABE, DATE, an alpha test, untextured */
    RD_MP_WHY_PATH,      /* the exact blend, GS state as shader data, the MSAA epoch, no module */
    RD_MP_WHY_PIPE,      /* its pipeline not made */
    RD_MP_WHY_COUNT
};

const char *rd__mblur_pass_why_text(int why);

/* The sprite's state against the form, pure (no device state): the
   motion blur's DrawState d, textured, its above-1x steps */
int rd__mblur_pass_state_why(const RdDrawState *d, int textured);

/* The GS's channel: ((cs - cd) fix >> 7) + cd (the arithmetic shift) */
int rd__mblur_pass_gs(int cs, int cd, int fix);
/* The form's channel under a blender model: the source term (cs fix) >> 7
   from the shader (an exact level), the constant k = fix / 128 held as an
   unsigned normalised fixed point of kbits (8..24; 0: exact); with
   perTerm the blender's 8-bit fixed point (lavapipe: the source and
   cd (1 - k) each rounded to a level, then added), else the sum in a float
   of mbits significant bits (11: half, 24: single; 0 exact) rounded to the
   nearest level */
int rd__mblur_pass_hw(int cs, int cd, int fix, int kbits, int mbits, int perTerm);
/* the steady state's bound in levels: ceil(128 / (128 - fix)) for a
   per-picture error of one level, 0 for fix 0 and 128 (exact both ways) */
uint32_t rd__mblur_pass_drift_bound(int fix);
/* the self-test's frame (cells into DISPLAY dw x dh and into SCENE w x h,
   list 7's MotionBlur at FIX 36 over SCENE); rd_mblur_local.c's self-test
   replays it too.  False when a command could not be recorded */
bool rd__mblur_pass_build_frame(RdFrame *f, uint32_t scene, uint32_t display, uint32_t w,
                                uint32_t h, uint32_t dw, uint32_t dh);

/* ICO_RD_MBLUR_PASS: -1 unset, 0, 1, 2 sabotage, 3 bench */
int rd__mblur_pass_env(void);
bool rd__mblur_pass_asked(void);
/* drawn, pure: the self-test passed (test 1), or failed on the shown
   picture alone (test 0 with basic: SCENE within the gate) where the
   bench's row draws it (its force, or ICO_RD_MBLUR_PASS=bench) */
bool rd__mblur_pass_ready(int test, bool basic, bool bench);
/* SCENE held the gate in the self-test: the bench's priced row offered */
bool rd__mblur_pass_bench_ok(void);
/* a level through the self-test's later effect: (level x
   RD_MP_SHOWN_TINT) >> 7, at most 255 */
int rd__mblur_pass_shown(int level);
/* asked and rd__mblur_pass_ready (or the bench's variant) */
bool rd__mblur_pass_on(void);
/* the bench (rd_bench.c): 0 off, 1 on (still behind the self-test, which a
   release candidate runs where the path is not asked), -1 back */
void rd__mblur_pass_force(int v);
/* -1 not run, 0 failed, 1 passed, 2 not applicable; words its line's */
int rd__mblur_pass_test_state(const char **words);

/* rd_fx_plan.c fxPlanDraw, for a motion blur that would take the swap:
   the reason it would not be drawn by the form (RD_MP_WHY_DRAWN: draw it) */
struct RdFxDraw;
int rd__mblur_pass_why(const struct RdFxDraw *x);
/* the key it draws with: the sprite's, fx_frame_ps, LERP, the bit */
void rd__mblur_pass_key_of(RdPipeKeyInt *k);
/* the fx_frame_ps flags it draws with: RD_FXF_OUT_PREMUL (none in the
   self-test's sabotaged replay) */
uint32_t rd__mblur_pass_flags(void);
/* after its pipeline's bind: the blend constant FIX / 128 */
void rd__mblur_pass_bind(RhiCommandList cl, uint32_t fix);
/* one motion blur seen: drawn by the form or kept with why; the target */
void rd__mblur_pass_note(int why, uint32_t w, uint32_t h);
/* the start-up set (rd_fx_plan.c rd__fx_enumerate): its key where asked or
   where a release candidate runs the self-test for the bench */
uint32_t rd__mblur_pass_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n);

/* the last replay's and the run's counts (the tool's --stats) */
void rd__mblur_pass_replay(uint32_t *drawn, uint32_t *kept, int *why);
void rd__mblur_pass_counts(uint64_t *drawn, uint64_t *kept);
/* the 10 s line (rd_lamps.c rd_lamps_line) and its text (the unit test) */
int rd__mblur_pass_line_text(char *buf, size_t n, uint64_t drawn,
                             const uint64_t why[RD_MP_WHY_COUNT], uint32_t w, uint32_t h);
void rd__mblur_pass_line(void);

/* rd_fog_path.c rd_fog_selftest, and the tool where ICO_RD_MBLUR_PASS is
   set: true when passed or not run here (not asked, and not a release
   candidate's bench) */
bool rd__mblur_pass_selftest(void);

#ifdef __cplusplus
}
#endif

#endif

/* rd_lowfx.h: soft effects drawn at fewer pixels where the picture they give
 * is held to a measured "looks the same" gate (port/render/rd_lowfx.c,
 * rd_lowfx_gate.c, rd_lowfx_selftest.c; docs/port/RENDER_PERF.md, "The shadow
 * levels at the PS2's sizes by the low effects' path").
 *
 * One path today: the shadow levels at the PS2's sizes above 1x.  Above 1x
 * and within RD_SR_LEVEL_CAP the shadow's three blur levels are drawn again
 * at the scene's scale (rd_shadowres.c: the count at its full size, a step
 * and a tent of two passes a level, 7 to 10 passes a shadow over up to 3 x 3
 * texels a GS pixel).  The PS2 drew them at its own sizes (SHADOW0..2: W/2 x
 * 256, W/4 x 128, W/8 x 64 GS pixels) and the composites magnified them with
 * one bilinear tap: the game's own level sprites still draw those, so the
 * path is rd_shadowres.c's "PS2's sizes" form (the tests' ICO_RD_SHADOW_FINE=0)
 * taken by default, behind a gate.  What it removes on a shadowed picture:
 * every fine pass (the step and the two tent passes of the three levels,
 * 3 x (1 + 1/4 + 1/16) x L^2 of SHADOW0's GS area, L the levels' odd whole
 * scale) and the full-size count where it is drawn (a scene-sized pass);
 * what it changes: the penumbra (its width 11.3 to 24.3 SCENE texels at 3x
 * over the level grid's phase, its middle wandering 3.8 texels: the
 * staircase along a slanted edge the fine levels were made to remove) and a
 * thin shadow's darkness (0.73 to 1.36 of its mean on a bar 2 GS rows tall,
 * the fine chain 0.92 to 1.06).  At 1x and above the cap nothing changes:
 * the levels are the PS2's there already.
 *
 * The gate (rd_lowfx_gate, pure; port/render/test/lowfx_gate.py the same
 * rule for the fixtures' pictures), the low picture against the reference
 * (the levels at the scene's scale) on the same frame, each pixel's change
 * the shadow made (the picture without the composites, the base, less the
 * picture; with no base the picture itself), RGB only:
 *   - moved: a pixel whose two pictures differ by more than its tolerance
 *     (RD_LOWFX_SHADOW_NEAR levels plus RD_LOWFX_SHADOW_REL_PCT % of the
 *     larger of its two changes) must find, within RD_LOWFX_SHADOW_REACH_GS
 *     GS pixels on each axis (ceil(reach x scale) texels), a pixel of the
 *     other picture whose change is within that tolerance of its own, both
 *     ways: no edge moved further than the reach, no shadow missing, added or
 *     doubled.  Those that fail cover at most RD_LOWFX_SHADOW_MOVED_GS2 GS
 *     pixels of area in all (floor(area x sx x sy) texels);
 *   - darkness: the sum of the low picture's changes over the reference's
 *     within 1 +- RD_LOWFX_SHADOW_DARK_PCT % (with a base);
 *   - the largest channel difference at most RD_LOWFX_SHADOW_LEVELS and the
 *     pixels differing at all at most RD_LOWFX_SHADOW_ANY_PPM a million.
 * Why these numbers.  Derived first (rd_shadowres.c, rd_shadow_fine_ab.cmake):
 * the PS2 chain's penumbra middle wanders 1.27 GS pixels and its 10-90 width
 * spans 3.8 to 8.1 GS pixels at 3x, so the place where its ramp crosses a
 * value lies within (8.1 - 3.8) / 2 + 1.27 = 3.4 GS pixels of the fine
 * ramp's: a reach of 4; 35 % of the larger change for a thin shadow's
 * darkness; 6 levels for the two chains' rounding through three composites
 * (rd_shadow_fine_ab check 5).  Then measured on the ten fixtures of
 * rd_lowfx_shadow_ab, the PS2's sizes against the levels at the scene's
 * scale at 3x, 2x (MSAA), 2.79 x 2.41, 2.81 x 2.41 and 1 x 2 (v01117
 * BATCH2FIX-A, the check of 2026-11-30): of the pixels beyond their
 * tolerance all but at most 7 a frame find their match within 3 GS pixels
 * (the reach of 4 holds with a GS pixel to spare); the few that do not are
 * single texels or one-texel-wide runs of up to 7 on a thin shadow where
 * the PS2 chain's darkness peaks 14 to 25 levels above anything the fine
 * chain has within the reach (their match lies 4 to 10 GS pixels away, one
 * texel 27 at 1 x 2): at most 1.5 GS pixels of area a frame, so an area of
 * 4 (2.7 times the worst; the sabotage's 32-pixel move gives 44,000).  The
 * summed darkness measured 0.959 to 1.188: shadow by shadow the PS2 chain
 * is 0.74 to 1.47 times the fine chain's (its darkness swings with the level
 * grid's phase), at most 16.6 levels a channel on average over a shadow of
 * 72 GS pixels; the 1.188 is one shadow of 26 x 53 GS pixels on the owner's
 * Pixel at 2.79 x 2.41, 15 levels deep under the fine chain and 22 under the
 * PS2's sizes.  No split by thinness passes every frame (the thick shadows
 * reach 1.19 to 1.36): 30 % (1.6 times the worst).  The
 * largest difference measured 38 levels and the differing pixels 11,398 ppm;
 * the levels and the share bound a fault the others would not name (a
 * picture changed outside any shadow by a wrong texture): 128 levels, a
 * quarter of the picture (the start-up check's broad volumes differ on up
 * to a tenth).
 *
 * Where it is asked (rd__lowfx_shadow_mode): the tests' ICO_RD_LOWFX_SHADOW
 * (1 on whatever the check finds, held on until the check passes, 0 off,
 * sabotage held with the check's low arm drawn wrong), else the device
 * table's SHADOW_PS2 (no row sets it: off on every device in a release),
 * else a release candidate's build (ICO_RC_TOOLS) on by default, held; off
 * for a start after a lost one (ICO_LOSS_ROW).  Held until its start-up
 * check (rd__lowfx_selftest: a shadow frame of its own on SCENE at its real
 * size and scale, drawn with the levels at the scene's scale and at the
 * PS2's sizes, SCENE read back after each and held to the gate) passes; off
 * for the run where it fails; run again at each new SCENE size
 * (rd__lowfx_scene_remade) while it has not passed.
 *
 * Not built here, with the arithmetic (v01117/handbacks/LOWFX.md): the fog
 * at half resolution (its full-size apply is a full-target pass like the
 * fill it replaces, so no pass or fragment falls) and the softening's
 * decimation from a half-size copy of SCENE (the copy reads the same
 * 4.38 Mpx and writes 1.1 Mpx more). */
#ifndef PORT_RENDER_RD_LOWFX_H
#define PORT_RENDER_RD_LOWFX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The shadow path's gate (the header) */
#define RD_LOWFX_SHADOW_REACH_GS 4u
#define RD_LOWFX_SHADOW_NEAR 6u
#define RD_LOWFX_SHADOW_REL_PCT 35u
#define RD_LOWFX_SHADOW_DARK_PCT 30u
#define RD_LOWFX_SHADOW_LEVELS 128u
#define RD_LOWFX_SHADOW_ANY_PPM 250000u
#define RD_LOWFX_SHADOW_MOVED_GS2 4u

/* the start-up check's sabotage: the low arm's volumes moved by this many
 * GS pixels to the right, far past the reach and a penumbra */
#define RD_LOWFX_SABOTAGE_SHIFT_GS 32

typedef struct RdLowfxRule {
    uint32_t reachX, reachY; /* texels an edge may move on each axis */
    uint32_t nearLevels;     /* the tolerance's levels */
    uint32_t relPct;         /* and its share of the larger change, % */
    uint32_t darkPct;        /* the darkness ratio within 1 +- this %, with a base */
    uint32_t levels;         /* the largest channel difference */
    uint32_t anyPpm;         /* the pixels differing at all, a million */
    uint32_t movedMax;       /* the moved pixels allowed, texels (an area in GS pixels) */
} RdLowfxRule;

typedef struct RdLowfxGate {
    uint64_t pixels, differ, searched, moved;
    uint32_t largest;
    uint32_t movedX, movedY; /* the first moved pixel (row order) */
    double darkRef, darkLow; /* the sums of the changes (RGB levels), with a base */
    bool based;              /* a base (or a flat base) was given */
    bool holds;
} RdLowfxGate;

/* The shadow path's rule at a scene of sx x sy texels a GS pixel */
RdLowfxRule rd_lowfx_shadow_rule(float sx, float sy);

/* The gate (pure): ref (the reference) and low, w x h RGBA8 rows stride
 * bytes apart; base the picture without the composites (same layout) or
 * NULL, flat a flat base colour (RGB) used where base is NULL, or NULL: then
 * the pictures themselves are compared (no darkness).  false when the
 * buffers cannot be read (out zeroed but pixels) */
bool rd_lowfx_gate(const uint8_t *ref, const uint8_t *low, const uint8_t *base,
                   const uint8_t flat[3], uint32_t w, uint32_t h, uint32_t stride,
                   const RdLowfxRule *rule, RdLowfxGate *out);
/* "P of M pixels differ (S ppm), the largest by D levels, K beyond their
 * tolerance, N moved beyond the reach (RX x RY texels, at most A)[, the first
 * at (x,y)], darkness Q (...)" */
void rd_lowfx_gate_words(const RdLowfxGate *g, const RdLowfxRule *rule, char *out, size_t size);

/* The mode's decision (pure): env the tests' word (NULL none), row the
 * device table's SHADOW_PS2, rc a release candidate's build, lost the loss
 * ladder's count; *forced the tests' 1 (on whatever the check finds),
 * *held held until the check passes, *sabotage the check's low arm wrong */
enum { RD_LOWFX_OFF = 0, RD_LOWFX_ON = 1 };

enum {
    RD_LOWFX_BY_NONE = 0, /* off: no word, no row, not a release candidate */
    RD_LOWFX_BY_ENV,      /* the tests' word */
    RD_LOWFX_BY_ROW,      /* the device table's SHADOW_PS2 */
    RD_LOWFX_BY_RC,       /* a release candidate's default */
    RD_LOWFX_BY_LOST      /* off: the loss ladder */
};

int rd_lowfx_mode_of(const char *env, bool row, bool rc, long lost, int *by, bool *forced,
                     bool *held, bool *sabotage);

/* ------------------------------------------------------- the renderer's */
struct RdTargetRec;
struct RdPerfRecord;

/* read the words and the row, the start line (rd_lamps.c rd__lamps_init) */
void rd__lowfx_init(void);
/* the levels are drawn at the PS2's sizes above 1x now (rd_shadowres.c
 * fineMode): on and not held, or the start-up check's low arm; false in its
 * reference arm */
bool rd__lowfx_shadow_takes(void);
/* on and its check passed (the bench's candidate), held, asked at all */
bool rd__lowfx_shadow_on(void);
bool rd__lowfx_shadow_held(void);
bool rd__lowfx_shadow_asked(void);
/* rd_shadowres.c: a shadow above 1x within the cap drawn at the PS2's sizes
 * by the path (cx, cy the count's scale, w0 x h0 SHADOW0's GS size) */
void rd__lowfx_shadow_drawn(float cx, float cy, uint32_t w0, uint32_t h0);
/* the start-up check (rd_lowfx_selftest.c; rd_lamps.c rd__lamps_selftest)
 * and again at a new SCENE size while it has not passed (rd_core.c) */
bool rd__lowfx_selftest(void);
void rd__lowfx_scene_remade(void);
/* the check's state: 0 not run, 1 passed, 2 failed, 3 not run here (the
 * scene's scale), and its words */
int rd__lowfx_test_state(const char **words);
/* the bench's variant (rd_bench.c RD_BENCH_S_LOWFX_SHADOW): 0 the path off,
 * 1 on, -1 as asked */
void rd__lowfx_shadow_bench_force(int v);
/* the 10 s line (rd_lamps.c rd_lamps_line) and --stats' */
void rd__lowfx_line(void);
void rd__lowfx_stats(char *out, size_t size);

/* rd_lowfx_selftest.c's own, rd_lowfx.c's state */
void rd__lowfx_self_arm(int arm); /* 0 none, 1 the reference, 2 the low arm */
uint32_t rd__lowfx_self_low_chains(void);
void rd__lowfx_verdict(int state, const char *words);
bool rd__lowfx_sabotaged(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_RENDER_RD_LOWFX_H */

/* rd_crack_reduce.h: the crack fill inside the reduction above 1x
 * (port/render/rd_crack_reduce.c; docs/port/RENDER_POST.md, "Crack filling
 * above 1x", the part "Inside the reduction").
 *
 * Today's fill (rd_crack_fill.c) is armed by SCENE's fog under Enhanced
 * above 1x and drawn at list 7 (or where rd__crack_fill_place holds it): a
 * snapshot of SCENE's colour, a count pass and a fill pass over SCENE, each
 * crack texel (blit.hlsl crack_at on SCENE's depth) given its nearer end's
 * colour.  This unit draws no pass: the reduction's hardware sprite (list
 * 12, SCENE into DISPLAY, rd_reduce_hw.c's sprite_reduce_ps) is drawn by
 * sprite_reduce_crack_ps, which reads each texel of its footprint as the
 * fill would have left it (the same test on the same depth, the same
 * texel read).  Where nothing between the fill's place and the reduction
 * changes SCENE, the reduction's value is the one it takes today from the
 * filled SCENE: byte for byte where each pixel samples a texel at its
 * centre; elsewhere the footprint's blend of the resolved texels by the
 * filter's weights in 256ths (the sampler's own sample where no texel of the
 * footprint is a crack), within a level of the device's filter, which rounds
 * its sub-texel weight its own way (the Pixel's reduction is such a case:
 * 842 GS pixels of 2.812 texels, 2367.7 texels, into 2366 pixels, so the
 * samples drift across the texels by 0.0007 texel a pixel).
 *
 * The frame (rd__crack_reduce_scan, before the store plan's walk) is taken
 * only where the order change cannot show:
 *   - SCENE's colour read by nothing between list 7 and the reduction (no
 *     texture of SCENE, no post sprite, no copy): the softening (list 10's
 *     AA chain reads SCENE), the glow's and the aura's snapshots, the depth
 *     of field, the flare.  Such a frame keeps today's fill, which runs on
 *     the unsoftened texels before the softening's taps (READ);
 *   - every draw onto SCENE after list 7 one of: opaque with its depth
 *     written and every channel (its colour and depth replace both: the
 *     test at the reduction sees what it covers), translucent with a depth
 *     test and no depth write (a crack under it takes its neighbour's
 *     colour after the draw: the same draw over the same surface, apart
 *     from the draw's own edge crossing the crack; the A/B prints the
 *     levels), or a fades fold sprite the reduction draws after the fill.
 *     Anything else (a 2D sprite over SCENE without a depth write, a
 *     translucent draw that writes depth, a depth-only draw, a clear) keeps
 *     today's fill (DRAW);
 *   - the reduction from SCENE by the hardware sprite (rd_blur.c
 *     rd__blur_screen_fallback), nothing touching SCENE after it, not under
 *     MSAA, the exact blend, a display layer, the present from SCENE, the
 *     paused hold, a pass window, the border's strips.
 * At the reduction (rd__crack_reduce_at) the walk checks the draw: the
 * sprite_reduce_ps window open, the GS's own filter on both axes (r->a1xGs:
 * a sprite off it carries DF_ABOVE1X, which the hardware reduction's window
 * refuses, RD_REDUCE_HW_HELD, so the entry could never be bound), bilinear
 * clamped sampling of SCENE with its depth sampled; any failing draws today's fill
 * there, before the reduction (rd__crack_fill_before_reduction: the same pass and copy,
 * the picture today's).  A reduction that then drew another way (the note
 * or the turn refused: never seen in the tests) is counted missed, said
 * once, and the unit holds itself off for the run.
 *
 * Where there is no reduction pass (no fill either way): 1x (the fill is
 * not armed, no crack exists at scale 1), the Original preset (no fill),
 * the display layer's presets (FSR and the temporal upscalers take SCENE
 * at the reduction: refused, today's fill), the present from SCENE
 * (refused).  Every backend with the module: the self-test decides.
 *
 * The store plan keeps SCENE's depth to the reduction (rd_store_plan.c) in
 * place of the fill's place.  The bench prices that store alone
 * (rd__crack_reduce_force 2: today's fill with the depth kept to list 12).
 *
 * Start-up self-test (rd__crack_reduce_selftest): a random RGBA8 source and
 * an RGBA16F depth (exact halves) with runs of 1 to 4 texels behind their
 * ends, at the Pixel's 2366 x 1080 at 2.812 x 2.411 (1:1, a whole texel to
 * the right) and a source at 4.75 into 2x (not 1:1, reach 3), two DrawCB
 * forms each (the reduction; nearest with DECAL and FBA).  The reference is
 * the device's own picture by today's path: today's fill (crack_fill_ps, its
 * full test, every texel written) over a copy of the source, then
 * sprite_reduce_ps over the filled copy; each case within RD_CR_LEVELS_ONE
 * (the 1:1 case) or RD_CR_LEVELS_SCALED levels, never above
 * RD_CR_LEVELS_MAX.  Why levels at 1:1: the case's samples drift across
 * the texels (above: the target maps 842 GS pixels to 2366 pixels, 2.810 a
 * GS pixel, the source 2.812 texels a GS pixel), and where a footprint
 * holds a crack the entry blends by its own weights, round(fraction x 256)
 * / 256 (sprite.hlsl reduce_crack_sample), where the device's filter takes
 * the fraction to its sub-texel bits its own way (Vulkan leaves the
 * rounding to the device, subTexelPrecisionBits): the two weights can lie a
 * 256th apart, a level of 8 bits where the texels lie 128 or more apart.
 * The Adreno 640's first run: 87 for 86 in green at pixel (3, 2), whose
 * sample lies 0.5025 texel past column 3 and 0.5027 past row 1, so the
 * entry weighs the far texels 129/256 on each axis where a filter that
 * truncates to 8 bits weighs them 128/256.  Against the device's own
 * picture by today's path (its run after that) the Adreno 640 drew 69
 * pixels of 2555280 more than a level apart, the largest 2 (A1938ACC for
 * A1918ACB at pixel (634, 27)): the device's filter and the entry's
 * weights each round, so two roundings can meet on one channel.  No exact
 * form exists without the device's own weights (texel fetches at 1:1
 * would drop the filter today's reduction applies), so the case is held to
 * the owner's bound for an imperceptible difference, 2 levels; the pass
 * line still says the pixels over 1 level and the largest.
 * The CPU's fill (rd__crack_reduce_cpu_at, crack_test.hlsli in C) stays: it
 * counts the crack texels, and the texels where the device's fill differs
 * from it are said in the line (the CPU test holds the C model to its
 * cases).  Any difference over the levels keeps today's fill for the run,
 * and so does a case that compares nothing: no crack texel on the CPU, none
 * today's fill changed on the device, or either picture read back all zero
 * (a draw that did not happen).  The refusal names the case, the first
 * pixel apart with its two values, how many pixels are over and the largest
 * difference (the CPU test covers the words: rd__crack_reduce_compare,
 * rd__crack_reduce_judge).  =sabotage gives the entry a reach of 0 (no crack
 * found): it must refuse.
 *
 * Switch: ICO_RD_CRACK_REDUCE=0|1|sabotage (the tests' word, no config
 * key) over RD_CRACK_REDUCE_DEFAULT: on in a release candidate
 * (ICO_RC_TOOLS), off in a release until the phone and the owner have seen
 * it; off after a lost start (ICO_LOSS_ROW). */
#ifndef PORT_RENDER_RD_CRACK_REDUCE_H
#define PORT_RENDER_RD_CRACK_REDUCE_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;
struct Replay;

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_CRACK_REDUCE_DEFAULT 1
#else
#define RD_CRACK_REDUCE_DEFAULT 0
#endif

#define RD_CRACK_REDUCE_NAME "sprite_reduce_crack_ps"
#define RD_CRACK_REDUCE_NAME_NODUAL "sprite_reduce_crack_ps_nodual"

/* why a frame keeps today's fill (the 10 s line's words) */
enum {
    RD_CR_WHY_NONE,   /* taken: the fill inside the reduction */
    RD_CR_WHY_OFF,    /* the switch, the build's default, the bench, the loss ladder */
    RD_CR_WHY_TEST,   /* no module, or its self-test not passed */
    RD_CR_WHY_MODE,   /* MSAA, the exact blend, a display layer, the present from SCENE,
                          the hold, a pass window, the border's strips */
    RD_CR_WHY_READ,   /* SCENE's colour read between list 7 and the reduction */
    RD_CR_WHY_DRAW,   /* a draw onto SCENE after list 7 of another form */
    RD_CR_WHY_AFTER,  /* SCENE touched after the reduction */
    RD_CR_WHY_NO_RED, /* no reduction from SCENE by the hardware sprite */
    RD_CR_WHY_AT,     /* the reduction's draw refused it (today's fill drawn there) */
    RD_CR_WHY_MISSED, /* the reduction drew another way: unfilled, the unit off */
    RD_CR_WHY_COUNT
};

/* a command's class after the fill's place (pure but for the target and
 * texture records): the fold's sprites are passed as folded */
enum {
    RD_CR_CLASS_NONE,        /* SCENE not touched */
    RD_CR_CLASS_OPAQUE,      /* opaque, depth and every channel written */
    RD_CR_CLASS_TRANSLUCENT, /* blended, depth tested, no depth write */
    RD_CR_CLASS_FOLDED,      /* drawn by the reduction after the fill (rd_fades_fold.c) */
    RD_CR_CLASS_READ,        /* SCENE read as a texture, by a post sprite or a copy */
    RD_CR_CLASS_OTHER,       /* any other draw or command onto SCENE */
};

int rd__crack_reduce_class(const RdCmd *c, const RdStateBlock *st, uint32_t scene, bool folded);
const char *rd__crack_reduce_why_text(int why);

/* the switch's word (NULL: the environment's): -1 unset, 0, 1, 2 sabotage */
int rd__crack_reduce_env(const char *env);
/* the bench's variant: -1 the switch's, 0 off, 1 on, 2 the depth kept to
 * the reduction with today's fill (the store's price alone) */
void rd__crack_reduce_force(int v);
bool rd__crack_reduce_on(void);
int rd__crack_reduce_test_state(const char **words);

void rd__crack_reduce_init(void);
void rd__crack_reduce_shutdown(void);
bool rd__crack_reduce_selftest(void);

/* rd_store_plan.c, before its walk: the frame's verdict and the
 * reduction's ordinal */
void rd__crack_reduce_scan(const RdFrame *f, int keep);
/* the store plan's walk: SCENE's depth kept to command ord (true: it is the
 * reduction this frame's plan keeps it to) */
bool rd__crack_reduce_keep_at(uint32_t ord);
/* this replay's plan keeps SCENE's depth to its reduction (the fill's late
 * scan then left out: no fill to place, or the bench's store row) */
bool rd__crack_reduce_keeps(void);
/* rd_crack_fill.c rd__crack_fill, where today's fill would arm: true, the
 * fill left to the reduction (not armed) */
bool rd__crack_reduce_claim(void);
/* rd_replay.c, the reduction's hardware sprite before its window */
void rd__crack_reduce_at(struct Replay *r);
/* rd_pixel_plan.c after rd__reduce_hw_note: the reach and share into the
 * DrawCB of the draw the twin will take */
void rd__crack_reduce_note(const RdPipeKeyInt *key, struct IcoDrawCB *cb);
/* rd_reduce_hw.c rd__reduce_hw_turn: the twin's key turned to the crack
 * entry inside the window (the key unchanged outside it) */
RdPipeKeyInt rd__crack_reduce_twin(const RdPipeKeyInt *twin);
/* rd_replay.c bindDraw: the draw's group (SCENE's depth in t2 inside the
 * window, else rd__tex_group_date's) */
RhiBindGroup rd__crack_reduce_group(RhiTexture t, RhiSampler s, RhiTexture date);
/* rd_reduce_hw.c rd__reduce_hw_end: the window closed */
void rd__crack_reduce_end(void);

/* the 10 s line and the counts (frames taken, seen; the last why) */
void rd__crack_reduce_line(void);
void rd__crack_reduce_counts(uint64_t *taken, uint64_t *seen, int *lastWhy);

/* crack_test.hlsli's crack_at in C over a depth of w x h floats (row
 * major): true and the texel it takes, else false (from = p) */
bool rd__crack_reduce_cpu_at(const float *z, int w, int h, int x, int y, int rx, int ry,
                             float share, int *fx, int *fy);

/* the self-test's levels (above): the 1:1 case's, the scaled case's, and
 * the bound neither may pass (the owner's: imperceptible, 2 levels) */
#define RD_CR_LEVELS_ONE 2
#define RD_CR_LEVELS_SCALED 1
#define RD_CR_LEVELS_MAX 2

/* one self-test case's outcome (rd__crack_reduce_selftest; pure parts here
 * for the CPU test): why it did not run (NULL: it ran), the first pixel more
 * than the case's levels apart (-1: none) and its two values, the pixels
 * over the levels, those over 1 level (whatever the levels: the pass line
 * says them) and the largest difference (levels of one channel), the
 * crack texels the CPU found, the texels today's fill changed on the
 * device, the texels where the device's fill and the CPU's differ (said,
 * not judged) and the pixels of each picture with any channel not zero (0:
 * that draw did not happen) */
typedef struct RdCrRun {
    const char *why;
    int bad, worst;
    uint8_t got[4], want[4];
    uint64_t texels, over, overOne, cracks, moved, cpuApart, drawnWant, drawnGot;
} RdCrRun;

/* want and got (w x h RGBA8, their row pitches in bytes) compared: o's bad,
 * got, want, over, overOne, worst, drawnWant and drawnGot set (the rest
 * kept) */
void rd__crack_reduce_compare(const uint8_t *want, uint32_t wantPitch, const uint8_t *got,
                              uint32_t gotPitch, uint32_t w, uint32_t h, int tol, RdCrRun *o);
/* a case's verdict at tol levels: 1 passed (words untouched), else 2 and
 * the words of the refusal (a case not run, the reference's or the drawn
 * picture's emptiness, or the first pixel apart with its two different
 * values, the pixels over tol and the largest difference) */
int rd__crack_reduce_judge(const RdCrRun *o, const char *name, uint32_t tw, int tol, bool sabotage,
                           char *words, size_t n);

#ifdef __cplusplus
}
#endif

#endif

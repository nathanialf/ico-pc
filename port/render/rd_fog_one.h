/* rd_fog_one.h: the fog in one pass on a GPU without the local read
 * (port/render/rd_fog_one.c, rd_fog_path.c; docs/port/RENDER_PERF.md, "The
 * fog in one pass").
 *
 * On a tile-based GPU without the local read (the Adreno 640 of the Pixel 4
 * XL, every tile-based phone whose driver has no
 * VK_KHR_dynamic_rendering_local_read) the fog of SCENE cost three passes
 * over the whole picture: the depth copied (rd_core.c rd__depth_copy_take,
 * the copy path the tile-based order took first), the fog in a pass of
 * SCENE's colour alone, and the crack fill above 1x in a pass of its own
 * after lists 4-6 (rd_crack_fill.c).  Two parts take two of them away:
 *
 * 1. The tile-based order in place first (rd_fog_path.c platformOrder,
 *    rd__fog_tiler_inplace): inplace, copy, buffer instead of copy, inplace,
 *    buffer, so the fog samples SCENE's depth where it is (RHI_STATE_DEPTH_READ,
 *    a pass that binds no depth: Vulkan's DEPTH_STENCIL_READ_ONLY_OPTIMAL,
 *    D3D11's shader resource view of a depth no view binds, OpenGL's depth
 *    texture with no framebuffer holding it).  The same bytes: the copy is
 *    the depth's bits, and the fog's self-test (rd_fog_selftest) still picks
 *    the first path that passes, so a device whose in-place read fails keeps
 *    the copy.  The stencil stays loaded and stored with the depth there
 *    (rd_stencil_selftest.c decide): the Adreno 710 that read the depth as
 *    far in place (commit a54e2f896) did so with the stencil cut, and the
 *    crack fill's own in-place read has run with the stencil kept on every
 *    tile-based GPU since.  ICO_RD_FOG_TILER=0 (the tests' A/B, no config
 *    key) and a start after a lost one (ICO_LOSS_ROW) keep the copy first.
 *
 * 2. The crack fill in the fog's pass (FOGFILL, rd__fog_fill_take from
 *    rd_replay.c doFog): where the fog reads SCENE's own depth in place or
 *    through its copy (not the local read, the MSAA epoch or the buffer
 *    path) and the crack fill is armed by it (Enhanced, above 1x), SCENE's
 *    colour is swapped with its snapshot texture at the fog, the fog's own
 *    pass begins without a load, the fill is its first draw (crack_fill_ps
 *    over every texel, rd_crack_fill.c rd__crack_fill_at_fog) and the fog
 *    its second, through fog_crack_ps: fog_lut_ps where the fill copied the
 *    texel, and at a texel the fill gave its nearer end's colour the end's
 *    depth texel and dither cell, so the crack is drawn what the end is
 *    drawn.  The fill then has no pass of its own after lists 4-6, and the
 *    fog's pass loads nothing.
 *    Not byte for byte: the crack takes its end's colour before lists 4-6
 *    instead of after them, and the crack is found on the depth before lists
 *    4-6 write theirs.  A texel that is no crack is the same bytes (the
 *    same fog arithmetic over the same colour); a crack whose end lists 4-6
 *    do not touch is the same bytes too.  Held to a measured gate per
 *    fixture (rd_fog_one_ab: tools/png_dirs_diff.py --gate, the numbers in
 *    rd_fog_one.cmake) and to a start-up self-test on the device
 *    (rd__fog_fill_selftest: a frame with cracks and nothing between the fog
 *    and the fill, where the two orders must give the same bytes).  On by
 *    default in a release candidate (ICO_RC_TOOLS) until the owner has seen
 *    it, off in a release (RD_FOG_FILL_DEFAULT); ICO_RD_FOG_FILL=0|1|sabotage
 *    is the tests' switch (no config key); a start after a lost one keeps it
 *    off (the loss ladder). */
#ifndef PORT_RENDER_RD_FOG_ONE_H
#define PORT_RENDER_RD_FOG_ONE_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct Replay;
struct IcoDrawCB;

/* ---------------------------------------- 1. the tile-based order in place */

/* ICO_RD_FOG_TILER: -1 unset, 0, 1 (env NULL reads the environment) */
int rd__fog_tiler_env(const char *env);
/* the tile-based order without the local read takes the in-place read
 * first (not ICO_RD_FOG_TILER=0, not after a lost start; read once a run) */
bool rd__fog_tiler_inplace(void);
/* its words for the start line */
const char *rd__fog_tiler_words(void);
/* the tests: the switch read again */
void rd__fog_tiler_reset(void);

/* -------------------------------------- 2. the crack fill in the fog's pass */

/* on in a release candidate (ICO_RC_TOOLS) until the owner has seen it,
 * off in a release */
#ifndef RD_FOG_FILL_DEFAULT
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_FOG_FILL_DEFAULT 1
#else
#define RD_FOG_FILL_DEFAULT 0
#endif
#endif

#define RD_FOG_FILL_NAME "fog_crack_ps"
#define RD_FOG_FILL_NAME_NODUAL "fog_crack_ps_nodual"

/* The gate the fill's pictures are held to (rd_fog_one_ab: tools/
 * png_dirs_diff.py --gate, its numbers read from here), every target of
 * every fixture against the fill in a pass of its own, a pixel's difference
 * its largest channel difference:
 *   - a pixel differs by at most RD_FOG_FILL_GATE_LEVELS levels, or is a
 *     wide pixel: a crack that took its end's colour before lists 4-6
 *     instead of after them (any difference), at most
 *     RD_FOG_FILL_GATE_WIDE_PPM a million of a work target's pixels or
 *     RD_FOG_FILL_GATE_WIDE_MIN, whichever is more, none in a 2 x 2 block
 *     (a crack is under a texel wide at every scale the fill draws at);
 *   - pixels differing at all at most RD_FOG_FILL_GATE_ANY_PPM a million;
 *   - the shown targets (SCENE, DISPLAY, the presented picture) at most
 *     RD_FOG_FILL_GATE_SHOWN_WIDE wide pixels: 500 a million of the Pixel
 *     4 XL's 3040 x 1440.
 * The share is the native draw's (rd_native.h RD_NATIVE_GATE_ANY_PPM), the
 * owner's "looks the same" bound; the wide allowance is the cracks', a
 * number of texels of the order of the fill's own count (unmeasured on the
 * phone: the game does not count them), for the owner to rule on with the
 * test's measured lines. */
#define RD_FOG_FILL_GATE_LEVELS 2u
#define RD_FOG_FILL_GATE_WIDE_PPM 500u
#define RD_FOG_FILL_GATE_WIDE_MIN 16u
#define RD_FOG_FILL_GATE_ANY_PPM 500u
#define RD_FOG_FILL_GATE_SHOWN_WIDE 2189u

/* fog_crack_ps's g_aux1.x bit 0: the crack's shift left out (the
 * self-test's sabotage) */
#define RD_FOG_FILL_AUX_NO_SHIFT 1u

/* why a fog drew without the fill in its pass (the 10 s line, --stats) */
enum {
    RD_FOG_FILL_WHY_NONE = 0, /* the fill drawn first in the fog's pass */
    RD_FOG_FILL_WHY_OFF,      /* the switch, the build's default 0, the bench, the loss ladder */
    RD_FOG_FILL_WHY_MODULE,   /* no fog_crack_ps module (or its two-pass twin) here */
    RD_FOG_FILL_WHY_TEST,     /* its self-test failed or has not run */
    RD_FOG_FILL_WHY_PATH,     /* the local read, the MSAA epoch, the buffer path, another depth */
    RD_FOG_FILL_WHY_FILL,     /* no crack fill armed by this fog (1x, Original, off, skipped) */
    RD_FOG_FILL_WHY_SWAP,     /* the fill's swap not allowed (its test, MSAA, the split, ...) */
    RD_FOG_FILL_WHY_PIPE,     /* a pipeline missing (the fog's twin or the fill's) */
    RD_FOG_FILL_WHY_COUNT
};

const char *rd__fog_fill_why_text(int why);

/* ICO_RD_FOG_FILL: -1 unset, 0, 1, 2 sabotage (env NULL reads the
 * environment) */
int rd__fog_fill_env(const char *env);

/* The fog's own gate, pure: why the fill cannot be drawn in this fog's
 * pass before the crack fill's own conditions (RD_FOG_FILL_WHY_NONE: it
 * may), in the order the switch, the modules, the path, the self-test.
 * wanted the switch; module the modules made; test 1 passed; otherPath
 * the local read, the MSAA epoch, the buffer path or a depth not the
 * colour target's own */
int rd__fog_fill_gate(bool wanted, bool module, int test, bool otherPath);

/* in force: the switch, the modules, the self-test passed */
bool rd__fog_fill_on(void);
/* the bench's switch (rd_bench.c): 0 off, 1 on (behind the modules and the
 * self-test), -1 the environment's and the default again */
void rd__fog_fill_force(int v);

/* fog_crack_ps's key for a fog key (fs RD_FS_FOG; any other key as it is) */
RdPipeKeyInt rd__fog_fill_twin(const RdPipeKeyInt *k);
/* the start-up set (rd_pipeline.c rd__enumerate_reachable_fog): the twin of
 * every key out[0..n0) of fs RD_FS_FOG, where the modules are made and the
 * switch asks for them */
uint32_t rd__fog_fill_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);

/* rd_replay.c doFog, after the depth source, before the fog's pass: true
 * when the fill was drawn as the first draw of the fog's pass now open on
 * SCENE (the swap taken, the fill disarmed for this replay), aux0 the words
 * fog_crack_ps reads (rd__fog_fill_cb); false: the fog draws as before.
 * pl the fog's planned passes (their twins' pipelines checked before
 * anything is drawn); otherPath as rd__fog_fill_gate's.  Counted. */
bool rd__fog_fill_take(struct Replay *r, RdTargetRec *tc, const RdTargetRec *tz, bool otherPath,
                       const RdDrawPass *pl, int npl, uint32_t aux0[4]);
/* the fog's DrawCB words for fog_crack_ps (after fillDrawCB) */
void rd__fog_fill_cb(struct IcoDrawCB *cb, const uint32_t aux0[4]);
/* doFog's pass key after the fill: fog_crack_ps's twin where its pipeline
 * is made (else kept, counted and said) */
void rd__fog_fill_key(RdPipeKeyInt *k);

/* the modules (rd_lamps.c rd__lamps_init / rd__lamps_shutdown) */
void rd__fog_fill_init(void);
void rd__fog_fill_shutdown(void);

/* The start-up self-test (rd_fog_path.c rd_fog_selftest, and again at a
 * new SCENE size, rd__fog_scene_remade): true when passed, not asked or not
 * applicable (the fog's depth by the local read or the buffer path, where
 * the fill has no pass of its own to save) */
bool rd__fog_fill_selftest(void);
/* 0 not run, 1 passed, 2 failed or not run with a reason, 3 not applicable;
 * words its line's */
int rd__fog_fill_test_state(const char **words);

/* The self-test's frame: RD_FOG_FILL_COLS columns of cells, a slit
 * RD_FOG_FILL_SLIT sixteenths of a GS pixel wide after each but the last.
 * rd__fog_fill_slit: the slit after column k (1 .. RD_FOG_FILL_COLS - 1)
 * of a frame w GS pixels wide on a target of sx texels a GS pixel with ox
 * texels left out (RdTargetRec), its left edge in 12.4 from the frame's
 * left: a texel centre inside it at least sx / 32 texels from either edge
 * at every scale and crop (rd_fog_one_test at the phones' scales) */
#define RD_FOG_FILL_COLS 17u
#define RD_FOG_FILL_SLIT 2
int32_t rd__fog_fill_slit(uint32_t k, uint32_t w, float sx, float ox);

/* the 10 s line (rd_lamps.c rd_lamps_line) */
void rd__fog_fill_line(void);
/* the run's counts since rd_init (the tool's --stats): fogs with the fill
 * in their pass, fogged replays, the last reason one was not */
void rd__fog_fill_counts(uint64_t *taken, uint64_t *seen, int *lastWhy);
/* the last replay's (the A/B) */
void rd__fog_fill_replay(uint32_t *taken, uint32_t *seen);

/* rd_crack_fill.c: the fill's side.  rd__crack_fill_fog_why: why the fill
 * armed at this fog cannot be drawn in its pass (RD_FOG_FILL_WHY_FILL,
 * _SWAP, _PIPE) or RD_FOG_FILL_WHY_NONE; rd__crack_fill_at_fog: the swap,
 * the pass begun on SCENE's colour without a load, the fill over every
 * texel, the fill disarmed; aux0 fog_crack_ps's words (the reach, the
 * share, EARLY); false when the swap could not be taken (nothing drawn, the
 * fill still armed) */
int rd__crack_fill_fog_why(const RdTargetRec *tc);
bool rd__crack_fill_at_fog(struct Replay *r, RdTargetRec *tc, uint32_t aux0[4]);
/* the self-test's replays: the crack fill as if the preset were Enhanced
 * (1), not drawn at all (2), as the settings say (0) */
void rd__crack_fill_test_mode(int mode);

#ifdef __cplusplus
}
#endif

#endif

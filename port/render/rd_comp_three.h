/* rd_comp_three.h: the shadow composites of one shadow as one draw
 * (port/render/rd_comp_three.c, the pure parts in rd_comp_three_math.c;
 * docs/port/RENDER_PERF_2.md "The shadow composites as one draw").
 *
 * What.  Shadow.c composites its three blur levels into SCENE with three
 * sprites in a row (list 3: SHADOW2, SHADOW1, SHADOW0), each the LERP
 * (Cs - Cd) As + Cd under ATST GREATER 0, MODULATE with TCC, its own vertex
 * alpha, DATE (DATM 0) and Z write off; they share one pass and one DATE
 * set-up (rd_date_one.c).  Each draw's blend rounds to 8 bits.  Here the
 * three are one draw, sprite_comp3_ps: each level's colour and alpha as
 * sprite_comp_ps makes them (the same texel, vertex colour and alpha test),
 * combined in the shader as
 *     S = the sum over the kept levels of Cs_k f_k times every (1 - f_j)
 *         after it,   F = the product of (1 - f_k),   f_k = min(As_k, 0x80) / 0x80
 * and blended once: Cd' = S + Cd F (rd_pipeline.c RD_BP_DST_FIX: dst factor
 * SRC1), the alpha the last kept level's As (ONE / ZERO, as each draw writes
 * it).  A level its alpha test discards is the identity, as its draw is; no
 * level kept: discarded (the destination untouched, as by the three).
 *
 * NOT byte-exact: a reversible item under the owner's rule (a picture change
 * only where it is not noticeable, fixed for this release at "within 2
 * levels everywhere").  Against today's three blends, each rounded to
 * nearest, over Cd 0-255, As 0-128 on each level and Cs 0, 32, 64, 128, 200,
 * 255 (rd_c3_model_*, the test's brute force): at most 1 level with the
 * factor and the colour exact in the blender, 2 with the factor held at 8
 * bits, 3 at 9 inputs where the blender holds both the factor and the
 * colour at 8 bits and rounds each step's factor too (rd_c3_cases: those
 * nine and the 2-level corners).  Today's own three blends are up to 3
 * levels from the GS's floors.  The start-up self-test draws those inputs
 * on the device both ways: more than 2 levels anywhere refuses the unit.
 *
 * Where.  Vulkan with dual-source blending, single-sampled, not the exact
 * blend; a device without dual-source blending keeps the three draws (the
 * Mali class: its composites are two passes each, rd_pipeline.c
 * rd__expand_no_dual, and this unit's module is never made there).  Two or
 * three composites in a row are one draw where:
 *   - each is a shadow composite (rd_shadow_box.c rd__shadow_box_comp_alpha,
 *     the box scan's role), its largest As at most 0x80;
 *   - each key is the composite's form of sprite_ps's dual-source plain build
 *     (rd_comp_spec_key_form COMPOSITE, gs.nodual 0, no destination read)
 *     and its DrawCB of sprite_comp_ps's flags (rd_comp_spec_flags_why:
 *     TEXTURED, TCC, with or without DATE by the snapshot), one pass, one run
 *     of its own (nothing joined);
 *   - each follows the one before with nothing drawn between: the same pass
 *     and write serial, the same DATE set-up (rd_date_one.c shares it), key,
 *     pipeline, FrameCB, alpha test words, DATE flags, vertex count and
 *     positions, scissor before the volumes' box; each draw's vertex colour
 *     one colour; each level's normalised UVs an affine map of the last's
 *     (exact to 1e-6 at every vertex).
 * The one draw is drawn where the last composite's run is (the run turned in
 * place: its vertices, the key with the entry and blend changed, the DrawCB
 * with the other levels' colours and maps, a group of four textures), with
 * its scissor the hull of the composites' own (each cut to the volumes' box
 * or their rectangles, rd_shadow_rects.c): a pixel outside a composite's
 * own reads its level's alpha 0 (the box's and the rectangles' proof), so
 * that level is the identity there.  Anything else draws the held
 * composites as they were, in order, before it (counted by why).
 *
 * Switch: ICO_RD_COMP_THREE=0|1|sabotage (the tests' word, no config key)
 * over RD_COMP_THREE_DEFAULT: on in a release candidate (ICO_RC_TOOLS), off
 * in a release; off after a lost start (ICO_LOSS_ROW).  Off, both hooks
 * return at once and the replay is today's, byte for byte.  =sabotage: the
 * self-test's one draws take the second level's vertex alpha at 3/4, so it
 * must refuse.
 *
 * Start-up self-test (rd__c3_selftest, rd_start_checks.c RD_CHECK_COMP_THREE,
 * appended): a frame on SCENE at its real size and scale, a destination
 * (DECAL, nearest), then two shadows' composites: one of three 32x32 levels
 * in 4x4-texel cells holding rd_c3_cases' inputs and random ones (each
 * channel its own Cs and Cd), one of the game's level sizes (106x64,
 * 212x128, 424x256) from random sources with a third of their alphas 0 and
 * the game's vertex alpha; replayed with the unit off and on, SCENE read
 * back each time.  Passed: every texel within 2 levels on every channel,
 * the on replay took both shadows as one draw each (6 composites, 2 draws),
 * the off replay none.  Anything else keeps the draws for the run, said in
 * one line with the largest difference and where. */
#ifndef PORT_RENDER_RD_COMP_THREE_H
#define PORT_RENDER_RD_COMP_THREE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rhi.h"
#include "shader_consts.h"

#ifdef __cplusplus
extern "C" {
#endif

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_COMP_THREE_DEFAULT 1
#else
#define RD_COMP_THREE_DEFAULT 0
#endif

#define RD_C3_NAME "sprite_comp3_ps"
#define RD_C3_NAME_DATE "sprite_comp3_date_ps"

/* the bound: the largest level difference the self-test accepts */
#define RD_C3_LEVELS 2
/* the UV map's tolerance (normalised units) */
#define RD_C3_UV_EPS 1e-6

/* why a shadow composite was drawn as before (the 10 s line's words) */
enum {
    RD_C3_WHY_NONE = 0, /* inside the one draw */
    RD_C3_WHY_OFF,      /* the switch, the build's default, the bench, the loss ladder */
    RD_C3_WHY_TEST,     /* no module, or its self-test not passed */
    RD_C3_WHY_DEVICE,   /* no dual-source blending, MSAA, not Vulkan */
    RD_C3_WHY_FORM,     /* the key, the DrawCB's flags, two passes, a run joined */
    RD_C3_WHY_ALPHA,    /* a level's largest As above 0x80 */
    RD_C3_WHY_ALONE,    /* no composite of the same shadow before or after it */
    RD_C3_WHY_MATCH,    /* the one before differs (pass, key, DATE, vertices, colour) */
    RD_C3_WHY_MAP,      /* a level's UVs not an affine map of the last's */
    RD_C3_WHY_PIPE,     /* the one draw's pipeline or group not made */
    RD_C3_WHY_COUNT
};

const char *rd__c3_why_text(int why);

/* ------------------------------------------------- the pure parts */

/* the switch's word (NULL: the environment's): 0 (0, off), 1 (1, on), 2
 * (sabotage), -1 unset or another word */
int rd_c3_env(const char *env);
/* a vertex colour packed as the shader reads it (R | G << 8 | B << 16 | A << 24) */
uint32_t rd_c3_pack(const uint8_t rgba[4]);
/* true with *packed when every vertex has one colour */
bool rd_c3_one_colour(const IcoSpriteVertex *v, uint32_t n, uint32_t *packed);
/* true when the two draws' vertices stand at the same places (x, y, z) */
bool rd_c3_same_places(const IcoSpriteVertex *a, const IcoSpriteVertex *b, uint32_t n);
/* the level's normalised UVs (u invW - crop, v invH) as an affine map of the
 * last level's at every vertex: map = (su, sv, ou, ov) with
 * level = last * s + o, exact to RD_C3_UV_EPS; false where none is */
bool rd_c3_uv_map(const IcoSpriteVertex *lv, float lInvW, float lInvH, float lCrop,
                  const IcoSpriteVertex *cv, float cInvW, float cInvH, float cCrop, uint32_t n,
                  float map[4]);
/* the hull of a and b (an empty one, w or h 0, is left out) */
RhiRect rd_c3_hull(RhiRect a, RhiRect b);
/* a cut to b (w 0 when they do not meet) */
RhiRect rd_c3_cut(RhiRect a, RhiRect b);

/* the arithmetic (the CPU test's proof and the self-test's reference
 * inputs): today's three hardware LERPs, each rounded to nearest (q8: the
 * factor held at 8 bits), and the one draw (f8: F at 8 bits, s8: S at 8
 * bits), each over n levels in the draws' order, cs and as per level (As 0:
 * the level discarded) */
int rd_c3_model_today(int cd, const int *cs, const int *as, int n, bool q8);
int rd_c3_model_one(int cd, const int *cs, const int *as, int n, bool f8, bool s8);

/* the inputs the self-test draws first: Cs (every level), As of the three
 * levels, Cd */
typedef struct RdC3Case {
    uint8_t cs, a[3], cd;
} RdC3Case;

#define RD_C3_CASES 14
extern const RdC3Case rd_c3_cases[RD_C3_CASES];

/* ------------------------------------------------- the replay */

/* rd_lamps.c: the module made (Vulkan, dual-source) and the state cleared;
 * the module and the group's layout destroyed */
void rd__c3_init(void);
void rd__c3_shutdown(void);
/* in force: the switch, the module, the self-test passed */
bool rd__c3_on(void);
/* the bench's variant: -1 the switch's, 0 off, 1 on (still behind the
 * module and the self-test) */
void rd__c3_force(int v);
/* 0 not run, 1 passed, 2 failed or not run with a reason; its words */
int rd__c3_test_state(const char **words);
/* the start-up self-test (above); true when passed or not asked */
bool rd__c3_selftest(void);

/* rd_pipeline.c: the entries' slots, their names, the group's layout
 * (t1, s1, t2, t3, s3, t4, s4) */
bool rd__c3_fs(uint8_t fs);
const char *rd__c3_fs_name(uint8_t fs);
RhiBindGroupLayout rd__c3_layout(void);

/* the 10 s line (rd_lamps.c), the run's counts (rd_replay_tool --stats):
 * composites inside a one draw, one draws, composites seen, the last why */
void rd__c3_line(void);
void rd__c3_counts(uint64_t *taken, uint64_t *draws, uint64_t *seen, int *lastWhy);
/* the last replay's: composites inside a one draw, one draws, seen */
void rd__c3_replay(uint32_t *taken, uint32_t *draws, uint32_t *seen);

#ifdef __cplusplus
}
#endif

#endif /* PORT_RENDER_RD_COMP_THREE_H */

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
 * levels everywhere").  Each level's factor is held at 8 bits in the shader
 * (round(As x 255 / 128) / 255), the factor a blender with 8-bit factors
 * takes from each draw's c1, so the one draw folds the factors the three
 * blends take.  The bound, rounding to nearest with both factors and colours
 * at 8 bits (RD_C3_BL_Q8): today's three each round within half a level,
 * carried on by the factors after them, so they lie within
 * 0.5 (1 + g3 + g2 g3) < 1.5 levels of the exact chain on the same factors
 * (g = 1 - f, below 1 for As 1 and up); the one draw rounds S to 8 bits
 * (0.5), F to 8 bits (0.5 Cd / 255 <= 0.5) and its blend (0.5): within 1.5.
 * The two then lie under 3 apart, and as whole levels within 2.  The
 * Adreno 640 is this blender: its first self-test (each factor then exact
 * in the shader) read 8C for 89 at rd_c3_cases[0], 140 for 137 in the model.
 * The CPU test's sweep (rd_c3_model_*: Cd 0-255, As 0-128 on each level in
 * steps of 7 and its ends, Cs 0, 32, 64, 128, 200, 255) holds 2 there and
 * with the factor exact in the blender (RD_C3_BL_EXACT).  Rounding down
 * (RD_C3_BL_DOWN): each of the three loses up to a level, the one draw one,
 * so the one draw adds RD_C3_BIAS_DOWN to S (rd_c3_bias, by the native
 * draw's measured rounding, rd_native_round.h; 0 for every other kind and
 * where not measured): today's then lie in (E - 3, E], the one draw's in
 * (E - 3, E], within 2 where S is not under the bias; where every kept
 * level's Cs is 0 S is 0, the bias is lost to the target's clamp, and Cs 0,
 * As 21 1 1, Cd 158 gives 130 for 127, 3 levels.  An 8-bit-products blender
 * (RD_C3_BL_PRODUCTS: each step's two products rounded apart, up to a level
 * either way) has no bias that holds: at 0 Cs 32, As 14 14 14, Cd 29 is 3
 * under and Cs 32, As 21 1 1, Cd 76 is 3 over, and every bias from -1 to 1
 * in halves leaves inputs over 2 (lavapipe's forest tint is this model's,
 * so its self-test may refuse the unit).  The start-up self-test draws
 * rd_c3_cases (the nine inputs the 8-bit blender reached 3 at with the
 * factors exact in the shader, then corners) and random inputs on the
 * device both ways: more than 2 levels anywhere refuses the unit.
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

#include "rd_native_round.h"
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

/* the blenders the arithmetic models (the CPU test's proof):
 *   EXACT     the factor exact, each blend rounded to nearest once
 *   Q8        the factor (c1) and the colour (c0) held at 8 bits, rounded
 *             to nearest once (the Adreno 640: its first self-test read 8C
 *             for 89 at rd_c3_cases[0], this model's 140 for 137)
 *   DOWN      as Q8, each blend rounded down
 *   PRODUCTS  as Q8, each product rounded to nearest, then added (an
 *             8-bit-products blender: lavapipe's forest tint, 11 of 24
 *             channels a level above the GS's floor, is this model's) */
typedef enum RdC3Blender {
    RD_C3_BL_EXACT,
    RD_C3_BL_Q8,
    RD_C3_BL_DOWN,
    RD_C3_BL_PRODUCTS,
    RD_C3_BL_N
} RdC3Blender;

/* the one draw's bias in levels where the blend rounds down (rd_c3_bias) */
#define RD_C3_BIAS_DOWN (-1.0f)
/* today's three hardware LERPs on blender b, and the one draw
 * (sprite_comp3_ps: each level's factor held at 8 bits, S plus bias levels
 * clamped to 0..1, then the blender's Cs + Cd F), each over n levels in the
 * draws' order, cs and as per level (As 0: the level discarded) */
int rd_c3_model_today(int cd, const int *cs, const int *as, int n, RdC3Blender b);
int rd_c3_model_one(int cd, const int *cs, const int *as, int n, RdC3Blender b, float bias);
/* the one draw's bias (levels) for the device's blend rounding as the native
 * draw's check measured it (rd_native_round.h rd__blend_round_device):
 * RD_C3_BIAS_DOWN where it rounds down, else 0 (to nearest, within a level,
 * not measured) */
float rd_c3_bias(bool measured, RdBlendRound kind);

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

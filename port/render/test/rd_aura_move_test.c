/* rd_aura_move_test.c: the pure parts of the aura at the shadow break
 * (port/render/rd_aura_move.c, CPU only):
 *   - the paste's reasons (LERP As, no PABE, FBA, DATE or alpha test,
 *     textured);
 *   - the form (the source term (Cs a) >> 7 from the shader, Cd (1 - a) from
 *     the blender, a = min(As, 128) / 128) against the GS's floor under each
 *     model (a exact or at 10 or 16 bits, the arithmetic exact, in half or
 *     single floats; lavapipe's 8-bit fixed point, a at 8 bits, each product
 *     rounded): every Cs, Cd and As 0..128 within RD_AM_GATE_LEVELS, As 0
 *     and 128 exact; lavapipe's measured texel (the first form's 2 levels);
 *   - the paste's RGBAQ within RD_AM_RGBAQ_MAX (the game's 64);
 *   - the feedback loop on the CPU (SCENE pasted, FEED128 the rounded
 *     average of two pasted SCENE pixels, the next picture's paste reading
 *     it through RGBAQ 64, a new scene under it each picture): after 12
 *     pictures SCENE within RD_AM_DRIFT_LEVELS of the GS's loop for every
 *     As 1..128 under every model (the same bytes at As 128 where the
 *     arithmetic is exact); RGBAQ 128's largest printed (refused);
 *   - the plan's walk on hand-built frames: moved (the range and the paste
 *     found, the state at list 8 recorded) at the shadow break, and at the
 *     glow's break (SCENE bound again after list 7's WORK0: the range after
 *     it, a Z write before it no refusal); refused for a SCENE depth write
 *     between, an aura target drawn into after the last break, a mesh in
 *     the range, no break, the paste with PABE; no aura: -1;
 *   - the paste's pipeline: the blend state its key is made with
 *     (rd__key_blend_state: ONE / ONE_MINUS_SRC_ALPHA, alpha CONSTANT /
 *     ZERO) applied to fx_frame_ps's output by an 8-bit blender, the sum
 *     rounded once or each product rounded: every Cs, Cd, As 0..128 within
 *     RD_AM_GATE_LEVELS, alpha As; the first key (RD_NODUAL_ONEPASS alone:
 *     SRC_ALPHA, the premultiplied term weighted twice) gives the Pixel 4
 *     XL's self-test bytes 0B0E1125 where the GS gives 1F272625;
 *   - the 10 s line's text. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_aura_move.h"
#include "rd_onepass.h" /* RD_NODUAL_ONEPASS: the key's first form */

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* the factor's bits (0 exact), the arithmetic's significant bits (0 exact,
   11 half, 24 single), 8-bit fixed point with each product rounded
   (lavapipe).  An 8-bit factor with half floats is left out (2 levels at As
   60 and 67: rd_aura_move.h) */
static const int kModels[][3] = {{0, 0, 0},   {0, 11, 0}, {0, 24, 0}, {10, 11, 0},
                                 {16, 24, 0}, {8, 24, 0}, {8, 0, 1},  {0, 0, 1}};
#define NMODELS ((int)(sizeof(kModels) / sizeof(kModels[0])))

/* the target ids the walk is given: SCENE, AURA_WORK, WORK0, FEED128, AURA_TAP */
static const uint32_t kIds[5] = {1, 14, 6, 12, 15};

static void target(RdFrame *f, int l, uint32_t color, uint32_t depth)
{
    RdCmd *c = rd__st_push(f, l, RDC_TARGET);
    if (c) {
        c->u[0] = color;
        c->u[1] = depth;
        c->u[2] = 512u | (448u << 16);
    }
}

static void post(RdFrame *f, int l, uint8_t kind)
{
    RdCmd *c = rd__st_push(f, l, RDC_POST_STUB);
    if (c) {
        c->b[0] = kind;
    }
}

/* the paste with its record: RGBAQ (rgb, rgb, rgb, 128) */
static void paste(RdFrame *f, uint8_t rgb)
{
    RdPostRec p;
    memset(&p, 0, sizeof(p));
    p.rgba[0] = p.rgba[1] = p.rgba[2] = rgb;
    p.rgba[3] = 128;
    RdCmd *c = rd__st_push(f, 8, RDC_POST_STUB);
    if (c) {
        c->b[0] = RD_POST_AURA;
        c->u[1] = rd__frame_payload(f, &p, (uint32_t)sizeof(p));
        c->u[2] = (uint32_t)sizeof(p);
    }
}

/* the committed frames' shape: list 0 a mesh on SCENE, list 3 the resolve
   and a composite, list 8 AURA_WORK (SCENE's depth), WORK0, FEED128, then
   SCENE and the paste.  what: 0 the shape, 1 a Z write between, 2 the
   glow's WORK0 drawn into in list 7 (then SCENE bound again: the break the
   range moves to), 3 a mesh in the range, 4 no resolve, 5 the paste with
   PABE, 6 no aura, 7 the paste's RGBAQ 128, 8 the glow's WORK0 and WORK0
   drawn into again after SCENE's last binding in list 7, 9 the Z write of 1
   and the glow of 2 (the write before the glow's break) */
static void build(RdFrame *f, int what)
{
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    target(f, 0, kIds[0], kIds[0]);
    (void)rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_ON);
    (void)rd__st_push(f, 0, RDC_MESH);
    if (what != 4) {
        (void)rd__st_push(f, 3, RDC_SHADOW_RESOLVE);
    }
    (void)rd__st_push1(f, 3, RDC_ZWRITE, what == 1 || what == 9 ? RD_ZWRITE_ON : RD_ZWRITE_OFF);
    target(f, 3, kIds[0], kIds[0]);
    (void)rd__st_push(f, 3, RDC_SCREEN);
    if (what == 2 || what == 8 || what == 9) {
        target(f, 7, kIds[2], 0);
        post(f, 7, RD_POST_FLARE);
    }
    (void)rd__st_push1(f, 7, RDC_ZWRITE, RD_ZWRITE_OFF);
    target(f, 7, kIds[0], kIds[0]);
    post(f, 7, RD_POST_MOTION_BLUR);
    if (what == 8) {
        target(f, 7, kIds[2], 0); /* after the last break: refused */
        post(f, 7, RD_POST_FLARE);
    }
    if (what != 6) {
        target(f, 8, kIds[1], kIds[0]);
        post(f, 8, RD_POST_AURA);
        if (what == 3) {
            (void)rd__st_push(f, 8, RDC_SKINNED);
        }
        target(f, 8, kIds[2], 0);
        post(f, 8, RD_POST_AURA);
        target(f, 8, kIds[3], 0);
        post(f, 8, RD_POST_AURA);
    }
    target(f, 8, kIds[0], kIds[0]);
    (void)rd__st_push1(f, 8, RDC_PABE, what == 5 ? 1 : 0);
    RdCmd *c = rd__st_push(f, 8, RDC_ALPHA);
    if (c) {
        c->b[0] = RD_BLEND_LERP_AS_ALT;
    }
    c = rd__st_push(f, 8, RDC_TEXTURE);
    if (c) {
        c->u[0] = 0; /* no record: an image, not a target */
        c->b[0] = RD_TEXFN_MODULATE;
        c->b[1] = RD_TCC_RGBA;
    }
    (void)rd__st_push1(f, 8, RDC_ABE, 1);
    paste(f, what == 7 ? 128 : 64);
}

/* ---------------------------------------------- the paste's pipeline
 * The blend state the paste's key is made with (rd__key_blend_state, as
 * the device gets it) applied to fx_frame_ps's output for the form (c0.rgb
 * = (Cs a') >> 7, c0.a = a' / 128, a' = min(As, 128)) over Cd: a blender
 * holding every factor at 8 bits (the constant 128 / 255 too), the sum in
 * floats rounded once (perTerm 0) or each product rounded (perTerm 1:
 * lavapipe).  The test the first key failed on the Pixel 4 XL. */
static double bfactor(RhiBlendFactor f, double srcA)
{
    const double k = 128.0 / 255.0;
    switch (f) {
    case RHI_BF_ZERO:
        return 0.0;
    case RHI_BF_ONE:
        return 1.0;
    case RHI_BF_SRC_ALPHA:
        return srcA;
    case RHI_BF_ONE_MINUS_SRC_ALPHA:
        return 1.0 - srcA;
    case RHI_BF_CONSTANT:
        return k;
    case RHI_BF_ONE_MINUS_CONSTANT:
        return 1.0 - k;
    default:
        return -1.0; /* a factor the paste never takes: fails the check */
    }
}

static int blendCh(const RhiBlendState *b, int alpha, int src, int dst, int a8, int perTerm)
{
    const double sa = (double)a8 / 255.0;
    const double fs = bfactor(alpha ? b->srcAlpha : b->srcColor, sa);
    const double fd = bfactor(alpha ? b->dstAlpha : b->dstColor, sa);
    if (fs < 0.0 || fd < 0.0) {
        return -1000;
    }
    /* the factors at 8 bits */
    const double f8s = floor(fs * 255.0 + 0.5) / 255.0, f8d = floor(fd * 255.0 + 0.5) / 255.0;
    if (perTerm) {
        return (int)floor((double)src * f8s + 0.5) + (int)floor((double)dst * f8d + 0.5);
    }
    return (int)floor((double)src * f8s + (double)dst * f8d + 0.5);
}

/* the paste of texel (cs, as) over SCENE's cd (cs after MODULATE by RGBAQ
   64: what the texel's half is): the stored RGB channel and alpha */
static void pasteHw(const RhiBlendState *b, int cs, int cd, int as, int perTerm, int *rgb,
                    int *alpha)
{
    const int ap = as < 128 ? as : 128;
    const int a8 = (int)floor((double)ap / 128.0 * 255.0 + 0.5); /* c0.a at 8 bits */
    const int c0 = (cs * ap) >> 7;
    *rgb = blendCh(b, 0, c0, cd, a8, perTerm);
    *alpha = blendCh(b, 1, a8, 0x40, a8, perTerm);
}

static void checkPastePipeline(void)
{
    RdPipeKeyInt k;
    memset(&k, 0, sizeof(k));
    k.colorFmt = RHI_FMT_RGBA8_UNORM;
    rd__aura_move_key_of(&k);
    const RhiBlendState b = rd__key_blend_state(&k);
    CHECK(b.enable && b.srcColor == RHI_BF_ONE && b.dstColor == RHI_BF_ONE_MINUS_SRC_ALPHA &&
          b.srcAlpha == RHI_BF_CONSTANT && b.dstAlpha == RHI_BF_ZERO && b.writeMask == 0xF);
    int worst = 0, worstA = 0;
    for (int perTerm = 0; perTerm < 2; perTerm++) {
        for (int as = 0; as <= 128; as++) {
            for (int cs = 0; cs < 256; cs++) {
                for (int cd = 0; cd < 256; cd++) {
                    int rgb = 0, alpha = 0;
                    pasteHw(&b, cs, cd, as, perTerm, &rgb, &alpha);
                    const int e = abs(rgb - rd__aura_move_gs(cs, cd, as));
                    const int ea = abs(alpha - as);
                    worst = e > worst ? e : worst;
                    worstA = ea > worstA ? ea : worstA;
                }
            }
        }
    }
    printf("the paste's pipeline over every Cs, Cd, As 0..128: the largest %d level(s), alpha %d\n",
           worst, worstA);
    CHECK(worst <= (int)RD_AM_GATE_LEVELS && worstA == 0);
    /* the Pixel 4 XL's texel 2 of 256: SCENE's dark cell 1 (3, 5, 11),
       DISPLAY's bright cell 1 (207, 250, 213) at As 37, Cs its half
       (103, 125, 106): the GS 1F272625 */
    static const int kCs[3] = {103, 125, 106}, kCd[3] = {3, 5, 11}, kGs[3] = {0x1F, 0x27, 0x26},
                     kPhone[3] = {0x0B, 0x0E, 0x11};
    RdPipeKeyInt old = k;
    old.gs.nodual = (uint8_t)RD_NODUAL_ONEPASS; /* the first key */
    const RhiBlendState bo = rd__key_blend_state(&old);
    for (int ch = 0; ch < 3; ch++) {
        int rgb = 0, alpha = 0, rgbOld = 0, alphaOld = 0;
        CHECK(rd__aura_move_gs(kCs[ch], kCd[ch], 37) == kGs[ch]);
        pasteHw(&b, kCs[ch], kCd[ch], 37, 0, &rgb, &alpha);
        pasteHw(&bo, kCs[ch], kCd[ch], 37, 0, &rgbOld, &alphaOld);
        CHECK(abs(rgb - kGs[ch]) <= (int)RD_AM_GATE_LEVELS && alpha == 0x25);
        CHECK(rgbOld == kPhone[ch] && alphaOld == 0x25); /* the phone's bytes */
    }
}

int main(void)
{
    checkPastePipeline();

    /* the paste's reasons */
    RdDrawState d;
    memset(&d, 0, sizeof(d));
    d.abe = 1;
    d.blend = RD_BLEND_LERP_AS_ALT;
    CHECK(rd__aura_move_paste_why(&d, 1) == RD_AM_WHY_MOVED);
    CHECK(rd__aura_move_paste_why(&d, 0) == RD_AM_WHY_PASTE);
    d.pabe = 1;
    CHECK(rd__aura_move_paste_why(&d, 1) == RD_AM_WHY_PASTE);
    d.pabe = 0;
    d.fba = 1;
    CHECK(rd__aura_move_paste_why(&d, 1) == RD_AM_WHY_PASTE);
    d.fba = 0;
    d.blend = RD_BLEND_LERP_FIX;
    CHECK(rd__aura_move_paste_why(&d, 1) == RD_AM_WHY_PASTE);
    d.blend = RD_BLEND_LERP_AS;
    d.test.ate = 1;
    CHECK(rd__aura_move_paste_why(&d, 1) == RD_AM_WHY_PASTE);

    /* the arithmetic: every Cs, Cd, As under every model */
    int worst = 0, worstLow = 0;
    for (int m = 0; m < NMODELS; m++) {
        for (int as = 0; as <= 128; as++) {
            for (int cs = 0; cs < 256; cs++) {
                for (int cd = 0; cd < 256; cd++) {
                    const int e =
                        rd__aura_move_hw(cs, cd, as, kModels[m][0], kModels[m][1], kModels[m][2]) -
                        rd__aura_move_gs(cs, cd, as);
                    const int a = e < 0 ? -e : e;
                    worst = a > worst ? a : worst;
                    worstLow = e < worstLow ? e : worstLow;
                    if (as == 0 || as == 128) {
                        CHECK(e == 0);
                    }
                }
            }
        }
    }
    printf("blender models: the largest difference %d level, the lowest %d\n", worst, worstLow);
    CHECK(worst <= (int)RD_AM_GATE_LEVELS);
    /* lavapipe's texel (Cs 250, Cd 5, As 37: the first form gave 77) */
    CHECK(rd__aura_move_gs(250, 5, 37) == 75);
    CHECK(rd__aura_move_hw(250, 5, 37, 8, 0, 1) == 76);

    /* the paste's RGBAQ */
    static const uint8_t kGame[4] = {64, 64, 64, 128}, kWhole[4] = {128, 128, 128, 128},
                         kOne[4] = {64, 65, 64, 128};
    CHECK(rd__aura_move_gain_ok(kGame));
    CHECK(!rd__aura_move_gain_ok(kWhole));
    CHECK(!rd__aura_move_gain_ok(kOne));

    /* the feedback loop, 12 pictures */
    enum { N = 64 };

    int maxGame = 0, maxWhole = 0;
    for (int r = 0; r < 2; r++) {
        const int rgbaq = r ? 128 : (int)RD_AM_RGBAQ_MAX; /* the paste's MODULATE */
        for (int m = 0; m < NMODELS; m++) {
            for (int as = 1; as <= 128; as++) {
                int gsScene[N], hwScene[N], gsFeed[N / 2], hwFeed[N / 2];
                for (int k = 0; k < N / 2; k++) {
                    gsFeed[k] = hwFeed[k] = (k * 37) % 256;
                }
                for (int pic = 0; pic < 12; pic++) {
                    for (int k = 0; k < N; k++) {
                        const int scene = (k * 13 + pic * 29) % 256; /* the picture's own scene */
                        gsScene[k] = rd__aura_move_gs((gsFeed[k / 2] * rgbaq) >> 7, scene, as);
                        hwScene[k] = rd__aura_move_hw((hwFeed[k / 2] * rgbaq) >> 7, scene, as,
                                                      kModels[m][0], kModels[m][1], kModels[m][2]);
                    }
                    for (int k = 0; k < N / 2; k++) {
                        gsFeed[k] = (gsScene[2 * k] + gsScene[2 * k + 1] + 1) / 2;
                        hwFeed[k] = (hwScene[2 * k] + hwScene[2 * k + 1] + 1) / 2;
                    }
                }
                int e = 0;
                for (int k = 0; k < N; k++) {
                    const int x = abs(hwScene[k] - gsScene[k]);
                    e = x > e ? x : e;
                }
                if (r) {
                    maxWhole = e > maxWhole ? e : maxWhole;
                } else {
                    maxGame = e > maxGame ? e : maxGame;
                }
            }
        }
    }
    printf("feedback after 12 pictures: RGBAQ %u within %d for every As 1-128; RGBAQ 128 (refused) "
           "%d\n",
           RD_AM_RGBAQ_MAX, maxGame, maxWhole);
    CHECK(maxGame <= 2 && maxGame <= (int)RD_AM_DRIFT_LEVELS);

    /* the plan's walk */
    static RdFrame f;
    RdAuraMovePlan p;
    build(&f, 0);
    memset(&p, 0, sizeof(p));
    CHECK(rd__aura_move_scan(&f, 0, kIds, &p) == RD_AM_WHY_MOVED);
    CHECK(p.resolveList == 3 && p.resolveIdx == 0);
    CHECK(p.count == 6); /* three TARGETs and three sprites before 8:6, the TARGET on SCENE */
    CHECK(p.pasteIdx == 11);
    CHECK(p.st.color == kIds[0] && p.st.depth == kIds[0]); /* list 7's last target */
    uint32_t base = 0;
    for (int l = 0; l < RD_AURA_LIST; l++) {
        base += f.lists[l].count;
    }
    CHECK(p.base == base);
    rd__frame_free(&f);
    CHECK(p.kind == RD_AM_BREAK_RESOLVE);
    /* the glow's WORK0 in list 7, then SCENE bound again: moved to that
       break (list 7's TARGET on SCENE, command 3), the same range */
    build(&f, 2);
    memset(&p, 0, sizeof(p));
    CHECK(rd__aura_move_scan(&f, 0, kIds, &p) == RD_AM_WHY_MOVED);
    CHECK(p.resolveList == 7 && p.resolveIdx == 3 && p.kind == RD_AM_BREAK_SMALL);
    CHECK(p.count == 6 && p.pasteIdx == 11);
    rd__frame_free(&f);
    /* a Z write before the glow's break: only what follows the last break
       counts */
    build(&f, 9);
    memset(&p, 0, sizeof(p));
    CHECK(rd__aura_move_scan(&f, 0, kIds, &p) == RD_AM_WHY_MOVED);
    CHECK(p.resolveList == 7 && p.resolveIdx == 3 && p.kind == RD_AM_BREAK_SMALL);
    rd__frame_free(&f);
    static const int kRefused[6][2] = {{1, RD_AM_WHY_DEPTH}, {8, RD_AM_WHY_TOUCH},
                                       {3, RD_AM_WHY_RANGE}, {4, RD_AM_WHY_RESOLVE},
                                       {5, RD_AM_WHY_PASTE}, {7, RD_AM_WHY_PASTE}};
    for (int k = 0; k < 6; k++) {
        build(&f, kRefused[k][0]);
        const int why = rd__aura_move_scan(&f, 0, kIds, &p);
        if (why != kRefused[k][1]) {
            printf("FAIL: frame %d: %s, want %s\n", kRefused[k][0], rd__aura_move_why_text(why),
                   rd__aura_move_why_text(kRefused[k][1]));
            failures++;
        }
        rd__frame_free(&f);
    }
    build(&f, 6);
    CHECK(rd__aura_move_scan(&f, 0, kIds, &p) == -1);
    rd__frame_free(&f);

    /* the 10 s line */
    uint64_t why[RD_AM_WHY_COUNT] = {0};
    why[RD_AM_WHY_TOUCH] = 2;
    char line[1200];
    (void)rd__aura_move_line_text(line, sizeof(line), 598, why, 3040, 1440);
    printf("%s\n", line);
    CHECK(strstr(line, "window: aura move: 598 auras with the small passes at the shadow break "
                       "and the paste by the one-pass blend, 2 kept the break (2 an aura target "
                       "used between) (3040x1440)") != NULL);
    CHECK(strstr(line, "fewer") == NULL); /* no passes claimed: the paste has a pass of its own */

    if (failures) {
        printf("rd_aura_move_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_aura_move_test: ok\n");
    return 0;
}

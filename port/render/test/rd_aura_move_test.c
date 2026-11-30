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
 *   - the 10 s line's text. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_aura_move.h"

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

int main(void)
{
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
    CHECK(strstr(line,
                 "window: aura move: 598 auras with the small passes at the shadow break "
                 "and the paste in SCENE's open pass, 2 kept the break (2 an aura target "
                 "used between); 598 full-target passes fewer (5235.6 Mpx of 3040x1440") != NULL);

    if (failures) {
        printf("rd_aura_move_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_aura_move_test: ok\n");
    return 0;
}

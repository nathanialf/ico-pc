/* rd_aura_move_test.c: the pure parts of the aura at the shadow break
 * (port/render/rd_aura_move.c, CPU only):
 *   - the paste's reasons (LERP As, no PABE, FBA, DATE or alpha test,
 *     textured);
 *   - the GS's floor against the blender's rounding with a = min(As, 128) /
 *     128 (the arithmetic exact, in half and in single floats): every Cs, Cd
 *     and As 0..128 within RD_AM_GATE_LEVELS, As 0 and 128 exact;
 *   - the feedback loop on the CPU (SCENE pasted, FEED128 the rounded
 *     average of two pasted SCENE pixels, the next picture's paste reading
 *     it, a new scene under it each picture): after 12 pictures SCENE within
 *     RD_AM_DRIFT_LEVELS of the GS's loop for As up to 96 under every model,
 *     the same bytes at As 128; the largest for As 97..127 printed;
 *   - the plan's walk on hand-built frames: moved (the range and the paste
 *     found, the state at list 8 recorded); refused for a SCENE depth write
 *     between, an aura target drawn into between (the glow's WORK0), a mesh
 *     in the range, no shadow resolve, the paste with PABE; no aura: -1;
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

static const int kModels[3] = {0, 11, 24}; /* exact, half, single */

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

/* the committed frames' shape: list 0 a mesh on SCENE, list 3 the resolve
   and a composite, list 8 AURA_WORK (SCENE's depth), WORK0, FEED128, then
   SCENE and the paste.  what: 0 the shape, 1 a Z write between, 2 the
   glow's WORK0 drawn into in list 7, 3 a mesh in the range, 4 no resolve,
   5 the paste with PABE, 6 no aura */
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
    (void)rd__st_push1(f, 3, RDC_ZWRITE, what == 1 ? RD_ZWRITE_ON : RD_ZWRITE_OFF);
    target(f, 3, kIds[0], kIds[0]);
    (void)rd__st_push(f, 3, RDC_SCREEN);
    if (what == 2) {
        target(f, 7, kIds[2], 0);
        post(f, 7, RD_POST_FLARE);
    }
    (void)rd__st_push1(f, 7, RDC_ZWRITE, RD_ZWRITE_OFF);
    target(f, 7, kIds[0], kIds[0]);
    post(f, 7, RD_POST_MOTION_BLUR);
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
    post(f, 8, RD_POST_AURA);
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
    for (int m = 0; m < 3; m++) {
        for (int as = 0; as <= 128; as++) {
            for (int cs = 0; cs < 256; cs++) {
                for (int cd = 0; cd < 256; cd++) {
                    const int e =
                        rd__aura_move_hw(cs, cd, as, kModels[m]) - rd__aura_move_gs(cs, cd, as);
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

    /* the feedback loop, 12 pictures */
    enum { N = 64 };

    int maxLow = 0, maxHigh = 0;
    for (int m = 0; m < 3; m++) {
        for (int as = 1; as <= 128; as++) {
            int gsScene[N], hwScene[N], gsFeed[N / 2], hwFeed[N / 2];
            for (int k = 0; k < N / 2; k++) {
                gsFeed[k] = hwFeed[k] = (k * 37) % 256;
            }
            for (int pic = 0; pic < 12; pic++) {
                for (int k = 0; k < N; k++) {
                    const int scene = (k * 13 + pic * 29) % 256; /* the picture's own scene */
                    gsScene[k] = rd__aura_move_gs(gsFeed[k / 2], scene, as);
                    hwScene[k] = rd__aura_move_hw(hwFeed[k / 2], scene, as, kModels[m]);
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
            if (as <= 96) {
                maxLow = e > maxLow ? e : maxLow;
            } else if (as < 128) {
                maxHigh = e > maxHigh ? e : maxHigh;
            } else {
                CHECK(e == 0);
            }
        }
    }
    printf("feedback after 12 pictures: As 1-96 within %d, As 97-127 within %d, As 128 exact\n",
           maxLow, maxHigh);
    CHECK(maxLow <= (int)RD_AM_DRIFT_LEVELS);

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
    static const int kRefused[5][2] = {{1, RD_AM_WHY_DEPTH},
                                       {2, RD_AM_WHY_TOUCH},
                                       {3, RD_AM_WHY_RANGE},
                                       {4, RD_AM_WHY_RESOLVE},
                                       {5, RD_AM_WHY_PASTE}};
    for (int k = 0; k < 5; k++) {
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

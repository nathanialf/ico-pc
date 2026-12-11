/* rd_blind_test: the blind test's rows on the renderer's side (rd_blind.h,
 * rd_blind.c; port/platform/blind_rows.h), no device:
 *   - every row of blind_rows.h but glowhold (its own switch) is a row of
 *     the renderer's, and every renderer's row is one of blind_rows.h;
 *   - each row's arm B, once taken, flips exactly what its environment
 *     switch flips: tweenhold the hold as ICO_RD_TWEEN_SHADOW=hold,
 *     tweenholdany as =hold-any, pairsall the shared side quads' form as
 *     ICO_RD_VOLUME_PAIRS=all (rd__volume_pairs_mode RD_VP_ALL, wanted),
 *     v124pic the last two together; arm A the window drawn and the exact
 *     form; -1 nothing (the switches as ever); a row leaves the other
 *     units as they were;
 *   - a flip is not taken before the latch (rd__blind_latch): the arms
 *     read the word taken, not the word set;
 *   - in a release candidate's build each row is set through its own
 *     switch (blind_rows.h's function), as window_blind.c sets it.
 * frames (a device; 77 without): a synthetic shadow scene from the repo (a
 * grey SCENE, the shared side quads' self-test meshes counted into WORK2
 * with SCENE's depth, the game's three level sprites and three composites,
 * as rd_tween_hold.c's self-test draws them) replayed under each arm:
 * pairsall's arm A the bytes of no arm (the exact form), arm B the bytes of
 * the form ICO_RD_VOLUME_PAIRS=all selects (the bench's force 2, the same
 * mode), v124pic's arm B the same, and arm B differs from arm A with more
 * triangles left out; each arm taken at its replay, not before.
 * flip DIR (a device, not a ctest): the same scene at the phone's setting
 * (3040x1440, full height), SCENE of arm A and of arm B written to
 * DIR/pairs-exact.png and DIR/pairs-all.png for tools/png_flip.py.
 * The fixtures' side (the rows on game frames, a flip between ticks) is
 * rd_blind_ab.cmake's (their shadow volumes are generated, with no shared
 * side quad, so pairsall's picture is shown here). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_blind.h"
#include "rd_internal.h"
#include "vk/rhi_vk.h"
#include "rd_price_env.h"
#include "rd_volume_pairs.h"
#include "blind_rows.h"

static int fails;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

#define ROW_NAME(name, a, b, fn) name,
static const char *const k_names[] = {ICO_BLIND_ROWS(ROW_NAME)};
#define N_ROWS ((int)(sizeof(k_names) / sizeof(k_names[0])))

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
typedef void (*Switch)(int arm);
#define ROW_SWITCH(name, a, b, fn) fn,
static const Switch k_switch[] = {ICO_BLIND_ROWS(ROW_SWITCH)};
#endif

/* row (blind_rows.h's index) to arm, as the window sets it */
static void setRow(int row, int arm)
{
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
    k_switch[row](arm);
#else
    rd__blind_row_set(rd__blind_row_find(k_names[row]), arm);
#endif
}

/* what the row's arm B must be, from its environment switch's words */
typedef struct {
    int tween; /* rd__blind_tween() after arm B, -1 not this row's */
    int pairs; /* rd__volume_pairs_mode() after arm B, -1 not this row's */
} Want;

static Want wantOf(const char *name)
{
    Want w = {-1, -1};
    if (strcmp(name, "tweenhold") == 0) {
        w.tween = rd__price_tween_shadow_of("hold");
    } else if (strcmp(name, "tweenholdany") == 0) {
        w.tween = rd__price_tween_shadow_of("hold-any");
    } else if (strcmp(name, "pairsall") == 0) {
        w.pairs = rd__volume_pairs_env("all") == 3 ? RD_VP_ALL : -2;
    } else if (strcmp(name, "v124pic") == 0) {
        w.tween = rd__price_tween_shadow_of("hold-any");
        w.pairs = rd__volume_pairs_env("all") == 3 ? RD_VP_ALL : -2;
    }
    return w;
}

static int cpuChecks(void)
{
    /* the rows match */
    int named = 0;
    for (int i = 0; i < N_ROWS; i++) {
        if (strcmp(k_names[i], "glowhold") == 0) {
            CHECK(rd__blind_row_find(k_names[i]) < 0, "glowhold has its own switch");
            continue;
        }
        named++;
        CHECK(rd__blind_row_find(k_names[i]) >= 0, "%s is a row of the renderer's", k_names[i]);
    }
    CHECK(named == RD_BLIND_ROW_COUNT, "%d rows of blind_rows.h on the renderer's side, %d there",
          named, (int)RD_BLIND_ROW_COUNT);
    for (int r = 0; r < RD_BLIND_ROW_COUNT; r++) {
        int found = 0;
        for (int i = 0; i < N_ROWS; i++) {
            found += strcmp(k_names[i], rd__blind_row_name(r)) == 0;
        }
        CHECK(found == 1, "the renderer's row %s is in blind_rows.h", rd__blind_row_name(r));
    }
    CHECK(rd__blind_row_find("fog") < 0 && rd__blind_row_find(NULL) < 0, "no row fog");
    CHECK(rd__price_tween_shadow_of("hold") == RD_TWEEN_SHADOW_HOLD &&
              rd__price_tween_shadow_of("hold-any") == RD_TWEEN_SHADOW_HOLD_ANY,
          "the switch's words");

    /* nothing taken: the switches as ever */
    rd__blind_latch(1);
    CHECK(rd__blind_pairs() == -1 && rd__blind_tween() == -1 && rd__blind_key() == 0,
          "no arm at the start");
    const int modeNone = rd__volume_pairs_mode();
    const bool wantedNone = rd__volume_pairs_wanted();

    for (int i = 0; i < N_ROWS; i++) {
        if (strcmp(k_names[i], "glowhold") == 0) {
            continue;
        }
        const char *n = k_names[i];
        const Want w = wantOf(n);
        CHECK(w.tween != -1 || w.pairs != -1, "%s: its environment switch known", n);
        /* arm B: set, not yet taken */
        setRow(i, 1);
        CHECK(rd__blind_pairs() == -1 && rd__blind_tween() == -1,
              "%s: arm B set but not taken before the latch", n);
        rd__blind_latch(10u + (uint32_t)i);
        CHECK(rd__blind_tween() == (w.tween >= 0 ? w.tween : -1),
              "%s arm B: the shadow levels between ticks %d, its switch's %d", n, rd__blind_tween(),
              w.tween);
        if (w.pairs >= 0) {
            CHECK(rd__blind_pairs() == 1 && rd__volume_pairs_mode() == RD_VP_ALL &&
                      rd__volume_pairs_wanted(),
                  "%s arm B: every shared pair (ICO_RD_VOLUME_PAIRS=all's form)", n);
        } else {
            CHECK(rd__blind_pairs() == -1 && rd__volume_pairs_mode() == modeNone &&
                      rd__volume_pairs_wanted() == wantedNone,
                  "%s arm B: the shared side quads untouched", n);
        }
        CHECK(w.pairs != -2, "%s: ICO_RD_VOLUME_PAIRS=all's word", n);
        /* arm A */
        setRow(i, 0);
        rd__blind_latch(20u + (uint32_t)i);
        CHECK(rd__blind_tween() == (w.tween >= 0 ? 0 : -1), "%s arm A: the window drawn (%d)", n,
              rd__blind_tween());
        if (w.pairs >= 0) {
            CHECK(rd__blind_pairs() == 0 && rd__volume_pairs_mode() == RD_VP_EXACT &&
                      rd__volume_pairs_wanted(),
                  "%s arm A: the exact form", n);
        }
        /* back to the player's settings */
        setRow(i, -1);
        rd__blind_latch(30u + (uint32_t)i);
        CHECK(rd__blind_pairs() == -1 && rd__blind_tween() == -1 && rd__blind_key() == 0 &&
                  rd__volume_pairs_mode() == modeNone,
              "%s -1: no arm", n);
    }

    /* one row leaves the other's unit: tweenhold B, then pairsall B */
    rd__blind_row_set(RD_BLIND_ROW_TWEENHOLD, 1);
    rd__blind_row_set(RD_BLIND_ROW_PAIRSALL, 1);
    rd__blind_latch(40);
    CHECK(rd__blind_tween() == RD_TWEEN_SHADOW_HOLD && rd__blind_pairs() == 1,
          "two rows' units side by side");
    rd__blind_row_set(RD_BLIND_ROW_PAIRSALL, -1);
    rd__blind_latch(41);
    CHECK(rd__blind_tween() == RD_TWEEN_SHADOW_HOLD && rd__blind_pairs() == -1,
          "pairsall's end leaves tweenhold's arm");
    rd__blind_row_set(RD_BLIND_ROW_TWEENHOLD, -1);
    rd__blind_latch(42);

    if (fails) {
        printf("rd_blind: %d failed\n", fails);
        return 1;
    }
    printf("rd_blind: %d rows (%s), each arm B the switch's form, arm A, -1; taken at the latch "
           "alone%s\n",
           named, "tweenhold, pairsall, tweenholdany, v124pic",
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
           "; set through blind_rows.h's switches"
#else
           ""
#endif
    );
    return 0;
}

/* ------------------------------------------------------------ the frames */

#define LEVELS 3

static bool sprite(RdFrame *f, int32_t x0, int32_t y0, int32_t x1, int32_t y1, float u0, float v0,
                   float u1, float v1, const uint8_t rgba[4])
{
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    v[0].x = x0;
    v[0].y = y0;
    v[1].x = x1;
    v[1].y = y1;
    v[0].s = u0;
    v[0].t = v0;
    v[1].s = u1;
    v[1].t = v1;
    v[0].q = v[1].q = 1.0f;
    memcpy(v[0].rgba, rgba, 4);
    memcpy(v[1].rgba, rgba, 4);
    RdCmd *c = rd__st_push(f, 3, RDC_SCREEN);
    if (c) {
        c->b[0] = RD_PRIM_SPRITES;
        c->b[1] = RD_SPACE_WORLD;
        c->b[2] = 1;
        c->u[0] = rd__frame_payload(f, v, (uint32_t)sizeof(v));
        c->u[1] = 2;
    }
    return c != NULL;
}

static bool target(RdFrame *f, uint32_t color, uint32_t depth, uint32_t w, uint32_t h, bool offset)
{
    RdCmd *c = rd__st_push(f, 3, RDC_TARGET);
    if (c) {
        c->u[0] = color;
        c->u[1] = depth;
        c->u[2] = (w & 0xFFFF) | ((h & 0xFFFF) << 16);
        c->b[0] = offset ? RD_TARGET_OFFSET : 0;
    }
    return c != NULL;
}

static bool texture(RdFrame *f, uint32_t t)
{
    const RdTex x = rd_target_texture((RdTarget){t}, RD_VIEW_RGBA);
    RdCmd *c = x.id ? rd__st_push(f, 3, RDC_TEXTURE) : NULL;
    if (c) {
        c->u[0] = x.id;
        c->b[0] = RD_TEXFN_MODULATE;
        c->b[1] = RD_TCC_RGBA;
    }
    RdCmd *fl = c ? rd__st_push(f, 3, RDC_FILTER) : NULL;
    if (fl) {
        fl->b[0] = RD_FILTER_LINEAR;
        fl->b[1] = RD_FILTER_LINEAR;
    }
    return fl != NULL;
}

static int32_t gx(uint32_t w, uint32_t px16)
{
    return (2048 - (int32_t)(w / 2)) * 16 + (int32_t)px16;
}

/* the scene: SCENE's depth cleared as the pairs' self-test clears it, SCENE
 * grey, the self-test's volumes counted into WORK2 with SCENE's depth, the
 * levels and the composites as rd_tween_hold.c's self-test draws them */
static bool buildScene(RdFrame *f, uint32_t scene, uint32_t count, uint32_t w, uint32_t h,
                       const uint32_t lv[LEVELS], const uint32_t lw[LEVELS],
                       const uint32_t lh[LEVELS])
{
    static RdFrame vp;
    memset(&vp, 0, sizeof(vp));
    if (!rd__volume_pairs_test_frame(&vp, scene, w, h)) {
        return false;
    }
    const RdCmd *clear = NULL, *strip = NULL;
    for (uint32_t i = 0; i < vp.lists[3].count; i++) {
        const RdCmd *c = &vp.lists[3].cmds[i];
        clear = c->type == RDC_CLEAR ? c : clear;
        strip = c->type == RDC_SHADOW_STRIP ? c : strip;
    }
    static const uint8_t kGrey[4] = {176, 160, 144, 0x40}, kLevel[4] = {128, 128, 128, 0x80};
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    const uint8_t step = (uint8_t)(rd__shadow_disc_step() == 8 ? 8 : 0);
    bool ok = clear && strip && target(f, scene, scene, w, h, true);
    RdCmd *cl = ok ? rd__st_push(f, 3, RDC_CLEAR) : NULL;
    if (cl) {
        *cl = *clear;
    }
    ok = cl && rd__st_push(f, 3, RDC_TEXTURE_OFF) && rd__st_push1(f, 3, RDC_ABE, 0) &&
         rd__st_push1(f, 3, RDC_ZWRITE, RD_ZWRITE_OFF) && rd__st_test(f, 3, RD_TEST_Z_ALWAYS) &&
         sprite(f, gx(w, 0), gx(h, 0), gx(w, w * 16u), gx(h, h * 16u), 0, 0, 0, 0, kGrey) &&
         target(f, count, scene, w, h, false) && rd__st_test(f, 3, RD_TEST_Z_GEQUAL);
    RdCmd *rc = ok ? rd__st_push(f, 3, RDC_SHADOW_RESET) : NULL;
    if (rc) {
        rc->b[0] = step;
    }
    RdCmd *c = rc ? rd__st_push(f, 3, RDC_SHADOW_STRIP) : NULL;
    if (c) {
        *c = *strip;
        c->u[1] = rd__frame_payload(f, vp.payload + strip->u[1], strip->u[2]);
    }
    RdCmd *rv = c ? rd__st_push(f, 3, RDC_SHADOW_RESOLVE) : NULL;
    if (rv) {
        rv->b[0] = step;
    }
    rd__frame_free(&vp);
    ok = rv != NULL && rd__st_push1(f, 3, RDC_COLCLAMP, 1) && rd__st_push1(f, 3, RDC_FBA, 0) &&
         rd__st_test(f, 3, RD_TEST_Z_ALWAYS);
    uint32_t src = count, sw = w;
    for (int k = 0; k < LEVELS && ok; k++) {
        ok = target(f, lv[k], 0, lw[k], lh[k], false) && texture(f, src) &&
             rd__st_push1(f, 3, RDC_ABE, 0) &&
             sprite(f, gx(lw[k], 0) - 4, gx(lh[k], 0) - 4, gx(lw[k], lw[k] * 16u) - 4,
                    gx(lh[k], lh[k] * 16u) - 4, 4.0f, 4.0f, (float)(sw * 16u + 4u),
                    (float)(2u * lh[k] * 16u + 4u), kLevel);
        src = lv[k];
        sw = lw[k];
    }
    ok = ok && target(f, scene, scene, w, h, true);
    RdCmd *a = ok ? rd__st_push(f, 3, RDC_ALPHA) : NULL;
    if (a) {
        a->b[0] = 4;
        a->b[1] = 0;
    }
    ok = a != NULL && rd__st_test(f, 3, 0x3400Du);
    static const uint8_t kAlpha[LEVELS] = {40, 80, 120};
    for (int k = LEVELS - 1; k >= 0 && ok; k--) {
        const uint8_t rgba[4] = {0, 0, 0, kAlpha[k]};
        const uint32_t vRows = h >> (k + 1);
        ok = texture(f, lv[k]) && rd__st_push1(f, 3, RDC_ABE, 1) &&
             sprite(f, gx(w, 0), gx(h, 0), gx(w, w * 16u), gx(h, h * 16u), 4.0f, 4.0f,
                    (float)(lw[k] * 16u + 4u), (float)(vRows * 16u + 4u), rgba);
    }
    return ok && rd__st_push1(f, 3, RDC_ZWRITE, RD_ZWRITE_OFF);
}

/* the arms a replay is drawn under */
enum { ARM_NONE = 0, ARM_PAIRS_A, ARM_PAIRS_B, ARM_V124_B, ARM_FORCE_ALL, ARM_COUNT };

static void armSet(int arm)
{
    /* both rows back to none first (they share the shared side quads'
       unit; a blind test runs one row at a time), then the arm's row */
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
    rd_pairsall_blind_set(-1);
    rd_v124pic_blind_set(-1);
    if (arm == ARM_PAIRS_A || arm == ARM_PAIRS_B) {
        rd_pairsall_blind_set(arm == ARM_PAIRS_B);
    } else if (arm == ARM_V124_B) {
        rd_v124pic_blind_set(1);
    }
#else
    rd__blind_row_set(RD_BLIND_ROW_PAIRSALL, -1);
    rd__blind_row_set(RD_BLIND_ROW_V124PIC, -1);
    if (arm == ARM_PAIRS_A || arm == ARM_PAIRS_B) {
        rd__blind_row_set(RD_BLIND_ROW_PAIRSALL, arm == ARM_PAIRS_B);
    } else if (arm == ARM_V124_B) {
        rd__blind_row_set(RD_BLIND_ROW_V124PIC, 1);
    }
#endif
    rd__volume_pairs_force(arm == ARM_FORCE_ALL ? 2 : -1);
}

/* the scene drawn under each arm, SCENE read back: px[arm], dropped[arm] */
static int drawArms(const RdSettings *st, uint8_t *px[ARM_COUNT], uint64_t dropped[ARM_COUNT],
                    uint32_t *tw, uint32_t *th, int arms)
{
    if (!rd_init(640, 448, st, NULL)) {
        printf("rd_blind_test: SKIP: no usable device\n");
        return 77;
    }
    const bool passed = rd__volume_pairs_selftest();
    const char *words = NULL;
    (void)rd__volume_pairs_test_state(&words);
    printf("  the shared side quads' self-test: %s\n", words);
    CHECK(passed && rd__volume_pairs_test_all() == 1, "the self-test passed, every pair within");
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id, count = rd_target(RD_TARGET_WORK2).id;
    RdTargetRec *t = scene ? rd__target_rec(scene) : NULL;
    const RdTargetRec *tw2 = count ? rd__target_rec(count) : NULL;
    uint32_t lv[LEVELS], lw[LEVELS], lh[LEVELS];
    bool lok = true;
    for (int k = 0; k < LEVELS; k++) {
        lv[k] = rd_target((RdTargetId)(RD_TARGET_SHADOW0 + k)).id;
        const RdTargetRec *l = lv[k] ? rd__target_rec(lv[k]) : NULL;
        lw[k] = l ? l->w : 0;
        lh[k] = l ? l->h : 0;
        lok = lok && l && lw[k] >= 4u && lh[k] >= 4u;
    }
    static RdFrame f;
    memset(&f, 0, sizeof(f));
    if (!t || !t->withDepth || !tw2 || tw2->w != t->w || tw2->h != t->h || !lok ||
        !buildScene(&f, scene, count, t->w, t->h, lv, lw, lh)) {
        printf("rd_blind_test: no SCENE, scene-sized WORK2 and levels, or no frame\n");
        rd_shutdown();
        return 1;
    }
    const size_t size = (size_t)t->tw * t->th * 4u;
    *tw = t->tw;
    *th = t->th;
    g_rd.msaaBlocked = true;
    for (int arm = 0; arm < arms && !fails; arm++) {
        px[arm] = malloc(size);
        const uint32_t before = rd__blind_key();
        armSet(arm);
        CHECK(rd__blind_key() == before, "arm %d set, not taken before the replay", arm);
        uint64_t s0, c0, t0, d0, p0, s1, c1, t1, d1, p1;
        rd__volume_pairs_counts(&s0, &c0, &t0, &d0, &p0);
        t->clearPending = 1;
        uint32_t rw = 0, rh = 0;
        const bool done = px[arm] && rd__replay_frame(&f, 0, false) &&
                          rd__read_target(rd_target(RD_TARGET_SCENE), px[arm], size, &rw, &rh) &&
                          rw == t->tw && rh == t->th;
        rd__volume_pairs_counts(&s1, &c1, &t1, &d1, &p1);
        dropped[arm] = d1 - d0;
        CHECK(done, "arm %d: replay and readback", arm);
        CHECK(s1 > s0, "arm %d: the volume strip seen", arm);
        CHECK((arm == ARM_PAIRS_A) == (rd__blind_pairs() == 0) &&
                  (arm == ARM_PAIRS_B || arm == ARM_V124_B) == (rd__blind_pairs() == 1),
              "arm %d: taken at its replay (%d)", arm, rd__blind_pairs());
    }
    armSet(ARM_NONE);
    rd__frame_free(&f);
    CHECK(rhi_vk_validation_error_count() == 0, "no validation error");
    rd_shutdown();
    return 0;
}

static size_t differ(const uint8_t *a, const uint8_t *b, size_t texels, size_t *dark)
{
    size_t n = 0;
    *dark = 0;
    for (size_t i = 0; i < texels; i++) {
        n += memcmp(&a[i * 4u], &b[i * 4u], 4) != 0;
        *dark += a[i * 4u] < 176u;
    }
    return n;
}

static int frames(const char *flipDir)
{
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ENHANCED;
    if (flipDir) {
        /* the phone's setting: 3040x1440, the full-height scene */
        st.aspect = 3040.0f / 1440.0f;
        st.sceneWidth = 3040;
        st.sceneHeight = 1440;
        st.fullHeightScene = 1;
        st.outputWidth = 3040;
        st.outputHeight = 1440;
    } else {
        st.aspect = 16.0f / 9.0f;
        st.sceneScale = 2.0f;
        st.fullPixel = 1;
        st.outputWidth = 1280;
        st.outputHeight = 720;
    }
    uint8_t *px[ARM_COUNT] = {0};
    uint64_t dropped[ARM_COUNT] = {0};
    uint32_t w = 0, h = 0;
    const int arms = flipDir ? ARM_PAIRS_B + 1 : ARM_COUNT;
    const int rc = drawArms(&st, px, dropped, &w, &h, arms);
    if (rc != 0 || fails) {
        for (int i = 0; i < ARM_COUNT; i++) {
            free(px[i]);
        }
        return rc ? rc : 1;
    }
    const size_t texels = (size_t)w * h;
    size_t dark = 0;
    const size_t ab = differ(px[ARM_PAIRS_A], px[ARM_PAIRS_B], texels, &dark);
    printf("  %ux%u: arm A %llu triangles left out, arm B %llu; %zu texels differ, %zu shadowed\n",
           w, h, (unsigned long long)dropped[ARM_PAIRS_A], (unsigned long long)dropped[ARM_PAIRS_B],
           ab, dark);
    CHECK(dark > 0, "the scene has shadows");
    CHECK(dropped[ARM_PAIRS_B] > dropped[ARM_PAIRS_A] && dropped[ARM_PAIRS_A] > 0,
          "every shared pair leaves out more than the exact form");
    CHECK(ab > 0, "arm B's picture differs from arm A's");
    if (flipDir) {
        char a[1024], b[1024];
        snprintf(a, sizeof(a), "%s/pairs-exact.png", flipDir);
        snprintf(b, sizeof(b), "%s/pairs-all.png", flipDir);
        CHECK(rd_write_png(a, px[ARM_PAIRS_A], w, h, w * 4u, 0) &&
                  rd_write_png(b, px[ARM_PAIRS_B], w, h, w * 4u, 0),
              "the pictures written");
        printf("  written: %s, %s\n", a, b);
    } else {
        size_t d2 = 0;
        CHECK(differ(px[ARM_NONE], px[ARM_PAIRS_A], texels, &d2) == 0 &&
                  dropped[ARM_NONE] == dropped[ARM_PAIRS_A],
              "arm A: the bytes of no arm (the exact form)");
        CHECK(differ(px[ARM_FORCE_ALL], px[ARM_PAIRS_B], texels, &d2) == 0 &&
                  dropped[ARM_FORCE_ALL] == dropped[ARM_PAIRS_B],
              "arm B: the bytes of the every-pair form ICO_RD_VOLUME_PAIRS=all selects");
        CHECK(differ(px[ARM_V124_B], px[ARM_PAIRS_B], texels, &d2) == 0 &&
                  dropped[ARM_V124_B] == dropped[ARM_PAIRS_B],
              "v124pic's arm B: pairsall's arm B's bytes");
    }
    for (int i = 0; i < ARM_COUNT; i++) {
        free(px[i]);
    }
    if (fails) {
        printf("rd_blind_test frames: %d failed\n", fails);
        return 1;
    }
    printf("rd_blind_test frames: pairsall arm A the exact form's bytes, arm B the every-pair "
           "form's (as ICO_RD_VOLUME_PAIRS=all), v124pic's arm B the same, each taken at its "
           "replay\n");
    return 0;
}

int main(int argc, char **argv)
{
    const char *mode = argc > 1 ? argv[1] : "cpu";
    if (strcmp(mode, "cpu") == 0) {
        return cpuChecks();
    }
    if (strcmp(mode, "frames") == 0) {
        return frames(NULL);
    }
    if (strcmp(mode, "flip") == 0 && argc > 2) {
        return frames(argv[2]);
    }
    printf("usage: rd_blind_test [cpu | frames | flip DIR]\n");
    return 2;
}

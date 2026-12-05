/* rd_l11_pass_test.c: list 11 in a pass of its own while SCENE's depth is
 * read after the step (rd_tail_depth.c, "List 11 apart"; docs/port/
 * WORK_BUFFERS.md "List 11 while the depth lives on").
 *
 *   rd_l11_pass_test            the A/B (ctest rd_l11_pass)
 *   rd_l11_pass_test sabotage   the twin (ctest rd_l11_pass_sabotage)
 *
 * On a Vulkan device (77 without one), Enhanced at 16:9 and scale 2, the
 * tail depth unit asked (ICO_RD_TAIL_DEPTH=1) and its start-up self-test
 * run here, the effects depth forced (rd__force_effects_depth: SCENE's depth
 * read after the replay, as the crack fill at the end reads it on the
 * phone), three synthetic frames in the paused picture's shape: list 0
 * clears SCENE and draws a Z GEQUAL sprite that writes the depth, list 4 a
 * pass on WORK3 then a Z-tested sprite on SCENE, list 8 a pass on WORK3 (the
 * aura's passes), list 11 on SCENE:
 *   A  the dim and a blended band, Z ALWAYS, no Z write: form A (the pass
 *      without the depth);
 *   B  the same and a Z GEQUAL sprite without a write: form B (the depth
 *      read-only);
 *   W  a sprite under Z ALWAYS with the Z write on (another Z): kept as
 *      today (no list 11 pass of its own).
 * Each frame is replayed with list 11 apart off (rd__tail_depth_l11_force 0)
 * and on (1), twice each, and SCENE's colour and depth read back after the
 * second: byte for byte equal, and the path RAN (--stats' counts: replays,
 * passes without the depth for A, read-only passes for B, none for W).
 * The sabotage (ICO_RD_L11_NODEPTH=sabotage): frame W taken by form A, its
 * Z write lost, so SCENE's depth differs on and off (the A/B sees it); A
 * and B as before.  No validation error. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_tail_depth.h"
#include "vk/rhi_vk.h"

static int failures;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* a sprite over rows [y0, y1) of a w x h frame (GS offset 2048 - w / 2),
   colour rgba, GS Z z */
static bool sprite(RdFrame *f, int list, uint32_t w, uint32_t h, uint32_t y0, uint32_t y1,
                   const uint8_t rgba[4], uint32_t z)
{
    RdScreenVtx v[2];
    const int32_t ox = 2048 - (int32_t)(w / 2), oy = 2048 - (int32_t)(h / 2);
    memset(v, 0, sizeof(v));
    v[0].x = ox * 16;
    v[0].y = (oy + (int32_t)y0) * 16;
    v[1].x = (ox + (int32_t)w) * 16;
    v[1].y = (oy + (int32_t)y1) * 16;
    for (int k = 0; k < 2; k++) {
        v[k].q = 1.0f;
        v[k].z = z;
        memcpy(v[k].rgba, rgba, 4);
    }
    RdCmd *c = rd__st_push(f, list, RDC_SCREEN);
    if (!c) {
        return false;
    }
    c->b[0] = RD_PRIM_SPRITES;
    c->b[1] = RD_SPACE_FULLFRAME;
    c->u[0] = rd__frame_payload(f, v, (uint32_t)sizeof(v));
    c->u[1] = 2;
    return true;
}

/* untextured, ABE abe (LERP As), the TEST word, the Z write */
static bool state(RdFrame *f, int list, int abe, uint64_t test, uint8_t zwrite)
{
    if (!rd__st_push(f, list, RDC_TEXTURE_OFF)) {
        return false;
    }
    RdCmd *bl = rd__st_push(f, list, RDC_BLEND); /* b[0] RdBlend, b[1] FIX, b[2] ABE */
    if (!bl) {
        return false;
    }
    bl->b[0] = RD_BLEND_LERP_AS;
    bl->b[1] = 0;
    bl->b[2] = (uint8_t)abe;
    return rd__st_test(f, list, test) && rd__st_push1(f, list, RDC_ZWRITE, zwrite);
}

static bool workPass(RdFrame *f, int list, uint32_t work)
{
    static const uint8_t kRed[4] = {0x60, 0x10, 0x10, 0x80};
    RdCmd *wt = rd__st_push(f, list, RDC_TARGET);
    if (wt) {
        wt->u[0] = work;
        wt->u[1] = 0; /* no depth */
        wt->u[2] = 256u | (128u << 16);
        wt->b[0] = RD_TARGET_OFFSET;
    }
    return wt && state(f, list, 0, RD_TEST_Z_ALWAYS, RD_ZWRITE_OFF) &&
           sprite(f, list, 256, 128, 0, 128, kRed, 0);
}

/* the paused picture's shape; kind 'A', 'B' or 'W' (the header) */
static bool build(RdFrame *f, uint32_t number, char kind, uint32_t scene, uint32_t work, uint32_t w,
                  uint32_t h)
{
    static const uint8_t kGrey[4] = {0x40, 0x48, 0x50, 0x80};
    static const uint8_t kDim[4] = {0, 0, 0, 76};
    static const uint8_t kBand[4] = {0x90, 0x70, 0x20, 0x50};
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->number = number;
    f->gsW = w;
    f->gsH = h;
    bool ok = rd__st_target(f, 0, scene, w, h);
    RdCmd *c = rd__st_push(f, 0, RDC_CLEAR);
    if (c) {
        c->u[0] = scene;
        memcpy(c->b, kGrey, 4);
        c->b[4] = 1;
        c->u[1] = 0;
    }
    /* the depth written to a level apart from the clear's in the top half */
    ok = ok && c && state(f, 0, 0, RD_TEST_Z_GEQUAL, RD_ZWRITE_ON) &&
         sprite(f, 0, w, h, 0, h / 2u, kGrey, 0x00400000u);
    ok = ok && workPass(f, 4, work) && rd__st_target(f, 4, scene, w, h) &&
         state(f, 4, 0, RD_TEST_Z_GEQUAL, RD_ZWRITE_OFF) && sprite(f, 4, w, h, 0, h, kGrey, 0);
    ok = ok && workPass(f, 8, work);
    ok = ok && rd__st_target(f, 11, scene, w, h) &&
         state(f, 11, 1, RD_TEST_Z_ALWAYS, RD_ZWRITE_OFF) && sprite(f, 11, w, h, 0, h, kDim, 0) &&
         sprite(f, 11, w, h, h / 4u, h / 2u, kBand, 0);
    if (kind == 'B') {
        /* Z GEQUAL at a Z between the two levels: drawn on the bottom half */
        ok = ok && state(f, 11, 1, RD_TEST_Z_GEQUAL, RD_ZWRITE_OFF) &&
             sprite(f, 11, w, h, 0, h, kBand, 0x00200000u);
    } else if (kind == 'W') {
        ok = ok && state(f, 11, 0, RD_TEST_Z_ALWAYS, RD_ZWRITE_ON) &&
             sprite(f, 11, w, h, h / 2u, h, kBand, 0x00800000u);
    }
    return ok;
}

typedef struct Arm {
    uint8_t *color;
    float *depth;
    uint32_t w, h;
    uint64_t replays, draws, passesA, passesB;
} Arm;

/* "list 11 apart: R replays, D draws, A passes without the depth, B
   read-only" from --stats' words */
static void counts(Arm *a)
{
    char text[1024];
    rd__tail_depth_text(text, sizeof(text));
    const char *p = strstr(text, "list 11 apart: ");
    unsigned long long r = 0, d = 0, pa = 0, pb = 0;
    if (p && sscanf(p,
                    "list 11 apart: %llu replays, %llu draws, %llu passes without the depth, %llu "
                    "read-only",
                    &r, &d, &pa, &pb) == 4) {
        a->replays = r;
        a->draws = d;
        a->passesA = pa;
        a->passesB = pb;
    }
}

static bool run(const RdFrame *f, int on, Arm *a)
{
    rd__tail_depth_l11_force(on);
    Arm before;
    memset(&before, 0, sizeof(before));
    counts(&before);
    bool ok = rd__replay_frame(f, 0, false) && rd__replay_frame(f, 0, false);
    counts(a);
    a->replays -= before.replays;
    a->draws -= before.draws;
    a->passesA -= before.passesA;
    a->passesB -= before.passesB;
    const RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    a->w = t ? t->tw : 0u;
    a->h = t ? t->th : 0u;
    const size_t n = (size_t)a->w * a->h;
    a->color = (uint8_t *)malloc(n * 4u);
    a->depth = (float *)malloc(n * sizeof(float));
    uint32_t w = 0, h = 0;
    ok = ok && a->color && a->depth &&
         rd__read_target(rd_target(RD_TARGET_SCENE), a->color, n * 4u, &w, &h) && w == a->w &&
         h == a->h &&
         rd__read_target_depth(rd_target(RD_TARGET_SCENE), a->depth, n * sizeof(float), &w, &h) &&
         w == a->w && h == a->h;
    return ok;
}

static void armFree(Arm *a)
{
    free(a->color);
    free(a->depth);
}

/* frame kind on and off: equal (or the depth apart where apart) */
static void ab(RdFrame *f, char kind, bool sabotage)
{
    Arm off, on;
    memset(&off, 0, sizeof(off));
    memset(&on, 0, sizeof(on));
    CHECK(run(f, 0, &off), "frame %c replayed with list 11 apart off", kind);
    CHECK(run(f, 1, &on), "frame %c replayed with list 11 apart on", kind);
    const size_t n = (size_t)on.w * on.h;
    const bool colorSame = on.color && off.color && memcmp(on.color, off.color, n * 4u) == 0;
    const bool depthSame = on.depth && off.depth && memcmp(on.depth, off.depth, n * 4u) == 0;
    printf("  frame %c: on %llu replays, %llu draws, %llu passes without the depth, %llu "
           "read-only; off %llu replays; colour %s, depth %s\n",
           kind, (unsigned long long)on.replays, (unsigned long long)on.draws,
           (unsigned long long)on.passesA, (unsigned long long)on.passesB,
           (unsigned long long)off.replays, colorSame ? "the same" : "apart",
           depthSame ? "the same" : "apart");
    CHECK(off.replays == 0 && off.draws == 0, "frame %c off: list 11 apart ran", kind);
    if (kind == 'W' && sabotage) {
        CHECK(on.passesA == 2, "frame W sabotaged: %llu passes without the depth, 2 expected",
              (unsigned long long)on.passesA);
        CHECK(!depthSame,
              "frame W sabotaged: SCENE's depth the same on and off (the A/B is blind)");
    } else {
        CHECK(colorSame, "frame %c: SCENE's colour apart on and off", kind);
        CHECK(depthSame, "frame %c: SCENE's depth apart on and off", kind);
    }
    if (kind == 'A') {
        CHECK(on.replays == 2 && on.passesA == 2 && on.passesB == 0 && on.draws >= 4,
              "frame A: form A did not run");
    } else if (kind == 'B') {
        CHECK(on.replays == 2 && on.passesB == 2 && on.passesA == 0 && on.draws >= 6,
              "frame B: form B did not run");
    } else if (!sabotage) {
        CHECK(on.replays == 0 && on.passesA == 0 && on.passesB == 0, "frame W: taken");
    }
    armFree(&off);
    armFree(&on);
}

int main(int argc, char **argv)
{
    const bool sabotage = argc > 1 && strcmp(argv[1], "sabotage") == 0;
    printf("rd_l11_pass_test%s\n", sabotage ? " sabotage" : "");
#ifdef _WIN32
    _putenv("ICO_RD_TAIL_DEPTH=1");
    _putenv("ICO_RD_FADES_FOLD=0"); /* list 11's sprites drawn into SCENE */
    _putenv(sabotage ? "ICO_RD_L11_NODEPTH=sabotage" : "ICO_RD_L11_NODEPTH=1");
#else
    setenv("ICO_RD_TAIL_DEPTH", "1", 1);
    setenv("ICO_RD_FADES_FOLD", "0", 1); /* list 11's sprites drawn into SCENE */
    setenv("ICO_RD_L11_NODEPTH", sabotage ? "sabotage" : "1", 1);
#endif
    const uint32_t w = 640, h = 448;
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ENHANCED;
    st.aspect = 16.0f / 9.0f;
    st.sceneScale = 2.0f;
    st.fullPixel = 1;
    st.outputWidth = 1280;
    st.outputHeight = 720;
    if (!rd_init(w, h, &st, NULL)) {
        printf("rd_l11_pass_test: SKIP: no usable Vulkan device\n");
        return 77;
    }
    CHECK(g_rd.profile.storePlan && !g_rd.profile.storeAll, "the store plan in force");
    CHECK(rd__tail_depth_selftest() && rd__tail_depth_on(), "the tail depth unit on");
    const char *words = NULL;
    (void)rd__tail_depth_l11_test_state(&words);
    printf("  list 11's check: %s\n", words);
    g_rd.settings.effectsDepth = 1;
    rd__force_effects_depth(true); /* SCENE's depth read after the replay */
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    const uint32_t work = rd_target(RD_TARGET_WORK3).id;
    const RdTargetRec *t = rd__target_rec(scene);
    CHECK(t && t->withDepth && t->depth.id, "SCENE with a depth");
    static RdFrame f;
    const char kinds[3] = {'A', 'B', 'W'};
    for (int i = 0; t && i < 3; i++) {
        CHECK(build(&f, 10u + (uint32_t)i, kinds[i], scene, work, w, h), "frame %c built",
              kinds[i]);
        ab(&f, kinds[i], sabotage);
        rd__frame_free(&f);
    }
    rd__force_effects_depth(false);
    rd__tail_depth_l11_force(-1);
    CHECK(rhi_vk_validation_error_count() == 0, "%u validation errors",
          rhi_vk_validation_error_count());
    rd_shutdown();
    if (failures) {
        printf("rd_l11_pass_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_l11_pass_test: ok\n");
    return 0;
}

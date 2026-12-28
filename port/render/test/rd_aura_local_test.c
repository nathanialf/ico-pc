/* rd_aura_local_test.c: the aura's paste on the local read by its
 * straight-line entry (rd_aura_local.c; docs/port/RENDER_POST.md, "The aura's
 * paste on the local read").
 *
 *   rd_aura_local_test
 *
 * On a device that reads SCENE inside the pass, rd_aura_frame.c's two frames
 * (the paste alone, whole, over cells of every alpha; the chain, whose paste
 * is its band) are replayed by fx_local_ps and by the entry, at Enhanced 2x
 * and 3x, 4:3 and 16:9:
 *
 *   bytes   every texel of SCENE the same, all four channels
 *   count   without the entry fx_local_ps shades every texel of the paste;
 *           with it the entry shades nine in ten or more of them, and the two
 *           together no more than before
 *   check   passes at each scale; with its colour changed (its sabotage) it
 *           refuses at a texel, and fx_local_ps draws the paste whole again
 *
 * At 1x the entry takes nothing, for the scale and not for its check, which
 * runs nothing and says so.  Vulkan and
 * OpenGL ES; 77 without a device or a local read. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_aura_frame.h"
#include "rd_aura_local.h"
#include "rd_aura_paste.h"
#include "rd_internal.h"

static int s_fail;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

static void size(RdPreset preset, float scale, float aspect)
{
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.outputWidth = 640;
    st.outputHeight = (uint32_t)(640.0f / aspect);
    st.aspect = aspect;
    st.preset = preset;
    st.sceneScale = scale;
    rd_set_settings(&st);
    rd_begin_frame();
    rd_end_frame(0);
}

static uint8_t *take(const RdFrame *f, RdAuraLocalCounts *d, uint32_t *w, uint32_t *h)
{
    RdAuraLocalCounts a, b;
    rd__aura_local_counts(&a);
    CHECK(rd__replay_frame(f, 0, false), "the frame not replayed");
    rd__aura_local_counts(&b);
    memset(d, 0, sizeof(*d));
    d->taken = b.taken - a.taken;
    d->seen = b.seen - a.seen;
    d->inside = b.inside - a.inside;
    d->beside = b.beside - a.beside;
    const RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    const size_t n = t ? (size_t)t->tw * t->th * 4u : 0;
    uint8_t *px = malloc(n + 4);
    if (!px || !rd__read_target(rd_target(RD_TARGET_SCENE), px, n, w, h)) {
        printf("FAIL: SCENE not read back\n");
        exit(1);
    }
    return px;
}

static void frames(const char *name, int what, bool taken)
{
    static RdFrame f;
    CHECK(rd__aura_frame_build(&f, what), "%s: the frame not built", name);
    rd__aura_paste_force(what == RD_AURA_FRAME_PASTE ? 0 : -1);
    RdAuraLocalCounts c0, c1;
    uint32_t w0 = 0, h0 = 0, w1 = 0, h1 = 0;
    rd__aura_local_force(0);
    uint8_t *a = take(&f, &c0, &w0, &h0);
    rd__aura_local_force(-1);
    uint8_t *b = take(&f, &c1, &w1, &h1);
    rd__aura_paste_force(-1);
    rd__frame_free(&f);
    size_t d = 0;
    CHECK(w0 == w1 && h0 == h1, "%s: the sizes", name);
    for (size_t k = 0; k < (size_t)w0 * h0; k++) {
        d += memcmp(a + 4 * k, b + 4 * k, 4) != 0;
    }
    free(a);
    free(b);
    const uint64_t all = c1.inside + c1.beside;
    printf("%s, %s: SCENE %ux%u: %llu of %llu pastes by the entry, %llu texels, %llu beside it by "
           "fx_local_ps; %zu differ\n",
           name, what == RD_AURA_FRAME_PASTE ? "whole" : "band", w0, h0,
           (unsigned long long)c1.taken, (unsigned long long)c1.seen, (unsigned long long)c1.inside,
           (unsigned long long)c1.beside, d);
    CHECK(d == 0, "%s: the bytes differ", name);
    CHECK(c0.seen == 1 && c0.taken == 0, "%s: the arm without the entry took it", name);
    CHECK(c1.seen == 1 && c1.taken == (taken ? 1u : 0u), "%s: %llu pastes by the entry", name,
          (unsigned long long)c1.taken);
    CHECK(!taken || (c1.inside * 10u >= all * 9u && all <= (uint64_t)w0 * h0),
          "%s: the entry shades %llu of %llu texels", name, (unsigned long long)c1.inside,
          (unsigned long long)all);
}

static void at(const char *name, float scale, float aspect)
{
    const char *words = NULL;
    size(RD_PRESET_ENHANCED, scale, aspect);
    CHECK(rd__aura_local_selftest(), "%s: the check refused", name);
    const int state = rd__aura_local_test_state(&words);
    printf("%s: check %d, %s\n", name, state, words);
    CHECK(state == 1 && rd__aura_local_on(), "%s: the entry is not on", name);
    frames(name, RD_AURA_FRAME_PASTE, true);
    frames(name, RD_AURA_FRAME_CHAIN, true);
}

static void sabotage(const char *v)
{
#ifdef _WIN32
    _putenv_s("ICO_RD_AURA_LOCAL", v ? v : "");
#else
    if (v) {
        setenv("ICO_RD_AURA_LOCAL", v, 1);
    } else {
        unsetenv("ICO_RD_AURA_LOCAL");
    }
#endif
}

int main(void)
{
    rd__set_not_implemented_fatal(true);
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.outputWidth = 640;
    st.outputHeight = 480;
    st.aspect = 4.0f / 3.0f;
    st.preset = RD_PRESET_ORIGINAL;
    st.sceneScale = 1.0f;
    if (!rd_init(512, 448, &st, NULL)) {
        printf("rd_aura_local_test: SKIP: no device\n");
        return 77;
    }
    if (!g_rd.profile.fxDstLocal || !g_rd.layoutLocal.id) {
        printf("rd_aura_local_test: SKIP: no local read for the paste on this device\n");
        rd_shutdown();
        return 77;
    }
    size(RD_PRESET_ORIGINAL, 1.0f, 4.0f / 3.0f);
    CHECK(rd__aura_local_selftest() && rd__aura_local_test_state(NULL) == 2, "the check ran at 1x");
    RdAuraLocalCounts n0, n1;
    rd__aura_local_counts(&n0);
    frames("original 1x 4:3", RD_AURA_FRAME_PASTE, false);
    rd__aura_local_counts(&n1);
    const char *said = NULL;
    (void)rd__aura_local_test_state(&said);
    CHECK(n1.why[RD_AL_WHY_SCALE] - n0.why[RD_AL_WHY_SCALE] == 1 &&
              n1.why[RD_AL_WHY_TEST] == n0.why[RD_AL_WHY_TEST],
          "1x: the reason is not the scale");
    CHECK(strstr(said, "SCENE at 1x") != NULL && strstr(said, "no local read") == NULL,
          "1x: the check says \"%s\"", said);

    at("enhanced 2x 4:3", 2.0f, 4.0f / 3.0f);
    at("enhanced 2x 16:9", 2.0f, 16.0f / 9.0f);
    at("enhanced 3x 16:9", 3.0f, 16.0f / 9.0f);

    /* the check refuses an entry that draws another colour */
    sabotage("sabotage");
    rd__aura_local_init();
    const char *words = NULL;
    const bool passed = rd__aura_local_selftest();
    (void)rd__aura_local_test_state(&words);
    printf("sabotaged: %s\n", words);
    CHECK(!passed && !rd__aura_local_on() && strstr(words, "failed at texel") != NULL,
          "the check passed another colour, or refused for another reason");
    frames("sabotaged", RD_AURA_FRAME_PASTE, false);
    sabotage(NULL);

    rd_shutdown();
    printf("rd_aura_local_test: %s\n", s_fail ? "FAILED" : "ok");
    return s_fail ? 1 : 0;
}

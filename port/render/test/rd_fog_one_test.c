/* rd_fog_one_test.c: the pure parts of the fog in one pass (port/render/
 * rd_fog_one.c, rd_fog_path.c's tile-based order; CPU only, no device).
 *   the tile-based order's switch: in place first unless ICO_RD_FOG_TILER=0
 *     or a start after a lost one (ICO_LOSS_ROW), each with its words
 *   ICO_RD_FOG_FILL's and ICO_RD_FOG_TILER's words
 *   rd__fog_fill_ready: drawn where the self-test passed, or where only its
 *     case with a draw after the fog failed and the bench's row draws it;
 *     never after a failed first case, a not-run or not-applicable test
 *   rd__fog_fill_gate: each reason in its order (the switch, the modules,
 *     the depth path, the self-test), none when all hold
 *   rd__fog_fill_slit: every slit of the self-test's frame leaves one to
 *     ceil(sx / 2) texel centres uncovered, one sx / 32 texels from its
 *     edges, at the phones' start and play scales and crops (5.9375; 3.75
 *     with 9 texels left out; 4.617; 2.8125 with 9.5) and every sixteenth
 *     from 1.0625 to 16 with crops 0 to 12 texels
 *   rd__fog_fill_twin: a fog key (rd__fog_plan's, fog_DrawFog's state)
 *     becomes fog_crack_ps's with the fast and discard-free bits cleared and
 *     the rest kept; any other key is kept
 *   rd__fog_fill_keys: with the switch on and the module (a stand-in id),
 *     the twin of each fog key and no other, once; without the module, or
 *     after a lost start, none; unset, the default: off in every build, the
 *     twins made only in a release candidate's build (RD_FOG_FILL_BENCH, for
 *     the bench's row), not drawn before the self-test ran
 *   rd__fog_fill_take: a fog before the self-test passed is counted and
 *     kept out with its reason (no replay touched), the replay's counts
 *   rd__fog_fill_cb: the words copied into aux0, aux1 cleared
 *   every reason has its words */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fastps.h"
#include "rd_fog_one.h"
#include "rd_nodiscard.h"
#include "shader_consts.h"

/* setenv for the tests: the mingw C runtime has _putenv_s instead (an
   empty value removes the variable there; NULL removes it on both). */
static void testSetEnv(const char *name, const char *value)
{
#ifdef _WIN32
    (void)_putenv_s(name, value ? value : "");
#else
    if (value) {
        (void)setenv(name, value, 1);
    } else {
        (void)unsetenv(name);
    }
#endif
}

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* fog_DrawFog's draw (rd_pipeline.c rd__enumerate_reachable_fog's state):
 * TEST GEQUAL, no Z write, ABE, LERP As, into SCENE (RGBA8) */
static int fogKeys(RdDrawPass dp[2])
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.test = rd_test_from_gs(RD_TEST_Z_GEQUAL);
    s.ds.zwrite = RD_ZWRITE_OFF;
    s.ds.abe = 1;
    s.ds.blend = RD_BLEND_LERP_AS;
    return rd__fog_plan(&s, RHI_FMT_RGBA8_UNORM, RD_FOG_INPLACE, dp);
}

static void testTiler(void)
{
    CHECK(rd__fog_tiler_env("") == -1);
    CHECK(rd__fog_tiler_env("0") == 0);
    CHECK(rd__fog_tiler_env("1") == 1);
    testSetEnv("ICO_RD_FOG_TILER", NULL);
    testSetEnv("ICO_LOSS_ROW", NULL);
    rd__fog_tiler_reset();
    CHECK(rd__fog_tiler_inplace());
    CHECK(strstr(rd__fog_tiler_words(), "in place first") != NULL);
    testSetEnv("ICO_RD_FOG_TILER", "0");
    rd__fog_tiler_reset();
    CHECK(!rd__fog_tiler_inplace());
    CHECK(strstr(rd__fog_tiler_words(), "ICO_RD_FOG_TILER=0") != NULL);
    testSetEnv("ICO_RD_FOG_TILER", NULL);
    testSetEnv("ICO_LOSS_ROW", "2");
    rd__fog_tiler_reset();
    CHECK(!rd__fog_tiler_inplace());
    CHECK(strstr(rd__fog_tiler_words(), "the loss ladder") != NULL);
    testSetEnv("ICO_LOSS_ROW", NULL);
    rd__fog_tiler_reset();
    CHECK(rd__fog_tiler_inplace());
}

static void testWords(void)
{
    CHECK(rd__fog_fill_env("") == -1);
    CHECK(rd__fog_fill_env("0") == 0);
    CHECK(rd__fog_fill_env("1") == 1);
    CHECK(rd__fog_fill_env("sabotage") == 2);
    CHECK(rd__fog_fill_env("bench") == 3);
    CHECK(RD_FOG_FILL_DEFAULT == 0); /* off by default in every build */
    for (int i = 0; i < RD_FOG_FILL_WHY_COUNT; i++) {
        CHECK(strcmp(rd__fog_fill_why_text(i), "?") != 0);
    }
    CHECK(strcmp(rd__fog_fill_why_text(RD_FOG_FILL_WHY_COUNT), "?") == 0);
}

static void testGate(void)
{
    CHECK(rd__fog_fill_gate(false, true, 1, false) == RD_FOG_FILL_WHY_OFF);
    CHECK(rd__fog_fill_gate(true, false, 1, false) == RD_FOG_FILL_WHY_MODULE);
    CHECK(rd__fog_fill_gate(true, true, 0, false) == RD_FOG_FILL_WHY_TEST);
    CHECK(rd__fog_fill_gate(true, true, 2, false) == RD_FOG_FILL_WHY_TEST);
    CHECK(rd__fog_fill_gate(true, true, 1, true) == RD_FOG_FILL_WHY_PATH);
    CHECK(rd__fog_fill_gate(true, true, 1, false) == RD_FOG_FILL_WHY_NONE);
    /* the order: the switch before the module before the path before the
       test (a fog on the local read is counted under the path, not as a
       self-test that has not passed) */
    CHECK(rd__fog_fill_gate(false, false, 0, true) == RD_FOG_FILL_WHY_OFF);
    CHECK(rd__fog_fill_gate(true, false, 0, true) == RD_FOG_FILL_WHY_MODULE);
    CHECK(rd__fog_fill_gate(true, true, 0, true) == RD_FOG_FILL_WHY_PATH);
    CHECK(rd__fog_fill_gate(true, true, 3, true) == RD_FOG_FILL_WHY_PATH);
    CHECK(rd__fog_fill_gate(true, true, 3, false) == RD_FOG_FILL_WHY_TEST);
}

static void testReady(void)
{
    for (int bench = 0; bench < 2; bench++) {
        CHECK(rd__fog_fill_ready(1, true, bench != 0));
        CHECK(rd__fog_fill_ready(1, false, bench != 0)); /* passed sets basic; either way */
        CHECK(!rd__fog_fill_ready(0, false, bench != 0));
        CHECK(!rd__fog_fill_ready(3, false, bench != 0));
        CHECK(!rd__fog_fill_ready(2, false, bench != 0)); /* the first case failed */
    }
    CHECK(!rd__fog_fill_ready(2, true, false)); /* the after case refuses it */
    CHECK(rd__fog_fill_ready(2, true, true));   /* the bench's row draws it */
}

static void testTwin(void)
{
    RdDrawPass dp[2];
    const int n = fogKeys(dp);
    CHECK(n >= 1);
    for (int i = 0; i < n; i++) {
        CHECK(dp[i].key.fs == RD_FS_FOG);
        RdPipeKeyInt k = dp[i].key;
        k.gs.nodual = (uint8_t)(1u | RD_NODUAL_FAST | RD_NODUAL_NODISCARD);
        const RdPipeKeyInt t = rd__fog_fill_twin(&k);
        CHECK(t.fs == RD_FS_FOG_CRACK);
        CHECK(t.gs.nodual == 1u);
        RdPipeKeyInt back = t;
        back.fs = k.fs;
        back.gs.nodual = k.gs.nodual;
        CHECK(memcmp(&back, &k, sizeof(k)) == 0); /* nothing else changed */
    }
    RdPipeKeyInt other = dp[0].key;
    other.fs = RD_FS_CRACK_FILL;
    const RdPipeKeyInt t = rd__fog_fill_twin(&other);
    CHECK(memcmp(&t, &other, sizeof(t)) == 0);
}

static void testKeys(void)
{
    RdDrawPass dp[2];
    const int n = fogKeys(dp);
    static RdPipeKeyInt keys[16];
    uint32_t nk = 0;
    for (int i = 0; i < n; i++) {
        nk = rd__add_pipe_key(keys, 16, nk, &dp[i].key);
    }
    RdPipeKeyInt other = dp[0].key;
    other.fs = RD_FS_CRACK_FILL;
    nk = rd__add_pipe_key(keys, 16, nk, &other);
    const RhiShader keep = g_rd.fs[RD_FS_FOG_CRACK], keepNd = g_rd.fsNoDual[RD_FS_FOG_CRACK];
    /* the switch on, no module: none */
    testSetEnv("ICO_RD_FOG_FILL", "1");
    testSetEnv("ICO_LOSS_ROW", NULL);
    rd__fog_fill_init();
    CHECK(rd__fog_fill_keys(keys, 16, nk, nk) == nk);
    /* the module (a stand-in id): one twin a fog key, once */
    g_rd.fs[RD_FS_FOG_CRACK].id = 0x7F000021u;
    g_rd.fsNoDual[RD_FS_FOG_CRACK].id = 0x7F000022u; /* whichever blend: the module there */
    const uint32_t n1 = rd__fog_fill_keys(keys, 16, nk, nk);
    CHECK(n1 == nk + (uint32_t)n);
    for (uint32_t i = nk; i < n1; i++) {
        CHECK(keys[i].fs == RD_FS_FOG_CRACK);
    }
    CHECK(rd__fog_fill_keys(keys, 16, n1, n1) == n1);
    /* the self-test not run: not on, and a fog is kept out with its reason
     * before anything touches the replay.  The fog's colour and depth one
     * target (SCENE's): the gate takes the path first, and no target (or
     * another depth) is RD_FOG_FILL_WHY_PATH whatever the test said */
    CHECK(!rd__fog_fill_on());
    const char *words = NULL;
    CHECK(rd__fog_fill_test_state(&words) == 0 && words != NULL);
    uint32_t aux[4] = {9u, 9u, 9u, 9u};
    static RdTargetRec scene;
    CHECK(!rd__fog_fill_take(NULL, &scene, &scene, false, dp, n, aux));
    CHECK(aux[0] == 0u && aux[1] == 0u && aux[2] == 0u && aux[3] == 0u);
    uint64_t t = 0, s = 0;
    int w = -1;
    rd__fog_fill_counts(&t, &s, &w);
    CHECK(t == 0u && s == 1u && w == RD_FOG_FILL_WHY_TEST);
    uint32_t rt = 9u, rs = 9u;
    rd__fog_fill_replay(&rt, &rs);
    CHECK(rt == 0u && rs == 1u);
    rd__fog_fill_line(); /* the 10 s line of the one fog */
    /* a lost start: off, no key */
    testSetEnv("ICO_LOSS_ROW", "1");
    rd__fog_fill_init();
    g_rd.fs[RD_FS_FOG_CRACK].id = 0x7F000021u;
    g_rd.fsNoDual[RD_FS_FOG_CRACK].id = 0x7F000022u;
    CHECK(rd__fog_fill_keys(keys, 16, nk, nk) == nk);
    CHECK(!rd__fog_fill_take(NULL, &scene, &scene, false, dp, n, aux));
    rd__fog_fill_counts(&t, &s, &w);
    CHECK(t == 0u && s == 1u && w == RD_FOG_FILL_WHY_OFF);
    /* no target: the path's reason before the test's */
    testSetEnv("ICO_LOSS_ROW", NULL);
    rd__fog_fill_init();
    g_rd.fs[RD_FS_FOG_CRACK].id = 0x7F000021u;
    g_rd.fsNoDual[RD_FS_FOG_CRACK].id = 0x7F000022u;
    CHECK(!rd__fog_fill_take(NULL, NULL, NULL, false, dp, n, aux));
    rd__fog_fill_counts(&t, &s, &w);
    CHECK(t == 0u && s == 1u && w == RD_FOG_FILL_WHY_PATH);
    testSetEnv("ICO_LOSS_ROW", NULL);
    /* the switch off: none */
    testSetEnv("ICO_RD_FOG_FILL", "0");
    rd__fog_fill_init();
    g_rd.fs[RD_FS_FOG_CRACK].id = 0x7F000021u;
    CHECK(rd__fog_fill_keys(keys, 16, nk, nk) == nk);
    /* unset: the default, off everywhere; a release candidate's build makes
       the twins for the self-test and the bench's row */
    testSetEnv("ICO_RD_FOG_FILL", NULL);
    rd__fog_fill_init();
    g_rd.fs[RD_FS_FOG_CRACK].id = 0x7F000021u;
    g_rd.fsNoDual[RD_FS_FOG_CRACK].id = 0x7F000022u;
    CHECK(rd__fog_fill_keys(keys, 16, nk, nk) == (RD_FOG_FILL_BENCH ? n1 : nk));
    CHECK(!rd__fog_fill_on());
    CHECK(!rd__fog_fill_bench_ok());
    CHECK(!rd__fog_fill_take(NULL, &scene, &scene, false, dp, n, aux));
    rd__fog_fill_counts(&t, &s, &w);
    CHECK(t == 0u && s == 1u && w == RD_FOG_FILL_WHY_OFF);
    g_rd.fs[RD_FS_FOG_CRACK] = keep;
    g_rd.fsNoDual[RD_FS_FOG_CRACK] = keepNd;
}

static void testCb(void)
{
    IcoDrawCB cb;
    memset(&cb, 0x5A, sizeof(cb));
    const uint32_t aux[4] = {3u, 2u, 0x3C800000u, 4u};
    rd__fog_fill_cb(&cb, aux);
    CHECK(memcmp(cb.aux0, aux, sizeof(aux)) == 0);
    CHECK(cb.aux1[0] == 0u && cb.aux1[1] == 0u && cb.aux1[2] == 0u && cb.aux1[3] == 0u);
    CHECK(cb.col[0] == 0x5A5A5A5Au); /* the fog's own words untouched */
}

/* The self-test's slits against the rasteriser at every scale the scene
 * takes: texel i's centre at texel coordinate i + 1/2, GS coordinate x (in
 * the frame) at x sx - ox + 1/2 (FrameCB's half texel); the left cell's
 * triangles cover the centres before the slit's left edge, the right
 * cell's those from its right edge on (the top-left rule), so the slit
 * leaves the centres c with X(g) <= c < X(g + RD_FOG_FILL_SLIT) uncovered.
 * Each slit must leave one to ceil(sx / 2) (the fill's reach), one of
 * them at least sx / 32 texels from both edges (past the sub-pixel snap).  The phones' scales (their
 * logs): the Pixel 4 XL's start 512x512 at 3040x1440 (5.9375) and play
 * 3.75 with SCENE's 9 texels left out of 816 GS pixels; the owner's
 * Pixel's start 512x512 at 2364x1080 (4.617) and play 2.812 of 848 with
 * 9.5 left out; then every sixteenth from 1.0625 to 16 with crops 0 to 12
 * texels in quarters. */
static int slitCheck(uint32_t w, float sx, float ox, const char *what)
{
    int bad = 0;
    const int reach = (int)ceil((double)sx / 2.0);
    for (uint32_t k = 1; k < RD_FOG_FILL_COLS; k++) {
        const int32_t g = rd__fog_fill_slit(k, w, sx, ox);
        const double xa = (double)g / 16.0 * (double)sx - (double)ox + 0.5;
        const double xb = (double)(g + RD_FOG_FILL_SLIT) / 16.0 * (double)sx - (double)ox + 0.5;
        int n = 0;
        double margin = 0.0; /* the best placed centre's distance to the nearer edge */
        for (int64_t i = (int64_t)floor(xa) - 1; i <= (int64_t)ceil(xb) + 1; i++) {
            const double c = (double)i + 0.5;
            if (c >= xa && c < xb) {
                n++;
                margin = fmax(margin, fmin(c - xa, xb - c));
            }
        }
        if (n < 1 || n > reach || margin < (double)sx / 32.0 - 1e-6) {
            if (bad == 0) {
                printf("FAIL slit %u at %s (w %u, sx %.4f, ox %.2f): %d centres, margin %.4f "
                       "texels\n",
                       k, what, w, (double)sx, (double)ox, n, margin);
            }
            bad++;
        }
    }
    return bad;
}

static void testSlits(void)
{
    CHECK(slitCheck(512, 3040.0f / 512.0f, 0.0f, "the Pixel 4 XL's start") == 0);
    CHECK(slitCheck(816, 3.75f, 9.0f, "the Pixel 4 XL's play") == 0);
    CHECK(slitCheck(512, 2364.0f / 512.0f, 0.0f, "the owner's Pixel's start") == 0);
    CHECK(slitCheck(848, 2.8125f, 9.5f, "the owner's Pixel's play") == 0);
    int bad = 0;
    for (int s16 = 17; s16 <= 256; s16++) {
        for (int q = 0; q <= 48; q++) {
            bad += slitCheck(848, (float)s16 / 16.0f, (float)q / 4.0f, "the sweep");
        }
    }
    CHECK(bad == 0);
}

int main(void)
{
    testSlits();
    testTiler();
    testWords();
    testGate();
    testReady();
    testTwin();
    testKeys();
    testCb();
    printf("rd_fog_one_test: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}

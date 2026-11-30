/* rd_fog_one_test.c: the pure parts of the fog in one pass (port/render/
 * rd_fog_one.c, rd_fog_path.c's tile-based order; CPU only, no device).
 *   the tile-based order's switch: in place first unless ICO_RD_FOG_TILER=0
 *     or a start after a lost one (ICO_LOSS_ROW), each with its words
 *   ICO_RD_FOG_FILL's and ICO_RD_FOG_TILER's words
 *   rd__fog_fill_gate: each reason in its order (the switch, the modules,
 *     the self-test, the depth path), none when all hold
 *   rd__fog_fill_twin: a fog key (rd__fog_plan's, fog_DrawFog's state)
 *     becomes fog_crack_ps's with the fast and discard-free bits cleared and
 *     the rest kept; any other key is kept
 *   rd__fog_fill_keys: with the switch on and the module (a stand-in id),
 *     the twin of each fog key and no other, once; without the module, or
 *     after a lost start, none
 *   rd__fog_fill_take: a fog before the self-test passed is counted and
 *     kept out with its reason (no replay touched), the replay's counts
 *   rd__fog_fill_cb: the words copied into aux0, aux1 cleared
 *   every reason has its words */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fastps.h"
#include "rd_fog_one.h"
#include "rd_nodiscard.h"
#include "shader_consts.h"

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
    unsetenv("ICO_RD_FOG_TILER");
    unsetenv("ICO_LOSS_ROW");
    rd__fog_tiler_reset();
    CHECK(rd__fog_tiler_inplace());
    CHECK(strstr(rd__fog_tiler_words(), "in place first") != NULL);
    setenv("ICO_RD_FOG_TILER", "0", 1);
    rd__fog_tiler_reset();
    CHECK(!rd__fog_tiler_inplace());
    CHECK(strstr(rd__fog_tiler_words(), "ICO_RD_FOG_TILER=0") != NULL);
    unsetenv("ICO_RD_FOG_TILER");
    setenv("ICO_LOSS_ROW", "2", 1);
    rd__fog_tiler_reset();
    CHECK(!rd__fog_tiler_inplace());
    CHECK(strstr(rd__fog_tiler_words(), "the loss ladder") != NULL);
    unsetenv("ICO_LOSS_ROW");
    rd__fog_tiler_reset();
    CHECK(rd__fog_tiler_inplace());
}

static void testWords(void)
{
    CHECK(rd__fog_fill_env("") == -1);
    CHECK(rd__fog_fill_env("0") == 0);
    CHECK(rd__fog_fill_env("1") == 1);
    CHECK(rd__fog_fill_env("sabotage") == 2);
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
    /* the order: the switch before the module before the test before the path */
    CHECK(rd__fog_fill_gate(false, false, 0, true) == RD_FOG_FILL_WHY_OFF);
    CHECK(rd__fog_fill_gate(true, false, 0, true) == RD_FOG_FILL_WHY_MODULE);
    CHECK(rd__fog_fill_gate(true, true, 0, true) == RD_FOG_FILL_WHY_TEST);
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
    setenv("ICO_RD_FOG_FILL", "1", 1);
    unsetenv("ICO_LOSS_ROW");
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
     * before anything touches the replay */
    CHECK(!rd__fog_fill_on());
    const char *words = NULL;
    CHECK(rd__fog_fill_test_state(&words) == 0 && words != NULL);
    uint32_t aux[4] = {9u, 9u, 9u, 9u};
    CHECK(!rd__fog_fill_take(NULL, NULL, NULL, false, dp, n, aux));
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
    setenv("ICO_LOSS_ROW", "1", 1);
    rd__fog_fill_init();
    g_rd.fs[RD_FS_FOG_CRACK].id = 0x7F000021u;
    g_rd.fsNoDual[RD_FS_FOG_CRACK].id = 0x7F000022u;
    CHECK(rd__fog_fill_keys(keys, 16, nk, nk) == nk);
    CHECK(!rd__fog_fill_take(NULL, NULL, NULL, false, dp, n, aux));
    rd__fog_fill_counts(&t, &s, &w);
    CHECK(t == 0u && s == 1u && w == RD_FOG_FILL_WHY_OFF);
    unsetenv("ICO_LOSS_ROW");
    /* the switch off: none */
    setenv("ICO_RD_FOG_FILL", "0", 1);
    rd__fog_fill_init();
    g_rd.fs[RD_FS_FOG_CRACK].id = 0x7F000021u;
    CHECK(rd__fog_fill_keys(keys, 16, nk, nk) == nk);
    unsetenv("ICO_RD_FOG_FILL");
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

int main(void)
{
    testTiler();
    testWords();
    testGate();
    testTwin();
    testKeys();
    testCb();
    printf("rd_fog_one_test: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}

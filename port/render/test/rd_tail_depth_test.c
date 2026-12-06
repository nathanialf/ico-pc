/* rd_tail_depth_test.c: the last step's draws on SCENE without its dead
 * depth (rd_tail_depth.c), CPU only.
 *
 *   1. the dead point: the last kept touch, an unknown command and list
 *      10's first ordinal, the latest of them; none past the replay;
 *   2. form 1's key: SCENE's kind of depth attached, the screen program, Z
 *      ALWAYS with the write on, and every field that refuses it;
 *   3. form 2's state (no depth read) and scale (untextured anywhere, a
 *      texture at whole scales alone);
 *   4. ICO_RD_TAIL_DEPTH's words;
 *   5. without a device: off, nothing counted, the self-test asks nothing,
 *      a replay's verdict kept for the self-test, the --stats words;
 *   6. a replay's verdict in its order, and a command the store plan does
 *      not know met in an earlier replay keeping the depth for the run (the
 *      second render review's L6). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_tail_depth.h"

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

static void testDeadFrom(void)
{
    CHECK(rd__tail_depth_dead_from(20, 0, 50, false) == 50, "a read before list 10: list 10");
    CHECK(rd__tail_depth_dead_from(60, 0, 50, false) == 60, "a read in list 10: after it");
    CHECK(rd__tail_depth_dead_from(20, 70, 50, false) == 70, "an unknown command after: after it");
    CHECK(rd__tail_depth_dead_from(0, 0, 50, false) == 50, "never read: list 10");
    CHECK(rd__tail_depth_dead_from(20, 0, 50, true) == UINT32_MAX, "read past the replay: none");
    CHECK(rd__tail_depth_dead_from(UINT32_MAX, 0, 50, false) == UINT32_MAX,
          "the last kept touch past the replay: none");
    CHECK(rd__tail_depth_dead_from(20, 0, UINT32_MAX, false) == UINT32_MAX, "no list 10: none");
}

static RdPipeKeyInt barsKey(void)
{
    RdPipeKeyInt k;
    memset(&k, 0, sizeof(k));
    k.gs.program = RD_PROG_SCREEN;
    k.gs.blend = RD_BLEND_LERP_FIX;
    k.gs.atst = RD_ATST_ALWAYS;
    k.gs.date = RD_DATE_OFF;
    k.gs.ztst = RD_ZTST_ALWAYS;
    k.gs.zwrite = RD_ZWRITE_ON;
    k.gs.colorMask = 0xF;
    k.gs.stencil = RD_STENCIL_OFF;
    k.gs.prim = RD_PRIM_TRIANGLES;
    k.fs = RD_FS_SPRITE;
    k.colorFmt = RHI_FMT_RGBA8_UNORM;
    k.depthFmt = RHI_FMT_D32F_S8;
    return k;
}

static void testKey(void)
{
    RdPipeKeyInt k = barsKey();
    CHECK(rd__tail_depth_key_dead(&k), "the bars' key: form 1's");
    k = barsKey();
    k.gs.zwrite = RD_ZWRITE_OFF;
    CHECK(!rd__tail_depth_key_dead(&k), "no write: nothing to leave out");
    k = barsKey();
    k.depthFmt = RHI_FMT_UNKNOWN;
    CHECK(!rd__tail_depth_key_dead(&k), "no depth attached");
    k = barsKey();
    k.gs.ztst = RD_ZTST_GEQUAL;
    CHECK(!rd__tail_depth_key_dead(&k), "a Z test reads the depth");
    k = barsKey();
    k.gs.date = RD_DATE_DEST_ALPHA_1;
    CHECK(!rd__tail_depth_key_dead(&k), "DATE");
    k = barsKey();
    k.gs.stencil = 1;
    CHECK(!rd__tail_depth_key_dead(&k), "a stencil");
    k = barsKey();
    k.gs.aa1 = 1;
    CHECK(!rd__tail_depth_key_dead(&k), "PRIM.AA1");
    k = barsKey();
    k.gs.afailSplit = 1;
    CHECK(!rd__tail_depth_key_dead(&k), "an alpha test's split");
    k = barsKey();
    k.gs.msaa = 4;
    CHECK(!rd__tail_depth_key_dead(&k), "a multisampled pass");
    k = barsKey();
    k.gs.program = RD_PROG_SCREEN + 1u;
    CHECK(!rd__tail_depth_key_dead(&k), "another program");
}

static void testState(void)
{
    RdDrawState d;
    memset(&d, 0, sizeof(d));
    d.test.zte = 1;
    d.test.ztst = RD_ZTST_ALWAYS;
    CHECK(rd__tail_depth_state_free(&d, 0, false), "Z ALWAYS: no read");
    d.test.zte = 0;
    d.test.ztst = RD_ZTST_GEQUAL;
    CHECK(rd__tail_depth_state_free(&d, 0, false), "ZTE off: no read");
    d.test.zte = 1;
    CHECK(!rd__tail_depth_state_free(&d, 0, false), "Z GEQUAL reads");
    d.test.ztst = RD_ZTST_ALWAYS;
    d.test.date = RD_DATE_DEST_ALPHA_0;
    CHECK(!rd__tail_depth_state_free(&d, 0, false), "DATE reads the stencil bit");
    d.test.date = RD_DATE_OFF;
    CHECK(!rd__tail_depth_state_free(&d, 1, false), "PRIM.AA1 reads its stencil pairs");
    CHECK(!rd__tail_depth_state_free(&d, 0, true), "a depth view sampled");
    CHECK(rd__tail_depth_scale_ok(false, 3.725f, 3.214f), "untextured at a fractional scale");
    CHECK(!rd__tail_depth_scale_ok(true, 3.725f, 3.214f), "textured at a fractional scale");
    CHECK(rd__tail_depth_scale_ok(true, 2.0f, 2.0f), "textured at 2x");
    CHECK(rd__tail_depth_scale_ok(true, 1.0f, 1.0f), "textured at 1x");
    CHECK(!rd__tail_depth_scale_ok(true, 2.0f, 2.5f), "textured, one axis fractional");
    for (int w = 0; w < RD_TD_WHY_COUNT; w++) {
        CHECK(strcmp(rd__tail_depth_why_text(w), "?") != 0, "why %d has words", w);
    }
    for (int w = 0; w < RD_TD2_WHY_COUNT; w++) {
        CHECK(strcmp(rd__tail_depth_why2_text(w), "?") != 0, "why2 %d has words", w);
    }
    CHECK(strcmp(rd__tail_depth_why_text(RD_TD_WHY_COUNT), "?") == 0, "past the reasons");
}

static void testEnv(void)
{
    CHECK(rd__tail_depth_env("0") == 0, "0");
    CHECK(rd__tail_depth_env("off") == 0, "off");
    CHECK(rd__tail_depth_env("1") == 1, "1");
    CHECK(rd__tail_depth_env("on") == 1, "on");
    CHECK(rd__tail_depth_env("sabotage") == 2, "sabotage");
    CHECK(rd__tail_depth_env("writes") == 3, "writes");
    CHECK(rd__tail_depth_env("") == -1, "empty: unset");
    CHECK(rd__tail_depth_env("yes") == -1, "another word: unset");
}

static void testNoDevice(void)
{
    rd__tail_depth_init();
    uint64_t replays = 9, writes = 9, nodepth = 9;
    rd__tail_depth_counts(&replays, &writes, &nodepth);
    CHECK(replays == 0 && writes == 0 && nodepth == 0, "init: nothing counted");
    CHECK(rd__tail_depth_asked(), "ICO_RD_TAIL_DEPTH=1: asked");
    CHECK(!rd__tail_depth_on(), "no device: off");
    CHECK(!rd__tail_depth_form2(), "no device: no form 2");
    rd__tail_depth_force(2);
    CHECK(!rd__tail_depth_on(), "the bench's both forms without a device or self-test: still off");
    rd__tail_depth_force(-1);
    CHECK(rd__tail_depth_selftest(), "no renderer up: nothing asked of the self-test");
    CHECK(rd__tail_depth_test_state(NULL) == 0, "the self-test not run");
    /* a replay's scan without a device: list 10 reached, the verdict kept
       for the self-test, nothing moved in the plan */
    RdFrame f;
    memset(&f, 0, sizeof(f));
    f.number = 7;
    RdCmd c;
    memset(&c, 0, sizeof(c));
    c.type = RDC_TEST;
    RdStateBlock st;
    rd__reset_state_block(&st);
    rd__tail_depth_scan_begin(&f);
    rd__tail_depth_scan_cmd(&c, &st, true, 40, 9);
    rd__tail_depth_scan_cmd(&c, &st, true, 50, 10);
    CHECK(rd__tail_depth_scan_end(1, true, 80, 30, 0, false) == UINT32_MAX,
          "the self-test not passed: the plan's last touch unchanged");
    rd__tail_depth_counts(&replays, &writes, &nodepth);
    CHECK(replays == 0, "no replay with the dead depth (%llu)", (unsigned long long)replays);
    char text[512];
    rd__tail_depth_text(text, sizeof text);
    printf("  --stats: %s\n", text);
    static const char kWant[] = "tail depth off (self-test not run): 0 of 1 replays with SCENE's "
                                "depth dead in the last step, 0 draws changed: 0 dead Z writes "
                                "left out, 0 draws without the depth (0 passes begun without it, 0 "
                                "open passes joined); list 11 apart: 0 replays, 0 draws, 0 "
                                "passes without the depth, 0 read-only, 0 open passes ended, 0 "
                                "read-only refused, 0 draws kept (its check not run)";
    CHECK(strcmp(text, kWant) == 0, "the stats words: %s", text);
    rd__tail_depth_line(); /* the 10 s line: said (one replay kept, not by choice) */
}

static void testVerdict(void)
{
    CHECK(rd__tail_depth_verdict(true, 1, 1, true, false, 0u, false) == RD_TD_WHY_NONE, "taken");
    CHECK(rd__tail_depth_verdict(false, 1, 1, true, false, 0u, false) == RD_TD_WHY_OFF, "off");
    CHECK(rd__tail_depth_verdict(true, 2, 1, true, false, 0u, false) == RD_TD_WHY_TEST, "test");
    CHECK(rd__tail_depth_verdict(true, 1, 2, true, false, 0u, false) == RD_TD_WHY_PLAN, "mode");
    CHECK(rd__tail_depth_verdict(true, 1, 1, false, false, 0u, false) == RD_TD_WHY_PLAN, "have");
    CHECK(rd__tail_depth_verdict(true, 1, 1, true, true, 0u, false) == RD_TD_WHY_AFTER, "after");
    CHECK(rd__tail_depth_verdict(true, 1, 1, true, false, 9u, false) == RD_TD_WHY_UNKNOWN,
          "an unknown command in the replay");
    CHECK(rd__tail_depth_verdict(true, 1, 1, true, false, 0u, true) == RD_TD_WHY_UNKNOWN_RUN,
          "an unknown command met earlier in the run: the depth kept");
    CHECK(strstr(rd__tail_depth_why_text(RD_TD_WHY_UNKNOWN_RUN), "earlier in the run") != NULL,
          "its words");
}

/* list 11 apart: the pause menu's draws (Z ALWAYS, the Z write off, no
   DATE) leave the depth off while it is read after the step; a Z test, a Z
   write, DATE, PRIM.AA1 or a depth view keep it; the verdict per replay */
static void testL11(void)
{
    RdDrawState d;
    memset(&d, 0, sizeof(d));
    d.test.zte = 1;
    d.test.ztst = RD_ZTST_ALWAYS;
    d.zwrite = RD_ZWRITE_OFF;
    CHECK(rd__tail_depth_l11_free(&d, 0, false), "the menu's draw: no test, no write");
    d.zwrite = RD_ZWRITE_ON;
    CHECK(!rd__tail_depth_l11_free(&d, 0, false), "a Z write under ALWAYS: read after the step");
    d.zwrite = RD_ZWRITE_OFF;
    d.test.ztst = RD_ZTST_GEQUAL;
    CHECK(!rd__tail_depth_l11_free(&d, 0, false), "Z GEQUAL reads");
    d.test.ztst = RD_ZTST_ALWAYS;
    d.test.date = RD_DATE_DEST_ALPHA_0;
    CHECK(!rd__tail_depth_l11_free(&d, 0, false), "DATE");
    d.test.date = RD_DATE_OFF;
    CHECK(!rd__tail_depth_l11_free(&d, 1, false), "PRIM.AA1");
    CHECK(!rd__tail_depth_l11_free(&d, 0, true), "a depth view");
    /* form B's state: a Z test may read, nothing written */
    d.test.ztst = RD_ZTST_GEQUAL;
    CHECK(rd__tail_depth_l11_ro_free(&d, 0, false), "Z GEQUAL without a write: read-only");
    d.zwrite = RD_ZWRITE_ON;
    CHECK(!rd__tail_depth_l11_ro_free(&d, 0, false), "the Z write: not read-only");
    d.zwrite = RD_ZWRITE_OFF;
    d.test.date = RD_DATE_DEST_ALPHA_0;
    CHECK(!rd__tail_depth_l11_ro_free(&d, 0, false), "DATE: its stencil written");
    d.test.date = RD_DATE_OFF;
    CHECK(!rd__tail_depth_l11_ro_free(&d, 1, false) && !rd__tail_depth_l11_ro_free(&d, 0, true),
          "PRIM.AA1, a depth view: not read-only");
    /* the verdict: taken only where the depth lives on after the step */
#define V(env, on, tex, why, any, bad, badWhy, ro, frac)                                           \
    rd__tail_depth_l11_verdict(env, on, tex, why, any, bad, badWhy, ro, frac)
    CHECK(V(-1, true, false, RD_TD_WHY_AFTER, true, 0u, 0, false, false) == RD_TD3_WHY_NONE,
          "the depth read after the replay: form A");
    CHECK(V(1, true, false, RD_TD_WHY_UNKNOWN, true, 0u, 0, false, false) == RD_TD3_WHY_NONE,
          "an unknown command kept the depth: form A");
    CHECK(V(-1, true, false, RD_TD_WHY_UNKNOWN_RUN, true, 0u, 0, false, false) == RD_TD3_WHY_NONE,
          "one met earlier in the run: form A");
    CHECK(V(-1, true, false, RD_TD_WHY_NONE, true, 0u, 0, false, false) == RD_TD3_WHY_OFF,
          "the dead point: form 2's own");
    CHECK(V(-1, true, false, RD_TD_WHY_TEST, true, 0u, 0, false, false) == RD_TD3_WHY_OFF,
          "the self-test not passed");
    CHECK(V(-1, true, false, RD_TD_WHY_PLAN, true, 0u, 0, false, false) == RD_TD3_WHY_OFF,
          "no store plan");
    CHECK(V(0, true, false, RD_TD_WHY_AFTER, true, 0u, 0, false, false) == RD_TD3_WHY_OFF,
          "ICO_RD_L11_NODEPTH=0");
    CHECK(V(-1, false, false, RD_TD_WHY_AFTER, true, 0u, 0, false, false) == RD_TD3_WHY_OFF,
          "the unit not in force");
    CHECK(V(-1, true, false, RD_TD_WHY_AFTER, false, 0u, 0, false, false) == RD_TD3_WHY_EMPTY,
          "nothing on SCENE");
    CHECK(V(-1, true, true, RD_TD_WHY_AFTER, true, 7u, RD_TD3_WHY_DEPTH, false, false) ==
              RD_TD3_WHY_DEPTH,
          "a draw that writes the depth: kept");
    CHECK(V(-1, true, true, RD_TD_WHY_AFTER, true, 7u, RD_TD3_WHY_OTHER, true, true) ==
              RD_TD3_WHY_OTHER,
          "a draw that is no screen prim: kept");
    CHECK(V(-1, true, true, RD_TD_WHY_AFTER, true, 0u, 0, true, false) == RD_TD3_WHY_RO_TEST,
          "a Z-tested draw: form B");
    CHECK(V(-1, true, false, RD_TD_WHY_AFTER, true, 0u, 0, false, true) == RD_TD3_WHY_TEXTURED,
          "the menu's text at a fractional scale, its check refused: form B");
    CHECK(V(-1, true, true, RD_TD_WHY_AFTER, true, 0u, 0, false, true) == RD_TD3_WHY_NONE,
          "the menu's text at a fractional scale, its check passed: form A (no scale rule)");
#undef V
    CHECK(rd__tail_depth_l11_form(RD_TD3_WHY_NONE) == 1 &&
              rd__tail_depth_l11_form(RD_TD3_WHY_RO_TEST) == 2 &&
              rd__tail_depth_l11_form(RD_TD3_WHY_TEXTURED) == 2 &&
              rd__tail_depth_l11_form(RD_TD3_WHY_DEPTH) == 0 &&
              rd__tail_depth_l11_form(RD_TD3_WHY_OTHER) == 0 &&
              rd__tail_depth_l11_form(RD_TD3_WHY_OFF) == 0 &&
              rd__tail_depth_l11_form(RD_TD3_WHY_EMPTY) == 0,
          "the forms the verdicts take");
    CHECK(rd__tail_depth_l11_env("0") == 0 && rd__tail_depth_l11_env("1") == 1 &&
              rd__tail_depth_l11_env("sabotage") == 2 && rd__tail_depth_l11_env("x") == -1,
          "ICO_RD_L11_NODEPTH's words");
}

int main(void)
{
    printf("rd_tail_depth_test\n");
#ifdef _WIN32
    _putenv("ICO_RD_TAIL_DEPTH=1");
#else
    setenv("ICO_RD_TAIL_DEPTH", "1", 1);
#endif
    testDeadFrom();
    testKey();
    testState();
    testEnv();
    testNoDevice();
    testVerdict();
    testL11();
    if (failures) {
        printf("rd_tail_depth_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_tail_depth_test: ok\n");
    return 0;
}

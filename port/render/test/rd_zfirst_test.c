/* rd_zfirst_test.c: an alpha-test split by depth first (port/render/rd_zfirst.c), CPU only.
 *
 *   model     a pixel's colour and depth after a draw's fragments (each its depth, whether
 *             it passes the alpha test, its own colour), every sequence of up to four
 *             fragments over four depths and every start depth: the split's two passes
 *             (P1 the passing fragments with the Z write, P2 the failing ones without)
 *             against the form's three (A the passing fragments' depth, B every fragment's
 *             colour at the depth test without the Z write, C the failing ones): the same
 *             colour and depth under GEQUAL and ALWAYS for every sequence; under GREATER a
 *             sequence that differs (why the form refuses it); without C (the sabotage) a
 *             sequence that differs
 *   plan      the planner's own split of list 0's world state (TEST GREATER 0x60 AFAIL
 *             FB_ONLY, Z GEQUAL, the Z write, no blending): rd_zf_verdict takes it; A, B
 *             and C as rd_zf_expand makes them (A's colour masked, its discard and Z write
 *             kept; B without the test and the Z write, its key P2's; C P2); the sabotage
 *             leaves two
 *   refuse    blended (LERP As), AFAIL RGB_ONLY and ZB_ONLY, Z GREATER, the path (a
 *             destination read, the exact blend's modes, DATE), AFAIL KEEP and the merged
 *             one draw (Z write off): not taken, each by its reason
 *   count     rd__zf_plan with the form off: the plan unchanged, the note's verdict and As
 *             class; rd__zf_note_draw's run counts in the --stats words; rd_zf_as_class */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_zfirst.h"
#include "../../test/ico_check.h"

/* ---------------------------------------------------------------- model */

enum { Z_GEQUAL, Z_ALWAYS, Z_GREATER };

static bool ztest(int mode, int z, int stored)
{
    return mode == Z_ALWAYS ? true : mode == Z_GEQUAL ? z >= stored : z > stored;
}

typedef struct Frag {
    int z, pass, colour;
} Frag;

/* the split: P1 then P2 */
static void split(const Frag *f, int n, int mode, int z0, int *colour, int *depth)
{
    int c = -1, z = z0;
    for (int i = 0; i < n; i++) {
        if (f[i].pass && ztest(mode, f[i].z, z)) {
            c = f[i].colour;
            z = f[i].z;
        }
    }
    for (int i = 0; i < n; i++) {
        if (!f[i].pass && ztest(mode, f[i].z, z)) {
            c = f[i].colour;
        }
    }
    *colour = c;
    *depth = z;
}

/* the form: A, B, then C (withC false: the sabotage) */
static void form(const Frag *f, int n, int mode, int z0, bool withC, int *colour, int *depth)
{
    int c = -1, z = z0;
    for (int i = 0; i < n; i++) {
        if (f[i].pass && ztest(mode, f[i].z, z)) {
            z = f[i].z; /* A: depth alone */
        }
    }
    for (int i = 0; i < n; i++) {
        if (ztest(mode, f[i].z, z)) {
            c = f[i].colour; /* B: every fragment, no Z write */
        }
    }
    for (int i = 0; withC && i < n; i++) {
        if (!f[i].pass && ztest(mode, f[i].z, z)) {
            c = f[i].colour; /* C */
        }
    }
    *colour = c;
    *depth = z;
}

static void testModel(void)
{
    unsigned long seqs = 0, differ[3] = {0, 0, 0}, sab = 0;
    for (int n = 1; n <= 4; n++) {
        int total = 1;
        for (int i = 0; i < n; i++) {
            total *= 8; /* four depths x pass or fail */
        }
        for (int code = 0; code < total; code++) {
            Frag f[4];
            int x = code;
            for (int i = 0; i < n; i++) {
                f[i].z = x % 4;
                f[i].pass = (x / 4) % 2;
                f[i].colour = i;
                x /= 8;
            }
            for (int z0 = 0; z0 < 4; z0++) {
                seqs++;
                for (int mode = 0; mode < 3; mode++) {
                    int c1, d1, c2, d2;
                    split(f, n, mode, z0, &c1, &d1);
                    form(f, n, mode, z0, true, &c2, &d2);
                    differ[mode] += c1 != c2 || d1 != d2;
                    if (mode == Z_GEQUAL) {
                        int c3, d3;
                        form(f, n, mode, z0, false, &c3, &d3);
                        sab += c1 != c3 || d1 != d3;
                    }
                }
            }
        }
    }
    printf("model: %lu sequences; differ: GEQUAL %lu, ALWAYS %lu, GREATER %lu; without C %lu\n",
           seqs, differ[Z_GEQUAL], differ[Z_ALWAYS], differ[Z_GREATER], sab);
    CHECK(differ[Z_GEQUAL] == 0u, "GEQUAL: %lu sequences differ", differ[Z_GEQUAL]);
    CHECK(differ[Z_ALWAYS] == 0u, "ALWAYS: %lu sequences differ", differ[Z_ALWAYS]);
    CHECK(differ[Z_GREATER] != 0u, "GREATER: no sequence differs (the refusal unexplained)");
    CHECK(sab != 0u, "without C: no sequence differs (the sabotage would pass)");
}

/* ----------------------------------------------------------------- plan */

static RdStateBlock stateOf(uint64_t test, int zwrite, int blend)
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.test = rd_test_from_gs(test);
    s.ds.zwrite = zwrite ? RD_ZWRITE_ON : RD_ZWRITE_OFF;
    s.ds.abe = blend >= 0;
    s.ds.blend = (uint8_t)(blend >= 0 ? blend : RD_BLEND_LERP_AS);
    return s;
}

static int planOf(const RdStateBlock *s, RdDrawPass out[3])
{
    memset(out, 0, 3 * sizeof(*out));
    return rd__plan_screen_draw(s, RD_PRIM_TRIANGLES, RD_SPACE_WORLD, RHI_FMT_RGBA8_UNORM,
                                RHI_FMT_D32F_S8, out);
}

/* ATE GREATER 0x60 AFAIL FB_ONLY, Z GEQUAL: list 0's world */
#define WORLD 0x5160Du
/* the same with AFAIL RGB_ONLY (3), ZB_ONLY (2), KEEP (0), and with ZTST GREATER (3) */
#define WORLD_RGB (WORLD | (3u << 12))
#define WORLD_ZB ((WORLD & ~(3u << 12)) | (2u << 12))
#define WORLD_KEEP (WORLD & ~(3u << 12))
#define WORLD_GT ((WORLD & ~(3u << 17)) | (3u << 17))

static bool keyEq(const RdPipeKeyInt *a, const RdPipeKeyInt *b)
{
    return memcmp(a, b, sizeof(*a)) == 0;
}

static void testPlan(void)
{
    const RdStateBlock s = stateOf(WORLD, 1, -1);
    RdDrawPass pl[3];
    const int n = planOf(&s, pl);
    CHECK(n == 2, "the world's state plans %d passes, not the split's 2", n);
    CHECK(rd_zf_verdict(pl, n, true) == RD_ZF_V_TAKES, "the world's split not taken (%s)",
          rd_zf_verdict_name(rd_zf_verdict(pl, n, true)));
    const RdDrawPass p1 = pl[0], p2 = pl[1];
    RdDrawPass ex[3];
    memcpy(ex, pl, sizeof(ex));
    CHECK(rd_zf_expand(ex, false) == 3);
    /* A: P1 with the colour masked */
    RdPipeKeyInt ka = p1.key;
    ka.gs.colorMask = 0;
    CHECK(keyEq(&ex[0].key, &ka) && ex[0].modeZ == p1.modeZ && ex[0].flags == p1.flags,
          "A is not P1 with its colour masked");
    CHECK(ex[0].key.gs.zwrite == RD_ZWRITE_ON && (ex[0].modeZ & (1u << 8)) != 0u);
    /* B: P1 without the test and the Z write: P2's key */
    CHECK(ex[1].modeZ == 0u && keyEq(&ex[1].key, &p2.key) && ex[1].flags == p1.flags,
          "B is not P1 without the test on P2's key");
    /* C: P2 */
    CHECK(keyEq(&ex[2].key, &p2.key) && ex[2].modeZ == p2.modeZ, "C is not P2");
    memcpy(ex, pl, sizeof(ex));
    CHECK(rd_zf_expand(ex, true) == 2, "the sabotage keeps C");
}

static void testRefuse(void)
{
    RdDrawPass pl[3];
    RdStateBlock s = stateOf(WORLD, 1, RD_BLEND_LERP_AS);
    int n = planOf(&s, pl);
    CHECK(n == 2 && rd_zf_verdict(pl, n, true) == RD_ZF_V_BLEND, "blended: %s",
          rd_zf_verdict_name(rd_zf_verdict(pl, n, true)));
    s = stateOf(WORLD_RGB, 1, -1);
    n = planOf(&s, pl);
    CHECK(n == 2 && rd_zf_verdict(pl, n, true) == RD_ZF_V_AFAIL, "RGB_ONLY: %s",
          rd_zf_verdict_name(rd_zf_verdict(pl, n, true)));
    s = stateOf(WORLD_ZB, 1, -1);
    n = planOf(&s, pl);
    CHECK(n == 2 && rd_zf_verdict(pl, n, true) == RD_ZF_V_AFAIL, "ZB_ONLY: %d passes, %s", n,
          rd_zf_verdict_name(rd_zf_verdict(pl, n, true)));
    s = stateOf(WORLD_GT, 1, -1);
    n = planOf(&s, pl);
    CHECK(n == 2 && rd_zf_verdict(pl, n, true) == RD_ZF_V_ZTEST, "GREATER: %s",
          rd_zf_verdict_name(rd_zf_verdict(pl, n, true)));
    s = stateOf(WORLD, 1, -1);
    n = planOf(&s, pl);
    CHECK(rd_zf_verdict(pl, n, false) == RD_ZF_V_PATH, "the path refused: %s",
          rd_zf_verdict_name(rd_zf_verdict(pl, n, false)));
    RdDrawPass d[3];
    memcpy(d, pl, sizeof(d));
    d[0].key.dst = 1;
    d[1].key.dst = 1;
    CHECK(rd_zf_verdict(d, n, true) == RD_ZF_V_PATH, "a destination read taken");
    s = stateOf(WORLD_KEEP, 1, -1);
    n = planOf(&s, pl);
    CHECK(n == 1 && rd_zf_verdict(pl, n, true) == RD_ZF_V_NONE, "KEEP: %d passes", n);
    s = stateOf(WORLD, 0, -1);
    n = planOf(&s, pl);
    /* one draw under the alpha merge, else a pair whose passing pass writes no Z */
    CHECK(rd_zf_verdict(pl, n, true) != RD_ZF_V_TAKES, "Z write off: %d passes taken", n);
}

/* ---------------------------------------------------------------- count */

static void testCount(void)
{
    CHECK(rd_zf_as_class(0, 255) == RD_ZF_AS_UNKNOWN);
    CHECK(rd_zf_as_class(0, 127) == RD_ZF_AS_BOTH);
    CHECK(rd_zf_as_class(40, 255) == RD_ZF_AS_BOTH);
    const RdStateBlock s = stateOf(WORLD, 1, -1);
    RdDrawPass pl[3], before[3];
    int n = planOf(&s, pl);
    memcpy(before, pl, sizeof(pl));
    /* no device: the self-test never passed, so the form is off */
    CHECK(!rd__zf_on());
    const int m = rd__zf_plan(&s, (RdAlphaRange){0, 127}, false, pl, n);
    CHECK(m == n && memcmp(pl, before, sizeof(pl)) == 0, "the form off changed the plan");
    CHECK((rd__zf_last() & 0x0Fu) == RD_ZF_V_TAKES, "note 0x%02x", rd__zf_last());
    CHECK(((rd__zf_last() >> 4) & 7u) == RD_ZF_AS_BOTH && (rd__zf_last() & 0x80u) == 0u);
    rd__zf_note_draw();
    (void)rd__zf_plan(&s, (RdAlphaRange){0, 255}, false, pl, n);
    rd__zf_note_draw();
    RdStateBlock k = stateOf(WORLD_KEEP, 1, -1);
    n = planOf(&k, pl);
    (void)rd__zf_plan(&k, (RdAlphaRange){0, 255}, false, pl, n);
    rd__zf_note_draw();
    char text[512];
    const int len = rd__zf_stats_text(text, sizeof(text));
    printf("count: %s\n", text);
    CHECK(len > 0 && strstr(text, "alpha splits 2 of 3 VU draws (As not known 1, on both sides "
                                  "1); depth first off") != NULL,
          "the stats words: %s", text);
    CHECK(strstr(text, "0 drawn by it, 2 it takes") != NULL, "%s", text);
}

int main(void)
{
    g_rd.profile.alphaPlan = true;
    g_rd.dstMode = RD_BLEND_EXACT_OFF;
    testModel();
    testPlan();
    testRefuse();
    testCount();
    return ico_check_summary("rd_zfirst_test");
}

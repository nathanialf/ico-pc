/* rd_walk_keep_test.c: a VU draw pass's DrawCB kept across pictures by its
 * every input word (port/render/rd_walk_keep.h), on the CPU (no device:
 * fillDrawCB through rd__replay_fill_draw_cb, whose answers need none):
 *   l  the loss ladder's rung: ICO_LOSS_ROW 1 at the first read turns the
 *      memo off for the start (its tag "off: the loss ladder"), every
 *      DrawCB filled;
 *   m  the memo against fillDrawCB: 40,000 passes drawn from a pool of 100
 *      random passes (the state, the texture's record, the draw's setup,
 *      the pass, the preset and the filter's upgrade; a fifth of them out
 *      of the memo's reach: a target or a font texture, another pixel
 *      shader, a Full pixel crop), each through rd__walk_keep_draw_cb and
 *      through rd__replay_fill_draw_cb: the same DrawCB byte for byte, the
 *      counts fillDrawCB and its notes add (gridDraws, texaDraws,
 *      vuNoPlanes) the same; most passes in reach kept (the pool repeats:
 *      a third at least), none differing under the check mode, the passes
 *      out of reach never kept;
 *   u  the words the key leaves out do not move a DrawCB: the UV offset,
 *      the targets' ids, the GS size, the offset, the scissor, IIP, AA1,
 *      TEX1's other words aside, the TEST fields, FBMSK, the setup's other
 *      words (the texture's and DATE's ids, the depth, the screen words,
 *      the above-1x steps) and the pass's key but its pixel shader, changed
 *      at random under 3,000 passes: the DrawCB the one fillDrawCB fills;
 *   k  each key word fillDrawCB reads: a hand pair of passes that differ in
 *      that word's inputs alone and fill differently, and with that word
 *      left out of the key (rd__walk_keep_set_drop, the tests' mutation)
 *      the check mode finds the kept DrawCB of the first differing for the
 *      second; the same pair with the word kept: nothing differing;
 *   s  the start's check: the sabotage arm's DrawCB (a flag bit flipped)
 *      refused at its first hit, the memo off for the run after it ("off:
 *      the start's check"), every DrawCB the filled one; forgotten, it is
 *      on again and keeps once the check has filled its first
 *      RD_WALKKEEP_START_CHECKS kept DrawCBs again;
 *   t  the totals: asked, in reach, kept counted, the modes' (off: every
 *      DrawCB filled, none kept), the bench's force.
 * Exit 0 when every case holds. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_replay.h"
#include "rd_walk_keep.h"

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

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL: ");                                                                      \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

static uint32_t s_rng = 0x1F2E3D4Cu;

static uint32_t rnd(uint32_t n)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return n ? s_rng % n : s_rng;
}

static uint8_t s_chain[16]; /* a texture's GS levels (RdTexRec.gsChain: only whether it is set) */

/* one pass: everything its DrawCB may read, and what it may not */
typedef struct Pass {
    RdStateBlock st;
    /* texture st.tex's record (ids 1 and 2: g_rd.textures[0] and [1]) */
    uint8_t texKind, texFormat, texSrc, texRepl, texGsLevels, texMips, texChain;
    /* the draw's setup */
    int textured, mipmapped, replacement, gsLevels;
    uint32_t tfmt, tw, th;
    int crop; /* a Full pixel crop (out of reach) */
    /* the pass */
    RdDrawPass dp;
    /* the renderer's */
    RdPreset preset;
    uint8_t filterUpgrade;
} Pass;

static RdTargetRec s_tc, s_crop;

static const uint8_t kVuFs[4] = {RD_FS_VU, RD_FS_VU_TEXA, RD_FS_VU_NP, RD_FS_VU_TEXA_NP};

static void randomPass(Pass *c, bool reach)
{
    memset(c, 0, sizeof(*c));
    RdDrawState *d = &c->st.ds;
    d->test.ate = (uint8_t)rnd(2);
    d->test.atst = (uint8_t)rnd(8);
    d->test.aref = (uint8_t)rnd(256);
    d->blend = (uint8_t)rnd(RD_BLEND_COUNT);
    d->blendFix = (uint8_t)rnd(256);
    d->abe = (uint8_t)rnd(2);
    d->colclamp = (uint8_t)(rnd(8) != 0);
    d->texa = (uint8_t)rnd(3);
    d->texFn = (uint8_t)rnd(2);
    d->tcc = (uint8_t)rnd(2);
    d->magFilter = (uint8_t)rnd(2);
    d->minFilter = (uint8_t)rnd(2);
    d->wrap.s = (uint8_t)rnd(2);
    d->wrap.t = (uint8_t)rnd(2);
    d->colorMask = 15;
    d->texEnabled = (uint8_t)(rnd(5) != 0);
    c->st.tex = d->texEnabled ? 1u + rnd(2) : 0u;
    /* MMIN 2..5 with MXL 1..3 half the time (rd_tex1_mipmapped) */
    c->st.tex1Lod = rnd(2) ? (2u + rnd(4)) | (1u + rnd(3)) << 3 : rnd(2);
    c->texKind = RD_TEXKIND_IMAGE;
    c->texFormat = RD_TEXEL_RGBA8;
    c->texSrc = (uint8_t)rnd(3);
    c->texRepl = (uint8_t)(rnd(6) == 0);
    c->texGsLevels = (uint8_t)rnd(4);
    c->texMips = (uint8_t)(1u + rnd(3));
    c->texChain = (uint8_t)rnd(2);
    c->textured = d->texEnabled && rnd(8) != 0;
    c->mipmapped = c->textured && c->texMips > 1;
    c->replacement = c->textured && c->texRepl;
    c->gsLevels = c->textured && rnd(2) ? (int)c->texGsLevels : 0;
    c->tfmt = c->texSrc;
    c->tw = c->textured ? 16u << rnd(4) : 1u;
    c->th = c->textured ? 16u << rnd(4) : 1u;
    c->dp.key.fs = kVuFs[rnd(4)];
    c->dp.key.vs = RD_VS_VU_MAIN;
    c->dp.flags = rnd(4) == 0 ? (uint32_t)ICO_DF_PABE : rnd(2) ? 0u : (uint32_t)ICO_DF_FIX_FACTOR;
    c->dp.modeZ = rnd(8) | rnd(2) << 8;
    c->dp.aref = rnd(256);
    c->dp.fix = rnd(129);
    c->dp.csOnly = (uint8_t)(rnd(8) == 0);
    c->preset = rnd(2) ? RD_PRESET_ENHANCED : RD_PRESET_ORIGINAL;
    c->filterUpgrade = (uint8_t)rnd(3);
    if (!reach) {
        switch (rnd(4)) {
        case 0:
            c->dp.key.fs = RD_FS_SPRITE; /* another pixel shader's */
            break;
        case 1:
            c->texKind = RD_TEXKIND_TARGET; /* a target's border wrap and fold */
            d->texEnabled = 1;
            c->st.tex = 1;
            break;
        case 2:
            c->texFormat = RD_TEXEL_R8; /* a font's record */
            d->texEnabled = 1;
            c->st.tex = 1;
            break;
        default:
            c->crop = 1; /* a Full pixel crop's words */
            break;
        }
    }
}

/* the words of the pass set where fillDrawCB reads them */
static void setUp(const Pass *c, Replay *r, DrawSetup *ds)
{
    g_rd.settings.preset = c->preset;
    g_rd.filterUpgrade = c->filterUpgrade;
    g_rd.hasDevice = false;
    for (int i = 0; i < 2; i++) {
        RdTexRec *t = &g_rd.textures[i];
        t->live = 1;
        t->gen = 0;
        /* texture 2 differs from texture 1 only where the pass's tex says */
        t->kind = c->texKind;
        t->format = c->texFormat;
        t->src = c->texSrc;
        t->replacement = c->texRepl;
        t->gsLevels = c->texGsLevels;
        t->mipLevels = c->texMips;
        t->gsChain = c->texChain ? s_chain : NULL;
        t->target = 0;
    }
    memset(r, 0, sizeof(*r));
    r->st = c->st;
    memset(&s_tc, 0, sizeof(s_tc));
    s_tc.format = RHI_FMT_RGBA8_UNORM;
    s_tc.sx = s_tc.sy = 1.0f;
    s_tc.w = s_tc.tw = 512;
    s_tc.h = s_tc.th = 448;
    memset(&s_crop, 0, sizeof(s_crop));
    s_crop.tw = 640;
    s_crop.sx = 1.0f;
    s_crop.ox = 64.0f;
    memset(ds, 0, sizeof(*ds));
    ds->tc = &s_tc;
    ds->depthFmt = RHI_FMT_D32F_S8;
    ds->textured = c->textured;
    ds->mipmapped = c->mipmapped;
    ds->replacement = c->replacement;
    ds->gsLevels = c->gsLevels;
    ds->tfmt = c->tfmt;
    ds->tw = c->tw;
    ds->th = c->th;
    ds->texCrop = c->crop ? &s_crop : NULL;
}

typedef struct Filled {
    IcoDrawCB cb;
    uint32_t grid, texa, noPlanes; /* the counts it added */
} Filled;

static void fillOf(const Pass *c, bool memo, Filled *o)
{
    Replay r;
    DrawSetup ds;
    setUp(c, &r, &ds);
    const uint32_t g0 = g_rdPerf.gridDraws, t0 = g_rdPerf.texaDraws, n0 = g_rdPerf.vuNoPlanes;
    memset(&o->cb, 0xA5, sizeof(o->cb));
    if (memo) {
        rd__walk_keep_draw_cb(&r, &c->dp, &ds, &o->cb);
    } else {
        rd__replay_fill_draw_cb(&r, &c->dp, &ds, &o->cb);
    }
    o->grid = g_rdPerf.gridDraws - g0;
    o->texa = g_rdPerf.texaDraws - t0;
    o->noPlanes = g_rdPerf.vuNoPlanes - n0;
}

static bool filledSame(const Filled *a, const Filled *b)
{
    return memcmp(&a->cb, &b->cb, sizeof(a->cb)) == 0 && a->grid == b->grid && a->texa == b->texa &&
           a->noPlanes == b->noPlanes;
}

/* past the start's check: forgotten, then a pass kept and taken again
   until the check has filled RD_WALKKEEP_START_CHECKS of them again */
static void pastStart(const Pass *p)
{
    Filled f;
    rd__walk_keep_forget();
    for (uint32_t i = 0; i <= RD_WALKKEEP_START_CHECKS; i++) {
        fillOf(p, true, &f);
    }
}

/* ------------------------------------------------------------ the pairs */

typedef void (*Change)(Pass *c);

static void basePass(Pass *c)
{
    memset(c, 0, sizeof(*c));
    RdDrawState *d = &c->st.ds;
    d->test.atst = RD_ATST_ALWAYS;
    d->blend = RD_BLEND_LERP_AS;
    d->abe = 1;
    d->colclamp = 1;
    d->texa = RD_TEXA_80_80;
    d->magFilter = d->minFilter = RD_FILTER_LINEAR;
    d->colorMask = 15;
    d->texEnabled = 1;
    c->st.tex = 1;
    c->texKind = RD_TEXKIND_IMAGE;
    c->texFormat = RD_TEXEL_RGBA8;
    c->texSrc = RD_TEXSRC_RGBA32;
    c->texMips = 1;
    c->textured = 1;
    c->tw = c->th = 64;
    c->dp.key.fs = RD_FS_VU;
    c->dp.key.vs = RD_VS_VU_MAIN;
    c->dp.modeZ = RD_ATST_ALWAYS;
    c->dp.fix = 0x80;
    c->preset = RD_PRESET_ENHANCED;
}

/* the GS levels on the GS's grid (rd__gs_filter_int): Original, TEX1
   mipmapped, a chain of GS levels */
static void gridBase(Pass *c)
{
    c->preset = RD_PRESET_ORIGINAL;
    c->st.tex1Lod = 2u | 2u << 3;
    c->texGsLevels = 3;
    c->texChain = 1;
    c->gsLevels = 3;
}

static void chBlend(Pass *c) /* ds[0]: the ALPHA register */
{
    c->st.ds.blend = RD_BLEND_CS_AS_ADD_CD;
}

static void chColclamp(Pass *c) /* ds[1] */
{
    c->st.ds.colclamp = 0;
}

static void chDecal(Pass *c) /* ds[2] */
{
    c->st.ds.texFn = RD_TEXFN_DECAL;
}

static void chWrap(Pass *c) /* ds[3]: under the TEXA filter's own sampling */
{
    c->st.ds.wrap.s = RD_WRAP_CLAMP;
}

static void texaBase(Pass *c)
{
    c->dp.key.fs = RD_FS_VU_TEXA;
}

static void chTex1(Pass *c) /* tex1Lod: the level word (gsLodWord) */
{
    c->st.tex1Lod = 2u | 1u << 3;
}

static void chRepl(Pass *c) /* texRec2: a pack replacement takes no GS grid */
{
    c->texRepl = 1;
}

static void chTextured(Pass *c) /* setup */
{
    c->textured = 0;
}

static void chGsLevels(Pass *c) /* gsLevels */
{
    c->gsLevels = 2;
}

static void chTfmt(Pass *c) /* tfmt */
{
    c->tfmt = RD_TEXSRC_RGBA16;
}

static void chTw(Pass *c) /* tw */
{
    c->tw = 128;
}

static void chTh(Pass *c) /* th */
{
    c->th = 32;
}

static void chFs(Pass *c) /* fs */
{
    c->dp.key.fs = RD_FS_VU_TEXA;
}

static void chFlags(Pass *c) /* flags */
{
    c->dp.flags = ICO_DF_PABE;
}

static void chModeZ(Pass *c) /* modeZ */
{
    c->dp.modeZ = RD_ATST_GEQUAL | 1u << 8;
}

static void chAref(Pass *c) /* aref */
{
    c->dp.aref = 0x40;
}

static void chFix(Pass *c) /* fix */
{
    c->dp.fix = 0x20;
}

static void chCsOnly(Pass *c) /* csOnly */
{
    c->dp.csOnly = 1;
}

static void chPreset(Pass *c) /* dev: the preset (the GS grid in Original alone) */
{
    c->preset = RD_PRESET_ENHANCED;
}

static void upgradeBase(Pass *c)
{
    c->dp.key.fs = RD_FS_VU_TEXA;
    c->texMips = 3;
    c->mipmapped = 1;
}

static void chUpgrade(Pass *c) /* dev: the filter's upgrade (the TEXA filter's minified sampler) */
{
    c->filterUpgrade = 1;
}

typedef struct Pair {
    const char *word;
    uint32_t index; /* the key word (RdCbKey, in words) */
    Change base;    /* NULL: basePass alone */
    Change change;
} Pair;

static const Pair kPairs[] = {
    {"ds[0] (the blend)", 0, NULL, chBlend},
    {"ds[1] (COLCLAMP)", 1, NULL, chColclamp},
    {"ds[2] (the texture function)", 2, NULL, chDecal},
    {"ds[3] (the wrap)", 3, texaBase, chWrap},
    {"tex1Lod", 5, gridBase, chTex1},
    {"texRec2 (the pack flag)", 7, gridBase, chRepl},
    {"setup", 8, NULL, chTextured},
    {"gsLevels", 9, NULL, chGsLevels},
    {"tfmt", 10, NULL, chTfmt},
    {"tw", 11, NULL, chTw},
    {"th", 12, NULL, chTh},
    {"fs", 13, NULL, chFs},
    {"flags", 14, NULL, chFlags},
    {"modeZ", 15, NULL, chModeZ},
    {"aref", 16, NULL, chAref},
    {"fix", 17, NULL, chFix},
    {"csOnly", 18, NULL, chCsOnly},
    {"dev (the preset)", 19, gridBase, chPreset},
    {"dev (the filter's upgrade)", 19, upgradeBase, chUpgrade},
};

static uint32_t keyDiffer(const RdCbKey *a, const RdCbKey *b, uint32_t at, bool *atDiffers)
{
    uint32_t n = 0;
    const uint32_t *wa = (const uint32_t *)(const void *)a, *wb = (const uint32_t *)(const void *)b;
    for (uint32_t w = 0; w < RD_WALKKEEP_KEY_WORDS; w++) {
        n += wa[w] != wb[w] ? 1u : 0u;
    }
    *atDiffers = wa[at] != wb[at];
    return n;
}

int main(void)
{
    _Static_assert(RD_WALKKEEP_KEY_WORDS == 20u, "the key's words as the pairs number them");
    /* the texture records setUp writes (ids 1 and 2): rd_init allocates
       them, and this test runs without it (as rd_cmd_skip_test's) */
    g_rd.textures = calloc(RD_MAX_TEXTURES, sizeof(RdTexRec));
    if (!g_rd.textures) {
        printf("rd_walk_keep_test: no memory for the texture records\n");
        return 1;
    }
    /* l: the loss ladder's rung, at the first read of the mode */
    testSetEnv("ICO_LOSS_ROW", "1");
    testSetEnv("ICO_RD_WALKKEEP", NULL);
    CHECK(rd__walk_keep_mode() == RD_WALKKEEP_OFF && !rd__walk_keep_on() &&
              strcmp(rd__walk_keep_tag(), "off: the loss ladder") == 0,
          "l: ICO_LOSS_ROW 1: mode %d, tag '%s' (off: the loss ladder wanted)",
          rd__walk_keep_mode(), rd__walk_keep_tag());
    {
        Pass p;
        Filled a, b;
        randomPass(&p, true);
        RdWalkKeepTotals t0, t1;
        rd_walk_keep_totals(&t0);
        fillOf(&p, true, &a);
        fillOf(&p, true, &b);
        rd_walk_keep_totals(&t1);
        CHECK(t1.asked - t0.asked == 2u && t1.reach == t0.reach && t1.kept == t0.kept,
              "l: off by the loss ladder: %llu asked, %llu in reach, %llu kept (2, 0, 0 wanted)",
              (unsigned long long)(t1.asked - t0.asked), (unsigned long long)(t1.reach - t0.reach),
              (unsigned long long)(t1.kept - t0.kept));
    }
    testSetEnv("ICO_LOSS_ROW", NULL);
    rd__walk_keep_set_mode(RD_WALKKEEP_ON);
    rd__walk_keep_set_sabotage(0);
    rd__walk_keep_set_drop(-1);

    /* m: the memo against fillDrawCB over a repeating pool */
    {
        Pass p0;
        randomPass(&p0, true);
        pastStart(&p0);
    }

    enum { POOL = 100 };

    static Pass pool[POOL];
    for (int i = 0; i < POOL; i++) {
        randomPass(&pool[i], i % 5 != 0);
    }
    RdWalkKeepTotals t0, t1;
    rd_walk_keep_totals(&t0);
    uint32_t differ = 0, outKept = 0;
    for (int n = 0; n < 40000; n++) {
        const Pass *c = &pool[rnd(POOL)];
        Filled a, b;
        RdWalkKeepTotals k0, k1;
        rd_walk_keep_totals(&k0);
        fillOf(c, true, &a);
        rd_walk_keep_totals(&k1);
        fillOf(c, false, &b);
        if (!filledSame(&a, &b)) {
            if (differ++ == 0) {
                printf("m: pass %d: the memo's DrawCB differs from fillDrawCB's (mode %08x/%08x, "
                       "grid %u/%u, texa %u/%u)\n",
                       n, a.cb.mode[0], b.cb.mode[0], a.grid, b.grid, a.texa, b.texa);
            }
        }
        RdCbKey k;
        Replay r;
        DrawSetup ds;
        setUp(c, &r, &ds);
        if (!rd__walk_keep_key(&r, &c->dp, &ds, &k) && k1.kept != k0.kept) {
            outKept++;
        }
        if (n % 4000 == 3999) {
            g_rd.replayCounter++; /* the pictures go on */
        }
    }
    rd_walk_keep_totals(&t1);
    const uint64_t asked = t1.asked - t0.asked, reach = t1.reach - t0.reach,
                   kept = t1.kept - t0.kept;
    CHECK(differ == 0u, "m: %u of 40000 DrawCBs differ from fillDrawCB's", differ);
    CHECK(outKept == 0u, "m: %u passes out of the memo's reach kept", outKept);
    CHECK(asked == 40000u && reach > 20000u && reach < 40000u && kept * 3u >= reach,
          "m: %llu asked, %llu in reach, %llu kept (all asked, a share in reach, a third of "
          "those kept wanted)",
          (unsigned long long)asked, (unsigned long long)reach, (unsigned long long)kept);
    printf("m: 40000 passes: %llu in the memo's reach, %llu kept, the same DrawCBs and counts\n",
           (unsigned long long)reach, (unsigned long long)kept);
    /* the same under the check mode: none differing */
    rd__walk_keep_set_mode(RD_WALKKEEP_CHECK);
    rd_walk_keep_totals(&t0);
    for (int n = 0; n < 4000; n++) {
        Filled a;
        fillOf(&pool[rnd(POOL)], true, &a);
    }
    rd_walk_keep_totals(&t1);
    CHECK(t1.checked > t0.checked && t1.differ == t0.differ && t1.kept == t0.kept,
          "m: check: %llu checked, %llu differ, %llu kept (some checked, 0 differ, 0 kept)",
          (unsigned long long)(t1.checked - t0.checked),
          (unsigned long long)(t1.differ - t0.differ), (unsigned long long)(t1.kept - t0.kept));
    rd__walk_keep_set_mode(RD_WALKKEEP_ON);

    /* u: the words left out move no DrawCB */
    uint32_t moved = 0;
    for (int n = 0; n < 3000; n++) {
        Pass c = pool[rnd(POOL)];
        c.st.uvOffset[0] = (float)rnd(100) / 64.0f;
        c.st.color = 1u + rnd(4);
        c.st.depth = rnd(4);
        c.st.gsW = 512u + rnd(3) * 64u;
        c.st.gsH = 448u;
        c.st.useOffset = rnd(4);
        c.st.scissor[2] = (int32_t)rnd(640);
        c.st.gouraud = rnd(2);
        c.st.aa1 = rnd(2);
        c.st.ds.test.ate = (uint8_t)rnd(2);
        c.st.ds.test.atst = (uint8_t)rnd(8);
        c.st.ds.test.aref = (uint8_t)rnd(256);
        c.st.ds.test.date = (uint8_t)rnd(2);
        c.st.ds.test.zte = (uint8_t)rnd(2);
        c.st.ds.test.ztst = (uint8_t)rnd(4);
        c.st.ds.fbmsk = rnd(2) ? 0u : 0xFF000000u;
        c.dp.key.gs.blend = (uint8_t)rnd(RD_BLEND_COUNT);
        c.dp.key.colorFmt = (uint8_t)rnd(3);
        c.dp.key.dst = (uint8_t)rnd(2);
        c.dp.fixGs = rnd(256);
        c.dp.dstWant = (uint8_t)rnd(2);
        Filled a, b;
        Replay r;
        DrawSetup ds;
        setUp(&c, &r, &ds);
        ds.tdId = rnd(5);
        ds.screenCopy = (int)rnd(2);
        ds.screenPrim = (int)rnd(2);
        ds.a1xSteps = rnd(4);
        ds.dateStencil = (int)rnd(2);
        memset(&a.cb, 0, sizeof(a.cb));
        rd__walk_keep_draw_cb(&r, &c.dp, &ds, &a.cb);
        setUp(&c, &r, &ds);
        rd__replay_fill_draw_cb(&r, &c.dp, &ds, &b.cb);
        moved += memcmp(&a.cb, &b.cb, sizeof(a.cb)) != 0 ? 1u : 0u;
    }
    CHECK(moved == 0u, "u: %u of 3000 DrawCBs moved by a word the key leaves out", moved);

    /* k: each key word fillDrawCB reads, by a hand pair */
    for (size_t i = 0; i < sizeof(kPairs) / sizeof(kPairs[0]); i++) {
        const Pair *pr = &kPairs[i];
        Pass a, b;
        basePass(&a);
        if (pr->base) {
            pr->base(&a);
        }
        b = a;
        pr->change(&b);
        Filled fa, fb;
        fillOf(&a, false, &fa);
        fillOf(&b, false, &fb);
        CHECK(!filledSame(&fa, &fb), "k: %s: the pair fills the same (no read shown)", pr->word);
        RdCbKey ka, kb;
        Replay r;
        DrawSetup ds;
        setUp(&a, &r, &ds);
        const bool okA = rd__walk_keep_key(&r, &a.dp, &ds, &ka);
        setUp(&b, &r, &ds);
        const bool okB = rd__walk_keep_key(&r, &b.dp, &ds, &kb);
        bool atDiffers = false;
        const uint32_t nd = keyDiffer(&ka, &kb, pr->index, &atDiffers);
        CHECK(okA && okB && nd == 1u && atDiffers,
              "k: %s: the pair's keys differ in %u words, word %u %s (it alone wanted)", pr->word,
              nd, pr->index, atDiffers ? "among them" : "not");
        /* the mutation: word index left out of the key, the pair meets */
        RdWalkKeepTotals q0, q1;
        rd__walk_keep_set_mode(RD_WALKKEEP_CHECK);
        rd__walk_keep_set_drop((int)pr->index);
        rd__walk_keep_forget();
        rd_walk_keep_totals(&q0);
        Filled f;
        fillOf(&a, true, &f);
        fillOf(&b, true, &f);
        rd_walk_keep_totals(&q1);
        const bool caught = q1.differ > q0.differ;
        CHECK(caught, "k: %s: left out of the key, the check mode found no difference", pr->word);
        /* kept: the pair apart, nothing differing */
        rd__walk_keep_set_drop(-1);
        rd__walk_keep_forget();
        rd_walk_keep_totals(&q0);
        fillOf(&a, true, &f);
        fillOf(&b, true, &f);
        fillOf(&a, true, &f);
        fillOf(&b, true, &f);
        rd_walk_keep_totals(&q1);
        CHECK(q1.differ == q0.differ && q1.checked - q0.checked == 2u,
              "k: %s: with the word kept, %llu of %llu checked differing (0 of 2 wanted)", pr->word,
              (unsigned long long)(q1.differ - q0.differ),
              (unsigned long long)(q1.checked - q0.checked));
        printf("k: %s (word %u): read by fillDrawCB; left out of the key, %s\n", pr->word,
               pr->index, caught ? "caught by the check" : "not caught");
        rd__walk_keep_set_mode(RD_WALKKEEP_ON);
    }

    /* s: the start's check refuses the sabotage arm */
    {
        rd__walk_keep_set_mode(RD_WALKKEEP_ON);
        rd__walk_keep_set_sabotage(1);
        rd__walk_keep_forget();
        g_rd.replayCounter++;
        Pass p;
        basePass(&p);
        Filled a, b, want;
        fillOf(&p, false, &want);
        RdWalkKeepTotals s0, s1;
        rd_walk_keep_totals(&s0);
        fillOf(&p, true, &a); /* kept, its flag bit flipped */
        fillOf(&p, true, &b); /* the start's check: refused */
        rd_walk_keep_totals(&s1);
        CHECK(s1.differ - s0.differ == 1u && !rd__walk_keep_on() &&
                  strcmp(rd__walk_keep_tag(), "off: the start's check") == 0,
              "s: the sabotage arm: %llu differ, on %d, tag '%s' (1, off: the start's check)",
              (unsigned long long)(s1.differ - s0.differ), rd__walk_keep_on() ? 1 : 0,
              rd__walk_keep_tag());
        CHECK(filledSame(&a, &want) && filledSame(&b, &want),
              "s: the sabotage arm's pictures not fillDrawCB's");
        g_rd.replayCounter++;
        Filled c;
        rd_walk_keep_totals(&s0);
        fillOf(&p, true, &c);
        fillOf(&p, true, &c);
        rd_walk_keep_totals(&s1);
        CHECK(s1.kept == s0.kept && s1.reach == s0.reach && filledSame(&c, &want),
              "s: refused, %llu kept (0 wanted)", (unsigned long long)(s1.kept - s0.kept));
        /* forgotten without the sabotage: on again, kept once the start's
           check has filled its DrawCBs again */
        rd__walk_keep_set_sabotage(0);
        pastStart(&p);
        g_rd.replayCounter++;
        rd_walk_keep_totals(&s0);
        fillOf(&p, true, &c);
        rd_walk_keep_totals(&s1);
        /* (a debug build may fill it again: its cross-check) */
        CHECK(rd__walk_keep_on() && strcmp(rd__walk_keep_tag(), "on") == 0 &&
                  (s1.kept - s0.kept) + (s1.checked - s0.checked) == 1u && s1.differ == s0.differ &&
                  filledSame(&c, &want),
              "s: forgotten: on %d, tag '%s', %llu kept (1 wanted)", rd__walk_keep_on() ? 1 : 0,
              rd__walk_keep_tag(), (unsigned long long)(s1.kept - s0.kept));
        printf("s: the sabotage arm refused by the start's check, on again once forgotten\n");
    }

    /* t: the modes' totals and the bench's force */
    {
        Pass p;
        basePass(&p);
        Filled f;
        rd__walk_keep_set_mode(RD_WALKKEEP_OFF);
        rd_walk_keep_totals(&t0);
        fillOf(&p, true, &f);
        fillOf(&p, true, &f);
        rd_walk_keep_totals(&t1);
        CHECK(t1.asked - t0.asked == 2u && t1.kept == t0.kept && t1.reach == t0.reach &&
                  strcmp(rd__walk_keep_tag(), "off") == 0,
              "t: off: %llu asked, %llu kept, tag '%s'", (unsigned long long)(t1.asked - t0.asked),
              (unsigned long long)(t1.kept - t0.kept), rd__walk_keep_tag());
        rd__walk_keep_set_mode(RD_WALKKEEP_ON);
        rd__walk_keep_bench_force(0);
        CHECK(!rd__walk_keep_on() && strcmp(rd__walk_keep_tag(), "off: the bench") == 0,
              "t: the bench's force off: tag '%s'", rd__walk_keep_tag());
        rd_walk_keep_totals(&t0);
        fillOf(&p, true, &f);
        fillOf(&p, true, &f);
        rd_walk_keep_totals(&t1);
        CHECK(t1.kept == t0.kept, "t: the bench's force off: %llu kept",
              (unsigned long long)(t1.kept - t0.kept));
        rd__walk_keep_bench_force(-1);
        CHECK(rd__walk_keep_on(), "t: the bench's force back: off");
        CHECK(t1.replays > 0u, "t: no replay counted");
    }
    if (s_fail) {
        printf("rd_walk_keep_test: %d failures\n", s_fail);
        return 1;
    }
    printf("rd_walk_keep_test: every case holds\n");
    return 0;
}

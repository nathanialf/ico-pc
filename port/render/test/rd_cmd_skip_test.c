/* rd_cmd_skip_test.c: a VU draw's plan kept by its every input word
 * (port/render/rd_cmd_skip.h), on the CPU (no device: the planners' own
 * no-device answers):
 *   m  the memo against the planner: 40,000 calls drawn from a pool of 100
 *      random calls (the state, the program and vertex shader, the clip
 *      plane, the As range, the targets' formats and scales, a texture's
 *      record, the renderer's and the replay's words), each through
 *      rd__cmdskip_plan and through rd__cmdskip_plan_compute: the same pass
 *      count, every field of every pass the same, the planner's counts
 *      (alphaOnePass, alphaOpaque) added the same; most calls kept (the
 *      pool repeats: a third at least), none differing under the check
 *      mode;
 *   u  the words the key leaves out do not move a plan: the UV offset, the
 *      targets' ids, the GS size, the offset, the scissor, IIP, AA1, TEX1's
 *      mipmap fields and FBMSK changed at random under 3,000 calls: the
 *      plan the same;
 *   k  each key word a plan reads: a hand pair of calls that differ in that
 *      word's inputs alone and plan differently (the planner's own
 *      answers), and with that word left out of the key
 *      (rd__cmdskip_set_drop, the tests' mutation) the check mode finds
 *      the kept plan of the first differing for the second (the pair's keys
 *      differ in that word alone); the same pair with the word kept: nothing
 *      differing;
 *   t  the totals: plans asked and kept counted, the modes' (off: every
 *      call planned, none kept).
 * Exit 0 when every case holds. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_cmd_skip.h"
#include "rd_internal.h"
#include "rd_replay.h"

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

static uint32_t s_rng = 0x2545F491u;

static uint32_t rnd(uint32_t n)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return n ? s_rng % n : s_rng;
}

/* one call: everything a plan may read, and what it may not */
typedef struct Call {
    RdStateBlock st;
    uint8_t prog, vs, plane;
    RdAlphaRange as;
    RhiFormat colorFmt, depthFmt;
    float sx, sy;
    /* texture 1's record */
    uint8_t texKind, texFormat, texSrc, texRepl, texGsLevels, texGsReduced;
    /* the renderer's */
    uint8_t alphaPlan, planesFrac, uber, uberPremul, uberDate, noDual, passMerge, dynBlend;
    uint8_t alphaMerge, dstMode, passSamples;
    RdPreset preset;
    /* the replay's, and the pass's colour target (target 1) */
    int passOpen, passReadable, passStorage, dateStNow, tileNow;
    uint32_t passColor;
    RhiFormat passFmt;
    uint8_t passUsage;
} Call;

static RdTargetRec s_tc;

static void randomCall(Call *c)
{
    memset(c, 0, sizeof(*c));
    RdDrawState *d = &c->st.ds;
    d->test.ate = (uint8_t)rnd(2);
    d->test.atst = (uint8_t)rnd(8);
    d->test.aref = (uint8_t)rnd(256);
    d->test.afail = (uint8_t)rnd(4);
    d->test.date = (uint8_t)(rnd(4) == 0 ? 1u + rnd(2) : 0u);
    d->test.zte = (uint8_t)rnd(2);
    d->test.ztst = (uint8_t)rnd(4);
    d->blend = (uint8_t)rnd(RD_BLEND_COUNT);
    d->blendFix = (uint8_t)rnd(256);
    d->abe = (uint8_t)rnd(2);
    d->pabe = (uint8_t)(rnd(4) == 0);
    d->fba = (uint8_t)(rnd(4) == 0);
    d->zwrite = (uint8_t)rnd(2);
    d->colclamp = (uint8_t)(rnd(8) != 0);
    d->texa = (uint8_t)rnd(3);
    d->texFn = (uint8_t)rnd(4);
    d->tcc = (uint8_t)rnd(2);
    d->magFilter = (uint8_t)rnd(2);
    d->minFilter = (uint8_t)rnd(2);
    d->wrap.s = (uint8_t)rnd(2);
    d->wrap.t = (uint8_t)rnd(2);
    d->colorMask = (uint8_t)(rnd(4) ? 15u : rnd(16));
    d->texEnabled = (uint8_t)rnd(2);
    c->st.tex = d->texEnabled ? 1u : 0u;
    c->prog = (uint8_t)rnd(5);
    c->vs = (uint8_t)(rnd(2) ? RD_VS_VU_MAIN : RD_VS_VU_PRELIT + rnd(4));
    c->plane = (uint8_t)(rnd(4) == 0);
    const uint8_t lo = (uint8_t)rnd(256), hi = (uint8_t)rnd(256);
    c->as.lo = lo < hi ? lo : hi;
    c->as.hi = lo < hi ? hi : lo;
    if (rnd(3) == 0) {
        c->as.lo = c->as.hi = 0x80;
    }
    c->colorFmt = rnd(6) == 0 ? RHI_FMT_RGBA8_UINT : RHI_FMT_RGBA8_UNORM;
    c->depthFmt = rnd(3) == 0 ? RHI_FMT_UNKNOWN : RHI_FMT_D32F_S8;
    c->sx = rnd(3) == 0 ? 1.5f : 1.0f;
    c->sy = rnd(4) == 0 ? 2.25f : c->sx;
    c->texKind = RD_TEXKIND_IMAGE;
    c->texFormat = RD_TEXEL_RGBA8;
    c->texSrc = (uint8_t)rnd(3);
    c->texRepl = (uint8_t)(rnd(5) == 0);
    c->texGsLevels = (uint8_t)rnd(4);
    c->alphaPlan = (uint8_t)(rnd(4) != 0);
    c->planesFrac = (uint8_t)rnd(2);
    c->uber = (uint8_t)rnd(2);
    c->uberPremul = (uint8_t)rnd(2);
    c->uberDate = (uint8_t)rnd(2);
    c->noDual = (uint8_t)rnd(2);
    c->passMerge = (uint8_t)rnd(2);
    c->dynBlend = (uint8_t)rnd(2);
    c->alphaMerge = (uint8_t)(rnd(4) != 0);
    c->dstMode = (uint8_t)rnd(3);
    c->passSamples = (uint8_t)(rnd(4) == 0 ? 4u : rnd(2));
    c->preset = rnd(2) ? RD_PRESET_ENHANCED : RD_PRESET_ORIGINAL;
    c->passOpen = (int)rnd(4) != 0;
    c->passReadable = (int)rnd(2);
    c->passStorage = (int)rnd(2);
    c->dateStNow = (int)(rnd(4) == 0);
    c->tileNow = (int)rnd(2);
    c->passColor = rnd(5) ? 1u : 0u;
    c->passFmt = rnd(5) == 0 ? RHI_FMT_RGBA8_UINT : RHI_FMT_RGBA8_UNORM;
    c->passUsage = (uint8_t)rnd(4);
}

/* the words of the call set where the planner reads them */
static void setUp(const Call *c, Replay *r, DrawSetup *ds)
{
    g_rd.profile.alphaPlan = c->alphaPlan != 0;
    g_rd.profile.vuPlanesFrac = c->planesFrac != 0;
    g_rd.settings.preset = c->preset;
    g_rd.dstMode = c->dstMode;
    g_rd.uber = c->uber != 0;
    g_rd.uberPremul = c->uberPremul != 0;
    g_rd.uberDate = c->uberDate != 0;
    g_rd.hasDevice = false;
    g_rd.noDual = c->noDual != 0;
    g_rd.passMerge = c->passMerge != 0;
    g_rd.passSamples = c->passSamples;
    g_rd.dynBlend = c->dynBlend != 0;
    rd__set_alpha_merge(c->alphaMerge != 0);
    RdTexRec *t = &g_rd.textures[0];
    t->live = 1;
    t->gen = 0;
    t->kind = c->texKind;
    t->format = c->texFormat;
    t->src = c->texSrc;
    t->replacement = c->texRepl;
    t->gsLevels = c->texGsLevels;
    t->gsReduced = c->texGsReduced;
    RdTargetRec *pc = &g_rd.targets[0];
    pc->live = 1;
    pc->gen = 0;
    pc->format = c->passFmt;
    pc->dstUsage = c->passUsage;
    memset(r, 0, sizeof(*r));
    r->st = c->st;
    r->passOpen = c->passOpen;
    r->passReadable = c->passReadable;
    r->passStorage = c->passStorage;
    r->dateStNow = c->dateStNow;
    r->tileNow = c->tileNow;
    r->passColor = c->passColor;
    memset(&s_tc, 0, sizeof(s_tc));
    s_tc.format = c->colorFmt;
    s_tc.sx = c->sx;
    s_tc.sy = c->sy;
    memset(ds, 0, sizeof(*ds));
    ds->tc = &s_tc;
    ds->depthFmt = c->depthFmt;
}

static bool passSame(const RdDrawPass *a, const RdDrawPass *b)
{
    return memcmp(&a->key, &b->key, sizeof(a->key)) == 0 && a->flags == b->flags &&
           a->modeZ == b->modeZ && a->aref == b->aref && a->fix == b->fix && a->fixGs == b->fixGs &&
           a->dstWant == b->dstWant && a->csOnly == b->csOnly;
}

typedef struct Plan {
    int np;
    RdDrawPass dp[8];
    uint32_t onePass, opaque; /* the planner's counts it added */
} Plan;

static void planOf(const Call *c, bool memo, Plan *p)
{
    Replay r;
    DrawSetup ds;
    setUp(c, &r, &ds);
    const uint32_t o0 = g_rdPerf.alphaOnePass, q0 = g_rdPerf.alphaOpaque;
    memset(p->dp, 0, sizeof(p->dp));
    p->np = memo ? rd__cmdskip_plan(&r, &c->st, &ds, c->prog, c->vs, c->plane != 0, c->as, p->dp)
                 : rd__cmdskip_plan_compute(&r, &c->st, &ds, c->prog, c->vs, c->plane != 0, c->as,
                                            p->dp);
    p->onePass = g_rdPerf.alphaOnePass - o0;
    p->opaque = g_rdPerf.alphaOpaque - q0;
}

static bool planSame(const Plan *a, const Plan *b)
{
    bool same = a->np == b->np && a->onePass == b->onePass && a->opaque == b->opaque;
    for (int i = 0; same && i < a->np; i++) {
        same = passSame(&a->dp[i], &b->dp[i]);
    }
    return same;
}

/* the hand pairs of k: a base call and one change of the inputs of one key
   word (the planner's reads of rd_cmd_skip.h's list) */
typedef void (*Change)(Call *c);

static void baseCall(Call *c)
{
    memset(c, 0, sizeof(*c));
    RdDrawState *d = &c->st.ds;
    d->test.ate = 0;
    d->test.atst = RD_ATST_ALWAYS;
    d->test.zte = 1;
    d->test.ztst = RD_ZTST_GEQUAL;
    d->blend = RD_BLEND_LERP_AS;
    d->blendFix = 0x80;
    d->abe = 1;
    d->zwrite = RD_ZWRITE_ON;
    d->colclamp = 1;
    d->texa = RD_TEXA_80_80;
    d->magFilter = d->minFilter = RD_FILTER_LINEAR;
    d->colorMask = 15;
    d->texEnabled = 1;
    c->st.tex = 1;
    c->prog = RD_PROG_PRELIT;
    c->vs = RD_VS_VU_PRELIT;
    c->as.lo = 0;
    c->as.hi = 255;
    c->colorFmt = RHI_FMT_RGBA8_UNORM;
    c->depthFmt = RHI_FMT_D32F_S8;
    c->sx = c->sy = 1.0f;
    c->texKind = RD_TEXKIND_IMAGE;
    c->texFormat = RD_TEXEL_RGBA8;
    c->texSrc = RD_TEXSRC_RGBA32;
    c->alphaPlan = 1;
    c->alphaMerge = 1;
    c->dstMode = RD_BLEND_EXACT_OFF;
    c->preset = RD_PRESET_ORIGINAL;
    c->passOpen = 1;
    c->passColor = 1;
    c->passFmt = RHI_FMT_RGBA8_UNORM;
}

/* the fractional scale's planes (rd_pixel_plan.c rd__planes_dropped) */
static void planesBase(Call *c)
{
    c->planesFrac = 1;
    c->preset = RD_PRESET_ENHANCED;
    c->sx = c->sy = 1.5f;
}

/* the exact blend's storage read in an open storage-ready pass */
static void storageBase(Call *c)
{
    c->dstMode = RD_BLEND_EXACT_STORAGE;
    c->passUsage = RD_DST_USAGE_STORAGE;
}

static void chTest(Call *c) /* ds[0]: ATE on, GEQUAL 0x40, failing pixels keep nothing */
{
    c->st.ds.test.ate = 1;
    c->st.ds.test.atst = RD_ATST_GEQUAL;
    c->st.ds.test.aref = 0x40;
    c->st.ds.test.afail = RD_AFAIL_KEEP;
}

static void chZtst(Call *c) /* ds[1] */
{
    c->st.ds.test.ztst = RD_ZTST_ALWAYS;
}

static void chAbe(Call *c) /* ds[2] */
{
    c->st.ds.abe = 0;
}

static void chFba(Call *c) /* ds[3] */
{
    c->st.ds.fba = 1;
}

static void chFilter(Call *c) /* ds[4]: TEXA per texel with a linear filter only */
{
    c->st.ds.texa = 1;
    c->texSrc = RD_TEXSRC_RGBA16;
    c->st.ds.magFilter = c->st.ds.minFilter = RD_FILTER_NEAREST;
}

static void chFilterBase(Call *c)
{
    c->st.ds.texa = 1;
    c->texSrc = RD_TEXSRC_RGBA16;
}

static void chMask(Call *c) /* ds[5] */
{
    c->st.ds.colorMask = 7;
}

static void chVs(Call *c) /* draw */
{
    c->vs = RD_VS_VU_MAIN;
}

static void chAlpha(Call *c) /* alpha: the test decided for every pixel */
{
    chTest(c);
    c->as.lo = c->as.hi = 0x80;
}

static void chColorFmt(Call *c)
{
    c->colorFmt = RHI_FMT_RGBA8_UINT;
}

static void chDepthFmt(Call *c)
{
    c->depthFmt = RHI_FMT_UNKNOWN;
}

static void chSxBase(Call *c)
{
    planesBase(c);
}

static void chSxFrac(Call *c) /* sx alone fractional */
{
    planesBase(c);
    c->sy = 1.0f;
}

static void chSyBase(Call *c)
{
    planesBase(c);
    c->sx = 1.0f;
}

static void chSy(Call *c)
{
    planesBase(c);
    c->sx = 1.0f;
    c->sy = 1.0f;
}

static void chTexSrc(Call *c) /* texRec */
{
    chFilterBase(c);
    c->texSrc = RD_TEXSRC_RGBA32;
}

static void chGsLevels(Call *c) /* texRec2: a texture with GS levels keeps its planes */
{
    planesBase(c);
    c->texGsLevels = 3;
}

static void chReduced(Call *c) /* texRec2: the disc's reductions of the base do not */
{
    chGsLevels(c);
    c->texGsReduced = 1;
}

static void chNoDual(Call *c) /* flags */
{
    c->noDual = 1;
}

static void chDstMode(Call *c) /* modes */
{
    storageBase(c);
    c->dstMode = RD_BLEND_EXACT_OFF;
}

static void chPreset(Call *c)
{
    planesBase(c);
    c->preset = RD_PRESET_ORIGINAL;
}

static void chPassFmt(Call *c)
{
    storageBase(c);
    c->passFmt = RHI_FMT_RGBA8_UINT;
}

static void chPassUsage(Call *c)
{
    storageBase(c);
    c->passUsage = 0;
}

typedef struct Pair {
    const char *word;
    uint32_t index; /* the key word (RdPlanKey, in words) */
    Change base;    /* NULL: baseCall alone */
    Change change;
} Pair;

#define KW(f) ((uint32_t)(offsetof(RdPlanKey, f) / sizeof(uint32_t)))

static const Pair kPairs[] = {
    {"ds[0] (the alpha test)", 0, NULL, chTest},
    {"ds[1] (the Z test)", 1, NULL, chZtst},
    {"ds[2] (ABE)", 2, NULL, chAbe},
    {"ds[3] (FBA)", 3, NULL, chFba},
    {"ds[4] (the filters)", 4, chFilterBase, chFilter},
    {"ds[5] (the colour mask)", 5, NULL, chMask},
    {"draw (the vertex shader)", KW(draw), NULL, chVs},
    {"alpha (the As range)", KW(alpha), chTest, chAlpha},
    {"colorFmt", KW(colorFmt), NULL, chColorFmt},
    {"depthFmt", KW(depthFmt), NULL, chDepthFmt},
    {"sx", KW(sx), chSxFrac, chSy},
    {"sy", KW(sy), chSyBase, chSy},
    {"texRec (the source format)", KW(texRec), chFilterBase, chTexSrc},
    {"texRec2 (GS levels)", KW(texRec2), chSxBase, chGsLevels},
    {"texRec2 (the levels are reductions)", KW(texRec2), chGsLevels, chReduced},
    {"flags (no dual-source blending)", KW(flags), NULL, chNoDual},
    {"modes (the exact blend)", KW(modes), storageBase, chDstMode},
    {"preset", KW(preset), chSxBase, chPreset},
    {"passFmt", KW(passFmt), storageBase, chPassFmt},
    {"passUsage", KW(passUsage), storageBase, chPassUsage},
};

int main(void)
{
    g_rd.textures = calloc(RD_MAX_TEXTURES, sizeof(RdTexRec));
    if (!g_rd.textures) {
        printf("FAIL: no memory\n");
        return 1;
    }
    /* m: the memo against the planner over a pool that repeats */
    {
        enum { POOL = 100, CALLS = 40000 };

        static Call pool[POOL];
        for (int i = 0; i < POOL; i++) {
            randomCall(&pool[i]);
        }
        rd__cmdskip_set_mode(RD_CMDSKIP_ON);
        rd__cmdskip_set_drop(-1);
        rd__cmdskip_forget();
        RdCmdSkipTotals t0, t1;
        rd_cmd_skip_totals(&t0);
        g_rd.replayCounter = 1;
        uint32_t bad = 0;
        for (int n = 0; n < CALLS; n++) {
            const Call *c = &pool[rnd(POOL)];
            if (n % 500 == 0) {
                g_rd.replayCounter++; /* a replay a 500 calls: the counts handed over */
            }
            Plan a, b;
            planOf(c, true, &a);
            planOf(c, false, &b);
            if (!planSame(&a, &b)) {
                if (bad++ < 4) {
                    printf("m: call %d: the memo's plan (%d passes) is not the planner's (%d)\n", n,
                           a.np, b.np);
                }
            }
        }
        g_rd.replayCounter++;
        Plan p;
        planOf(&pool[0], true, &p); /* hands the last replay's counts over */
        rd_cmd_skip_totals(&t1);
        const uint64_t asked = t1.asked - t0.asked, kept = t1.kept - t0.kept;
        CHECK(bad == 0u, "m: %u of %d calls planned otherwise by the memo", bad, CALLS);
        CHECK(asked >= (uint64_t)CALLS && kept * 3u >= asked,
              "m: %llu asked, %llu kept (a third at least wanted: the pool repeats)",
              (unsigned long long)asked, (unsigned long long)kept);
        printf("m: %d calls of a pool of %d: %llu plans asked, %llu kept, the same plans\n", CALLS,
               POOL, (unsigned long long)asked, (unsigned long long)kept);
        /* the check mode over the same pool: nothing differs */
        rd__cmdskip_set_mode(RD_CMDSKIP_CHECK);
        rd_cmd_skip_totals(&t0);
        for (int n = 0; n < 5000; n++) {
            planOf(&pool[rnd(POOL)], true, &p);
        }
        g_rd.replayCounter++;
        planOf(&pool[0], true, &p);
        rd_cmd_skip_totals(&t1);
        CHECK(t1.checked > t0.checked && t1.differ == t0.differ,
              "m: check: %llu checked, %llu differing (0 wanted)",
              (unsigned long long)(t1.checked - t0.checked),
              (unsigned long long)(t1.differ - t0.differ));
        /* off: every call planned, none kept */
        rd__cmdskip_set_mode(RD_CMDSKIP_OFF);
        rd_cmd_skip_totals(&t0);
        for (int n = 0; n < 1000; n++) {
            planOf(&pool[rnd(POOL)], true, &p);
        }
        g_rd.replayCounter++;
        planOf(&pool[0], true, &p);
        rd_cmd_skip_totals(&t1);
        CHECK(t1.kept == t0.kept && t1.asked - t0.asked >= 1000u,
              "t: off: %llu kept (0 wanted) of %llu asked", (unsigned long long)(t1.kept - t0.kept),
              (unsigned long long)(t1.asked - t0.asked));
        rd__cmdskip_set_mode(RD_CMDSKIP_ON);
    }
    /* u: the words left out of the key move no plan */
    {
        uint32_t bad = 0;
        for (int n = 0; n < 3000; n++) {
            Call c;
            randomCall(&c);
            Plan a, b;
            planOf(&c, false, &a);
            Call o = c;
            o.st.uvOffset[0] = (float)rnd(100) / 7.0f;
            o.st.uvOffset[1] = -(float)rnd(100) / 3.0f;
            o.st.color = rnd(1000);
            o.st.depth = rnd(1000);
            o.st.gsW = 1 + rnd(2048);
            o.st.gsH = 1 + rnd(2048);
            o.st.useOffset = rnd(4);
            for (int i = 0; i < 4; i++) {
                o.st.scissor[i] = (int32_t)rnd(4096);
            }
            o.st.gouraud = rnd(2);
            o.st.aa1 = rnd(2);
            o.st.tex1Lod = rnd(0);
            o.st.ds.fbmsk = rnd(0);
            if (!c.st.ds.texEnabled) {
                o.st.tex = rnd(4); /* not read without TME */
            }
            planOf(&o, false, &b);
            bad += !planSame(&a, &b);
        }
        CHECK(bad == 0u, "u: %u of 3000 plans moved by a word the key leaves out", bad);
    }
    /* k: each key word read: its pair plans differently, and with the word
       left out of the key the check mode finds it */
    for (size_t i = 0; i < sizeof(kPairs) / sizeof(kPairs[0]); i++) {
        const Pair *pr = &kPairs[i];
        Call a, b;
        baseCall(&a);
        if (pr->base) {
            pr->base(&a);
        }
        baseCall(&b);
        pr->change(&b);
        Plan pa, pb;
        planOf(&a, false, &pa);
        planOf(&b, false, &pb);
        CHECK(!planSame(&pa, &pb), "k: %s: the pair plans the same (no read shown)", pr->word);
        RdPlanKey ka, kb;
        Replay r;
        DrawSetup ds;
        setUp(&a, &r, &ds);
        const bool okA = rd__cmdskip_key(&r, &a.st, &ds, a.prog, a.vs, a.plane != 0, a.as, &ka);
        setUp(&b, &r, &ds);
        const bool okB = rd__cmdskip_key(&r, &b.st, &ds, b.prog, b.vs, b.plane != 0, b.as, &kb);
        uint32_t differ = 0;
        for (uint32_t w = 0; w < RD_CMDSKIP_KEY_WORDS; w++) {
            differ +=
                ((const uint32_t *)(const void *)&ka)[w] != ((const uint32_t *)(const void *)&kb)[w]
                    ? 1u
                    : 0u;
        }
        CHECK(okA && okB && differ >= 1u &&
                  ((const uint32_t *)(const void *)&ka)[pr->index] !=
                      ((const uint32_t *)(const void *)&kb)[pr->index],
              "k: %s: the pair's keys do not differ in word %u", pr->word, pr->index);
        /* the mutation: word index left out (and every other word that
           differs, so the pair meets in one slot) */
        RdCmdSkipTotals t0, t1;
        rd__cmdskip_set_mode(RD_CMDSKIP_CHECK);
        rd__cmdskip_set_drop((int)pr->index);
        rd__cmdskip_forget();
        rd_cmd_skip_totals(&t0);
        Plan q;
        planOf(&a, true, &q);
        planOf(&b, true, &q);
        g_rd.replayCounter++;
        planOf(&a, true, &q);
        rd_cmd_skip_totals(&t1);
        const bool caught = t1.differ > t0.differ;
        CHECK(differ == 1u, "k: %s: the pair's keys differ in %u words (the one alone wanted)",
              pr->word, differ);
        CHECK(caught, "k: %s: left out of the key, the check mode found no difference", pr->word);
        /* kept: the pair apart, nothing differing */
        rd__cmdskip_set_drop(-1);
        rd__cmdskip_forget();
        rd_cmd_skip_totals(&t0);
        planOf(&a, true, &q);
        planOf(&b, true, &q);
        planOf(&a, true, &q);
        planOf(&b, true, &q);
        g_rd.replayCounter++;
        planOf(&a, true, &q);
        rd_cmd_skip_totals(&t1);
        CHECK(t1.differ == t0.differ, "k: %s: with the word kept, %llu of %llu checked differing",
              pr->word, (unsigned long long)(t1.differ - t0.differ),
              (unsigned long long)(t1.checked - t0.checked));
        printf("k: %s (word %u): read by the plan; left out of the key, %s\n", pr->word, pr->index,
               caught ? "caught by the check" : "not caught");
        rd__cmdskip_set_mode(RD_CMDSKIP_ON);
    }
    if (s_fail) {
        printf("rd_cmd_skip_test: %d failures\n", s_fail);
        return 1;
    }
    printf("rd_cmd_skip_test: every case holds\n");
    return 0;
}

/*
 * port/platform/bench_plan.c
 *
 * The rc-only bench's pure parts (bench_plan.h).
 */
#include "bench_plan.h"
#include "bench_rows.h" /* the families' words */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------ the picks */

void ico_bench_pick_init(IcoBenchPick *p)
{
    memset(p, 0, sizeof(*p));
    p->runPlan = ICO_BENCH_PLAN_NONE;
    p->armed = -1;
    p->stageKind = -1;
    p->fxNeed = ICO_BENCH_FX_ALL;
}

int ico_bench_kind_is_scene(int kind)
{
    return (kind >= ICO_BENCH_BOAT && kind <= ICO_BENCH_ROOM3) || kind == ICO_BENCH_DEJA;
}

int ico_bench_stage_kind(int stage, int boat, int hall43, int hall45, int room3, int deja)
{
    if (stage < 0) {
        return -1;
    }
    return stage == boat     ? ICO_BENCH_BOAT
           : stage == hall43 ? ICO_BENCH_HALL43
           : stage == hall45 ? ICO_BENCH_HALL45
           : stage == room3  ? ICO_BENCH_ROOM3
           : stage == deja   ? ICO_BENCH_DEJA
                             : -1;
}

int ico_bench_pick_stage(IcoBenchPick *p, int kind, uint64_t tris, uint32_t frame)
{
    if (kind != p->stageKind) {
        p->stageKind = kind;
        p->stagePics = 0;
        p->stageMost = 0;
        if (ico_bench_kind_is_scene(p->armed) && p->armed != kind) {
            p->armed = -1; /* its stage is over */
        }
    }
    if (!ico_bench_kind_is_scene(kind)) {
        return -1;
    }
    p->stagePics++;
    const int most = tris >= p->stageMost;
    if (most) {
        p->stageMost = tris;
    }
    if ((p->used & (1u << kind)) != 0 || (p->armed >= 0 && p->armed != kind)) {
        return -1;
    }
    if (p->armed == kind) {
        /* armed and its frame not yet kept (the renderer no longer held it):
           a later picture takes the arm, the boat's only at nine tenths of
           the stage's most triangles or more */
        if (kind == ICO_BENCH_BOAT && tris * 10u < p->stageMost * 9u) {
            return -1;
        }
        p->armedFrame = frame;
        return kind;
    }
    switch (kind) {
    case ICO_BENCH_BOAT:
        if (p->stagePics <= ICO_BENCH_BOAT_SETTLE || !most) {
            return -1;
        }
        break;
    case ICO_BENCH_HALL43:
    case ICO_BENCH_HALL45:
    case ICO_BENCH_DEJA:
        if (p->stagePics <= ICO_BENCH_HALL_SETTLE) {
            return -1;
        }
        break;
    default:
        if (p->stagePics <= ICO_BENCH_ROOM_SETTLE) {
            return -1;
        }
        break;
    }
    p->armed = kind;
    p->armedFrame = frame;
    return kind;
}

int ico_bench_pick_effects(IcoBenchPick *p, int inOpening, unsigned fx, uint32_t frame)
{
    if (inOpening) {
        return -1; /* the opening's pictures have their own kinds */
    }
    p->playPics++;
    const unsigned need =
        p->fxNeed & ICO_BENCH_FX_ALL ? p->fxNeed & ICO_BENCH_FX_ALL : ICO_BENCH_FX_ALL;
    if ((fx & need) != need || (p->used & (1u << ICO_BENCH_EFFECTS)) != 0 ||
        p->playPics <= ICO_BENCH_EFFECTS_SETTLE ||
        (p->armed >= 0 && p->armed != ICO_BENCH_EFFECTS)) {
        return -1;
    }
    p->armed = ICO_BENCH_EFFECTS;
    p->armedFrame = frame;
    p->fxKept = fx & ICO_BENCH_FX_ALL;
    return ICO_BENCH_EFFECTS;
}

int ico_bench_pick_play(IcoBenchPick *p, int inPlay, int room3, unsigned fx, uint32_t frame)
{
    if (!inPlay || !room3) {
        p->play3Pics = 0;
        if (p->armed == ICO_BENCH_PLAY3) {
            p->armed = -1; /* out of play: the next run of play arms it again */
        }
        return -1;
    }
    p->play3Pics++;
    const unsigned need = p->fxNeed & ICO_BENCH_FX_MBLUR;
    if ((fx & need) != need || (p->used & (1u << ICO_BENCH_PLAY3)) != 0 ||
        p->play3Pics <= ICO_BENCH_PLAY_SETTLE || (p->armed >= 0 && p->armed != ICO_BENCH_PLAY3)) {
        return -1;
    }
    p->armed = ICO_BENCH_PLAY3;
    p->armedFrame = frame;
    return ICO_BENCH_PLAY3;
}

unsigned ico_bench_fx_need(int motionBlurOn, int softeningOn)
{
    return ICO_BENCH_FX_AURA | (motionBlurOn ? ICO_BENCH_FX_MBLUR : 0u) |
           (softeningOn ? ICO_BENCH_FX_SOFTEN : 0u);
}

int ico_bench_pick_follow(IcoBenchPick *p, uint32_t newest, int newestHeld)
{
    if (p->armed < 0 || p->armed == ICO_BENCH_PAUSE || !newestHeld || newest <= p->armedFrame) {
        return 0;
    }
    p->armedFrame = newest;
    p->followed++;
    return 1;
}

void ico_bench_run_order(const int *kinds, int n, int *order)
{
    int at = 0;
    for (int pass = 0; pass < 5; pass++) {
        for (int i = 0; i < n; i++) {
            const int rank =
                kinds[i] == ICO_BENCH_PLAY3                                                 ? 0
                : kinds[i] == ICO_BENCH_EFFECTS                                             ? 1
                : kinds[i] == ICO_BENCH_DEJA                                                ? 2
                : (kinds[i] == ICO_BENCH_LAMPS_PLAIN || kinds[i] == ICO_BENCH_LAMPS_VOLUME) ? 3
                                                                                            : 4;
            if (rank == pass) {
                order[at++] = i;
            }
        }
    }
}

const char *ico_bench_fx_words(unsigned fx, char *buf, size_t n)
{
    static const struct {
        unsigned bit;
        const char *name;
    } kFx[] = {{ICO_BENCH_FX_MBLUR, "the motion blur"},
               {ICO_BENCH_FX_SOFTEN, "the softening"},
               {ICO_BENCH_FX_AURA, "the aura"}};

    size_t at = 0;
    if (n == 0) {
        return buf;
    }
    buf[0] = '\0';
    for (size_t i = 0; i < sizeof(kFx) / sizeof(kFx[0]); i++) {
        if ((fx & kFx[i].bit) == 0) {
            continue;
        }
        const int m = snprintf(buf + at, n - at, "%s%s", at ? ", " : "", kFx[i].name);
        if (m < 0 || (size_t)m >= n - at) {
            break;
        }
        at += (size_t)m;
    }
    if (at == 0) {
        snprintf(buf, n, "none");
    }
    return buf;
}

static void endRun(IcoBenchPick *p)
{
    p->runPlan = ICO_BENCH_PLAN_NONE;
    p->run = 0;
}

/* the kind a picture of this plan and run meets, -1 none */
static int kindOf(const IcoBenchPick *p, int plan, int withVolume)
{
    if (plan == ICO_BENCH_PLAN_LAMPS && p->run > ICO_BENCH_LAMPS_RUN) {
        return withVolume ? ICO_BENCH_LAMPS_VOLUME : ICO_BENCH_LAMPS_PLAIN;
    }
    if (plan == ICO_BENCH_PLAN_DARK && p->run > ICO_BENCH_DARK_RUN) {
        return ICO_BENCH_DARK;
    }
    if (plan == ICO_BENCH_PLAN_WHOLE && p->run > ICO_BENCH_SUN_RUN) {
        return ICO_BENCH_SUN;
    }
    return -1;
}

int ico_bench_pick_picture(IcoBenchPick *p, int inOpening, int plan, int withVolume, uint32_t frame)
{
    if (!inOpening) {
        endRun(p);
        p->haveFrame = 0;
        if (p->armed >= 0 && p->armed < ICO_BENCH_PAUSE) {
            p->armed = -1; /* an arm of the opening (a scene's stays) */
        }
        return -1;
    }
    if (plan != ICO_BENCH_PLAN_DARK && plan != ICO_BENCH_PLAN_LAMPS &&
        plan != ICO_BENCH_PLAN_WHOLE) {
        if (!(p->haveFrame && frame == p->lastFrame)) {
            endRun(p); /* a new frame without a plan */
        }
        return -1;
    }
    if (plan == p->runPlan) {
        p->run++;
    } else {
        p->runPlan = plan;
        p->run = 1;
    }
    p->haveFrame = 1;
    p->lastFrame = frame;
    const int kind = kindOf(p, plan, withVolume);
    if (kind < 0 || (p->used & (1u << kind)) != 0) {
        return -1;
    }
    if (p->armed >= 0 && p->armed != kind) {
        return -1; /* one at a time: the pump keeps the armed one first */
    }
    p->armed = kind;
    p->armedFrame = frame;
    return kind;
}

void ico_bench_pick_done(IcoBenchPick *p, int ok)
{
    (void)ok;
    if (p->armed >= 0) {
        p->used |= 1u << p->armed;
    }
    p->armed = -1;
}

const char *ico_bench_kind_name(int kind)
{
    switch (kind) {
    case ICO_BENCH_LAMPS_VOLUME:
        return "a lamps picture with a shadow volume";
    case ICO_BENCH_LAMPS_PLAIN:
        return "a lamps picture without a shadow volume";
    case ICO_BENCH_DARK:
        return "a dark picture";
    case ICO_BENCH_SUN:
        return "a sun picture (the glow's whole chain)";
    case ICO_BENCH_PAUSE:
        return "the paused picture";
    case ICO_BENCH_BOAT:
        return "the boat (a heavy picture)";
    case ICO_BENCH_HALL43:
        return "the hall cutscene of stage 43 (the statue or a guard drawn)";
    case ICO_BENCH_HALL45:
        return "the hall cutscene of stage 45 (the statue or a guard drawn)";
    case ICO_BENCH_ROOM3:
        return "the first room (stage 3)";
    case ICO_BENCH_EFFECTS:
        return "a play picture with the effects (the motion blur, the softening and the aura, "
               "each where its switch is on)";
    case ICO_BENCH_PLAY3:
        return "the first room in play (stage 3, the player in control; the motion blur where "
               "its switch is on)";
    case ICO_BENCH_DEJA:
        return "the deja vu scene (stage 40, an aura object drawn)";
    case ICO_BENCH_TITLE:
        return "the title screen (its fog)";
    default:
        return "a picture";
    }
}

int ico_bench_input_verdict(uint64_t eventNs, uint64_t startNs, int repeat)
{
    if (repeat) {
        return ICO_BENCH_INPUT_REPEAT;
    }
    if (eventNs == 0 || eventNs < startNs) {
        return ICO_BENCH_INPUT_BEFORE;
    }
    if (eventNs - startNs < ICO_BENCH_SKIP_GUARD_NS) {
        return ICO_BENCH_INPUT_GUARD;
    }
    return ICO_BENCH_INPUT_SKIPS;
}

const char *ico_bench_input_words(int verdict)
{
    switch (verdict) {
    case ICO_BENCH_INPUT_SKIPS:
        return "a new press";
    case ICO_BENCH_INPUT_BEFORE:
        return "from before the bench";
    case ICO_BENCH_INPUT_GUARD:
        return "inside the bench's first 0.5 s";
    case ICO_BENCH_INPUT_REPEAT:
        return "a held key's repeat";
    default:
        return "?";
    }
}

const char *ico_bench_plan_name(uint32_t glowLight)
{
    static const char *const kNames[] = {"none", "dark", "lamps", "whole", "off"};
    return glowLight < sizeof(kNames) / sizeof(kNames[0]) ? kNames[glowLight] : "?";
}

/* ---------------------------------------------------------- the schedule */

int ico_bench_schedule(int variants, int rounds, int every, IcoBenchBlock *out, int max)
{
    if (variants < 1 || variants > ICO_BENCH_VARIANTS || rounds < 1 || rounds > ICO_BENCH_ROUNDS ||
        every < 1 || !out) {
        return 0;
    }
    const int m = variants - 1;
    int n = 0;
#define PUT(v_, r_)                                                                                \
    do {                                                                                           \
        if (n >= max) {                                                                            \
            return 0;                                                                              \
        }                                                                                          \
        out[n].variant = (uint8_t)(v_);                                                            \
        out[n].round = (uint8_t)(r_);                                                              \
        n++;                                                                                       \
    } while (0)
    for (int r = 0; r < rounds; r++) {
        const int o = m ? (r * m) / rounds : 0;
        PUT(0, r);
        for (int i = 0; i < m; i++) {
            PUT(1 + (o + i) % m, r);
            if ((i + 1) % every == 0 && i + 1 < m) {
                PUT(0, r);
            }
        }
        if (m) {
            PUT(0, r);
        }
    }
#undef PUT
    return n;
}

int ico_bench_schedule_pairs(int variants, int pairs, IcoBenchBlock *out, int max)
{
    if (variants < 1 || variants > ICO_BENCH_VARIANTS || pairs < 1 || pairs > ICO_BENCH_PAIRS_MAX ||
        !out) {
        return 0;
    }
    int n = 0;
    if (variants == 1) {
        if (max < 1) {
            return 0;
        }
        out[0].variant = 0;
        out[0].round = 0;
        out[0].pair = 0;
        return 1;
    }
    for (int v = 1; v < variants; v++) {
        for (int p = 0; p < pairs; p++) {
            if (n + 2 > max) {
                return 0;
            }
            const uint16_t serial = (uint16_t)((v - 1) * pairs + p + 1);
            const int first = (p & 1) ? v : 0;
            out[n].variant = (uint8_t)first;
            out[n].round = (uint8_t)p;
            out[n].pair = serial;
            n++;
            out[n].variant = (uint8_t)(first ? 0 : v);
            out[n].round = (uint8_t)p;
            out[n].pair = serial;
            n++;
        }
    }
    return n;
}

int ico_bench_k(double pictureMs, int blocks, int w, double budgetMs, int least, int most)
{
    if (!(pictureMs > 0.0) || blocks < 1) {
        return most;
    }
    const double k = floor(budgetMs / (pictureMs * (double)blocks)) - (double)w;
    if (k < (double)least) {
        return least;
    }
    return k > (double)most ? most : (int)k;
}

/* ----------------------------------------------------------- statistics */

static int bench_plan_cmp(const void *a, const void *b)
{
    const float x = *(const float *)a, y = *(const float *)b;
    return (x > y) - (x < y);
}

double ico_bench_quantile(const float *v, int n, double p)
{
    if (n <= 0 || !v) {
        return 0.0;
    }
    float tmp[ICO_BENCH_ROUNDS * ICO_BENCH_BLOCKS];
    float *s = n <= (int)(sizeof(tmp) / sizeof(tmp[0])) ? tmp : malloc((size_t)n * sizeof(float));
    if (!s) {
        return 0.0;
    }
    memcpy(s, v, (size_t)n * sizeof(float));
    qsort(s, (size_t)n, sizeof(float), bench_plan_cmp);
    const double h = (double)(n - 1) * p;
    const int lo = (int)floor(h);
    double q = s[lo];
    if (lo + 1 < n) {
        q += (h - (double)lo) * ((double)s[lo + 1] - (double)s[lo]);
    }
    if (s != tmp) {
        free(s);
    }
    return q;
}

IcoBenchStat ico_bench_stat(const float *v, int n)
{
    IcoBenchStat st;
    st.n = n;
    st.median = ico_bench_quantile(v, n, 0.5);
    st.q1 = ico_bench_quantile(v, n, 0.25);
    st.q3 = ico_bench_quantile(v, n, 0.75);
    return st;
}

/* a block's kept picture times; their count */
static int blockPics(const IcoBenchRun *run, int b, float *out)
{
    int n = 0;
    for (int j = 0; j < run->ns[b]; j++) {
        if (!run->s[b][j].excluded) {
            out[n++] = run->s[b][j].pictureMs;
        }
    }
    return n;
}

static double blockMedian(const IcoBenchRun *run, int b, int *n)
{
    float v[ICO_BENCH_K_MAX];
    *n = blockPics(run, b, v);
    return ico_bench_quantile(v, *n, 0.5);
}

/* the nearest baseline block of the round from b in direction dir with a
   kept sample, -1 none */
static int bracket(const IcoBenchRun *run, int b, int dir)
{
    for (int i = b + dir; i >= 0 && i < run->nBlocks; i += dir) {
        if (run->block[i].round != run->block[b].round) {
            break;
        }
        if (run->block[i].variant == 0) {
            int n = 0;
            (void)blockMedian(run, i, &n);
            if (n > 0) {
                return i;
            }
        }
    }
    return -1;
}

/* the baseline half of block b's alternation (its neighbour with the same
   serial and variant 0), -1 none */
static int partner(const IcoBenchRun *run, int b)
{
    for (int d = -1; d <= 1; d += 2) {
        const int i = b + d;
        if (i >= 0 && i < run->nBlocks && run->block[i].pair == run->block[b].pair &&
            run->block[i].variant == 0) {
            return i;
        }
    }
    return -1;
}

/* row v's paired differences against its alternations' baseline halves (the
   paired schedule), else its medians against the baseline's (base) */
static void pairsOf(const IcoBenchRun *run, int v, IcoBenchResult *r, const IcoBenchResult *base)
{
    static float d[ICO_BENCH_PAIRS_MAX * ICO_BENCH_K_MAX * 2], dp[sizeof(d) / sizeof(d[0])],
        dd[sizeof(d) / sizeof(d[0])], dl[sizeof(d) / sizeof(d[0])], ds[sizeof(d) / sizeof(d[0])],
        da[sizeof(d) / sizeof(d[0])];
    const int cap = (int)(sizeof(d) / sizeof(d[0]));
    int n = 0;
    r->pairRuns = 0;
    r->pairLo = r->pairHi = 0.0;
    for (int b = 0; b < run->nBlocks; b++) {
        if (run->block[b].variant != v || run->block[b].pair == 0) {
            continue;
        }
        const int a = partner(run, b);
        if (a < 0) {
            continue;
        }
        float one[ICO_BENCH_K_MAX];
        int m = 0;
        for (int j = 0; j < run->ns[b] && j < run->ns[a]; j++) {
            const IcoBenchSample *x = &run->s[b][j], *y = &run->s[a][j];
            if (x->excluded || y->excluded || n >= cap) {
                continue;
            }
            one[m++] = x->pictureMs - y->pictureMs;
            d[n] = x->pictureMs - y->pictureMs;
            dp[n] = (float)x->passes - (float)y->passes;
            dd[n] = (float)x->draws - (float)y->draws;
            dl[n] = x->loadMB - y->loadMB;
            ds[n] = x->storeMB - y->storeMB;
            da[n] = x->areaMpx - y->areaMpx;
            n++;
        }
        if (m == 0) {
            continue;
        }
        const double med = ico_bench_quantile(one, m, 0.5);
        if (r->pairRuns == 0 || med < r->pairLo) {
            r->pairLo = med;
        }
        if (r->pairRuns == 0 || med > r->pairHi) {
            r->pairHi = med;
        }
        r->pairRuns++;
    }
    r->pair = ico_bench_stat(d, n);
    if (n > 0) {
        r->dPasses = ico_bench_quantile(dp, n, 0.5);
        r->dDraws = ico_bench_quantile(dd, n, 0.5);
        r->dLoadMB = ico_bench_quantile(dl, n, 0.5);
        r->dStoreMB = ico_bench_quantile(ds, n, 0.5);
        r->dAreaMpx = ico_bench_quantile(da, n, 0.5);
    } else if (r->ran > 0 && base->ran > 0) {
        r->dPasses = r->passes - base->passes;
        r->dDraws = r->draws - base->draws;
        r->dLoadMB = r->loadMB - base->loadMB;
        r->dStoreMB = r->storeMB - base->storeMB;
        r->dAreaMpx = r->areaMpx - base->areaMpx;
    }
}

unsigned ico_bench_flags_of(const IcoBenchResult *r, int removes)
{
    unsigned f = 0;
    double lo = 0.0, hi = 0.0, mid = 0.0;
    int ranged = 0;
    if (r->pairRuns >= 2) {
        lo = r->pairLo;
        hi = r->pairHi;
        mid = r->pair.median;
        ranged = 1;
    } else if (r->deltaRounds >= 2) {
        lo = r->deltaLo;
        hi = r->deltaHi;
        mid = r->delta;
        ranged = 1;
    } else if (r->pair.n > 0) {
        mid = r->pair.median;
    } else {
        mid = r->delta;
    }
    const int inside = ranged && lo <= 0.0 && hi >= 0.0;
    if (inside) {
        f |= ICO_BENCH_FLAG_NOISE;
    }
    if (removes) {
        if (r->dPasses > 0.5) {
            f |= ICO_BENCH_FLAG_PASSES_UP;
        }
        if (r->dLoadMB > ICO_BENCH_FLAG_MB) {
            f |= ICO_BENCH_FLAG_LOAD_UP;
        }
        if (mid > 0.0 && ranged && !inside) {
            f |= ICO_BENCH_FLAG_SLOWER;
        }
    }
    return f;
}

const char *ico_bench_flag_words(unsigned flags, char *buf, size_t n)
{
    static const struct {
        unsigned bit;
        const char *word;
    } k[] = {{ICO_BENCH_FLAG_NOISE, "inside_noise"},
             {ICO_BENCH_FLAG_PASSES_UP, "passes_up"},
             {ICO_BENCH_FLAG_LOAD_UP, "loaded_up"},
             {ICO_BENCH_FLAG_SLOWER, "slower"},
             {ICO_BENCH_FLAG_REPLACED_NONE, "replaced_none"},
             {ICO_BENCH_FLAG_REPLACED_PART, "replaced_part"}};

    size_t at = 0;
    if (n == 0) {
        return buf;
    }
    buf[0] = '\0';
    for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); i++) {
        if ((flags & k[i].bit) != 0u && at < n) {
            const int w = snprintf(buf + at, n - at, "%s%s", at ? "+" : "", k[i].word);
            at = w > 0 ? at + (size_t)w : at;
        }
    }
    if (buf[0] == '\0') {
        snprintf(buf, n, "none");
    }
    return buf;
}

void ico_bench_results(const IcoBenchRun *run, IcoBenchResult *out, IcoBenchDrift *drift)
{
    static float pic[ICO_BENCH_BLOCKS * ICO_BENCH_K_MAX], gpu[ICO_BENCH_BLOCKS * ICO_BENCH_K_MAX],
        wait[ICO_BENCH_BLOCKS * ICO_BENCH_K_MAX], passes[ICO_BENCH_BLOCKS * ICO_BENCH_K_MAX],
        draws[ICO_BENCH_BLOCKS * ICO_BENCH_K_MAX], tris[ICO_BENCH_BLOCKS * ICO_BENCH_K_MAX],
        load[ICO_BENCH_BLOCKS * ICO_BENCH_K_MAX], store[ICO_BENCH_BLOCKS * ICO_BENCH_K_MAX],
        area[ICO_BENCH_BLOCKS * ICO_BENCH_K_MAX], cal[ICO_BENCH_BLOCKS * ICO_BENCH_K_MAX],
        mhz[ICO_BENCH_BLOCKS * ICO_BENCH_K_MAX], busy[ICO_BENCH_BLOCKS * ICO_BENCH_K_MAX];
    for (int v = 0; v < run->nVariants; v++) {
        IcoBenchResult *r = &out[v];
        memset(r, 0, sizeof(*r));
        int np = 0, ng = 0, nc = 0, nm = 0, nb = 0;
        double dsum = 0.0;
        for (int b = 0; b < run->nBlocks; b++) {
            if (run->block[b].variant != v) {
                continue;
            }
            for (int j = 0; j < run->ns[b]; j++) {
                const IcoBenchSample *s = &run->s[b][j];
                if (s->excluded) {
                    continue;
                }
                pic[np] = s->pictureMs;
                wait[np] = s->waitMs;
                passes[np] = (float)s->passes;
                draws[np] = (float)s->draws;
                tris[np] = (float)s->tris;
                load[np] = s->loadMB;
                store[np] = s->storeMB;
                area[np] = s->areaMpx;
                np++;
                r->replaced += s->replaced;
                r->replacedIn += s->replaced ? 1 : 0;
                if (s->gpuValid) {
                    gpu[ng++] = s->gpuMs;
                }
                if (s->calValid) {
                    cal[nc++] = s->calMs;
                }
                if (s->mhz > 0) {
                    mhz[nm++] = (float)s->mhz;
                }
                if (s->busyValid) {
                    busy[nb++] = (float)s->busy;
                }
                r->last = *s;
            }
            if (v == 0) {
                continue;
            }
            int n = 0;
            const double med = blockMedian(run, b, &n);
            if (n == 0) {
                continue;
            }
            const int before = bracket(run, b, -1), after = bracket(run, b, 1);
            if (before < 0 && after < 0) {
                continue;
            }
            int nb = 0, na = 0;
            const double mb = before >= 0 ? blockMedian(run, before, &nb) : 0.0;
            const double ma = after >= 0 ? blockMedian(run, after, &na) : 0.0;
            const double base = before >= 0 && after >= 0 ? (mb + ma) / 2.0 : before >= 0 ? mb : ma;
            const double d = med - base;
            if (r->deltaRounds == 0 || d < r->deltaLo) {
                r->deltaLo = d;
            }
            if (r->deltaRounds == 0 || d > r->deltaHi) {
                r->deltaHi = d;
            }
            dsum += d;
            r->deltaRounds++;
        }
        r->ran = np;
        r->pic = ico_bench_stat(pic, np);
        r->gpu = ico_bench_stat(gpu, ng);
        r->cal = ico_bench_stat(cal, nc);
        r->mhz = nm ? ico_bench_quantile(mhz, nm, 0.5) : -1.0;
        r->busy = nb ? ico_bench_quantile(busy, nb, 0.5) : -1.0;
        r->wait = ico_bench_stat(wait, np);
        r->passes = ico_bench_quantile(passes, np, 0.5);
        r->draws = ico_bench_quantile(draws, np, 0.5);
        r->tris = ico_bench_quantile(tris, np, 0.5);
        r->loadMB = ico_bench_quantile(load, np, 0.5);
        r->storeMB = ico_bench_quantile(store, np, 0.5);
        r->areaMpx = ico_bench_quantile(area, np, 0.5);
        r->delta = r->deltaRounds ? dsum / (double)r->deltaRounds : 0.0;
    }
    for (int v = 1; v < run->nVariants; v++) {
        pairsOf(run, v, &out[v], &out[0]);
        out[v].flags = ico_bench_flags_of(&out[v], run->info[v].removes);
        if (run->info[v].replaces && out[v].ran > 0) {
            /* a row that replaces draws: none replaced is not the row */
            out[v].flags |= out[v].replacedIn == 0           ? ICO_BENCH_FLAG_REPLACED_NONE
                            : out[v].replacedIn < out[v].ran ? ICO_BENCH_FLAG_REPLACED_PART
                                                             : 0u;
        }
    }
    if (drift) {
        memset(drift, 0, sizeof(*drift));
        for (int b = 0; b < run->nBlocks; b++) {
            if (run->block[b].variant != 0) {
                continue;
            }
            int n = 0;
            const double m = blockMedian(run, b, &n);
            if (n == 0) {
                continue;
            }
            if (drift->blocks == 0) {
                drift->first = drift->lo = drift->hi = m;
            }
            drift->lo = m < drift->lo ? m : drift->lo;
            drift->hi = m > drift->hi ? m : drift->hi;
            drift->last = m;
            drift->blocks++;
        }
    }
}

int ico_bench_variants_ran(const IcoBenchResult *res, int n)
{
    int k = 0;
    for (int v = 0; v < n; v++) {
        k += res[v].ran > 0;
    }
    return k;
}

/* ---------------------------------------------------------------- lines */

#define PUTS(...)                                                                                  \
    do {                                                                                           \
        const int k_ = at < size ? snprintf(out + at, size - at, __VA_ARGS__) : 0;                 \
        if (k_ > 0) {                                                                              \
            at = at + (size_t)k_ < size ? at + (size_t)k_ : (size > 0 ? size - 1 : 0);             \
        }                                                                                          \
    } while (0)

int ico_bench_head_line(char *out, size_t size, const IcoBenchRun *run, uint32_t commands,
                        uint32_t kb, const char *presentMode, int gpuStamps)
{
    size_t at = 0;
    if (size) {
        out[0] = '\0';
    }
    if (run->pairs > 0) {
        PUTS("bench: frame %d of %d: %s (frame %u, %u commands, %u KB): %d variants, %d "
             "alternation%s a row of the baseline's half and the row's (ABBA), each %d replays "
             "passed over after the switch and %d timed; present mode %s; GPU stamps %s",
             run->frame, run->frames, ico_bench_kind_name(run->kind), run->number, commands, kb,
             run->nVariants, run->pairs, run->pairs == 1 ? "" : "s", run->w, run->k,
             presentMode ? presentMode : "unknown",
             gpuStamps > 0    ? "yes"
             : gpuStamps == 0 ? "no"
                              : "not known (no replay was timed)");
        return (int)at;
    }
    PUTS("bench: frame %d of %d: %s (frame %u, %u commands, %u KB): %d variants, %d round%s of "
         "%d warm-up and %d timed replays each, a baseline after every %d; present mode %s; GPU "
         "stamps %s",
         run->frame, run->frames, ico_bench_kind_name(run->kind), run->number, commands, kb,
         run->nVariants, run->rounds, run->rounds == 1 ? "" : "s", run->w, run->k, run->every,
         presentMode ? presentMode : "unknown",
         gpuStamps > 0    ? "yes"
         : gpuStamps == 0 ? "no"
                          : "not known (no replay was timed)");
    return (int)at;
}

static void cutsText(char *out, size_t size, const IcoBenchSample *s)
{
    size_t at = 0;
    if (size) {
        out[0] = '\0';
    }
    PUTS("plan %s, no volume %u, composites skipped %u, volumes merged %u, crack fills %u, SCENE "
         "presented %u",
         ico_bench_plan_name(s->plan), s->noVolume, s->emptyComposites, s->merged, s->crackFills,
         s->presentScene);
}

/* the variant line's end: the counters against the baseline's, the paired
   times, the flags */
static void checkText(char *out, size_t size, size_t *atp, const IcoBenchRun *run, int v,
                      const IcoBenchResult *r)
{
    size_t at = *atp;
    char words[96];
    PUTS(" | against its baselines: passes %+.0f, draws %+.0f, loaded %+.1f MB, stored %+.1f MB, "
         "pass area %+.2f Mpx",
         r->dPasses, r->dDraws, r->dLoadMB, r->dStoreMB, r->dAreaMpx);
    if (r->pair.n > 0) {
        PUTS(" | paired %+.2f ms (IQR %+.2f to %+.2f, n %d; alternations %+.2f to %+.2f, %d)",
             r->pair.median, r->pair.q1, r->pair.q3, r->pair.n, r->pairLo, r->pairHi, r->pairRuns);
    }
    if (run->info[v].replaces) {
        PUTS(" | replaced %u draws by its own body in %d of %d timed replays", r->replaced,
             r->replacedIn, r->ran);
    }
    if (run->info[v].pin) {
        PUTS(" | pinned: its commands passed over at the replay, every plan the baseline's");
    }
    if (r->flags & ~ICO_BENCH_FLAG_NOISE) {
        PUTS(" | FLAGGED, not what its name says: %s",
             ico_bench_flag_words(r->flags & ~ICO_BENCH_FLAG_NOISE, words, sizeof(words)));
    }
    if (r->flags & ICO_BENCH_FLAG_NOISE) {
        PUTS(" | inside the noise");
    }
    *atp = at;
}

int ico_bench_variant_line(char *out, size_t size, const IcoBenchRun *run, int v,
                           const IcoBenchResult *r)
{
    size_t at = 0;
    char cuts[192];
    if (size) {
        out[0] = '\0';
    }
    cutsText(cuts, sizeof(cuts), &r->last);
    PUTS("bench: frame %d | %s | ", run->frame, run->info[v].name);
    if (r->ran == 0) {
        PUTS("no timed replay kept");
        return (int)at;
    }
    PUTS("%.0f passes, %.0f draws, %.0f triangles | picture %.2f ms (%.2f-%.2f, n %d) | ",
         r->passes, r->draws, r->tris, r->pic.median, r->pic.q1, r->pic.q3, r->pic.n);
    if (r->gpu.n > 0) {
        PUTS("GPU %.2f ms (%.2f-%.2f) | ", r->gpu.median, r->gpu.q1, r->gpu.q3);
    } else {
        PUTS("GPU no stamps | ");
    }
    PUTS("wait %.2f ms | ", r->wait.median);
    if (r->cal.n > 0) {
        /* the calibration pass (rd_gpuclock.h): the same work every replay */
        PUTS("calibration %.3f ms (%.3f-%.3f, n %d) | ", r->cal.median, r->cal.q1, r->cal.q3,
             r->cal.n);
    }
    if (r->mhz >= 0.0) {
        PUTS("GPU clock %.0f MHz | ", r->mhz);
    }
    if (r->busy >= 0.0) {
        PUTS("GPU busy %.0f %% | ", r->busy);
    }
    if (v == 0) {
        PUTS("the baseline");
    } else if (r->deltaRounds > 0) {
        PUTS("%+.2f ms against the baselines (rounds %+.2f to %+.2f)", r->delta, r->deltaLo,
             r->deltaHi);
    } else {
        PUTS("no baseline beside it");
    }
    PUTS(" | removed %u | cuts: %s", run->info[v].removed, cuts);
    if (v > 0) {
        checkText(out, size, &at, run, v, r);
    }
    return (int)at;
}

int ico_bench_drift_line(char *out, size_t size, const IcoBenchRun *run, const IcoBenchDrift *d)
{
    size_t at = 0;
    if (size) {
        out[0] = '\0';
    }
    if (d->blocks == 0) {
        PUTS("bench: frame %d: the baseline kept no timed replay", run->frame);
        return (int)at;
    }
    PUTS("bench: frame %d: the baseline over %d blocks: first %.2f ms, last %.2f ms, from %.2f to "
         "%.2f ms (drift %.2f ms)",
         run->frame, d->blocks, d->first, d->last, d->lo, d->hi, d->hi - d->lo);
    return (int)at;
}

int ico_bench_rank(const IcoBenchRun *run, const IcoBenchResult *res, int *order, int max)
{
    int n = 0;
    for (int v = 1; v < run->nVariants && n < max; v++) {
        if (!run->info[v].knock || res[v].deltaRounds == 0) {
            continue;
        }
        /* insertion by saving (-delta), most first; ties by the number */
        int at = n;
        while (at > 0 && -res[order[at - 1]].delta < -res[v].delta) {
            order[at] = order[at - 1];
            at--;
        }
        order[at] = v;
        n++;
    }
    return n;
}

int ico_bench_rank_line(char *out, size_t size, const IcoBenchRun *run, const IcoBenchResult *res,
                        const int *order, int n, int from, int count)
{
    size_t at = 0;
    if (size) {
        out[0] = '\0';
    }
    PUTS("bench: frame %d: what removing each part saves (the picture %.2f ms)%s:", run->frame,
         res[0].pic.median, from > 0 ? ", on" : "");
    for (int i = from; i < n && i < from + count; i++) {
        PUTS("%s %s %.2f ms", i > from ? "," : "", run->info[order[i]].name, -res[order[i]].delta);
    }
    return (int)at;
}

int ico_bench_sum_line(char *out, size_t size, const IcoBenchRun *run, const IcoBenchResult *res)
{
    size_t at = 0;
    double lists = 0.0, parts = 0.0;
    for (int v = 1; v < run->nVariants; v++) {
        if (res[v].deltaRounds == 0) {
            continue;
        }
        if (run->info[v].sum == 1) {
            lists -= res[v].delta;
        } else if (run->info[v].sum == 2) {
            parts -= res[v].delta;
        }
    }
    const double pic = res[0].pic.median;
    const double pl = pic > 0.0 ? 100.0 * lists / pic : 0.0,
                 pp = pic > 0.0 ? 100.0 * parts / pic : 0.0;
    if (size) {
        out[0] = '\0';
    }
    PUTS(
        "bench: frame %d: the lists' savings add up to %.2f ms of the picture's %.2f ms (%.0f %%), "
        "the parts' (the shadow window, the composites, the fog with the crack fill it arms, the "
        "glow's parts, the aura, the other effects, the reduction) to %.2f ms (%.0f %%); what "
        "neither holds is the present, the uploads, the passes' own loads and stores and what a "
        "part enables in a later pass",
        run->frame, lists, pic, pl, parts, pp);
    return (int)at;
}

int ico_bench_undo_line(char *out, size_t size, int frame, const char *name, const IcoBenchUndo *u)
{
    size_t at = 0;
    if (size) {
        out[0] = '\0';
    }
    if (u == NULL || u->kind == ICO_BENCH_UNDO_NONE) {
        return 0;
    }
    PUTS("bench: frame %d | %s | ", frame, name ? name : "?");
    if (u->kind == ICO_BENCH_UNDO_PIPES) {
        PUTS(
            "made again: %u pipelines (%s the driver's cache asked: %u made through it, %u without "
            "it; %u failed, %u keys past the bound) in %.1f ms on the drawing thread (the longest "
            "%.1f ms); binds %llu: %llu to a pipeline made again, %llu as they were (%llu not the "
            "cache's pipeline for their key",
            u->made, u->cacheAsked ? "through" : "without", u->viaCache, u->noCache, u->failed,
            u->overBound, u->ms, u->longestMs, (unsigned long long)u->binds,
            (unsigned long long)u->turned, (unsigned long long)(u->notCached + u->outside),
            (unsigned long long)u->notCached);
        if (u->lampsKeys > 0) {
            PUTS(", %llu outside the lamps' %u keys", (unsigned long long)u->outside, u->lampsKeys);
        }
        PUTS(")");
    } else if (u->kind == ICO_BENCH_UNDO_ARENA) {
        PUTS("placed by the old arena's rule: %u meshes (every retired span free at once first: %u "
             "spans, %llu KB), %s%u in another place than the fix had them (%u in another chunk); "
             "put back where they were after it %u, not %u; written again in its blocks %llu "
             "meshes, %llu in place",
             u->meshes, u->retiredFreed, (unsigned long long)(u->retiredBytes / 1024u),
             u->placedKnown ? "" : "not known yet: ", u->moved, u->chunkMoved, u->back, u->notBack,
             (unsigned long long)u->rewrites, (unsigned long long)u->inPlace);
    } else {
        PUTS("held once more: %llu KB written of %llu KB asked (the bytes the live check holds)",
             (unsigned long long)(u->heldWritten / 1024u),
             (unsigned long long)(u->heldAsked / 1024u));
    }
    return (int)at;
}

int ico_bench_csv_header(char *out, size_t size)
{
    return snprintf(out, size,
                    "frame,kind,number,variant,knock,removed,passes,draws,triangles,picture_ms,"
                    "picture_q1,picture_q3,picture_n,gpu_ms,gpu_q1,gpu_q3,gpu_n,wait_ms,delta_ms,"
                    "delta_lo_ms,delta_hi_ms,delta_rounds,drift_ms,plan,no_volume,"
                    "empty_composites,merged,crack_fills,present_scene,excluded,loaded_mb,"
                    "stored_mb,area_mpx,d_passes,d_draws,d_loaded_mb,d_stored_mb,d_area_mpx,"
                    "pair_ms,pair_q1_ms,pair_q3_ms,pair_n,pair_lo_ms,pair_hi_ms,pair_runs,"
                    "removes,pinned,families,flags,cal_ms,cal_q1_ms,cal_q3_ms,cal_n,gpu_mhz,"
                    "gpu_busy");
}

int ico_bench_csv_row(char *out, size_t size, const IcoBenchRun *run, int v,
                      const IcoBenchResult *r, const IcoBenchDrift *d)
{
    size_t at = 0;
    if (size) {
        out[0] = '\0';
    }
    PUTS("%d,%d,%u,\"%s\",%u,%u,%.0f,%.0f,%.0f,%.3f,%.3f,%.3f,%d,%.3f,%.3f,%.3f,%d,%.3f,%.3f,%.3f,"
         "%.3f,%d,%.3f,%s,%u,%u,%u,%u,%u,%u",
         run->frame, run->kind, run->number, run->info[v].name, run->info[v].knock,
         run->info[v].removed, r->passes, r->draws, r->tris, r->pic.median, r->pic.q1, r->pic.q3,
         r->pic.n, r->gpu.median, r->gpu.q1, r->gpu.q3, r->gpu.n, r->wait.median, r->delta,
         r->deltaLo, r->deltaHi, r->deltaRounds, d->blocks ? d->hi - d->lo : 0.0,
         ico_bench_plan_name(r->last.plan), r->last.noVolume, r->last.emptyComposites,
         r->last.merged, r->last.crackFills, r->last.presentScene, run->excluded);
    {
        /* the check counters' columns, after the old ones (tools read 0, 3, 9, 18) */
        char fam[64], words[96];
        PUTS(",%.2f,%.2f,%.3f,%.1f,%.1f,%.2f,%.2f,%.3f,%.3f,%.3f,%.3f,%d,%.3f,%.3f,%d,%u,%u,%s,%s",
             r->loadMB, r->storeMB, r->areaMpx, v ? r->dPasses : 0.0, v ? r->dDraws : 0.0,
             v ? r->dLoadMB : 0.0, v ? r->dStoreMB : 0.0, v ? r->dAreaMpx : 0.0, r->pair.median,
             r->pair.q1, r->pair.q3, r->pair.n, r->pairLo, r->pairHi, r->pairRuns,
             run->info[v].removes, run->info[v].pin,
             ico_bench_fam_words(run->info[v].fam, fam, sizeof(fam)),
             ico_bench_flag_words(v ? r->flags : 0u, words, sizeof(words)));
    }
    /* the calibration pass's columns (rd_gpuclock.h), the clock's and busy's
       medians (-1: not read) */
    PUTS(",%.3f,%.3f,%.3f,%d,%.0f,%.0f", r->cal.median, r->cal.q1, r->cal.q3, r->cal.n, r->mhz,
         r->busy);
    return (int)at;
}

/* ------------------------------------------------------------ the floor */

/* a row's difference against the baseline and its spread: the paired
   median and quartiles where the schedule is paired, else the rounds' delta
   and range; 0 where it has none */
static int floorDiff(const IcoBenchRun *run, const IcoBenchResult *r, double d[3])
{
    if (run->pairs > 0 && r->pair.n > 0) {
        d[0] = r->pair.median;
        d[1] = r->pair.q1;
        d[2] = r->pair.q3;
        return 1;
    }
    if (run->pairs <= 0 && r->deltaRounds > 0) {
        d[0] = r->delta;
        d[1] = r->deltaLo;
        d[2] = r->deltaHi;
        return 1;
    }
    return 0;
}

/* the variant at floor place p with a difference (d set), -1 none */
static int floorRow(const IcoBenchRun *run, const IcoBenchResult *res, int p, double d[3])
{
    for (int v = 1; v < run->nVariants; v++) {
        if (run->info[v].floor == p && floorDiff(run, &res[v], d)) {
            return v;
        }
    }
    return -1;
}

/* the account's places: the stack (0 the picture, 1 the passes, 2 list 0's
   work, 3 the loads and stores, 4 lists 1 and 2's work: against A), its tag
   and its words; the baseline is
   ICO_BENCH_FLOOR_KINDS here */
typedef struct FloorPlace {
    int place, stack;
    const char *tag, *words;
} FloorPlace;

#define FLOOR_BASE ICO_BENCH_FLOOR_KINDS

static const FloorPlace k_floor[] = {
    {ICO_BENCH_FLOOR_C, 0, "C",
     "the passes of lists 0 to 2 and DISPLAY's with nothing drawn in them, and the present"},
    {ICO_BENCH_FLOOR_B, 0, "B", "+ the reduction's draws into DISPLAY"},
    {ICO_BENCH_FLOOR_B0, 0, "B0", "+ the draws of lists 1 and 2"},
    {ICO_BENCH_FLOOR_A, 0, "A", "+ list 0's draws (A: lists 0 to 2, the reduction, the present)"},
    {ICO_BENCH_FLOOR_L3, 0, "A3", "+ list 3, the shadows"},
    {ICO_BENCH_FLOOR_L6, 0, "A6", "+ lists 4 to 6 with the fog"},
    {ICO_BENCH_FLOOR_CRACK, 0, "A6c", "+ the crack fill"},
    {ICO_BENCH_FLOOR_L7, 0, "A7", "+ list 7, the glow's first level and the motion blur"},
    {ICO_BENCH_FLOOR_L9, 0, "A9", "+ lists 8 and 9, the aura and the glow's other levels"},
    {ICO_BENCH_FLOOR_L10, 0, "A10", "+ list 10, the softening and its fold into the reduction"},
    {FLOOR_BASE, 0, "baseline", "+ lists 11 and 12 (the baseline)"},
    {ICO_BENCH_FLOOR_E, 1, "E",
     "every list's actions passed over: the uploads, the vertex "
     "pre-pass and the present"},
    {ICO_BENCH_FLOOR_D, 1, "D",
     "+ every pass of the lists begun, loaded, cleared and stored, "
     "nothing drawn in them"},
    {FLOOR_BASE, 1, "baseline", "+ every draw of the lists (the baseline)"},
    {ICO_BENCH_FLOOR_A_UNTEX, 2, "A-untextured",
     "A with list 0 untextured (no texture, alpha test or blending)"},
    {ICO_BENCH_FLOOR_A_DEPTH, 2, "A-depth", "A with list 0 depth-only (its colour writes masked)"},
    {ICO_BENCH_FLOOR_UNTEX, 2, "untextured",
     "list 0 untextured (no texture, alpha test or blending)"},
    {ICO_BENCH_FLOOR_DEPTH, 2, "depth", "list 0 depth-only (its colour writes masked)"},
    {ICO_BENCH_FLOOR_X_COLOR, 3, "X-colour",
     "one pass more loading and storing SCENE's colour, nothing drawn"},
    {ICO_BENCH_FLOOR_X_ALL, 3, "X-all",
     "one pass more loading and storing SCENE's colour, depth and stencil, nothing drawn"},
    {ICO_BENCH_FLOOR_AREA, 3, "area",
     "SCENE's passes over their draws' boxes (meshes and DATE draws too)"},
    {ICO_BENCH_FLOOR_X_COPY, 3, "X-copy",
     "SCENE's depth not copied for the fog (the copy an earlier replay took read again)"},
    {ICO_BENCH_FLOOR_A_SCISSOR, 2, "A-scissor",
     "A with list 0 under a one-pixel scissor (its vertices, binning and draws; no pixel)"},
    {ICO_BENCH_FLOOR_A_NOZW, 2, "A-noZwrite",
     "A with list 0 without its Z write (its depth test kept)"},
    {ICO_BENCH_FLOOR_A_NOZ, 2, "A-noZ", "A with list 0 with neither depth test nor Z write"},
    {ICO_BENCH_FLOOR_RED_NEAREST, 3, "reduction-nearest",
     "the reduction's texture read by one nearest tap (a bound)"},
    {ICO_BENCH_FLOOR_B1, 4, "A-L1", "A less list 1's draws (its passes kept)"},
    {ICO_BENCH_FLOOR_B2, 4, "A-L2", "A less list 2's draws (its passes kept)"},
    {ICO_BENCH_FLOOR_A1_SCISSOR, 4, "A1-scissor",
     "A with list 1 under a one-pixel scissor (its vertices, binning and draws; no pixel)"},
    {ICO_BENCH_FLOOR_A2_SCISSOR, 4, "A2-scissor",
     "A with list 2 under a one-pixel scissor (its vertices, binning and draws; no pixel)"},
    {ICO_BENCH_FLOOR_A1_UNTEX, 4, "A1-untextured",
     "A with list 1 untextured (no texture, alpha test or blending)"},
    {ICO_BENCH_FLOOR_A2_UNTEX, 4, "A2-untextured",
     "A with list 2 untextured (no texture, alpha test or blending)"},
    {ICO_BENCH_FLOOR_A12_NOZ, 4, "A12-noZ",
     "A with lists 1 and 2 with neither depth test nor Z write (every fragment shaded)"},
    {ICO_BENCH_FLOOR_A12_NOZW, 4, "A12-noZwrite",
     "A with lists 1 and 2 without their Z write (their depth test kept)"},
};

#define FLOOR_PLACES ((int)(sizeof(k_floor) / sizeof(k_floor[0])))

static const char *const k_floorStack[] = {"the picture", "the passes", "list 0's work",
                                           "the loads and stores", "lists 1 and 2's work"};

/* the place k_floor[k] has in run: its difference (d), its variant (-1:
   the baseline, -2: not in the run) */
static int floorAt(const IcoBenchRun *run, const IcoBenchResult *res, int k, double d[3])
{
    if (k_floor[k].place == FLOOR_BASE) {
        d[0] = d[1] = d[2] = 0.0;
        return -1;
    }
    const int v = floorRow(run, res, k_floor[k].place, d);
    return v >= 0 ? v : -2;
}

int ico_bench_floor_line(char *out, size_t size, const IcoBenchRun *run, const IcoBenchResult *res,
                         int i)
{
    size_t at = 0;
    if (size) {
        out[0] = '\0';
    }
    int rows = 0;
    for (int v = 1; v < run->nVariants; v++) {
        rows += run->info[v].floor != ICO_BENCH_FLOOR_NONE;
    }
    if (rows == 0 || i < 0) {
        return 0;
    }
    const double base = res[0].pic.median;
    if (i == 0) {
        PUTS("bench: frame %d | floor: the account of a picture of %.2f ms (the baseline's median, "
             "%d floor rows): each row is the picture with layers left out, built on the one "
             "below; a layer's time is its row's %s difference against the baseline less the one "
             "below's, the spread from their %s",
             run->frame, base, rows, run->pairs > 0 ? "paired" : "rounds'",
             run->pairs > 0 ? "quartiles" : "ranges");
        return (int)at;
    }
    /* line i: the i-th place the run has (the baseline closes each stack
       that has a row below it) */
    int n = 0;
    for (int k = 0; k < FLOOR_PLACES; k++) {
        double d[3];
        const int v = floorAt(run, res, k, d);
        if (v == -2) {
            continue;
        }
        /* the nearest place below in the same stack the run has */
        int below = -1, vb = -2;
        double db[3] = {0.0, 0.0, 0.0};
        const int stack = k_floor[k].stack;
        if (stack <= 1) {
            for (int j = k - 1; j >= 0 && k_floor[j].stack == stack; j--) {
                if ((vb = floorAt(run, res, j, db)) != -2) {
                    below = j;
                    break;
                }
            }
            if (v == -1 && below < 0) {
                continue; /* a stack with no row: no baseline line */
            }
        } else if (k_floor[k].place == ICO_BENCH_FLOOR_A_UNTEX ||
                   k_floor[k].place == ICO_BENCH_FLOOR_A_DEPTH || stack == 4) {
            vb = floorRow(run, res, ICO_BENCH_FLOOR_A, db);
            if (vb < 0) {
                continue; /* A not in the run: no account against it */
            }
        } else {
            vb = -1; /* against the baseline */
        }
        if (++n != i) {
            continue;
        }
        PUTS("bench: frame %d | floor | %s: %s (%s) | ", run->frame, k_floorStack[stack],
             k_floor[k].words, k_floor[k].tag);
        if (stack <= 1 && below < 0) {
            /* the bottom of the stack: its own time */
            PUTS("%.2f ms (%.2f to %.2f) | %.2f ms of %.2f so far", base + d[0], base + d[1],
                 base + d[2], base + d[0], base);
        } else {
            const double add = d[0] - db[0], lo = d[1] - db[2], hi = d[2] - db[1];
            const char *over = stack <= 1 ? k_floor[below].tag : vb == -1 ? "the baseline" : "A";
            PUTS("%s %+.2f ms over %s (%+.2f to %+.2f)", stack <= 1 ? "adds" : "changes", add, over,
                 lo, hi);
            if (stack <= 1) {
                PUTS(" | %.2f ms of %.2f so far", base + d[0], base);
            }
        }
        /* what the layer moved, against the one below (the baseline's 0) */
        const IcoBenchResult *r = v >= 0 ? &res[v] : NULL;
        const IcoBenchResult *rb = vb >= 0 ? &res[vb] : NULL;
        const double dp = (r ? r->dPasses : 0.0) - (rb ? rb->dPasses : 0.0);
        const double dd = (r ? r->dDraws : 0.0) - (rb ? rb->dDraws : 0.0);
        const double dl = (r ? r->dLoadMB : 0.0) - (rb ? rb->dLoadMB : 0.0);
        const double ds = (r ? r->dStoreMB : 0.0) - (rb ? rb->dStoreMB : 0.0);
        PUTS(" | passes %+.0f, draws %+.0f, loaded %+.1f MB, stored %+.1f MB", dp, dd, dl, ds);
        if (r && r->flags) {
            char words[96];
            PUTS(" | its row %s", ico_bench_flag_words(r->flags, words, sizeof(words)));
        }
        return (int)at;
    }
    return 0;
}

int ico_bench_off_word(const char *v)
{
    if (v == NULL || v[0] == '\0' || strcmp(v, "0") == 0 || strcmp(v, "off") == 0) {
        return 0;
    }
    return strcmp(v, "1") == 0 || strcmp(v, "on") == 0 ? 1 : -1;
}

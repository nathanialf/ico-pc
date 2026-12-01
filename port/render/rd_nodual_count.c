/* rd_nodual_count.c: the two-pass blend's counts (rd_nodual_count.h). */
#include "rd_nodual_count.h"

#include <stdio.h>
#include <string.h>

#include "rd_fastps.h"    /* RD_NODUAL_FAST */
#include "rd_internal.h"  /* RdPipeKeyInt, g_rd, RD_FS_* */
#include "rd_nodiscard.h" /* RD_NODUAL_NODISCARD */
#include "rd_onepass_comp.h"

#define CELLS ((uint32_t)RD_FS_SLOTS * RD_NDC_FORMS * RD_NDC_ROLES)

/* the run's draws by module, form and role, and the totals (atomics: the
   replaying thread writes, the bench's and the tool's read) */
static uint64_t s_cell[CELLS];
static uint64_t s_draws, s_role[RD_NDC_ROLES], s_own;
static uint64_t s_mark[CELLS];           /* rd__ndc_mark */
static _Thread_local int32_t t_cur = -1; /* the bound key's cell, -1 none */

/* ------------------------------------------------------------ the pure part */

int rd_ndc_role(const RdPipeKeyInt *k)
{
    if ((k->gs.nodual & RD_NODUAL_ONEPASS) != 0u) {
        return RD_NDC_ONE;
    }
    const RdBlendPath bp =
        k->colorFmt == RHI_FMT_RGBA8_UINT ? RD_BP_NONE : rd__blend_path(k->gs.blend);
    if (k->gs.colorMask == 8u && bp == RD_BP_NONE) {
        return RD_NDC_ALPHA; /* rd__expand_no_dual's alpha pass */
    }
    if (k->gs.nodual != 0u && (bp == RD_BP_LERP || bp == RD_BP_DST_FIX) &&
        (k->gs.colorMask & 8u) == 0u) {
        return RD_NDC_COLOUR; /* its colour pass (the factor in c0.a) */
    }
    return RD_NDC_SINGLE;
}

int rd_ndc_form(const RdPipeKeyInt *k)
{
    const uint8_t nd = k->gs.nodual;
    if (nd == 0u) {
        return RD_NDC_OWN;
    }
    if ((nd & RD_NODUAL_FAST) != 0u) {
        return (nd & RD_NODUAL_NODISCARD) != 0u ? RD_NDC_FAST_ND : RD_NDC_FAST;
    }
    return (nd & RD_NODUAL_NODISCARD) != 0u ? RD_NDC_ND : RD_NDC_PLAIN;
}

/* ------------------------------------------------------------ the counting */

void rd__ndc_bind(const RdPipeKeyInt *k, int turn)
{
    if (!g_rd.noDual || k == NULL) {
        t_cur = -1;
        return;
    }
    RdPipeKeyInt t = *k;
    /* a single key the pipeline turns to its *_nodual twin (rd_pipeline.c
       drawKeyTurned) draws through it */
    if (t.gs.nodual == 0u && rd__fs_has_no_dual(t.fs) && t.dst == RHI_DST_READ_NONE) {
        t.gs.nodual = 1u;
    }
    const uint32_t fs = turn == 1   ? (uint32_t)RD_FS_SPRITE_COMP
                        : turn == 2 ? (uint32_t)RD_FS_SPRITE_REDUCE
                        : turn == 3 ? (uint32_t)RD_FS_SPRITE_FLAT
                        : turn == 4 ? (uint32_t)RD_FS_SPRITE_A1X
                                    : (uint32_t)t.fs;
    if (fs >= (uint32_t)RD_FS_SLOTS) {
        t_cur = -1;
        return;
    }
    const int form = rd_ndc_form(&t);
    /* a module without a two-pass form: its draws single passes */
    const int role = form == RD_NDC_OWN ? RD_NDC_SINGLE : rd_ndc_role(&t);
    t_cur = (int32_t)((fs * RD_NDC_FORMS + (uint32_t)form) * RD_NDC_ROLES + (uint32_t)role);
}

void rd__ndc_draw(void)
{
    if (!g_rd.noDual || t_cur < 0) {
        return;
    }
    const uint32_t c = (uint32_t)t_cur;
    __atomic_fetch_add(&s_cell[c], 1u, __ATOMIC_RELAXED);
    __atomic_fetch_add(&s_draws, 1u, __ATOMIC_RELAXED);
    __atomic_fetch_add(&s_role[c % RD_NDC_ROLES], 1u, __ATOMIC_RELAXED);
    if ((c / RD_NDC_ROLES) % RD_NDC_FORMS == RD_NDC_OWN) {
        __atomic_fetch_add(&s_own, 1u, __ATOMIC_RELAXED);
    }
}

static uint64_t ld(const uint64_t *v)
{
    return __atomic_load_n(v, __ATOMIC_RELAXED);
}

void rd__ndc_snap(RdNdcSnap *out)
{
    memset(out, 0, sizeof(*out));
    out->draws = ld(&s_draws);
    for (int i = 0; i < RD_NDC_ROLES; i++) {
        out->role[i] = ld(&s_role[i]);
    }
    out->own = ld(&s_own);
    rd__op_run_counts(&out->opPairs, &out->opOne, &out->opNative, out->opRefused);
    rd__opc_run_counts(&out->opcPairs, &out->opcOne, out->opcRefused);
    for (int k = 0; k < RD_OPS_KINDS; k++) {
        rd__ops_run_counts(k, &out->opsPairs[k], &out->opsOne[k], out->opsRefused[k]);
    }
    rd__adrop_run_counts(&out->adPairs, &out->adDropped, out->adWhy);
    out->replay = g_rd.replayCounter;
}

void rd__ndc_mark(void)
{
    for (uint32_t i = 0; i < CELLS; i++) {
        s_mark[i] = ld(&s_cell[i]);
    }
}

/* the PUTS of bench_plan.c: append, never past cap */
#define PUTS(...)                                                                                  \
    do {                                                                                           \
        const int k_ = at < cap ? snprintf(out + at, cap - at, __VA_ARGS__) : 0;                   \
        if (k_ > 0) {                                                                              \
            at = at + (size_t)k_ < cap ? at + (size_t)k_ : (cap > 0 ? cap - 1 : 0);                \
        }                                                                                          \
    } while (0)

/* " (in one pass Q; kept two-pass: why n, ...)" of a refusal array */
static size_t keptText(char *out, size_t cap, size_t at, const uint64_t *a, const uint64_t *b,
                       int n, const char *(*name)(int), double d, const char *lead)
{
    bool any = false;
    for (int i = 1; i < n; i++) {
        const uint64_t v = b[i] - (a != NULL ? a[i] : 0u);
        if (v == 0u) {
            continue;
        }
        PUTS("%s %s %.1f", any ? "," : lead, name(i), (double)v / d);
        any = true;
    }
    if (!any) {
        PUTS("%s none", lead);
    }
    return at;
}

static const char *opName(int why)
{
    return rd_op_reason_name(why);
}

static const char *opcName(int why)
{
    return rd_opc_reason_name(why);
}

static const char *adName(int why)
{
    return rd__adrop_why_text(why);
}

/* the module list: the cells since the mark (or since the start), the
   largest first, at most max modules */
static size_t modulesText(char *out, size_t cap, size_t at, bool sinceMark, double d, int max)
{
    enum { MODS = (int)RD_FS_SLOTS * RD_NDC_FORMS };

    static uint64_t sum[MODS];
    for (int m = 0; m < MODS; m++) {
        sum[m] = 0;
        for (int r = 0; r < RD_NDC_ROLES; r++) {
            const uint32_t c = (uint32_t)m * RD_NDC_ROLES + (uint32_t)r;
            sum[m] += ld(&s_cell[c]) - (sinceMark ? s_mark[c] : 0u);
        }
    }
    PUTS("; modules:");
    bool any = false;
    for (int shown = 0; shown < max; shown++) {
        int best = -1;
        for (int m = 0; m < MODS; m++) {
            if (sum[m] != 0u && (best < 0 || sum[m] > sum[best])) {
                best = m;
            }
        }
        if (best < 0) {
            break;
        }
        RdPipeKeyInt k;
        memset(&k, 0, sizeof(k));
        k.fs = (uint8_t)(best / RD_NDC_FORMS);
        const int form = best % RD_NDC_FORMS;
        k.gs.nodual = form == RD_NDC_OWN    ? 0u
                      : form == RD_NDC_ND   ? (uint8_t)(RD_NODUAL_ON | RD_NODUAL_NODISCARD)
                      : form == RD_NDC_FAST ? (uint8_t)(RD_NODUAL_ON | RD_NODUAL_FAST)
                      : form == RD_NDC_FAST_ND
                          ? (uint8_t)(RD_NODUAL_ON | RD_NODUAL_FAST | RD_NODUAL_NODISCARD)
                          : (uint8_t)RD_NODUAL_ON;
        char name[64];
        rd__key_fs_name(&k, name, sizeof(name));
        uint64_t r4[RD_NDC_ROLES];
        for (int r = 0; r < RD_NDC_ROLES; r++) {
            const uint32_t c = (uint32_t)best * RD_NDC_ROLES + (uint32_t)r;
            r4[r] = ld(&s_cell[c]) - (sinceMark ? s_mark[c] : 0u);
        }
        PUTS("%s %s colour %.1f alpha %.1f one %.1f single %.1f", any ? "," : "", name,
             (double)r4[RD_NDC_COLOUR] / d, (double)r4[RD_NDC_ALPHA] / d,
             (double)r4[RD_NDC_ONE] / d, (double)r4[RD_NDC_SINGLE] / d);
        any = true;
        sum[best] = 0;
    }
    if (!any) {
        PUTS(" none");
    }
    return at;
}

static size_t countsText(char *out, size_t cap, const RdNdcSnap *a, const RdNdcSnap *b, double d,
                         bool sinceMark)
{
    size_t at = 0;
#define DIF(f) ((double)(b->f - (a != NULL ? a->f : 0u)) / d)
    PUTS("%.1f draws (two-pass entries: colour passes %.1f, alpha passes %.1f, one-pass carries "
         "%.1f, single passes %.1f; other modules %.1f); pairs: VU %.1f (in one pass %.1f, %.1f of "
         "them native draws';",
         DIF(draws), DIF(role[RD_NDC_COLOUR]), DIF(role[RD_NDC_ALPHA]), DIF(role[RD_NDC_ONE]),
         DIF(role[RD_NDC_SINGLE]) - DIF(own), DIF(own), DIF(opPairs), DIF(opOne), DIF(opNative));
    at = keptText(out, cap, at, a != NULL ? a->opRefused : NULL, b->opRefused, RD_OP_REASONS,
                  opName, d, " kept two-pass:");
    PUTS("), shadow composites %.1f (in one pass %.1f;", DIF(opcPairs), DIF(opcOne));
    at = keptText(out, cap, at, a != NULL ? a->opcRefused : NULL, b->opcRefused, RD_OP_REASONS,
                  opcName, d, " kept two-pass:");
    PUTS("), screen draws %.1f (in one pass %.1f;", DIF(opsPairs[RD_OPS_SCREEN]),
         DIF(opsOne[RD_OPS_SCREEN]));
    at = keptText(out, cap, at, a != NULL ? a->opsRefused[RD_OPS_SCREEN] : NULL,
                  b->opsRefused[RD_OPS_SCREEN], RD_OPS_REASONS, rd_ops_reason_name, d,
                  " kept two-pass:");
    PUTS("), the fog %.1f (in one pass %.1f;", DIF(opsPairs[RD_OPS_FOG]), DIF(opsOne[RD_OPS_FOG]));
    at = keptText(out, cap, at, a != NULL ? a->opsRefused[RD_OPS_FOG] : NULL,
                  b->opsRefused[RD_OPS_FOG], RD_OPS_REASONS, rd_ops_reason_name, d,
                  " kept two-pass:");
    PUTS("); composites' alpha passes not drawn %.1f of %.1f (", DIF(adDropped), DIF(adPairs));
    /* the alpha drop's own reasons for the ones drawn */
    at = keptText(out, cap, at, a != NULL ? a->adWhy : NULL, b->adWhy, RD_ADROP_WHY_COUNT, adName,
                  d, "drawn:");
    PUTS(")");
#undef DIF
    return modulesText(out, cap, at, sinceMark, d, 10);
}

int rd__ndc_text(char *out, size_t cap, const RdNdcSnap *a, const RdNdcSnap *b)
{
    if (out == NULL || cap == 0) {
        return 0;
    }
    out[0] = '\0';
    const uint32_t n = b->replay - a->replay;
    size_t at = 0;
    PUTS("%u replays, a replay: ", (unsigned)n);
    at += countsText(out + at, cap - at, a, b, n ? (double)n : 1.0, true);
    return (int)at;
}

int rd__ndc_stats_text(char *out, size_t cap)
{
    if (out == NULL || cap == 0) {
        return 0;
    }
    out[0] = '\0';
    RdNdcSnap b;
    rd__ndc_snap(&b);
    size_t at = 0;
    PUTS("two-pass blend %s: the run: ", g_rd.noDual ? "in force" : "not in force");
    at += countsText(out + at, cap - at, NULL, &b, 1.0, false);
    return (int)at;
}

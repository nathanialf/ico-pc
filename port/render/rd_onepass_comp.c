/* rd_onepass_comp.c: the shadow composites in one pass (rd_onepass_comp.h;
 * docs/port/PIPELINES.md "The one-pass blend").  The pure
 * part (rd_opc_why, rd_opc_key) is port/render/test/rd_onepass_comp_test.c's;
 * the take, the counts and the lines are the renderer's. */
#include "rd_onepass_comp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_ab_run.h"
#include "rd_comp_spec.h"
#include "rd_internal.h"
#include "rd_nodiscard.h" /* rd__pipeline_twin */
#include "rd_onepass.h"
#include "rd_shadow_box.h"

/* ------------------------------------------------------------ the pure part */

int rd_opc_why(const RdDrawPass *ex, int ne, uint32_t hi, bool on, bool made, bool judgeOff,
               uint32_t samples)
{
    if (ex == NULL || ne != 2 || !rd__no_dual_second(ex, 1)) {
        return -1;
    }
    if (!on) {
        return RD_OP_CLASS;
    }
    int why = rd_op_why(&ex[0], &ex[1], hi > 255u ? (uint8_t)255u : (uint8_t)hi, samples);
    if (why == RD_OP_ONE && !made) {
        why = RD_OP_UNMADE;
    } else if (why == RD_OP_ONE && judgeOff) {
        why = RD_OP_TRIAL;
    }
    return why;
}

RdPipeKeyInt rd_opc_key(const RdPipeKeyInt *k, bool sabotage)
{
    RdPipeKeyInt t = *k;
    t.gs.colorMask = (uint8_t)(t.gs.colorMask | 8u);
    if (!sabotage) {
        t.gs.nodual = (uint8_t)(t.gs.nodual | RD_NODUAL_ONEPASS);
    }
    return t;
}

const char *rd_opc_reason_name(int why)
{
    return why == RD_OP_CLASS ? "the blend not in use" : rd_op_reason_name(why);
}

/* ------------------------------------------------------------ the renderer */

typedef struct OpcCounts {
    uint64_t pairs, one, refused[RD_OP_REASONS];
} OpcCounts;

/* the block's (the window's 10 s clause) and the run's (the tool's stats),
   written on the replaying thread, read on the window's (atomics) */
static OpcCounts s_block, s_run;
static int s_sabotage = -1; /* ICO_RD_ONEPASS_SABOTAGE=comp, read once */
static int s_env = -1;      /* ICO_RD_ONEPASS_COMP=0 (the tests' A/B arm), read once */
static bool s_said;

static void add(uint64_t *a, uint64_t *b, uint64_t v)
{
    __atomic_fetch_add(a, v, __ATOMIC_RELAXED);
    __atomic_fetch_add(b, v, __ATOMIC_RELAXED);
}

static bool sabotage(void)
{
    if (s_sabotage < 0) {
        const char *e = getenv("ICO_RD_ONEPASS_SABOTAGE");
        s_sabotage = e != NULL && strcmp(e, "comp") == 0;
        if (s_sabotage) {
            rd__log("one-pass blend: ICO_RD_ONEPASS_SABOTAGE=comp: a shadow composite taken in one "
                    "pass keeps the two-pass key's factor for its alpha (the bytes must differ)");
        }
    }
    return s_sabotage != 0;
}

/* the tests' A/B arm: ICO_RD_ONEPASS_COMP=0 leaves every composite's pair in
   two passes, not counted (the one-pass blend's VU pairs as they are) */
static bool envOff(void)
{
    if (s_env < 0) {
        const char *e = getenv("ICO_RD_ONEPASS_COMP");
        s_env = e != NULL && strcmp(e, "0") == 0;
        if (s_env) {
            rd__log("one-pass blend: ICO_RD_ONEPASS_COMP=0: the shadow composites' pairs in two "
                    "passes");
        }
    }
    return s_env != 0;
}

/* made, or asked for in the background (rd_onepass_run.c madeOrAsked's
   rule: the forced tests' made in the draw, the gathering's named) */
static bool made(const RdPipeKeyInt *t)
{
    if (rd__pipeline_gathering() || rd__op_forced()) {
        return true;
    }
    return rd__pipeline_twin(t).id != 0;
}

void rd__opc_take(RdDrawPass *ex, int *ne)
{
    uint32_t hi = 255u;
    if (ex == NULL || ne == NULL || *ne != 2 || !rd__no_dual_second(ex, 1) ||
        !rd__shadow_box_comp_alpha(&hi) || rd__comp_spec_testing() || envOff()) {
        return;
    }
    /* the rc bench's rows without dual-source blending take it as play's
       one-pass blend would (rd_nodual_bench.h), outside the judge */
    const bool judged = rd__op_triable();
    const bool on = judged || rd__op_bench_forced();
    const bool sab = sabotage();
    const RdPipeKeyInt t = rd_opc_key(&ex[0].key, sab);
    /* the pipelines asked for only for a pair the proof takes */
    int why = rd_opc_why(ex, *ne, hi, on, true, false, g_rd.passSamples);
    if (why == RD_OP_ONE) {
        bool m = made(&t);
        if (m && rd__comp_spec_on()) {
            const RdPipeKeyInt tw = rd__comp_spec_twin(&t);
            m = made(&tw);
        }
        why = rd_opc_why(ex, *ne, hi, on, m, judged && rd__ab_off(RD_AB_ONEPASS), g_rd.passSamples);
    }
    if (why < 0) {
        return;
    }
    add(&s_block.pairs, &s_run.pairs, 1u);
    if (why != RD_OP_ONE) {
        add(&s_block.refused[why], &s_run.refused[why], 1u);
    }
    if (judged && (why == RD_OP_ONE || why == RD_OP_TRIAL)) {
        rd__ab_used(RD_AB_ONEPASS); /* a replay the rule changes (its off arm: would have) */
    } else if (judged && why == RD_OP_UNMADE) {
        rd__ab_unused(RD_AB_ONEPASS);
        rd__ab_unmade();
    }
    if (why != RD_OP_ONE) {
        return;
    }
    add(&s_block.one, &s_run.one, 1u);
    ex[0].key = t; /* the alpha pass not drawn */
    *ne = 1;
    if (!s_said) {
        s_said = true;
        rd__log("one-pass blend: a shadow composite drawn in one pass, frame %u (command %u, its "
                "As at most %u; reported once)",
                g_rd.replayCounter, g_rdStoreOrd, (unsigned)hi);
    }
}

static uint64_t takeN(uint64_t *v)
{
    return __atomic_exchange_n(v, 0u, __ATOMIC_RELAXED);
}

/* "(kept two-pass: why n, ...)" of c, divided by d; at most cap bytes */
static int keptText(char *out, size_t cap, const OpcCounts *c, double d)
{
    int at = snprintf(out, cap, "kept two-pass:");
    bool any = false;
    for (int i = 1; i < RD_OP_REASONS && at > 0 && (size_t)at < cap; i++) {
        if (c->refused[i] == 0u) {
            continue;
        }
        at += snprintf(out + at, cap - (size_t)at, "%s %s %.1f", any ? "," : "",
                       rd_opc_reason_name(i), (double)c->refused[i] / d);
        any = true;
    }
    if (!any && at > 0 && (size_t)at < cap) {
        at += snprintf(out + at, cap - (size_t)at, " none");
    }
    return at;
}

size_t rd__opc_text(char *out, size_t cap, unsigned n)
{
    if (out == NULL || cap == 0) {
        return 0;
    }
    OpcCounts c;
    c.pairs = takeN(&s_block.pairs);
    c.one = takeN(&s_block.one);
    for (int i = 0; i < RD_OP_REASONS; i++) {
        c.refused[i] = takeN(&s_block.refused[i]);
    }
    out[0] = '\0';
    if (c.pairs == 0u) {
        return 0;
    }
    const double d = n ? (double)n : 1.0;
    char kept[256];
    (void)keptText(kept, sizeof(kept), &c, d);
    const int k = snprintf(out, cap, "; shadow composites in one pass: %.1f a picture of %.1f (%s)",
                           (double)c.one / d, (double)c.pairs / d, kept);
    return k < 0 ? 0u : ((size_t)k < cap ? (size_t)k : cap - 1u);
}

int rd__opc_stats_text(char *out, size_t cap)
{
    char kept[256];
    (void)keptText(kept, sizeof(kept), &s_run, 1.0);
    return snprintf(out, cap,
                    "one-pass composites: %llu of %llu shadow composites' pairs in one pass (%s)",
                    (unsigned long long)s_run.one, (unsigned long long)s_run.pairs, kept);
}

void rd__opc_run_counts(uint64_t *pairs, uint64_t *one, uint64_t *refused)
{
    *pairs = __atomic_load_n(&s_run.pairs, __ATOMIC_RELAXED);
    *one = __atomic_load_n(&s_run.one, __ATOMIC_RELAXED);
    for (int i = 0; i < RD_OP_REASONS; i++) {
        refused[i] = __atomic_load_n(&s_run.refused[i], __ATOMIC_RELAXED);
    }
}

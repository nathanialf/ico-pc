/* rd_onepass_screen.c: the screen draws' and the fog's pairs in one pass
 * (rd_onepass_screen.h; docs/port/PIPELINES.md "The one-pass blend").  The
 * pure part (rd_ops_fs_ok, rd_ops_why, rd_ops_fog_hi) is
 * port/render/test/rd_onepass_screen_test.c's; the take, the counts and the
 * lines are the renderer's. */
#include "rd_onepass_screen.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_ab_run.h"
#include "rd_comp_spec.h"
#include "rd_fog_one.h" /* rd__fog_fill_twin */
#include "rd_internal.h"
#include "rd_nodiscard.h" /* rd__pipeline_twin */
#include "rd_onepass_comp.h"
#include "rd_reduce_hw.h"
#include "rd_shadow_box.h"
#include "rd_soft_hw.h"

/* ------------------------------------------------------------ the pure part */

bool rd_ops_fs_ok(uint8_t fs)
{
    switch (fs) {
    case RD_FS_SPRITE:
    case RD_FS_SPRITE_TEXA:
    case RD_FS_SPRITE_STQ:
    case RD_FS_SPRITE_PLANES:
    case RD_FS_SPRITE_TEXA_PLANES:
    case RD_FS_SPRITE_STQ_PLANES:
    case RD_FS_FOG:
    case RD_FS_FOG_BUFFER:
    case RD_FS_FOG_MS:
    case RD_FS_FOG_LOCAL:
    case RD_FS_FOG_CRACK:
        return true;
    default:
        return false; /* the text shaders, PRIM.AA1: their alpha is coverage */
    }
}

int rd_ops_why(const RdDrawPass *c, const RdDrawPass *a, uint32_t hi, bool on, bool lean, bool made,
               bool judgeOff, uint32_t samples)
{
    if (!rd_ops_fs_ok(c->key.fs)) {
        return RD_OPS_ENTRY;
    }
    if (!on) {
        return RD_OP_CLASS;
    }
    /* the proof's reason first, so the counts say why a lean entry's draw
       would stay two-pass anyway (a FIX factor, the softening's) */
    int why = rd_op_why(c, a, hi > 255u ? (uint8_t)255u : (uint8_t)hi, samples);
    if (why == RD_OP_ONE && lean) {
        why = RD_OPS_LEAN;
    } else if (why == RD_OP_ONE && !made) {
        why = RD_OP_UNMADE;
    } else if (why == RD_OP_ONE && judgeOff) {
        why = RD_OP_TRIAL;
    }
    return why;
}

uint32_t rd_ops_fog_hi(const uint8_t lut[1024], uint8_t alpha)
{
    uint32_t top = 0;
    for (int i = 0; i < 256; i++) {
        top = lut[i * 4 + 3] > top ? lut[i * 4 + 3] : top;
    }
    /* gs_fog_channel: (lo (256 - f) + hi f) mul plus a dither under 2^15,
       shifted by 15: at most ceil(top mul / 128); the texture function's
       (t mul) >> 7 at most floor of it.  mul the vertex alpha, or 128 under
       DECAL: the larger of both */
    const uint32_t mul = alpha > 128u ? alpha : 128u;
    uint32_t tcc = (top * mul + 127u) / 128u;
    tcc = tcc > 255u ? 255u : tcc;
    return tcc > alpha ? tcc : alpha;
}

const char *rd_ops_reason_name(int why)
{
    if (why == RD_OPS_LEAN) {
        return "lean entry";
    }
    if (why == RD_OPS_UNCHECKED) {
        return "its device check not passed";
    }
    if (why == RD_OPS_ENTRY) {
        return "alpha not As";
    }
    return rd_opc_reason_name(why);
}

/* ------------------------------------------------------------ the renderer */

typedef struct OpsCounts {
    uint64_t pairs, one, refused[RD_OPS_REASONS];
} OpsCounts;

/* the block's (the window's 10 s clause) and the run's (the tool's stats, the
   bench rows' line), written on the replaying thread (atomics) */
static OpsCounts s_block[RD_OPS_KINDS], s_run[RD_OPS_KINDS];
static int s_sabotage = -1; /* ICO_RD_ONEPASS_SABOTAGE=screen, read once */
static int s_env = -1;      /* ICO_RD_ONEPASS_SCREEN=0 (the tests' A/B arm), read once */
static bool s_benchOff;     /* the rc bench's row without it */
static bool s_benchLeanOld; /* the rc bench's row: lean entries' pairs kept two-pass */
static bool s_said[RD_OPS_KINDS];
/* the device check (rd_onepass_check.c): its arm, its counts, the verdicts */
static int s_chkArm = -1;
static int s_chk[RD_OPS_KINDS] = {-1, -1};
static uint64_t s_chkOne[RD_OPS_KINDS], s_chkUnmade[RD_OPS_KINDS];

void rd__ops_check_arm(int arm)
{
    s_chkArm = arm < 0 ? -1 : arm;
}

void rd__ops_check_take(int kind, uint64_t *one, uint64_t *unmade)
{
    if (kind < 0 || kind >= RD_OPS_KINDS) {
        return;
    }
    if (one != NULL) {
        *one = s_chkOne[kind];
    }
    if (unmade != NULL) {
        *unmade = s_chkUnmade[kind];
    }
    s_chkOne[kind] = 0;
    s_chkUnmade[kind] = 0;
}

void rd__ops_check_set(int kind, int verdict)
{
    if (kind >= 0 && kind < RD_OPS_KINDS) {
        s_chk[kind] = verdict > 0 ? 1 : 0;
    }
}

int rd__ops_check_state(int kind)
{
    return kind >= 0 && kind < RD_OPS_KINDS ? s_chk[kind] : -1;
}

static void add(uint64_t *a, uint64_t *b, uint64_t v)
{
    __atomic_fetch_add(a, v, __ATOMIC_RELAXED);
    __atomic_fetch_add(b, v, __ATOMIC_RELAXED);
}

static bool sabotage(void)
{
    if (s_sabotage < 0) {
        const char *e = getenv("ICO_RD_ONEPASS_SABOTAGE");
        s_sabotage = e != NULL && strcmp(e, "screen") == 0;
        if (s_sabotage) {
            rd__log("one-pass blend: ICO_RD_ONEPASS_SABOTAGE=screen: a screen draw's or the fog's "
                    "pair taken in one pass keeps the two-pass key's factor for its alpha (the "
                    "bytes must differ)");
        }
    }
    return s_sabotage != 0;
}

/* the tests' A/B arm: ICO_RD_ONEPASS_SCREEN=0 leaves these pairs in two
   passes, counted as the blend not in use */
static bool envOff(void)
{
    if (s_env < 0) {
        const char *e = getenv("ICO_RD_ONEPASS_SCREEN");
        s_env = e != NULL && strcmp(e, "0") == 0;
        if (s_env) {
            rd__log("one-pass blend: ICO_RD_ONEPASS_SCREEN=0: the screen draws' and the fog's "
                    "pairs in two passes");
        }
    }
    return s_env != 0;
}

void rd__ops_bench_off(int off)
{
    s_benchOff = off > 0;
}

/* made, or asked for in the background (rd_onepass_comp.c made's rule);
   the fog's key with its crack fill's twin too (rd_fog_one.c
   rd__fog_fill_key turns a fog pass after the fill to fog_crack_ps, and a
   pass without that twin's pipeline is drawn by fog_lut_ps, which fogs a
   filled crack by its own depth: the one-pass key needs both); where the
   fill's module was not made (a release: rd__fog_fill_possible) no fog
   pass is ever turned to it, and the twin, which could never be made,
   is not waited for (a release on a device without dual-source blending
   kept every fog pair in two passes for want of it) */
static bool made(const RdPipeKeyInt *t)
{
    if (rd__pipeline_gathering() || rd__op_forced()) {
        return true;
    }
    if (rd__pipeline_twin(t).id == 0) {
        return false;
    }
    if (!rd__fog_fill_possible()) {
        return true;
    }
    const RdPipeKeyInt f = rd__fog_fill_twin(t);
    return f.fs == t->fs || rd__pipeline_twin(&f).id != 0;
}

/* a draw a lean entry of its own takes at bind, which would refuse its
   one-pass key: none now (the composites' and the softening's form, which
   the untextured and above-1x entries share, take the one-pass key; the
   reduction's form is a part of the softening's, and its draws are never
   blended); rd_onepass_screen.h rd__ops_bench_lean_old: the rc bench's row
   with the rule before */
static bool lean(const RdPipeKeyInt *k)
{
    if (s_benchLeanOld) {
        return rd_comp_spec_key_form(k) != RD_COMP_SPEC_FORM_NONE ||
               (rd__soft_hw_on() && rd__soft_hw_key_ok(k)) ||
               (rd__reduce_hw_on() && rd__reduce_hw_key_ok(k));
    }
    return false;
}

void rd__ops_bench_lean_old(int on)
{
    s_benchLeanOld = on > 0;
}

RhiPipeline rd__ops_lean_pipe(const RdPipeKeyInt *t)
{
    if ((t->gs.nodual & RD_NODUAL_ONEPASS) == 0u || rd__op_forced() || rd__pipeline_gathering()) {
        return rd__get_pipeline(t);
    }
    return rd__pipeline_twin(t); /* made, or asked for in the background */
}

void rd__ops_take(RdDrawPass *ex, int *ne, uint32_t hi, int kind)
{
    if (ex == NULL || ne == NULL || *ne < 2 || kind < 0 || kind >= RD_OPS_KINDS || !g_rd.noDual ||
        rd__comp_spec_testing()) {
        return;
    }
    uint32_t compHi = 255u;
    if (kind == RD_OPS_SCREEN && rd__shadow_box_comp_alpha(&compHi)) {
        return; /* a shadow composite: rd_onepass_comp.c's */
    }
    /* the rc bench's rows without dual-source blending take it as play's
       one-pass blend would (rd_nodual_bench.h), outside the judge; in play
       a kind's pairs only once its arm of the device check passed (the
       tests' forced blend and the bench's rows without it) */
    const bool check = s_chkArm >= 0;
    const bool judged = !check && rd__op_triable();
    const bool forced = rd__op_forced() || rd__op_bench_forced();
    const bool on0 =
        check ? s_chkArm >= 1 : (judged || rd__op_bench_forced()) && !envOff() && !s_benchOff;
    const bool on = on0 && (check || forced || s_chk[kind] == 1);
    const bool sab = check ? s_chkArm == 2 : sabotage();
    for (int i = 0; i + 1 < *ne; i++) {
        if (!rd__no_dual_second(ex, i + 1)) {
            continue;
        }
        const RdPipeKeyInt t = rd_opc_key(&ex[i].key, sab);
        const bool ln = lean(&ex[i].key);
        int why = rd_ops_why(&ex[i], &ex[i + 1], hi, on, ln, true, false, g_rd.passSamples);
        if (why == RD_OP_ONE) {
            /* the pipeline asked for only for a pair the proof takes */
            why = rd_ops_why(&ex[i], &ex[i + 1], hi, on, ln, made(&t),
                             judged && rd__ab_off(RD_AB_ONEPASS), g_rd.passSamples);
        } else if (why == RD_OP_CLASS && on0 && !on) {
            why = RD_OPS_UNCHECKED; /* in use but for its device check */
        }
        if (check) {
            /* the device check's replays: its own counts, not play's */
            s_chkOne[kind] += why == RD_OP_ONE ? 1u : 0u;
            s_chkUnmade[kind] += why == RD_OP_UNMADE ? 1u : 0u;
            if (why == RD_OP_ONE) {
                ex[i].key = t;
                for (int j = i + 1; j + 1 < *ne; j++) {
                    ex[j] = ex[j + 1];
                }
                (*ne)--;
            }
            continue;
        }
        add(&s_block[kind].pairs, &s_run[kind].pairs, 1u);
        if (why != RD_OP_ONE && why > 0 && why < RD_OPS_REASONS) {
            add(&s_block[kind].refused[why], &s_run[kind].refused[why], 1u);
        }
        if (judged && (why == RD_OP_ONE || why == RD_OP_TRIAL)) {
            rd__ab_used(RD_AB_ONEPASS); /* a replay the rule changes (its off arm: would have) */
        } else if (judged && why == RD_OP_UNMADE) {
            rd__ab_unused(RD_AB_ONEPASS);
            rd__ab_unmade();
        }
        if (why != RD_OP_ONE) {
            continue;
        }
        add(&s_block[kind].one, &s_run[kind].one, 1u);
        /* the colour pass carries A (the constant at bind), the alpha pass
           not drawn: the passes after it moved down */
        ex[i].key = t;
        for (int j = i + 1; j + 1 < *ne; j++) {
            ex[j] = ex[j + 1];
        }
        (*ne)--;
        if (!s_said[kind]) {
            s_said[kind] = true;
            rd__log("one-pass blend: %s drawn in one pass, frame %u (command %u, its As at most "
                    "%u; reported once)",
                    kind == RD_OPS_FOG ? "the fog" : "a screen draw", g_rd.replayCounter,
                    g_rdStoreOrd, (unsigned)hi);
        }
    }
}

static uint64_t takeN(uint64_t *v)
{
    return __atomic_exchange_n(v, 0u, __ATOMIC_RELAXED);
}

/* "kept two-pass: why n, ..." of the kinds' counts c, divided by d */
static int keptText(char *out, size_t cap, const OpsCounts *c, double d)
{
    int at = snprintf(out, cap, "kept two-pass:");
    bool any = false;
    for (int k = 0; k < RD_OPS_KINDS; k++) {
        for (int i = 1; i < RD_OPS_REASONS && at > 0 && (size_t)at < cap; i++) {
            if (c[k].refused[i] == 0u) {
                continue;
            }
            at += snprintf(out + at, cap - (size_t)at, "%s %s%s %.1f", any ? "," : "",
                           k == RD_OPS_FOG ? "fog " : "", rd_ops_reason_name(i),
                           (double)c[k].refused[i] / d);
            any = true;
        }
    }
    if (!any && at > 0 && (size_t)at < cap) {
        at += snprintf(out + at, cap - (size_t)at, " none");
    }
    return at;
}

size_t rd__ops_text(char *out, size_t cap, unsigned n)
{
    if (out == NULL || cap == 0) {
        return 0;
    }
    OpsCounts c[RD_OPS_KINDS];
    for (int k = 0; k < RD_OPS_KINDS; k++) {
        c[k].pairs = takeN(&s_block[k].pairs);
        c[k].one = takeN(&s_block[k].one);
        for (int i = 0; i < RD_OPS_REASONS; i++) {
            c[k].refused[i] = takeN(&s_block[k].refused[i]);
        }
    }
    out[0] = '\0';
    if (c[RD_OPS_SCREEN].pairs + c[RD_OPS_FOG].pairs == 0u) {
        return 0;
    }
    const double d = n ? (double)n : 1.0;
    char kept[512];
    (void)keptText(kept, sizeof(kept), c, d);
    const int k = snprintf(out, cap,
                           "; screen draws in one pass: %.1f a picture of %.1f, the fog's: %.1f of "
                           "%.1f (%s)",
                           (double)c[RD_OPS_SCREEN].one / d, (double)c[RD_OPS_SCREEN].pairs / d,
                           (double)c[RD_OPS_FOG].one / d, (double)c[RD_OPS_FOG].pairs / d, kept);
    return k < 0 ? 0u : ((size_t)k < cap ? (size_t)k : cap - 1u);
}

int rd__ops_stats_text(char *out, size_t cap)
{
    char kept[512];
    (void)keptText(kept, sizeof(kept), s_run, 1.0);
    return snprintf(out, cap,
                    "one-pass screen draws: %llu of %llu screen draws' pairs and %llu of %llu fog "
                    "pairs in one pass (%s)",
                    (unsigned long long)s_run[RD_OPS_SCREEN].one,
                    (unsigned long long)s_run[RD_OPS_SCREEN].pairs,
                    (unsigned long long)s_run[RD_OPS_FOG].one,
                    (unsigned long long)s_run[RD_OPS_FOG].pairs, kept);
}

void rd__ops_run_counts(int kind, uint64_t *pairs, uint64_t *one, uint64_t *refused)
{
    if (kind < 0 || kind >= RD_OPS_KINDS) {
        return;
    }
    if (pairs != NULL) {
        *pairs = __atomic_load_n(&s_run[kind].pairs, __ATOMIC_RELAXED);
    }
    if (one != NULL) {
        *one = __atomic_load_n(&s_run[kind].one, __ATOMIC_RELAXED);
    }
    for (int i = 0; refused != NULL && i < RD_OPS_REASONS; i++) {
        refused[i] = __atomic_load_n(&s_run[kind].refused[i], __ATOMIC_RELAXED);
    }
}

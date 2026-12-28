/* rd_vu_early.c: the premultiplied VU passes that keep a discard drawn with
 * early fragment tests where they write no depth and no stencil
 * (rd_vu_early.h says what and why).
 *
 *   rd_vez_eligible   the rule, pure (rd_vu_early_test calls it alone)
 *   rd__vez_pass      rd_vu_pm.c rd__vpm_pass: a pass it turned takes the
 *                     early twin's pipeline once made
 *   rd__vez_selftest  the twins against the premultiplied entries on the
 *                     device, byte for byte (the file's end)
 *
 * The modules are made in the self-test into g_rd.fs[rd_vez_slot(ez)]
 * (RD_FS_VU_EARLY + ez), slots past the name table's count (rd_internal.h
 * RD_FS_SLOTS); dual-source builds alone, as the entries they stand in for. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_vu_early.h"
#include "rd_check_record.h" /* the self-test's verdict kept between starts */
#include "rd_internal.h"
#include "rd_mesh.h"
#include "rd_native.h"
#include "rd_nodiscard.h" /* the twins' queue: rd__pipeline_twin and its make */
#include "rd_vu_lean.h"   /* the lean entries' forms (RD_VL_*) */
#include "rd_vu_pm.h"
#include "shader_consts.h"
#include "shaders_gen.h"

/* ------------------------------------------------------------ the pure part */

int rd_vez_eligible(const RdVezPass *p, int *ez)
{
    if (ez) {
        *ez = -1;
    }
    int e;
    if (p->lean > 0) {
        /* a lean entry (rd_vu_lean.h: 2 form + fba, then the two-pass roles) */
        const int vl = p->lean - 1;
        if (vl >= RD_VL_ALL) {
            return -1;
        }
        if (vl < RD_VL_ENTRIES && vl / 2 == RD_VL_FORM_ND) {
            return RD_VEZ_ND; /* no discard: early fragment tests already */
        }
        if (vl >= RD_VL_ENTRIES || p->nodual != 0u) {
            return RD_VEZ_NODUAL; /* its _nodual module: no early build */
        }
        e = RD_VEZ_LEAN + vl - 2;
    } else if (p->pm < 0 || p->pm >= RD_VPM_FBA) {
        return -1; /* (the FBA entries, rd_vu_pm.h: no early twin) */
    } else if (p->pm < RD_VPM_NP) {
        /* rd_vu_pm.h: 8 fix + 4 lod + form; the nd form has no discard and
           declares early fragment tests already */
        const int form = p->pm & 3;
        if (form == RD_VL_FORM_ND) {
            return RD_VEZ_ND;
        }
        e = (p->pm >> 3) * 6 + ((p->pm >> 2) & 1) * 3 + form - 1;
    } else {
        e = RD_VEZ_NP + (p->pm - RD_VPM_NP); /* 3 fix + form - 1, in both tables */
    }
    /* a pass that writes depth: the tests before the shader would write the
       depth of a fragment its discard then drops */
    if (!p->skipZ && p->zwrite == RD_ZWRITE_ON) {
        return RD_VEZ_ZWRITE;
    }
    /* a stencil test or write: never on these passes in play, refused all
       the same (the stencil ops would run before the discard) */
    if (p->stencil != RD_STENCIL_OFF) {
        return RD_VEZ_STENCIL;
    }
    if (ez) {
        *ez = e;
    }
    return RD_VEZ_ENTRY;
}

const char *rd_vez_reason_name(int why)
{
    static const char *const kNames[RD_VEZ_REASONS] = {"through an early twin",
                                                       "no discard (early already)",
                                                       "Z write",
                                                       "stencil",
                                                       "not made yet",
                                                       "its twin not tested",
                                                       "two-pass",
                                                       "the occlusion measurement"};
    return why >= 0 && why < RD_VEZ_REASONS ? kNames[why] : "?";
}

const char *rd_vez_entry_name(int ez)
{
    static const char *const kNames[RD_VEZ_ENTRIES] = {"vu_early_pm_s_ps",
                                                       "vu_early_pm_a_ps",
                                                       "vu_early_pm_b_ps",
                                                       "vu_early_pm_lod_s_ps",
                                                       "vu_early_pm_lod_a_ps",
                                                       "vu_early_pm_lod_b_ps",
                                                       "vu_early_pmfix_s_ps",
                                                       "vu_early_pmfix_a_ps",
                                                       "vu_early_pmfix_b_ps",
                                                       "vu_early_pmfix_lod_s_ps",
                                                       "vu_early_pmfix_lod_a_ps",
                                                       "vu_early_pmfix_lod_b_ps",
                                                       "vu_early_planes_pm_lod_s_ps",
                                                       "vu_early_planes_pm_lod_a_ps",
                                                       "vu_early_planes_pm_lod_b_ps",
                                                       "vu_early_planes_pmfix_lod_s_ps",
                                                       "vu_early_planes_pmfix_lod_a_ps",
                                                       "vu_early_planes_pmfix_lod_b_ps",
                                                       "vu_early_lean_s_ps",
                                                       "vu_early_lean_s_fba_ps",
                                                       "vu_early_lean_a_ps",
                                                       "vu_early_lean_a_fba_ps",
                                                       "vu_early_lean_b_ps",
                                                       "vu_early_lean_b_fba_ps"};
    return ez >= 0 && ez < RD_VEZ_ENTRIES ? kNames[ez] : "?";
}

int rd_vez_lean_of(int ez)
{
    return ez >= RD_VEZ_LEAN && ez < RD_VEZ_ENTRIES ? 2 + ez - RD_VEZ_LEAN : -1;
}

int rd_vez_pm_of(int ez)
{
    if (ez < 0 || ez >= RD_VEZ_LEAN) {
        return -1;
    }
    if (ez >= RD_VEZ_NP) {
        return RD_VPM_NP + ez - RD_VEZ_NP;
    }
    const int fix = ez / 6, lod = (ez / 3) & 1, form = ez % 3 + 1;
    return fix * 8 + lod * 4 + form;
}

int rd_vez_slot(int ez)
{
    return RD_FS_VU_EARLY + ez;
}

int rd_vez_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_VU_EARLY"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    if (strcmp(e, "held") == 0) {
        return 3;
    }
    return e[0] == '0' ? 0 : 1;
}

/* ------------------------------------------------------- the renderer's part */

enum { VEZ_OFF = 0, VEZ_HELD, VEZ_ON };

static struct {
    int env;
    long lost;
    int state;         /* VEZ_OFF, VEZ_HELD (until the self-test), VEZ_ON */
    bool forced;       /* ICO_RD_VU_EARLY=1: on without the self-test */
    int force;         /* the rc bench's row: -1 none, 0 the premultiplied entries */
    int test;          /* the self-test: -1 not run, 0 failed or not run, 1 passed */
    bool faulted;      /* off for the run after it was on (a pipeline not made) */
    uint32_t tookAt;   /* the replay whose first pass through a twin was counted */
    uint32_t unmadeAt; /* the replay whose first pass not made yet was counted */
    bool entryOk[RD_VEZ_ENTRIES];
    bool testing; /* the self-test's on arm */
    bool holding; /* the self-test's replays (every arm) */
    bool said[RD_VEZ_ENTRIES];
    char why[1500];
    /* a fault in play (rd__vez_fault, the render thread) writes its words here and
       publishes them by faultReady; the window thread's 10 s line reads them, never why */
    char faultWhy[320];
    int faultReady;
    uint64_t entries[RD_VEZ_ENTRIES], kept[RD_VEZ_REASONS];
    uint64_t selfEntries[RD_VEZ_ENTRIES], selfKept[RD_VEZ_REASONS];
} s_vez = {.env = -1, .force = -1, .test = -1};

/* the 10 s block's counts (__atomic: the line runs on the window's thread) */
static struct {
    uint64_t entries[RD_VEZ_ENTRIES], kept[RD_VEZ_REASONS], replays, pictures;
    uint64_t unmadePics;
    uint32_t unmadeLast;
} s_blk;

/* the state's words: a fault's once published, else the start's */
static const char *whyText(void)
{
    return __atomic_load_n(&s_vez.faultReady, __ATOMIC_ACQUIRE) ? s_vez.faultWhy : s_vez.why;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

static void stateLine(void)
{
    rd__log("vu early: the VU passes with a discard (the s, a and b forms of vu_np_pm*_ps, "
            "vu_pm*_lod_*_ps and vu_np_lean_*_ps) by early twins (vu_early_*_ps: the depth test "
            "before the pixel) where the pass writes no depth and no stencil: %s",
            whyText());
}

void rd__vez_shutdown(void)
{
    for (int i = 0; i < RD_VEZ_ENTRIES; i++) {
        const int fs = rd_vez_slot(i);
        if (g_rd.hasDevice && g_rd.fs[fs].id) {
            rhi_destroy_shader(g_rd.fs[fs]);
        }
        g_rd.fs[fs] = (RhiShader){0};
    }
}

/* the eighteen modules; false (none kept) where one is missing */
static bool makeModules(void)
{
    bool all = true;
    for (int i = 0; all && i < RD_VEZ_ENTRIES; i++) {
        const int fs = rd_vez_slot(i);
        if (g_rd.fs[fs].id) {
            continue;
        }
        const char *n = rd_vez_entry_name(i);
        g_rd.fs[fs] = ico_find_shader(n) ? rd__make_shader(n) : (RhiShader){0};
        all = g_rd.fs[fs].id != 0;
    }
    if (!all) {
        rd__vez_shutdown();
    }
    return all;
}

void rd__vez_init(void)
{
    rd__vez_shutdown(); /* a renderer made again without a shutdown */
    const int force = s_vez.force;
    memset(&s_vez, 0, sizeof(s_vez));
    memset(&s_blk, 0, sizeof(s_blk));
    s_vez.force = force;
    s_vez.test = -1;
    s_vez.env = rd_vez_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_vez.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_vez.lost = s_vez.lost > 0 ? s_vez.lost : 0;
    const bool asked = s_vez.env >= 1 || (s_vez.env < 0 && RD_VU_EARLY_DEFAULT);
    if (s_vez.lost > 0) {
        s_vez.state = VEZ_OFF;
        snprintf(s_vez.why, sizeof(s_vez.why),
                 "off for this start: the loss ladder, %ld start%s in a row before this one lost "
                 "the graphics device or hung its driver, ICO_LOSS_ROW %ld, nothing written to "
                 "the settings",
                 s_vez.lost, s_vez.lost == 1 ? "" : "s", s_vez.lost);
    } else if (!asked) {
        s_vez.state = VEZ_OFF;
        snprintf(s_vez.why, sizeof(s_vez.why), "off (ICO_RD_VU_EARLY=0)");
    } else if (!g_rd.hasDevice) {
        s_vez.state = VEZ_OFF;
        snprintf(s_vez.why, sizeof(s_vez.why), "off (no device)");
    } else if (!rhi_limits()->dualSourceBlend) {
        s_vez.state = VEZ_OFF;
        snprintf(s_vez.why, sizeof(s_vez.why),
                 "off (no dual-source blending: the premultiplied entries are not built for the "
                 "two-pass passes, so there is no pass for the twins)");
    } else if (s_vez.env == 1) {
        if (!makeModules()) {
            s_vez.state = VEZ_OFF;
            snprintf(s_vez.why, sizeof(s_vez.why), "off (its modules not in the shader table)");
        } else {
            s_vez.state = VEZ_ON;
            s_vez.forced = true;
            for (int i = 0; i < RD_VEZ_ENTRIES; i++) {
                s_vez.entryOk[i] = true;
            }
            snprintf(s_vez.why, sizeof(s_vez.why),
                     "on (ICO_RD_VU_EARLY=1, the tests: no self-test, its pipelines made at the "
                     "next replay's start)");
        }
    } else {
        /* held: nothing of it exists on the device until its own self-test */
        s_vez.state = VEZ_HELD;
        snprintf(s_vez.why, sizeof(s_vez.why),
                 "held until its start-up self-test passes (%s; its modules made there, the last "
                 "start-up check, after the premultiplied entries' own)",
                 s_vez.env == 2   ? "ICO_RD_VU_EARLY=sabotage"
                 : s_vez.env == 3 ? "ICO_RD_VU_EARLY=held"
                                  : "the build's default, on in a release");
    }
    stateLine();
}

bool rd__vez_on(void)
{
    return s_vez.state == VEZ_ON;
}

bool rd__vez_self(void)
{
    return s_vez.holding;
}

int rd__vez_test_state(void)
{
    return s_vez.test;
}

bool rd__vez_key_is(uint8_t fs)
{
    return fs >= RD_FS_VU_EARLY && fs <= RD_FS_VU_EARLY_LAST;
}

const char *rd__vez_fs_name(uint8_t fs)
{
    return rd__vez_key_is(fs) ? rd_vez_entry_name(fs - RD_FS_VU_EARLY) : NULL;
}

/* a pass through twin ez (>= 0), or kept for reason why (ez < 0) */
static void count(int ez, int why)
{
    if (s_vez.holding) {
        if (ez >= 0) {
            s_vez.selfEntries[ez]++;
        } else {
            s_vez.selfKept[why]++;
        }
        return;
    }
    if (ez < 0) {
        s_vez.kept[why]++;
        blkAdd(&s_blk.kept[why], 1);
        if (why == RD_VEZ_UNMADE && s_vez.unmadeAt != g_rd.replayCounter) {
            s_vez.unmadeAt = g_rd.replayCounter; /* a picture with a pass not made yet */
            blkAdd(&s_blk.unmadePics, 1);
            __atomic_store_n(&s_blk.unmadeLast, g_rd.replayCounter, __ATOMIC_RELAXED);
        }
        return;
    }
    s_vez.entries[ez]++;
    blkAdd(&s_blk.entries[ez], 1);
    if (s_vez.tookAt != g_rd.replayCounter) {
        s_vez.tookAt = g_rd.replayCounter; /* a picture with a pass through them */
        blkAdd(&s_blk.pictures, 1);
    }
    if (!s_vez.said[ez]) {
        s_vez.said[ez] = true;
        rd__log("vu early: a VU pass with a discard drawn by %s (the depth test before the pixel, "
                "no depth or stencil written), frame %u (reported once a twin)",
                rd_vez_entry_name(ez), g_rd.replayCounter);
    }
}

/* the pass (key, pipe) its unit just turned, as in: its early twin's
   pipeline where the rule takes it and that pipeline is made */
static void takeTwin(RdPipeKeyInt *key, RhiPipeline *pipe, RdVezPass *in, bool unitSelf)
{
    if (unitSelf) {
        return; /* the entries' own start-up check: never turned */
    }
    if (s_vez.holding ? !s_vez.testing : s_vez.state != VEZ_ON) {
        return; /* held, off, or the self-test's off arms */
    }
    if (!s_vez.holding && s_vez.force == 0) {
        return; /* the rc bench's row: the entry for every such pass */
    }
    in->zwrite = key->gs.zwrite;
    in->stencil = key->gs.stencil;
    in->nodual = key->gs.nodual;
    in->skipZ = s_vez.env == 2;
    int ez = -1;
    const int v = rd_vez_eligible(in, &ez);
    if (v < 0) {
        return; /* not an entry of these: nothing counted */
    }
    if (v != RD_VEZ_ENTRY) {
        count(-1, v); /* why it keeps the late test (the nd forms: early already) */
        return;
    }
    if (!s_vez.holding && rd__occlusion_armed()) {
        /* the replay tool's hidden-draw measurement (rd_occlusion.c): an
           occlusion query counts the samples that pass the tests, so a
           fragment the test before the pixel passes and the shader then
           discards would be counted */
        count(-1, RD_VEZ_OCCLUSION);
        return;
    }
    if (!(s_vez.forced || s_vez.testing || s_vez.entryOk[ez])) {
        count(-1, RD_VEZ_UNTESTED);
        return;
    }
    const bool gathering = rd__pipeline_gathering();
    RdPipeKeyInt t = *key;
    t.fs = (uint8_t)rd_vez_slot(ez);
    const RhiPipeline tp = rd__pipeline_twin(&t); /* made, or asked for in the background */
    if (!tp.id || gathering) {
        count(-1, RD_VEZ_UNMADE);
        return;
    }
    *key = t;
    *pipe = tp;
    count(ez, 0);
}

/* the twin's key asked for with its entry's (in: the entry) */
static void askTwin(const RdPipeKeyInt *key, RdVezPass *in, bool unitSelf)
{
    if (unitSelf || (s_vez.holding ? !s_vez.testing : s_vez.state != VEZ_ON)) {
        return;
    }
    if (!s_vez.holding && s_vez.force == 0) {
        return;
    }
    in->zwrite = key->gs.zwrite;
    in->stencil = key->gs.stencil;
    in->nodual = key->gs.nodual;
    in->skipZ = s_vez.env == 2;
    int ez = -1;
    if (rd_vez_eligible(in, &ez) != RD_VEZ_ENTRY ||
        !(s_vez.forced || s_vez.testing || s_vez.entryOk[ez])) {
        return;
    }
    RdPipeKeyInt t = *key;
    t.fs = (uint8_t)rd_vez_slot(ez);
    (void)rd__pipeline_twin(&t); /* made, or asked for in the background */
}

void rd__vez_pass(RdPipeKeyInt *key, RhiPipeline *pipe, int pm, bool pmSelf)
{
    RdVezPass in;
    memset(&in, 0, sizeof(in));
    in.pm = pm;
    takeTwin(key, pipe, &in, pmSelf);
}

void rd__vez_ask(const RdPipeKeyInt *key, int pm, bool pmSelf)
{
    RdVezPass in;
    memset(&in, 0, sizeof(in));
    in.pm = pm;
    askTwin(key, &in, pmSelf);
}

void rd__vez_pass_lean(RdPipeKeyInt *key, RhiPipeline *pipe, int vl, bool vlSelf)
{
    RdVezPass in;
    memset(&in, 0, sizeof(in));
    in.lean = vl + 1;
    takeTwin(key, pipe, &in, vlSelf);
}

void rd__vez_ask_lean(const RdPipeKeyInt *key, int vl, bool vlSelf)
{
    RdVezPass in;
    memset(&in, 0, sizeof(in));
    in.lean = vl + 1;
    askTwin(key, &in, vlSelf);
}

void rd__vez_replay_begin(void)
{
    if (!s_vez.holding) {
        blkAdd(&s_blk.replays, 1);
    }
    if (s_vez.forced && s_vez.state == VEZ_ON && g_rd.hasDevice) {
        rd__pipeline_twin_tick(true); /* the tests' =1: made now, waited for */
    }
}

void rd__vez_fault(const char *what)
{
    if (s_vez.state == VEZ_OFF) {
        return;
    }
    snprintf(s_vez.faultWhy, sizeof(s_vez.faultWhy), "off for the run: %.280s", what ? what : "?");
    __atomic_store_n(&s_vez.faultReady, 1, __ATOMIC_RELEASE);
    __atomic_store_n(&s_vez.state, VEZ_OFF, __ATOMIC_RELEASE);
    s_vez.faulted = true;
    stateLine();
}

void rd__vez_force(int v)
{
    s_vez.force = v < 0 ? -1 : v;
}

bool rd__vez_frame_has_lean(const RdFrame *f)
{
    if (!f) {
        return false;
    }
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    RdStateBlock st = f->startState;
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        const RdCmdList *list = &f->lists[l];
        for (uint32_t i = 0; i < list->count; i++) {
            const RdCmd *c = &list->cmds[i];
            if (rd__cmd_is_state(c->type)) {
                (void)rd__apply_state(&st, c);
                continue;
            }
            if ((c->type != RDC_MESH && c->type != RDC_SKINNED && c->type != RDC_GRID) ||
                st.color != scene || !st.ds.texEnabled) {
                continue;
            }
            const RdTestState *t = &st.ds.test;
            const bool split = t->ate && t->atst != RD_ATST_ALWAYS &&
                               (t->afail == RD_AFAIL_FB_ONLY || t->afail == RD_AFAIL_RGB_ONLY);
            if (split || st.ds.zwrite == RD_ZWRITE_OFF) {
                return true;
            }
        }
    }
    return false;
}

/* the kept reasons with a count, ", "-joined ("none" where none) */
static void keptText(const uint64_t *k, char *out, size_t cap)
{
    size_t at = 0;
    out[0] = '\0';
    for (int i = RD_VEZ_ND; i < RD_VEZ_REASONS; i++) {
        if (!k[i]) {
            continue;
        }
        const int m = snprintf(out + at, cap - at, "%s%llu %s", at ? ", " : "",
                               (unsigned long long)k[i], rd_vez_reason_name(i));
        if (m < 0 || (size_t)m >= cap - at) {
            break;
        }
        at += (size_t)m;
    }
    if (at == 0u) {
        snprintf(out, cap, "none");
    }
}

/* the twins with a count "vu_early_pmfix_s_ps 3.0, ..." (scaled by 1 / d),
   "none" where none; the total */
static double entriesText(const uint64_t *e, double d, char *out, size_t cap)
{
    size_t at = 0;
    double total = 0.0;
    out[0] = '\0';
    for (int i = 0; i < RD_VEZ_ENTRIES; i++) {
        total += (double)e[i] / d;
        if (!e[i]) {
            continue;
        }
        const int m = snprintf(out + at, cap - at, "%s%s %.1f", at ? ", " : "",
                               rd_vez_entry_name(i), (double)e[i] / d);
        if (m < 0 || (size_t)m >= cap - at) {
            break;
        }
        at += (size_t)m;
    }
    if (at == 0u) {
        snprintf(out, cap, "none");
    }
    return total;
}

void rd__vez_line(void)
{
    uint64_t e[RD_VEZ_ENTRIES], k[RD_VEZ_REASONS];
    for (int i = 0; i < RD_VEZ_ENTRIES; i++) {
        e[i] = __atomic_exchange_n(&s_blk.entries[i], 0, __ATOMIC_RELAXED);
    }
    for (int i = 0; i < RD_VEZ_REASONS; i++) {
        k[i] = __atomic_exchange_n(&s_blk.kept[i], 0, __ATOMIC_RELAXED);
    }
    const uint64_t n = __atomic_exchange_n(&s_blk.replays, 0, __ATOMIC_RELAXED);
    const uint64_t pics = __atomic_exchange_n(&s_blk.pictures, 0, __ATOMIC_RELAXED);
    const uint64_t unmadePics = __atomic_exchange_n(&s_blk.unmadePics, 0, __ATOMIC_RELAXED);
    const uint32_t unmadeLast = __atomic_load_n(&s_blk.unmadeLast, __ATOMIC_RELAXED);
    if (n == 0u || (s_vez.state != VEZ_ON && s_vez.test != 0 && !s_vez.faulted)) {
        return; /* no replay, or held or off by the default (its state line says why) */
    }
    char kept[400], ent[900], late[96] = "";
    keptText(k, kept, sizeof(kept));
    const double total = entriesText(e, (double)n, ent, sizeof(ent));
    if (unmadePics != 0u) {
        snprintf(late, sizeof(late), " | a pass not made yet in %llu pictures, the last replay %u",
                 (unsigned long long)unmadePics, unmadeLast);
    }
    const bool on = __atomic_load_n(&s_vez.state, __ATOMIC_ACQUIRE) == VEZ_ON;
    fprintf(stderr,
            "window: vu early: %llu of %llu pictures drew VU passes with a discard by their early "
            "twins (the depth test before the pixel), %.1f passes a picture (%s) | kept on the "
            "lean and premultiplied entries, the depth test after the pixel (passes): %s%s%s%s\n",
            (unsigned long long)pics, (unsigned long long)n, total, ent, kept, late,
            on ? "" : " | off: ", on ? "" : whyText());
}

int rd__vez_stats_text(char *out, size_t cap)
{
    char kept[400], ent[900];
    keptText(s_vez.kept, kept, sizeof(kept));
    const double total = entriesText(s_vez.entries, 1.0, ent, sizeof(ent));
    return snprintf(out, cap,
                    "vu early: %.0f passes through the early twins (%s) | kept on the lean and "
                    "premultiplied entries: %s | %s",
                    total, ent, kept, whyText());
}

/* ------------------------------------------------------------ the self-test
 * A frame of its own on SCENE at its real size and scale (rd_vu_pm.c's
 * form, its block and textures): SCENE cleared (depth 0), Z GEQUAL,
 * Gouraud, MODULATE TCC, linear, REPEAT, an 8 x 8 RGBA32 texture of random
 * colours whose alphas lie in 0..128, and one with two GS levels after its
 * base under TEX1 MMIN 5, MXL 2, K +1.25; prelit meshes of two triangles:
 *   the occluder  untextured, no blend, Z write on, code 34, nearer than
 *                 the bands (GS Z 2097152 against their 1572864), over the
 *                 left part of every band: the bands' depth test fails
 *                 there, so the test before the pixel has texels to refuse
 *   bands 0 to 5  code 36 across the program's clip window (GS X 2048 -+
 *                 1400 against the window's -+ 1024 at their depth, the
 *                 native draw's own check's scissor case: not an exact
 *                 command, so the s form and the split's forms with the
 *                 side band's discard), 16 GS rows each, under ATE GREATER
 *                 0x60 AFAIL FB_ONLY:
 *     0 Cs As + Cd, Z write off: the alpha plan's one draw   (pm s)
 *     1 Cs FIX + Cd (FIX 61), Z write off                    (pmfix s)
 *     2 Cs FIX + Cd (FIX 53) on the levels, Z write off      (pmfix_lod s)
 *     3 Cs As + Cd on the levels, Z write off                (pm_lod s)
 *     4 Cd - Cs FIX (FIX 95), Z write on: the split, its first pass
 *       writing depth (refused: "Z write"), its second not (pmfix b)
 *     5 Cd - Cs As on the levels, Z write on: the split     (pm_lod a refused, b)
 *   bands 6 to 11 the lean entries' (rd_vu_lean.c), above them from GS Y
 *                 1940, the same width and code 36 (not exact: no nd form):
 *     6, 7  no blend, no test, Z write off, FBA off / on    (lean s, s_fba)
 *     8, 9  LERP As, FB_ONLY, Z write on (the title's list 2 splits), FBA
 *           off / on                    (a, a_fba refused: Z write; b, b_fba)
 *    10, 11 LERP As, RGB_ONLY, Z write off, FBA off / on   (a, b; a_fba, b_fba)
 *   the probe     untextured, Z write off, GS Z 0 over every band: drawn
 *                 only where no pass wrote depth, so a depth written by a
 *                 discarded fragment shows
 * Replayed as play draws it (the native draw as in force: its passes on
 * vu_np_ps's entries), and where the native draw is drawing again with it
 * held (the reference's passes: on the levels vu_ps's entries, the planes
 * kept); each arm without the twins, with them, without again, SCENE read
 * whole each time: the same bytes, at least two passes through the twins,
 * the split's first pass refused, the picture not the clear.  A twin that
 * drew nothing is not used in play.  ICO_RD_VU_EARLY=sabotage: the rule
 * does not look at the Z write, so the split's first pass takes its twin
 * too, the depth of every fragment its alpha test discards is written
 * before the discard, the probe is not drawn there and the pictures
 * differ: it must refuse. */
enum {
    VEZ_PM_BANDS = 6, /* the premultiplied entries' bands, then the lean entries' */
    VEZ_BANDS = 12,
    VEZ_OCCLUDER = 12,
    VEZ_PROBE = 13,
    VEZ_MESHES = 14
};

#define VEZ_VERTS 6
/* TEX1: MMIN 5 (linear between levels), MXL 2, LCM 0, L 0, K +20 sixteenths */
#define VEZ_TEX1 (5u | (2u << 3) | (20u << 16))
/* ATE GREATER 0x60 AFAIL FB_ONLY, ZTE, ZTST GEQUAL (rd_vu_lean.c VL_TEST_WORLD);
   the same under AFAIL RGB_ONLY */
#define VEZ_TEST_SPLIT 0x5160Du
#define VEZ_TEST_RGB 0x5360Du
#define VEZ_BAND_HX 1400.0f
#define VEZ_BAND_HY 8.0f
#define VEZ_TOP 1928.0f    /* the first lean band's top row less 4 */
#define VEZ_BOTTOM 2200.0f /* the last band's bottom row plus 4 */

static float vezBits(uint32_t u)
{
    float f;
    memcpy(&f, &u, 4);
    return f;
}

static void vezQw(float *d, float x, float y, float z, float w)
{
    d[0] = x;
    d[1] = y;
    d[2] = z;
    d[3] = w;
}

/* a band's centre row: the premultiplied ones from GS Y 2088, the lean
   ones above them from 1940 (inside the target's 448 rows about 2048) */
static float vezBandY(int c)
{
    return c < VEZ_PM_BANDS ? 2088.0f + 20.0f * (float)c
                            : 1940.0f + 20.0f * (float)(c - VEZ_PM_BANDS);
}

static uint8_t vezNoise(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

/* 8 x 8 RGBA32, alphas in 0..128; with levels: 4 x 4 and 2 x 2 after it */
static RdTex vezTexture(bool levels)
{
    uint8_t px[8 * 8 * 4];
    for (uint32_t i = 0; i < sizeof(px); i++) {
        px[i] = vezNoise(i, levels ? 0x3E91A57Bu : 0x6C2D18F3u);
        if (i % 4u == 3u) {
            px[i] = (uint8_t)(px[i] % 129u);
        }
    }
    const RdTex t = rd_create_texture_src(8, 8, px, RD_TEXSRC_RGBA32, "rd vu early self-test");
    if (levels && t.id) {
        uint8_t chain[(4 * 4 + 2 * 2) * 4];
        for (uint32_t i = 0; i < sizeof(chain); i++) {
            chain[i] = vezNoise(i, 0x15C7E3A9u);
            if (i % 4u == 3u) {
                chain[i] = (uint8_t)(chain[i] % 129u);
            }
        }
        rd__tex_set_levels(t, chain, 3, false);
    }
    return t;
}

/* mesh c: a band (c < VEZ_BANDS), the occluder or the probe; GS X = 2048 +
   16 x / z at the block below, GS Z = 3145728 (1 - 1 / z) */
static RdMesh vezMesh(int c)
{
    static float q[1 + VEZ_VERTS * RD_VU_QW_PRELIT][4];
    static const float kCorner[VEZ_VERTS][2] = {{-1, -1}, {1, -1}, {-1, 1},
                                                {1, -1},  {1, 1},  {-1, 1}};
    vezQw(q[0], vezBits(0x8000u | VEZ_VERTS), vezBits(0x30064000u), vezBits(0x512u), 0);
    uint32_t at = 1;
    const bool band = c < VEZ_BANDS;
    const float cy = (VEZ_TOP + VEZ_BOTTOM) * 0.5f, hy = (VEZ_BOTTOM - VEZ_TOP) * 0.5f;
    for (int v = 0; v < VEZ_VERTS; v++) {
        float gx, gy, z;
        if (band) {
            gx = 2048.0f + VEZ_BAND_HX * kCorner[v][0];
            gy = vezBandY(c) + VEZ_BAND_HY * kCorner[v][1];
            z = 2.0f;
        } else if (c == VEZ_OCCLUDER) {
            gx = 1898.0f + 150.0f * kCorner[v][0]; /* GS X 1748 .. 2048 */
            gy = cy + hy * kCorner[v][1];
            z = 3.0f;
        } else {
            gx = 2048.0f + VEZ_BAND_HX * kCorner[v][0];
            gy = cy + hy * kCorner[v][1];
            z = 1.0f;
        }
        vezQw(q[at++], (gx - 2048.0f) * z / 16.0f, (gy - 2048.0f) * z / 16.0f, z, 1.0f);
        vezQw(q[at++], kCorner[v][0] > 0.0f ? 2.0f : 0.0f, kCorner[v][1] > 0.0f ? 2.0f : 0.0f, 1.0f,
              v % 3 == 0 ? 0.0f : 1.0f);
        if (band) {
            vezQw(q[at++], (float)(70 + 19 * c + 9 * v), (float)(210 - 15 * v),
                  (float)(80 + 15 * c), 127.0f);
        } else if (c == VEZ_OCCLUDER) {
            vezQw(q[at++], 200.0f, 40.0f, 40.0f, 127.0f);
        } else {
            vezQw(q[at++], 30.0f, (float)(210 - 15 * v), 240.0f, 127.0f);
        }
    }
    const RdVuBatchDesc batch = {0, 0, 0};
    const RdVuMeshDesc d = {(const float (*)[4])q,
                            at,
                            RD_VU_QW_PRELIT,
                            1,
                            &batch,
                            0,
                            "rd vu early self-test",
                            NULL,
                            0,
                            0};
    return rd_create_vu_mesh(&d);
}

/* rd_vu_pm.c vpmBlock's VU memory (rd_vu_lean.c vlBlock's) */
static void vezBlock(RdVuBlock *b)
{
    float (*m)[4] = b->mem;
    memset(b, 0, sizeof(*b));
    vezQw(m[0], 0, 0, 0, 1);
    vezQw(m[1], 4095, 4095, 0, 16777215);
    vezQw(m[3], vezBits(0x8000u), vezBits(0x302EC000u), vezBits(0x512u), 0);
    vezQw(m[4], 16, 0, 0, 0);
    vezQw(m[5], 0, 16, 0, 0);
    vezQw(m[6], 2048, 2048, 3145728, 1);
    vezQw(m[7], 0, 0, -3145728, 0);
    vezQw(m[8], 1024, 0, 0, 0);
    vezQw(m[9], 0, 1024, 0, 0);
    vezQw(m[10], 0, 0, 1048576, 0);
    vezQw(m[11], 2048, 2048, 1048576, 1);
    for (int i = 0; i < 4; i++) {
        m[12 + i][i] = 1.0f;
        m[24 + i][i] = 1.0f;
    }
    memcpy(m[16], m[4], 4 * sizeof(m[0]));
    vezQw(m[20], 0.015625f, 0, 0, 0);
    vezQw(m[21], 0, 0.015625f, 0, 0);
    vezQw(m[22], 0, 0, 2, 1);
    vezQw(m[23], 0, 0, -3, 0);
}

/* a MESH command at code 34 (clip none), or 36 (the scissor's: band) */
static bool vezPushMesh(RdFrame *f, RdMesh mesh, uint32_t key, bool band)
{
    uint8_t buf[sizeof(RdVuPayload) + sizeof(RdVuBlock)];
    RdVuPayload p;
    RdVuBlock vu;
    memset(&p, 0, sizeof(p));
    p.code = band ? 36 : 34;
    p.clip = band ? RD_VU_CLIP_SCISSOR : RD_VU_CLIP_NONE;
    p.prog = RD_PROG_PRELIT;
    p.batchCount = 1;
    p.qwPerVertex = RD_VU_QW_PRELIT;
    vezBlock(&vu);
    memcpy(buf, &p, sizeof(p));
    memcpy(buf + sizeof(p), &vu, sizeof(vu));
    const uint32_t off = rd__frame_payload(f, buf, (uint32_t)sizeof(buf));
    RdCmd *c = rd__st_push(f, 0, RDC_MESH);
    if (!c) {
        return false;
    }
    c->b[0] = p.prog;
    c->b[1] = p.code;
    c->b[2] = p.clip;
    c->u[0] = mesh.id;
    c->u[1] = off;
    c->u[2] = (uint32_t)sizeof(buf);
    c->u[3] = 0;
    c->keyLo = key;
    return true;
}

/* a mesh's state: the blend (abe off with blend < 0), its FIX, the Z write,
   the TEST word, FBA, the texture (tex.id 0: off) and TEX1's fields */
static bool vezState(RdFrame *f, int blend, uint8_t fix, bool zw, uint32_t test, uint8_t fba,
                     RdTex tex, uint32_t tex1)
{
    RdCmd *b = rd__st_push(f, 0, RDC_BLEND);
    if (!b) {
        return false;
    }
    b->b[0] = (uint8_t)(blend < 0 ? RD_BLEND_LERP_AS : blend);
    b->b[1] = fix;
    b->b[2] = blend < 0 ? 0u : 1u;
    if (!rd__st_push1(f, 0, RDC_ZWRITE, zw ? RD_ZWRITE_ON : RD_ZWRITE_OFF) ||
        !rd__st_push1(f, 0, RDC_FBA, fba) || !rd__st_test(f, 0, test)) {
        return false;
    }
    if (!tex.id) {
        return rd__st_push(f, 0, RDC_TEXTURE_OFF) != NULL;
    }
    RdCmd *c = rd__st_push(f, 0, RDC_TEXTURE);
    if (!c) {
        return false;
    }
    c->u[0] = tex.id;
    c->b[0] = RD_TEXFN_MODULATE;
    c->b[1] = RD_TCC_RGBA;
    c = rd__st_push(f, 0, RDC_FILTER);
    if (!c) {
        return false;
    }
    c->b[0] = RD_FILTER_LINEAR;
    c->b[1] = RD_FILTER_LINEAR;
    c->u[0] = tex1;
    c = rd__st_push(f, 0, RDC_WRAP);
    if (!c) {
        return false;
    }
    c->b[0] = RD_WRAP_REPEAT;
    c->b[1] = RD_WRAP_REPEAT;
    return true;
}

static bool vezFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h, const RdMesh *mesh,
                     RdTex tex, RdTex lv)
{
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    bool ok = rd__st_target(f, 0, scene, w, h);
    RdCmd *c = ok ? rd__st_push(f, 0, RDC_CLEAR) : NULL;
    if (c) {
        c->u[0] = scene;
        c->b[0] = 0x20;
        c->b[1] = 0x30;
        c->b[2] = 0x40;
        c->b[3] = 0x80;
        c->b[4] = 1;
        c->u[1] = 0;
    }
    ok = ok && c && rd__st_push1(f, 0, RDC_PABE, 0) && rd__st_push1(f, 0, RDC_FBA, 0) &&
         rd__st_push1(f, 0, RDC_COLCLAMP, 1) && rd__st_push1(f, 0, RDC_SHADE, 1) &&
         rd__st_push1(f, 0, RDC_TEXA, RD_TEXA_80_80);
    const RdTex none = {0};
    /* the occluder first: its depth is what the bands' test reads */
    const uint32_t z = RD_TEST_Z_GEQUAL, sp = VEZ_TEST_SPLIT, rgb = VEZ_TEST_RGB;
    ok = ok && vezState(f, -1, 0, true, z, 0, none, 0) &&
         vezPushMesh(f, mesh[VEZ_OCCLUDER], (uint32_t)VEZ_OCCLUDER + 1u, false);
    for (int k = 0; ok && k < VEZ_BANDS; k++) {
        switch (k) {
        case 0:
            ok = vezState(f, RD_BLEND_CS_AS_ADD_CD, 0x80, false, sp, 0, tex, 0);
            break;
        case 1:
            ok = vezState(f, RD_BLEND_CS_FIX_ADD_CD, 61, false, sp, 0, tex, 0);
            break;
        case 2:
            ok = vezState(f, RD_BLEND_CS_FIX_ADD_CD, 53, false, sp, 0, lv, VEZ_TEX1);
            break;
        case 3:
            ok = vezState(f, RD_BLEND_CS_AS_ADD_CD, 0x80, false, sp, 0, lv, VEZ_TEX1);
            break;
        case 4:
            ok = vezState(f, RD_BLEND_CD_SUB_CS_FIX, 95, true, sp, 0, tex, 0);
            break;
        case 5:
            ok = vezState(f, RD_BLEND_CD_SUB_CS_AS, 0x80, true, sp, 0, lv, VEZ_TEX1);
            break;
        /* the lean entries' (rd_vu_lean.c: MODULATE TCC, no GS levels) */
        case 6: /* no blend, no test, Z write off: s */
        case 7: /* the same with FBA: s_fba */
            ok = vezState(f, -1, 0, false, z, (uint8_t)(k - 6), tex, 0);
            break;
        case 8: /* LERP As, FB_ONLY, Z write on (the title's list 2): a refused, b */
        case 9: /* the same with FBA: a_fba refused, b_fba */
            ok = vezState(f, RD_BLEND_LERP_AS, 0x80, true, sp, (uint8_t)(k - 8), tex, 0);
            break;
        default: /* 10, 11: LERP As, RGB_ONLY, Z write off: a and b (with FBA: _fba) */
            ok = vezState(f, RD_BLEND_LERP_AS, 0x80, false, rgb, (uint8_t)(k - 10), tex, 0);
            break;
        }
        ok = ok && vezPushMesh(f, mesh[k], (uint32_t)k + 1u, true);
    }
    /* the depth probe: untextured, no blend, Z write off, GS Z 0 */
    ok = ok && vezState(f, -1, 0, false, z, 0, none, 0) &&
         vezPushMesh(f, mesh[VEZ_PROBE], (uint32_t)VEZ_PROBE + 1u, false);
    return ok;
}

static bool vezReplayRead(const RdFrame *f, RdTargetRec *t, uint8_t *px, size_t size)
{
    if (!rd__replay_frame(f, 0, false) || rhi_device_lost()) {
        return false;
    }
    return rd__read_rhi_texture(t->color, &t->colorState, t->tw, t->th, px, size) &&
           !rhi_device_lost();
}

/* the frame's pipelines made before its compared replays (rd_vu_pm.c
   vpmGatherAll's form): the ordinary ones gathered and made on the
   workers; the premultiplied entries' keys and the twins', which a pass
   asks for only once the pipeline before it is made, queued by the replays
   after and made at once, waited for, until a replay queues none
   (VEZ_MAKE_ROUNDS at most) */
#define VEZ_MAKE_ROUNDS 5

static void vezGatherAll(const RdFrame *f, uint32_t *rounds)
{
    rd__replay_set_window(UINT32_MAX, 0);
    rd__pipeline_gather(true);
    (void)rd__replay_frame(f, 0, false);
    rd__pipeline_gather(false);
    rd__replay_set_window(0, 0);
    rhi_wait_idle();
    if (!rhi_device_lost()) {
        bool stopped = false;
        (void)rd__pipeline_create_gathered(&stopped);
    }
    for (int round = 0; round < VEZ_MAKE_ROUNDS && !rhi_device_lost(); round++) {
        (void)rd__replay_frame(f, 0, false);
        rhi_wait_idle();
        (*rounds)++;
        if (rd__pipeline_twin_queued() == 0u) {
            break; /* this replay bound nothing not made */
        }
        (void)rd__pipeline_twin_make_all();
    }
}

static void vezVerdict(bool pass, const char *words)
{
    s_vez.test = pass ? 1 : 0;
    if (pass) {
        s_vez.state = VEZ_ON;
        snprintf(s_vez.why, sizeof(s_vez.why), "on (self-test %s)", words);
    } else {
        s_vez.state = VEZ_OFF;
        for (int i = 0; i < RD_VEZ_ENTRIES; i++) {
            s_vez.entryOk[i] = false;
        }
        snprintf(s_vez.why, sizeof(s_vez.why), "off for the run (self-test %s)", words);
    }
    stateLine();
}

/* the check could not get its pipelines: held, as before it ran, its
   modules released, its verdict left to the next start's checks; never
   "failed" */
static void vezHeldNotRun(const char *words)
{
    s_vez.state = VEZ_HELD;
    s_vez.test = -1;
    for (int i = 0; i < RD_VEZ_ENTRIES; i++) {
        s_vez.entryOk[i] = false;
    }
    snprintf(s_vez.why, sizeof(s_vez.why),
             "held (self-test %s; tried again at the next start: nothing turned until it passes)",
             words);
    stateLine();
}

/* what lies at texel i of SCENE t: a band, the probe's rows between them,
   or "outside the bands" */
static const char *vezWhere(const RdTargetRec *t, size_t i)
{
    static const char *const kBand[VEZ_BANDS] = {"As add (s)",
                                                 "FIX add (s)",
                                                 "levels FIX add (s)",
                                                 "levels As add (s)",
                                                 "FIX sub split (a refused, b)",
                                                 "levels As sub split (a refused, b)",
                                                 "lean no test (s)",
                                                 "lean no test FBA (s_fba)",
                                                 "lean LERP split (a refused, b)",
                                                 "lean LERP split FBA (a_fba refused, b_fba)",
                                                 "lean LERP RGB_ONLY (a, b)",
                                                 "lean LERP RGB_ONLY FBA (a_fba, b_fba)"};
    const double gy =
        2048.0 - (double)t->h / 2.0 + ((double)(i / t->tw) + 0.5) * (double)t->h / (double)t->th;
    for (int c = 0; c < VEZ_BANDS; c++) {
        const double d = gy - (double)vezBandY(c);
        if (d >= -(double)VEZ_BAND_HY && d <= (double)VEZ_BAND_HY) {
            return kBand[c];
        }
    }
    return gy >= (double)VEZ_TOP && gy <= (double)VEZ_BOTTOM ? "the probe between the bands"
                                                             : "outside the bands";
}

typedef struct VezRun {
    bool okA, okB, okC;
    size_t differ, first, drawn, unsteady;
    int badArm;
    uint64_t ent[RD_VEZ_ENTRIES], kept[RD_VEZ_REASONS];
    uint32_t rounds;
    uint32_t tries;
} VezRun;

static void vezArms(const RdFrame *f, RdTargetRec *t, uint8_t *a, uint8_t *b, uint8_t *c,
                    size_t size, bool reference, VezRun *r)
{
    const uint32_t rounds = r->rounds;
    memset(r, 0, sizeof(*r));
    r->rounds = rounds;
    r->badArm = -1;
    const int nativeSelf = rd__native_self();
    const int arms = reference ? 2 : 1;
    for (int arm = 0; arm < arms; arm++) {
        /* arm 0 as play draws it; arm 1 the native draw held (its passes
           the reference's) */
        rd__native_self_set(arm == 0 ? nativeSelf : 1);
        s_vez.holding = true;
        s_vez.testing = true; /* the on arm's keys gathered and made first */
        vezGatherAll(f, &r->rounds);
        /* without the twins, with them, without again */
        s_vez.testing = false;
        r->okC = vezReplayRead(f, t, c, size);
        s_vez.testing = true;
        memset(s_vez.selfEntries, 0, sizeof(s_vez.selfEntries));
        memset(s_vez.selfKept, 0, sizeof(s_vez.selfKept));
        r->okA = r->okC && vezReplayRead(f, t, a, size);
        s_vez.testing = false;
        r->okB = r->okA && vezReplayRead(f, t, b, size);
        s_vez.holding = false;
        for (int i = 0; i < RD_VEZ_ENTRIES; i++) {
            r->ent[i] += s_vez.selfEntries[i];
        }
        for (int i = 0; i < RD_VEZ_REASONS; i++) {
            r->kept[i] += s_vez.selfKept[i];
        }
        if (!r->okA || !r->okB || !r->okC) {
            break;
        }
        for (size_t k = 0; k < size; k += 4u) {
            r->unsteady += memcmp(b + k, c + k, 4) != 0;
        }
        if (r->unsteady != 0u) {
            r->badArm = arm;
            break;
        }
        for (size_t k = 0; k < size; k += 4u) {
            r->drawn += b[k] != 0x20u || b[k + 1] != 0x30u || b[k + 2] != 0x40u;
            if (memcmp(a + k, b + k, 4) != 0 && r->differ++ == 0u) {
                r->first = k;
                r->badArm = arm;
            }
        }
        if (r->differ != 0u) {
            break;
        }
    }
    rd__native_self_set(nativeSelf);
}

/* the passes through each twin that drew, ", "-joined; the total */
static uint64_t vezEntryWords(const VezRun *r, char *ew, size_t cap)
{
    uint64_t total = 0;
    size_t at = 0;
    ew[0] = '\0';
    for (int i = 0; i < RD_VEZ_ENTRIES; i++) {
        total += r->ent[i];
        if (!r->ent[i]) {
            continue;
        }
        const int m = snprintf(ew + at, cap - at, "%s%s %llu", at ? ", " : "", rd_vez_entry_name(i),
                               (unsigned long long)r->ent[i]);
        if (m < 0 || (size_t)m >= cap - at) {
            break;
        }
        at += (size_t)m;
    }
    return total;
}

/* the self-test's record (rd_check_record.h): its word, its inputs (the
   entries its frame draws through and the native draw's reference arm),
   the passed verdict's detail (the twins it drew, which play takes) */
static const char *const kVezWords[] = {"ICO_RD_VU_EARLY", NULL};

static void vezInputs(char *out, size_t cap)
{
    snprintf(out, cap, "lean %s, premultiplied %s, native draw %s", rd__vl_on() ? "on" : "off",
             rd__vpm_on() ? "on" : "off",
             rd_native_draw_on() && !rd__native_held() ? "drawing" : "off");
}

/* a recorded verdict taken (true: passed): the state the test would leave,
   its modules made (the twins' pipelines are asked for in play, as after
   the test, whose own it releases) */
static bool vezRecorded(int v, const char *date, const char *detail)
{
    char words[160];
    if (v == RD_CKR_FAILED) {
        snprintf(words, sizeof(words), "failed on %s under %s, not rerun", date, rd__ckr_version());
        vezVerdict(false, words);
        return false;
    }
    unsigned long mask = 0;
    if (sscanf(detail, "twins %lx", &mask) != 1 || mask == 0) {
        vezVerdict(false, "not run: its record's detail not read");
        return false;
    }
    if (!makeModules()) {
        rd__vez_shutdown();
        vezVerdict(false, "not run: its modules not in the shader table");
        return false;
    }
    for (int i = 0; i < RD_VEZ_ENTRIES; i++) {
        s_vez.entryOk[i] = (mask >> i) & 1ul;
    }
    snprintf(words, sizeof(words), "passed on %s under %s, not rerun", date, rd__ckr_version());
    vezVerdict(true, words);
    return true;
}

bool rd__vez_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || s_vez.state != VEZ_HELD) {
        return true; /* off, or forced on: nothing to check */
    }
    RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    if (t == NULL || !t->color.id || !t->withDepth || t->format != RHI_FMT_RGBA8_UNORM) {
        vezVerdict(false, "not run: no SCENE target with a depth to run it on");
        return false;
    }
    if (!rd__vpm_on() && !rd__vl_on()) {
        /* no lean or premultiplied entry in play: no pass for the twins */
        vezVerdict(false, "not run: neither the lean nor the premultiplied entries are on "
                          "(rd_vu_lean.c, rd_vu_pm.c), so no pass takes them");
        return false;
    }
    char inputs[160], rdate[48], rdetail[64];
    vezInputs(inputs, sizeof(inputs));
    const int rec = rd__ckr_lookup("vu early", kVezWords, inputs, rdate, sizeof(rdate), rdetail,
                                   sizeof(rdetail));
    if (rec != RD_CKR_RUN) {
        return vezRecorded(rec, rdate, rdetail);
    }
    const double t0 = rd__now_ms();
    RdMesh mesh[VEZ_MESHES];
    bool meshes = true;
    for (int i = 0; i < VEZ_MESHES; i++) {
        mesh[i] = vezMesh(i);
        meshes = meshes && mesh[i].id;
    }
    const RdTex tex = vezTexture(false), lv = vezTexture(true);
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    const size_t size = (size_t)t->tw * t->th * 4u;
    uint8_t *a = malloc(size), *b = malloc(size), *c = malloc(size);
    static RdFrame f;
    /* its modules made here, after every check before it */
    const bool made = makeModules();
    const bool built = made && meshes && tex.id && lv.id && a && b && c &&
                       vezFrame(&f, scene, t->w, t->h, mesh, tex, lv);
    const uint32_t pipeMark = rd__pipeline_mark();
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true;
    /* the reference's passes too where play draws through the native draw */
    const bool reference = rd_native_draw_on() && !rd__native_held();
    const int arms = reference ? 2 : 1;
    VezRun r;
    memset(&r, 0, sizeof(r));
    r.badArm = -1;
    if (built) {
        vezArms(&f, t, a, b, c, size, reference, &r);
        r.tries = 1;
        if (r.okA && r.okB && r.okC && r.kept[RD_VEZ_UNMADE] != 0u && !rhi_device_lost()) {
            (void)rd__pipeline_twin_make_all();
            vezArms(&f, t, a, b, c, size, reference, &r);
            r.tries = 2;
        }
    }
    g_rd.msaaBlocked = wasBlocked;
    rd__pipeline_twin_forget_queued(); /* its frame's keys */
    char words[1300];
    bool pass = false, notMade = false;
    char ew[700];
    const uint64_t total = vezEntryWords(&r, ew, sizeof(ew));
    if (!built || !r.okA || !r.okB || !r.okC) {
        snprintf(words, sizeof(words), "not run: %s",
                 !made               ? "its modules not in the shader table"
                 : !built            ? "its frame could not be built"
                 : rhi_device_lost() ? "the device was lost in its replays"
                                     : "a replay or the readback failed");
    } else if (r.unsteady != 0u) {
        snprintf(words, sizeof(words),
                 "not tested: its frame drawn twice without the twins gave %zu of %ux%u texels "
                 "apart in arm %d (no verdict on the twins)",
                 r.unsteady, t->tw, t->th, r.badArm);
    } else if (r.differ != 0u) {
        const uint8_t *x = a + r.first, *y = b + r.first;
        snprintf(words, sizeof(words),
                 "failed: %zu of %ux%u texels differ in the %s arm, the first at texel %zu (%s): "
                 "%02X%02X%02X%02X for %02X%02X%02X%02X, %llu passes through the twins%s",
                 r.differ, t->tw, t->th, r.badArm == 1 ? "reference" : "play", r.first / 4u,
                 vezWhere(t, r.first / 4u), x[0], x[1], x[2], x[3], y[0], y[1], y[2], y[3],
                 (unsigned long long)total, s_vez.env == 2 ? ", ICO_RD_VU_EARLY=sabotage" : "");
    } else if (r.kept[RD_VEZ_UNMADE] != 0u) {
        notMade = true;
        snprintf(words, sizeof(words),
                 "not run: pipelines not made (%llu passes kept their premultiplied entry for "
                 "want of their twin's pipeline after %u replays that made them and %u draws of "
                 "its arms; %llu passes through the twins)",
                 (unsigned long long)r.kept[RD_VEZ_UNMADE], r.rounds, r.tries,
                 (unsigned long long)total);
    } else if (r.drawn == 0u || total < (rd__vl_on() ? 2u : 1u) || r.kept[RD_VEZ_ZWRITE] == 0u) {
        /* (with the lean entries off its frame has one pass for a twin, the
           premultiplied entry's: that twin alone is judged, and taken) */
        /* nothing reached the twins, or no pass with the Z write met the
           rule: no verdict on them, "not run", never "failed" (the lesson of
           the checks that did not draw an entry) */
        snprintf(words, sizeof(words),
                 "not run: its frame did not reach them (%zu texels drawn, %llu passes through "
                 "the twins, the split's first passes refused %llu, the lean entries %s, the "
                 "premultiplied %s)",
                 r.drawn, (unsigned long long)total, (unsigned long long)r.kept[RD_VEZ_ZWRITE],
                 rd__vl_on() ? "on" : "off", rd__vpm_on() ? "on" : "off");
    } else {
        pass = true;
        int undrawn = 0;
        for (int i = 0; i < RD_VEZ_ENTRIES; i++) {
            s_vez.entryOk[i] = r.ent[i] != 0u;
            undrawn += r.ent[i] == 0u;
        }
        snprintf(words, sizeof(words),
                 "passed: the same bytes on %ux%u texels in %d arm%s, %zu drawn, the native draw "
                 "%s, passes %s, the split's first passes refused %llu (Z write), %s%d twin%s not "
                 "drawn (not used in play), its twins' pipelines made in %u replays, in %.1f ms",
                 t->tw, t->th, arms, arms == 1 ? "" : "s", r.drawn,
                 rd_native_draw_on() ? "drawing" : "off", ew,
                 (unsigned long long)r.kept[RD_VEZ_ZWRITE],
                 undrawn == 0 ? "every twin drawn, " : "", undrawn, undrawn == 1 ? "" : "s",
                 r.rounds, rd__now_ms() - t0);
    }
    rd__frame_free(&f);
    const uint32_t released = rd__pipeline_forget_since(pipeMark);
    for (int i = 0; i < VEZ_MESHES; i++) {
        if (mesh[i].id) {
            rd_destroy_vu_mesh(mesh[i]);
        }
    }
    if (tex.id) {
        rd_destroy_texture(tex);
    }
    if (lv.id) {
        rd_destroy_texture(lv);
    }
    t->clearPending = 1; /* the next replay starts SCENE from its clear */
    if (pass) {
        const size_t at = strlen(words);
        snprintf(words + at, sizeof(words) - at, ", its %u pipelines released", (unsigned)released);
    } else if (!made || notMade) {
        rd__vez_shutdown(); /* held without its check: nothing of it on the device */
    }
    free(a);
    free(b);
    free(c);
    if (notMade) {
        vezHeldNotRun(words);
        return true;
    }
    if (pass || (built && r.okA && r.okB && r.okC && r.unsteady == 0u && r.differ != 0u)) {
        /* a verdict kept: passed (the twins it drew) or failed (texels apart) */
        unsigned long mask = 0;
        for (int i = 0; i < RD_VEZ_ENTRIES; i++) {
            mask |= s_vez.entryOk[i] ? 1ul << i : 0ul;
        }
        snprintf(rdetail, sizeof(rdetail), "twins %lx", mask);
        rd__ckr_store("vu early", kVezWords, inputs, pass, pass ? rdetail : "-");
    }
    vezVerdict(pass, words);
    return pass;
}

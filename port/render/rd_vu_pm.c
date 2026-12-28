/* rd_vu_pm.c: vu_np_ps's premultiplied passes by lean pixel entries
 * (rd_vu_pm.h says what and why).
 *
 *   rd_vpm_eligible   the gate, pure (rd_vu_pm_test calls it alone)
 *   rd__vpm_pass      rd_replay_vu.c vuDraw: a pass of the set takes its
 *                     entry's pipeline once made
 *   rd__vpm_selftest  the entries against vu_np_ps on the device, byte for
 *                     byte (the file's end)
 *
 * The modules are made in the self-test into g_rd.fs[rd_vpm_slot(entry)]
 * (RD_FS_VU_PM + entry, vu_ps's six from RD_FS_VU_PM_PLANES), slots past the
 * name table's count (rd_internal.h RD_FS_SLOTS): the dual-source builds, or
 * on a device without dual-source blending their _nodual builds into
 * g_rd.fsNoDual[slot] (rd_vu_pm.h "Without dual-source blending"). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_vu_pm.h"
#include "rd_check_record.h" /* the self-test's verdict kept between starts */
#include "rd_internal.h"
#include "rd_vu_early.h" /* the s, a and b forms' early twins */
#include "rd_mesh.h"
#include "rd_native.h"
#include "rd_nodiscard.h"     /* RD_NODUAL_ON */
#include "rd_onepass.h"       /* RD_NODUAL_ONEPASS */
#include "rd_vu_compact.h"    /* rd__attempt_selftest_name: another start-up check runs */
#include "rd_vu_skin_check.h" /* rd__vu_prepass_selftest_running */
#include "shader_consts.h"
#include "shaders_gen.h"

/* ------------------------------------------------------------ the pure part */

int rd_vpm_eligible(const RdVlPass *p, int *entry)
{
    if (entry) {
        *entry = -1;
    }
    /* vu_np_ps's plain build or a two-pass build of it (the one-pass blend's
       bit changes the blend state alone); not a destination read, nor a key
       the discard-free twins or the fast build took */
    const uint8_t nd = (uint8_t)(p->nodual & ~RD_NODUAL_ONEPASS);
    /* vu_ps: a reference pass that keeps the attribute planes (rd_pixel_plan.c) */
    const bool planes = p->fs == RD_FS_VU;
    if ((p->fs != RD_FS_VU_NP && !planes) || (nd != 0u && nd != RD_NODUAL_ON) ||
        p->dst != RHI_DST_READ_NONE) {
        return -1;
    }
    const uint32_t x = p->mode[0];
    /* the premultiplied forms alone (vu_dual_out_f's DF_PREMUL arm): the
       others are the lean entries' (rd_vu_lean.c) or vu_np_ps's */
    if ((x & (uint32_t)ICO_DF_PREMUL) == 0u) {
        return RD_VPM_PLAIN;
    }
    /* a two-pass key: the additive and subtractive forms are never split
       (rd__expand_no_dual), so a pass with a pass bit or the one-pass bit
       is none of theirs; without one it is the single pass, which the
       _nodual builds draw (whether they are made: rd__vpm_pass) */
    const uint32_t passBits = (uint32_t)ICO_DF_NODUAL_FACTOR | (uint32_t)ICO_DF_NODUAL_ALPHA_PASS;
    if (nd != 0u && ((x & passBits) != 0u || (p->nodual & RD_NODUAL_ONEPASS) != 0u)) {
        return RD_VPM_NODUAL;
    }
    /* the texture function: textured, MODULATE, TCC */
    const uint32_t tex = (uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_TCC_RGBA |
                         (p->skipDecal ? 0u : (uint32_t)ICO_DF_DECAL);
    if ((x & tex) != ((uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_TCC_RGBA)) {
        return RD_VPM_TEXTURE;
    }
    if ((p->mode[1] >> 8) != 0u) {
        return RD_VPM_TEXEL; /* vu_texa_expand_f's TEXFMT: RGBA32 (0) alone */
    }
    /* gs_sample: the sampler's own path, or SampleLevel at the GS's level
       (DF_GS_LOD alone: the lod entries) */
    if ((x & ((uint32_t)ICO_DF_NEAREST | (uint32_t)ICO_DF_GS_BILINEAR_GRID)) != 0u) {
        return RD_VPM_LEVELS;
    }
    if ((x & ((uint32_t)ICO_DF_DATE | (uint32_t)ICO_DF_DATM | (uint32_t)ICO_DF_DATE_DST)) != 0u) {
        return RD_VPM_DATE;
    }
    if ((x & (uint32_t)ICO_DF_PLANE) != 0u) {
        return RD_VPM_PLANE;
    }
    if (p->scaleZ != 0.0f) {
        return RD_VPM_CROP;
    }
    /* vu_dual_out_f's PABE arm (held clear in the entries) and FBA's MSB
       (held clear, or set in the As factor's FBA entries without the GS
       levels or the planes); C1_DST is read at run time there, as vu_np_ps
       reads it */
    const int fba = (x & (uint32_t)ICO_DF_FBA) != 0u ? 1 : 0;
    if ((x & (uint32_t)ICO_DF_PABE) != 0u ||
        (fba && (planes || (x & ((uint32_t)ICO_DF_FIX_FACTOR | (uint32_t)ICO_DF_GS_LOD)) != 0u))) {
        return RD_VPM_BLEND;
    }
    /* the alpha test's form (gs_alpha_discard, mode.z = atst | ate << 8 |
       split << 16), as rd_vl_eligible reads it */
    const uint32_t z = p->mode[2];
    int form;
    if ((z & 0x100u) == 0u) {
        form = p->exact && !planes ? RD_VL_FORM_ND : RD_VL_FORM_S;
    } else if ((z & 0xFFu) != 6u || ((z >> 16) & 3u) == 3u) {
        return RD_VPM_TEST;
    } else {
        form = ((z >> 16) & 3u) == 2u ? RD_VL_FORM_B : RD_VL_FORM_A;
    }
    const int fix = (x & (uint32_t)ICO_DF_FIX_FACTOR) != 0u ? 1 : 0;
    const int lod = (x & (uint32_t)ICO_DF_GS_LOD) != 0u ? 1 : 0;
    if (planes && !lod) {
        return RD_VPM_FLAT; /* a whole scale's reference pass: no entry of the planes' own */
    }
    if (fba) {
        if (entry) {
            *entry = RD_VPM_FBA + form;
        }
        return RD_VPM_ENTRY;
    }
    if (entry) {
        *entry = planes ? RD_VPM_NP + fix * 3 + form - 1 : fix * 8 + lod * 4 + form;
    }
    return RD_VPM_ENTRY;
}

const char *rd_vpm_reason_name(int why)
{
    static const char *const kNames[RD_VPM_REASONS] = {"through an entry",
                                                       "not premultiplied",
                                                       "two-pass",
                                                       "texture",
                                                       "texel",
                                                       "levels",
                                                       "DATE",
                                                       "plane",
                                                       "crop",
                                                       "blend or FBA",
                                                       "alpha test",
                                                       "not made yet",
                                                       "its entry not tested",
                                                       "planes without GS levels"};
    return why >= 0 && why < RD_VPM_REASONS ? kNames[why] : "?";
}

const char *rd_vpm_entry_name(int entry)
{
    static const char *const kNames[RD_VPM_ENTRIES] = {
        "vu_np_pm_nd_ps",        "vu_np_pm_s_ps",        "vu_np_pm_a_ps",
        "vu_np_pm_b_ps",         "vu_np_pm_lod_nd_ps",   "vu_np_pm_lod_s_ps",
        "vu_np_pm_lod_a_ps",     "vu_np_pm_lod_b_ps",    "vu_np_pmfix_nd_ps",
        "vu_np_pmfix_s_ps",      "vu_np_pmfix_a_ps",     "vu_np_pmfix_b_ps",
        "vu_np_pmfix_lod_nd_ps", "vu_np_pmfix_lod_s_ps", "vu_np_pmfix_lod_a_ps",
        "vu_np_pmfix_lod_b_ps",  "vu_pm_lod_s_ps",       "vu_pm_lod_a_ps",
        "vu_pm_lod_b_ps",        "vu_pmfix_lod_s_ps",    "vu_pmfix_lod_a_ps",
        "vu_pmfix_lod_b_ps",     "vu_np_pm_fba_nd_ps",   "vu_np_pm_fba_s_ps",
        "vu_np_pm_fba_a_ps",     "vu_np_pm_fba_b_ps"};
    return entry >= 0 && entry < RD_VPM_ENTRIES ? kNames[entry] : "?";
}

int rd_vpm_slot(int entry)
{
    return entry < RD_VPM_NP    ? RD_FS_VU_PM + entry
           : entry < RD_VPM_FBA ? RD_FS_VU_PM_PLANES + entry - RD_VPM_NP
                                : RD_FS_VU_PM_FBA + entry - RD_VPM_FBA;
}

int rd_vpm_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_VU_PM"); /* the tests only: no config key */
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

enum { VPM_OFF = 0, VPM_HELD, VPM_ON };

static struct {
    int env;
    long lost;
    int state;         /* VPM_OFF, VPM_HELD (until the self-test), VPM_ON */
    bool forced;       /* ICO_RD_VU_PM=1: on without the self-test */
    int force;         /* the rc bench's row: -1 none, 0 vu_np_ps (but the FBA entries') */
    int forceFba;      /* the other row: -1 none, 0 vu_np_ps (the FBA entries' passes) */
    int test;          /* the self-test: -1 not run, 0 failed or not run, 1 passed */
    bool faulted;      /* off for the run after it was on (a pipeline not made) */
    bool ndMade;       /* the _nodual builds made (a device without dual-source blending) */
    uint32_t tookAt;   /* the replay whose first pass through an entry was counted */
    uint32_t unmadeAt; /* the replay whose first pass not made yet was counted */
    bool entryOk[RD_VPM_ENTRIES];
    bool testing; /* the self-test's on arm */
    bool holding; /* the self-test's replays (both arms) */
    bool said[RD_VPM_ENTRIES];
    char why[1700];
    /* a fault in play (rd__vpm_fault, the render thread) writes its words here and
       publishes them by faultReady; the window thread's 10 s line reads them, never why */
    char faultWhy[320];
    int faultReady;
    uint64_t entries[RD_VPM_ENTRIES], kept[RD_VPM_REASONS];
    uint64_t selfEntries[RD_VPM_ENTRIES], selfKept[RD_VPM_REASONS];
} s_vpm = {.env = -1, .force = -1, .forceFba = -1, .test = -1};

/* the 10 s block's counts (__atomic: the line runs on the window's thread) */
static struct {
    uint64_t entries[RD_VPM_ENTRIES], kept[RD_VPM_REASONS], replays, pictures;
    uint64_t unmadePics; /* pictures with a pass not made yet */
    uint32_t unmadeLast; /* the last such picture's replay */
} s_blk;

/* the state's words: a fault's once published, else the start's */
static const char *whyText(void)
{
    return __atomic_load_n(&s_vpm.faultReady, __ATOMIC_ACQUIRE) ? s_vpm.faultWhy : s_vpm.why;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

static void stateLine(void)
{
    /* without dual-source blending: which builds, so a release log of that
       device says the form it drew (one pass each, no destination read) */
    const bool nd = g_rd.hasDevice && !rhi_limits()->dualSourceBlend;
    rd__log(
        "vu pm: the additive and subtractive VU passes (vu_np_ps's premultiplied forms) by "
        "lean entries (vu_np_pm_*_ps, vu_np_pmfix_*_ps, their _lod forms and vu_np_pm_fba_*_ps, one module a "
        "state%s): %s",
        nd ? "; no dual-source blending: their _nodual builds against vu_np_ps_nodual, one "
             "pass each as today's, no destination read"
           : "",
        whyText());
}

void rd__vpm_shutdown(void)
{
    for (int i = 0; i < RD_VPM_ENTRIES; i++) {
        const int fs = rd_vpm_slot(i);
        if (g_rd.hasDevice && g_rd.fs[fs].id) {
            rhi_destroy_shader(g_rd.fs[fs]);
        }
        if (g_rd.hasDevice && g_rd.fsNoDual[fs].id) {
            rhi_destroy_shader(g_rd.fsNoDual[fs]);
        }
        g_rd.fs[fs] = (RhiShader){0};
        g_rd.fsNoDual[fs] = (RhiShader){0};
    }
    s_vpm.ndMade = false;
}

/* the twenty-two modules: the dual-source builds where the device blends
   so, else their _nodual builds into g_rd.fsNoDual (the same slots; one
   pass each, rd_vu_pm.h); false (none kept) where one is missing */
static bool makeModules(void)
{
    const bool dual = !g_rd.hasDevice || rhi_limits()->dualSourceBlend;
    bool all = true;
    for (int i = 0; all && i < RD_VPM_ENTRIES; i++) {
        const int fs = rd_vpm_slot(i);
        RhiShader *slot = dual ? &g_rd.fs[fs] : &g_rd.fsNoDual[fs];
        if (slot->id) {
            continue;
        }
        char n[64];
        snprintf(n, sizeof(n), "%s%s", rd_vpm_entry_name(i), dual ? "" : "_nodual");
        *slot = ico_find_shader(n) ? rd__make_shader(n) : (RhiShader){0};
        all = slot->id != 0;
    }
    if (!all) {
        rd__vpm_shutdown();
    }
    s_vpm.ndMade = all && !dual;
    return all;
}

void rd__vpm_init(void)
{
    rd__vpm_shutdown(); /* a renderer made again without a shutdown */
    const int force = s_vpm.force, forceFba = s_vpm.forceFba;
    memset(&s_vpm, 0, sizeof(s_vpm));
    memset(&s_blk, 0, sizeof(s_blk));
    s_vpm.force = force;
    s_vpm.forceFba = forceFba;
    s_vpm.test = -1;
    s_vpm.env = rd_vpm_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_vpm.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_vpm.lost = s_vpm.lost > 0 ? s_vpm.lost : 0;
    const bool asked = s_vpm.env >= 1 || (s_vpm.env < 0 && RD_VU_PM_DEFAULT);
    if (s_vpm.lost > 0) {
        s_vpm.state = VPM_OFF;
        snprintf(s_vpm.why, sizeof(s_vpm.why),
                 "off for this start: the loss ladder, %ld start%s in a row before this one lost "
                 "the graphics device or hung its driver, ICO_LOSS_ROW %ld, nothing written to "
                 "the settings",
                 s_vpm.lost, s_vpm.lost == 1 ? "" : "s", s_vpm.lost);
    } else if (!asked) {
        s_vpm.state = VPM_OFF;
        snprintf(s_vpm.why, sizeof(s_vpm.why), "off (%s)",
                 s_vpm.env == 0 ? "ICO_RD_VU_PM=0" : "RD_VU_PM_DEFAULT 0");
    } else if (!g_rd.hasDevice) {
        s_vpm.state = VPM_OFF;
        snprintf(s_vpm.why, sizeof(s_vpm.why), "off (no device)");
    } else if (!rd__vu_np_made()) {
        s_vpm.state = VPM_OFF;
        snprintf(s_vpm.why, sizeof(s_vpm.why), "off (vu_np_ps not loaded: no pass for them)");
    } else if (rhi_limits()->dualSourceBlend && !g_rd.fs[RD_FS_VU_NP].id) {
        /* (without dual-source blending vu_np_ps_nodual alone is made: the
           _nodual builds draw its additive and subtractive passes, one pass
           each, rd_vu_pm.h) */
        s_vpm.state = VPM_OFF;
        snprintf(s_vpm.why, sizeof(s_vpm.why), "off (vu_np_ps not loaded: no pass for them)");
    } else if (s_vpm.env == 1) {
        if (!makeModules()) {
            s_vpm.state = VPM_OFF;
            snprintf(s_vpm.why, sizeof(s_vpm.why), "off (its modules not in the shader table)");
        } else {
            s_vpm.state = VPM_ON;
            s_vpm.forced = true;
            for (int i = 0; i < RD_VPM_ENTRIES; i++) {
                s_vpm.entryOk[i] = true;
            }
            snprintf(s_vpm.why, sizeof(s_vpm.why),
                     "on (ICO_RD_VU_PM=1, the tests: no self-test, its pipelines made at the next "
                     "replay's start)");
        }
    } else {
        /* held: nothing of it exists on the device until its own self-test */
        s_vpm.state = VPM_HELD;
        snprintf(s_vpm.why, sizeof(s_vpm.why),
                 "held until its start-up self-test passes (%s; its modules made there, after the "
                 "lean entries' check)",
                 s_vpm.env == 2   ? "ICO_RD_VU_PM=sabotage"
                 : s_vpm.env == 3 ? "ICO_RD_VU_PM=held"
                                  : "the build's default, on in a release");
    }
    stateLine();
}

bool rd__vpm_on(void)
{
    return s_vpm.state == VPM_ON;
}

int rd__vpm_test_state(void)
{
    return s_vpm.test;
}

bool rd__vpm_key_is_pm(uint8_t fs)
{
    return (fs >= RD_FS_VU_PM && fs <= RD_FS_VU_PM_LAST) ||
           (fs >= RD_FS_VU_PM_PLANES && fs <= RD_FS_VU_PM_PLANES_LAST) ||
           (fs >= RD_FS_VU_PM_FBA && fs <= RD_FS_VU_PM_FBA_LAST);
}

const char *rd__vpm_fs_name(uint8_t fs)
{
    if (fs >= RD_FS_VU_PM_PLANES && fs <= RD_FS_VU_PM_PLANES_LAST) {
        return rd_vpm_entry_name(RD_VPM_NP + fs - RD_FS_VU_PM_PLANES);
    }
    if (fs >= RD_FS_VU_PM_FBA && fs <= RD_FS_VU_PM_FBA_LAST) {
        return rd_vpm_entry_name(RD_VPM_FBA + fs - RD_FS_VU_PM_FBA);
    }
    return rd__vpm_key_is_pm(fs) ? rd_vpm_entry_name(fs - RD_FS_VU_PM) : NULL;
}

/* the s form's entry of the same blend, levels and FBA as nd entry e */
static int ndToS(int e)
{
    return e + 1;
}

static bool isNd(int e)
{
    return (e < RD_VPM_NP && (e & 3) == RD_VL_FORM_ND) || e == RD_VPM_FBA + RD_VL_FORM_ND;
}

/* a pass through entry e (>= 0), or kept for reason why (e < 0) */
static void count(int e, int why)
{
    if (!s_vpm.holding && rd__vez_self()) {
        return; /* the early twins' start-up check (rd_vu_early.c): not play's */
    }
    if (s_vpm.holding) {
        if (e >= 0) {
            s_vpm.selfEntries[e]++;
        } else {
            s_vpm.selfKept[why]++;
        }
        return;
    }
    if (e < 0) {
        s_vpm.kept[why]++;
        blkAdd(&s_blk.kept[why], 1);
        if (why == RD_VPM_UNMADE && s_vpm.unmadeAt != g_rd.replayCounter) {
            s_vpm.unmadeAt = g_rd.replayCounter; /* a picture with a pass not made yet */
            blkAdd(&s_blk.unmadePics, 1);
            __atomic_store_n(&s_blk.unmadeLast, g_rd.replayCounter, __ATOMIC_RELAXED);
        }
        return;
    }
    s_vpm.entries[e]++;
    blkAdd(&s_blk.entries[e], 1);
    if (s_vpm.tookAt != g_rd.replayCounter) {
        s_vpm.tookAt = g_rd.replayCounter; /* a picture with a pass through them */
        blkAdd(&s_blk.pictures, 1);
    }
    if (!s_vpm.said[e]) {
        s_vpm.said[e] = true;
        rd__log("vu pm: a pass of a VU draw drawn by %s%s%s, frame %u (reported once an entry)",
                rd_vpm_entry_name(e), s_vpm.ndMade ? "_nodual" : "",
                isNd(e) ? " (no discard, early fragment tests)" : "", g_rd.replayCounter);
    }
}

static bool entryUsable(int e)
{
    return s_vpm.forced || s_vpm.testing || s_vpm.entryOk[e];
}

void rd__vpm_pass(RdPipeKeyInt *key, RhiPipeline *pipe, const IcoDrawCB *cb, bool exact)
{
    if (s_vpm.holding ? !s_vpm.testing : s_vpm.state != VPM_ON) {
        return; /* held, off, or the self-test's off arm: nothing turned */
    }
    /* another start-up check's replays: never turned (the rule: no other
       path draws in a path's start-up check) */
    if (!s_vpm.holding &&
        (rd__attempt_selftest_name() != NULL || rd__vu_prepass_selftest_running() ||
         (rd__native_self() != 0 && !rd__vez_self()))) {
        return; /* (the early twins' check holds the native draw for its reference arm and
                   draws its passes through these entries, rd_vu_early.c) */
    }
    if (key->fs != RD_FS_VU_NP && key->fs != RD_FS_VU) {
        return; /* another entry took it (the lean entries, the twins) */
    }
    const bool gathering = rd__pipeline_gathering();
    if (!pipe->id && !gathering) {
        return;
    }
    RdVlPass in;
    memset(&in, 0, sizeof(in));
    in.fs = key->fs;
    in.nodual = key->gs.nodual;
    in.dst = key->dst;
    in.mask = key->gs.colorMask;
    memcpy(in.mode, cb->mode, sizeof(in.mode));
    in.scaleZ = cb->scale[2];
    in.exact = exact;
    in.skipDecal = s_vpm.env == 2;
    int e = -1;
    const int v = rd_vpm_eligible(&in, &e);
    if (v < 0 || v == RD_VPM_PLAIN) {
        return; /* not vu_np_ps's, or not this unit's form: nothing counted */
    }
    if (v != RD_VPM_ENTRY) {
        count(-1, v);
        return;
    }
    if (key->gs.nodual != 0u && !s_vpm.ndMade) {
        /* a two-pass key where the _nodual builds are not made (a device
           with dual-source blending: the forced two-pass blend, the rc
           bench's rows): vu_np_ps_nodual, never the dual-source module */
        count(-1, RD_VPM_NODUAL);
        return;
    }
    if (!s_vpm.holding && (e >= RD_VPM_FBA ? s_vpm.forceFba : s_vpm.force) == 0) {
        return; /* the rc bench's rows: vu_np_ps for every such pass */
    }
    if (isNd(e) && !entryUsable(e)) {
        e = ndToS(e); /* the nd entry not tested: the s entry (its discard keeps nothing back) */
    }
    if (!entryUsable(e)) {
        count(-1, RD_VPM_UNTESTED);
        return;
    }
    RdPipeKeyInt t = *key;
    t.fs = (uint8_t)rd_vpm_slot(e);
    const RhiPipeline tp = rd__pipeline_twin(&t); /* made, or asked for in the background */
    if (!tp.id || gathering) {
        count(-1, RD_VPM_UNMADE);
        rd__vez_ask(&t, e, s_vpm.holding); /* its early twin's key asked for with it */
        return;
    }
    *key = t;
    *pipe = tp;
    count(e, 0);
    /* the s, a and b forms with no depth or stencil written: their early
       twins (rd_vu_early.h) */
    rd__vez_pass(key, pipe, e, s_vpm.holding);
}

void rd__vpm_replay_begin(void)
{
    if (!s_vpm.holding) {
        blkAdd(&s_blk.replays, 1);
    }
    if (s_vpm.forced && s_vpm.state == VPM_ON && g_rd.hasDevice) {
        rd__pipeline_twin_tick(true); /* the tests' =1: made now, waited for */
    }
    rd__vez_replay_begin(); /* the early twins' (rd_vu_early.h) */
}

void rd__vpm_fault(const char *what)
{
    if (s_vpm.state == VPM_OFF) {
        return;
    }
    snprintf(s_vpm.faultWhy, sizeof(s_vpm.faultWhy), "off for the run: %.280s", what ? what : "?");
    __atomic_store_n(&s_vpm.faultReady, 1, __ATOMIC_RELEASE);
    __atomic_store_n(&s_vpm.state, VPM_OFF, __ATOMIC_RELEASE);
    s_vpm.faulted = true;
    stateLine();
}

void rd__vpm_force(int v)
{
    s_vpm.force = v < 0 ? -1 : v;
}

void rd__vpm_force_fba(int v)
{
    s_vpm.forceFba = v < 0 ? -1 : v;
}

bool rd__vpm_fba_can(void)
{
    if (s_vpm.state != VPM_ON) {
        return false;
    }
    for (int i = RD_VPM_FBA; i < RD_VPM_ENTRIES; i++) {
        if (s_vpm.forced || s_vpm.entryOk[i]) {
            return true;
        }
    }
    return false;
}

bool rd__vpm_frame_has_fba(const RdFrame *f)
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
            const uint8_t b = st.ds.blend;
            if ((c->type == RDC_MESH || c->type == RDC_SKINNED || c->type == RDC_GRID) &&
                st.color == scene && st.ds.abe && st.ds.fba && st.ds.texEnabled &&
                (b == RD_BLEND_CS_AS_ADD_CD || b == RD_BLEND_CD_SUB_CS_AS)) {
                return true;
            }
        }
    }
    return false;
}

bool rd__vpm_frame_has(const RdFrame *f)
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
            const uint8_t b = st.ds.blend;
            if ((c->type == RDC_MESH || c->type == RDC_SKINNED || c->type == RDC_GRID) &&
                st.color == scene && st.ds.abe && st.ds.texEnabled &&
                (b == RD_BLEND_CS_FIX_ADD_CD || b == RD_BLEND_CD_SUB_CS_FIX ||
                 b == RD_BLEND_CS_AS_ADD_CD || b == RD_BLEND_CD_SUB_CS_AS)) {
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
    for (int i = RD_VPM_NODUAL; i < RD_VPM_REASONS; i++) {
        if (!k[i]) {
            continue;
        }
        const int m = snprintf(out + at, cap - at, "%s%llu %s", at ? ", " : "",
                               (unsigned long long)k[i], rd_vpm_reason_name(i));
        if (m < 0 || (size_t)m >= cap - at) {
            break;
        }
        at += (size_t)m;
    }
    if (at == 0u) {
        snprintf(out, cap, "none");
    }
}

/* the entries with a count "vu_np_pmfix_s_ps 12.0, ..." (scaled by 1 / d),
   "none" where none; the total */
static double entriesText(const uint64_t *e, double d, char *out, size_t cap)
{
    size_t at = 0;
    double total = 0.0;
    out[0] = '\0';
    for (int i = 0; i < RD_VPM_ENTRIES; i++) {
        total += (double)e[i] / d;
        if (!e[i]) {
            continue;
        }
        const int m = snprintf(out + at, cap - at, "%s%s %.1f", at ? ", " : "",
                               rd_vpm_entry_name(i), (double)e[i] / d);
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

void rd__vpm_line(void)
{
    uint64_t e[RD_VPM_ENTRIES], k[RD_VPM_REASONS];
    for (int i = 0; i < RD_VPM_ENTRIES; i++) {
        e[i] = __atomic_exchange_n(&s_blk.entries[i], 0, __ATOMIC_RELAXED);
    }
    for (int i = 0; i < RD_VPM_REASONS; i++) {
        k[i] = __atomic_exchange_n(&s_blk.kept[i], 0, __ATOMIC_RELAXED);
    }
    const uint64_t n = __atomic_exchange_n(&s_blk.replays, 0, __ATOMIC_RELAXED);
    const uint64_t pics = __atomic_exchange_n(&s_blk.pictures, 0, __ATOMIC_RELAXED);
    const uint64_t unmadePics = __atomic_exchange_n(&s_blk.unmadePics, 0, __ATOMIC_RELAXED);
    const uint32_t unmadeLast = __atomic_load_n(&s_blk.unmadeLast, __ATOMIC_RELAXED);
    if (n == 0u || (s_vpm.state != VPM_ON && s_vpm.test != 0 && !s_vpm.faulted)) {
        return; /* no replay, or held or off by the default (its state line says why) */
    }
    char kept[512], ent[768], late[96] = "";
    keptText(k, kept, sizeof(kept));
    const double total = entriesText(e, (double)n, ent, sizeof(ent));
    if (unmadePics != 0u) {
        /* how long the background queue left them on vu_np_ps */
        snprintf(late, sizeof(late), " | a pass not made yet in %llu pictures, the last replay %u",
                 (unsigned long long)unmadePics, unmadeLast);
    }
    const bool on = __atomic_load_n(&s_vpm.state, __ATOMIC_ACQUIRE) == VPM_ON;
    fprintf(stderr,
            "window: vu pm: %llu of %llu pictures drew additive or subtractive VU passes through "
            "the lean entries, %.1f passes a picture (%s) | kept on vu_np_ps (passes): %s%s%s%s\n",
            (unsigned long long)pics, (unsigned long long)n, total, ent, kept, late,
            on ? "" : " | off: ", on ? "" : whyText());
}

int rd__vpm_stats_text(char *out, size_t cap)
{
    char kept[512], ent[768];
    keptText(s_vpm.kept, kept, sizeof(kept));
    const double total = entriesText(s_vpm.entries, 1.0, ent, sizeof(ent));
    return snprintf(out, cap,
                    "vu pm: %s | %.0f premultiplied passes through the lean entries (%s) | kept on "
                    "vu_np_ps: %s",
                    whyText(), total, ent, kept);
}

/* ------------------------------------------------------------ the self-test
 * A frame of its own on SCENE at its real size and scale (rd_vu_lean.c's
 * form): SCENE cleared, Z GEQUAL, Gouraud, MODULATE TCC, linear, REPEAT, an
 * 8 x 8 RGBA32 texture of random colours whose alphas lie in 0..128, and a
 * second one with two GS levels after its base (4 x 4 and 2 x 2, other
 * random colours) under TEX1 MMIN 5, MXL 2, K +1.25; prelit meshes of two
 * triangles at code 34, each in a cell of its own:
 *   0 Cs As + Cd, Z write on, no alpha test          (pm: nd or s)
 *   1 Cs FIX + Cd (FIX 61), ATE GREATER 0x60 FB_ONLY, Z write off: the
 *     alpha plan's one draw without the test       (pmfix: nd or s)
 *   2 Cd - Cs FIX (FIX 95), the split, Z write on    (pmfix: a and b)
 *   3 Cd - Cs As, the split, Z write on              (pm: a and b)
 *   4 Cs FIX + Cd (FIX 77) on the levels, FB_ONLY, Z write off
 *                                                    (pmfix_lod: nd or s)
 *   5 Cs As + Cd on the levels, the split, Z write on (pm_lod: a and b)
 *   6 Cs As + Cd on the levels, FB_ONLY, Z write off (pm_lod: nd or s)
 *   7 Cd - Cs FIX (FIX 40) on the levels, the split  (pmfix_lod: a and b)
 *   8 Cs FIX + Cd with DECAL: the CPU must refuse it (texture)
 *   9 Cs FIX + Cd (FIX 53) on the levels, FB_ONLY, Z write off, code 36:
 *     a band across the target past the program's clip window (GS X 2048
 *     -+ 1400 against the window's 2048 -+ 1024 at this depth, the native
 *     draw's own check's scissor case), so the native draw takes it in its
 *     one draw within the gate, not an exact command: its pass has no test
 *     and the side band's flag, the s form       (pmfix_lod: s)
 *  10 Cs As + Cd on the levels, the same band below it (pm_lod: s)
 * then the FBA cells (FBA on, the As factor, no levels; rd_vu_pm.h "FBA"):
 *  12 Cs As + Cd, the split, Z write on: the sea   (pm_fba: a and b)
 *  13 Cd - Cs As, no alpha test, Z write on        (pm_fba: nd or s)
 *  14 Cs As + Cd, no alpha test, Z write off, the band of code 36 below
 *     the others                                    (pm_fba: s)
 * then the depth probe (untextured, Z write off, GS Z 0 over the cells).
 * Cells 9 and 10 are the only way the lod entries' s form is drawn: a
 * texture with GS levels keeps the attribute planes on the reference's
 * passes (rd_pixel_plan.c), so vu_np_ps draws it only through the native
 * draw, and there a pass without the test is nd unless its command is not
 * exact (the lamps' "fogs" mesh, code 36 across the screen's edge: rc50's
 * "584 its entry not tested"); band 14 is the FBA entries' s form's the
 * same way.  Drawn in two arms where the native draw is
 * on (its exact commands: the nd entries; the bands: s), then held (the
 * reference's passes: the s entries; on the levels, cells 4 to 7 and the
 * bands, vu_ps's entries, the planes kept there); each arm
 * replayed without the entries, with them, without again, SCENE read whole
 * each time: the same bytes, at least two passes through the entries, the
 * decal refused, the picture not the clear.  An entry that drew nothing is
 * not used in play (an nd pass then takes the s entry, another keeps
 * vu_np_ps).  ICO_RD_VU_PM=sabotage: the rule does not look at DECAL, the
 * decal cell draws through an entry that reads MODULATE: the pictures
 * differ and it must refuse. */
enum {
    VPM_CELLS = 11, /* the cells and the bands before the probe */
    VPM_DECAL = 8,
    VPM_BAND0 = 9, /* the bands across the clip window (code 36) */
    VPM_PROBE = 11,
    VPM_FBA0 = 12,     /* the FBA cells */
    VPM_FBA_BAND = 14, /* their band */
    VPM_MESHES = 15
};

#define VPM_VERTS 6
#define VPM_HALF 12.0f
/* TEX1: MMIN 5 (linear between levels), MXL 2, LCM 0, L 0, K +20 sixteenths */
#define VPM_TEX1 (5u | (2u << 3) | (20u << 16))
/* ATE GREATER 0x60 AFAIL FB_ONLY, ZTE, ZTST GEQUAL (rd_vu_lean.c VL_TEST_WORLD) */
#define VPM_TEST_SPLIT 0x5160Du

static float vpmBits(uint32_t u)
{
    float f;
    memcpy(&f, &u, 4);
    return f;
}

static void vpmQw(float *d, float x, float y, float z, float w)
{
    d[0] = x;
    d[1] = y;
    d[2] = z;
    d[3] = w;
}

/* a cell's centre column: cells 0 to 8 from GS X 1928, the FBA cells 12
   and 13 after them (2198, 2228) */
static float vpmCellX(int c)
{
    return 2048.0f + 30.0f * ((float)(c >= VPM_FBA0 ? c - 3 : c) - 4.0f);
}

static bool vpmBand(int c)
{
    return c == VPM_BAND0 || c == VPM_BAND0 + 1 || c == VPM_FBA_BAND;
}

/* a band's centre row: below the probe (GS Y 2028..2068) and each other */
static float vpmBandY(int c)
{
    return 2088.0f + 20.0f * (float)(c == VPM_FBA_BAND ? 2 : c - VPM_BAND0);
}

static uint8_t vpmNoise(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

/* 8 x 8 RGBA32, alphas in 0..128; with levels: 4 x 4 and 2 x 2 after it */
static RdTex vpmTexture(bool levels)
{
    uint8_t px[8 * 8 * 4];
    for (uint32_t i = 0; i < sizeof(px); i++) {
        px[i] = vpmNoise(i, levels ? 0x51A3C2E1u : 0x2F6B1C35u);
        if (i % 4u == 3u) {
            px[i] = (uint8_t)(px[i] % 129u);
        }
    }
    const RdTex t = rd_create_texture_src(8, 8, px, RD_TEXSRC_RGBA32, "rd vu pm self-test");
    if (levels && t.id) {
        uint8_t chain[(4 * 4 + 2 * 2) * 4];
        for (uint32_t i = 0; i < sizeof(chain); i++) {
            chain[i] = vpmNoise(i, 0x7C15E9A3u);
            if (i % 4u == 3u) {
                chain[i] = (uint8_t)(chain[i] % 129u);
            }
        }
        rd__tex_set_levels(t, chain, 3, false);
    }
    return t;
}

static RdMesh vpmMesh(int c)
{
    static float q[1 + VPM_VERTS * RD_VU_QW_PRELIT][4];
    static const float kCorner[VPM_VERTS][2] = {{-1, -1}, {1, -1}, {-1, 1},
                                                {1, -1},  {1, 1},  {-1, 1}};
    vpmQw(q[0], vpmBits(0x8000u | VPM_VERTS), vpmBits(0x30064000u), vpmBits(0x512u), 0);
    uint32_t at = 1;
    const bool probe = c == VPM_PROBE;
    const bool band = vpmBand(c);
    for (int v = 0; v < VPM_VERTS; v++) {
        const float hx = probe ? 200.0f : band ? 1400.0f : VPM_HALF;
        const float hy = probe ? 20.0f : band ? 8.0f : VPM_HALF;
        const float gx = (probe || band ? 2048.0f : vpmCellX(c)) + hx * kCorner[v][0];
        const float gy = (band ? vpmBandY(c) : 2048.0f) + hy * kCorner[v][1];
        const float z = probe ? 1.0f : 2.0f; /* GS X = 2048 + 16 x / z */
        vpmQw(q[at++], (gx - 2048.0f) * z / 16.0f, (gy - 2048.0f) * z / 16.0f, z, 1.0f);
        vpmQw(q[at++], kCorner[v][0] > 0.0f ? 2.0f : 0.0f, kCorner[v][1] > 0.0f ? 2.0f : 0.0f, 1.0f,
              v % 3 == 0 ? 0.0f : 1.0f);
        vpmQw(q[at++], probe ? 30.0f : (float)(70 + 19 * c + 9 * v), (float)(210 - 15 * v),
              probe ? 240.0f : (float)(80 + 15 * c), 127.0f);
    }
    const RdVuBatchDesc batch = {0, 0, 0};
    const RdVuMeshDesc d = {
        (const float (*)[4])q, at, RD_VU_QW_PRELIT, 1, &batch, 0, "rd vu pm self-test", NULL, 0, 0};
    return rd_create_vu_mesh(&d);
}

/* rd_vu_lean.c vlBlock's VU memory (rd_fastps_selftest.c sceneBlock's) */
static void vpmBlock(RdVuBlock *b)
{
    float (*m)[4] = b->mem;
    memset(b, 0, sizeof(*b));
    vpmQw(m[0], 0, 0, 0, 1);
    vpmQw(m[1], 4095, 4095, 0, 16777215);
    vpmQw(m[3], vpmBits(0x8000u), vpmBits(0x302EC000u), vpmBits(0x512u), 0);
    vpmQw(m[4], 16, 0, 0, 0);
    vpmQw(m[5], 0, 16, 0, 0);
    vpmQw(m[6], 2048, 2048, 3145728, 1);
    vpmQw(m[7], 0, 0, -3145728, 0);
    vpmQw(m[8], 1024, 0, 0, 0);
    vpmQw(m[9], 0, 1024, 0, 0);
    vpmQw(m[10], 0, 0, 1048576, 0);
    vpmQw(m[11], 2048, 2048, 1048576, 1);
    for (int i = 0; i < 4; i++) {
        m[12 + i][i] = 1.0f;
        m[24 + i][i] = 1.0f;
    }
    memcpy(m[16], m[4], 4 * sizeof(m[0]));
    vpmQw(m[20], 0.015625f, 0, 0, 0);
    vpmQw(m[21], 0, 0.015625f, 0, 0);
    vpmQw(m[22], 0, 0, 2, 1);
    vpmQw(m[23], 0, 0, -3, 0);
}

/* a MESH command at code 34 (clip none), or 36 (the scissor's: band) */
static bool vpmPushMesh(RdFrame *f, RdMesh mesh, uint32_t key, bool band)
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
    vpmBlock(&vu);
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

/* a cell's state: the blend (abe off with blend < 0), its FIX, the Z write,
   the alpha test (split: VPM_TEST_SPLIT, else Z GEQUAL alone), the texture
   (tex.id 0: off), its function and TEX1's fields */
static bool vpmState(RdFrame *f, int blend, uint8_t fix, bool zw, bool split, RdTex tex,
                     uint8_t texFn, uint32_t tex1)
{
    RdCmd *b = rd__st_push(f, 0, RDC_BLEND);
    if (!b) {
        return false;
    }
    b->b[0] = (uint8_t)(blend < 0 ? RD_BLEND_LERP_AS : blend);
    b->b[1] = fix;
    b->b[2] = blend < 0 ? 0u : 1u;
    if (!rd__st_push1(f, 0, RDC_ZWRITE, zw ? RD_ZWRITE_ON : RD_ZWRITE_OFF) ||
        !rd__st_test(f, 0, split ? VPM_TEST_SPLIT : RD_TEST_Z_GEQUAL)) {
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
    c->b[0] = texFn;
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

static bool vpmFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h, const RdMesh *mesh,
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
    const uint8_t mod = RD_TEXFN_MODULATE;
    for (int k = 0; ok && k < VPM_CELLS; k++) {
        switch (k) {
        case 0:
            ok = vpmState(f, RD_BLEND_CS_AS_ADD_CD, 0x80, true, false, tex, mod, 0);
            break;
        case 1:
            ok = vpmState(f, RD_BLEND_CS_FIX_ADD_CD, 61, false, true, tex, mod, 0);
            break;
        case 2:
            ok = vpmState(f, RD_BLEND_CD_SUB_CS_FIX, 95, true, true, tex, mod, 0);
            break;
        case 3:
            ok = vpmState(f, RD_BLEND_CD_SUB_CS_AS, 0x80, true, true, tex, mod, 0);
            break;
        case 4:
            ok = vpmState(f, RD_BLEND_CS_FIX_ADD_CD, 77, false, true, lv, mod, VPM_TEX1);
            break;
        case 5:
            ok = vpmState(f, RD_BLEND_CS_AS_ADD_CD, 0x80, true, true, lv, mod, VPM_TEX1);
            break;
        case 6:
            ok = vpmState(f, RD_BLEND_CS_AS_ADD_CD, 0x80, false, true, lv, mod, VPM_TEX1);
            break;
        case 7:
            ok = vpmState(f, RD_BLEND_CD_SUB_CS_FIX, 40, true, true, lv, mod, VPM_TEX1);
            break;
        case VPM_DECAL:
            ok = vpmState(f, RD_BLEND_CS_FIX_ADD_CD, 61, true, false, tex, RD_TEXFN_DECAL, 0);
            break;
        case VPM_BAND0:
            ok = vpmState(f, RD_BLEND_CS_FIX_ADD_CD, 53, false, true, lv, mod, VPM_TEX1);
            break;
        default: /* VPM_BAND0 + 1 */
            ok = vpmState(f, RD_BLEND_CS_AS_ADD_CD, 0x80, false, true, lv, mod, VPM_TEX1);
            break;
        }
        ok = ok && vpmPushMesh(f, mesh[k], (uint32_t)k + 1u, vpmBand(k));
    }
    /* the FBA cells and their band, FBA on for them alone */
    ok = ok && rd__st_push1(f, 0, RDC_FBA, 1);
    for (int k = VPM_FBA0; ok && k < VPM_MESHES; k++) {
        if (k == VPM_FBA0) {
            ok = vpmState(f, RD_BLEND_CS_AS_ADD_CD, 0x80, true, true, tex, mod, 0);
        } else if (k == VPM_FBA0 + 1) {
            ok = vpmState(f, RD_BLEND_CD_SUB_CS_AS, 0x80, true, false, tex, mod, 0);
        } else {
            ok = vpmState(f, RD_BLEND_CS_AS_ADD_CD, 0x80, false, false, tex, mod, 0);
        }
        ok = ok && vpmPushMesh(f, mesh[k], (uint32_t)k + 1u, vpmBand(k));
    }
    ok = ok && rd__st_push1(f, 0, RDC_FBA, 0);
    /* the depth probe: untextured, no blend, Z write off, GS Z 0 */
    const RdTex none = {0};
    ok = ok && vpmState(f, -1, 0, false, false, none, RD_TEXFN_MODULATE, 0) &&
         vpmPushMesh(f, mesh[VPM_PROBE], (uint32_t)VPM_PROBE + 1u, false);
    return ok;
}

static bool vpmReplayRead(const RdFrame *f, RdTargetRec *t, uint8_t *px, size_t size)
{
    if (!rd__replay_frame(f, 0, false) || rhi_device_lost()) {
        return false;
    }
    return rd__read_rhi_texture(t->color, &t->colorState, t->tw, t->th, px, size) &&
           !rhi_device_lost();
}

/* the frame's pipelines made before its compared replays (rd_vu_lean.c
   vlGatherAll's form): the ordinary ones gathered and made on the workers;
   the entries' keys, which a pass asks for only once its own pipeline is
   made (rd_replay_vu.c: a pass without one is not drawn, so a gathering
   replay never reaches the entry's hook for it), queued by the replays
   after and made at once, waited for, until a replay queues none
   (VPM_MAKE_ROUNDS at most): every pipeline the compared replays bind is
   made before they draw.  The replays it took into *rounds */
#define VPM_MAKE_ROUNDS 4

static void vpmGatherAll(const RdFrame *f, uint32_t *rounds)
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
    for (int round = 0; round < VPM_MAKE_ROUNDS && !rhi_device_lost(); round++) {
        (void)rd__replay_frame(f, 0, false);
        rhi_wait_idle();
        (*rounds)++;
        if (rd__pipeline_twin_queued() == 0u) {
            break; /* this replay bound nothing not made */
        }
        (void)rd__pipeline_twin_make_all();
    }
}

static void vpmVerdict(bool pass, const char *words)
{
    s_vpm.test = pass ? 1 : 0;
    if (pass) {
        s_vpm.state = VPM_ON;
        snprintf(s_vpm.why, sizeof(s_vpm.why), "on (self-test %s)", words);
    } else {
        s_vpm.state = VPM_OFF;
        for (int i = 0; i < RD_VPM_ENTRIES; i++) {
            s_vpm.entryOk[i] = false;
        }
        snprintf(s_vpm.why, sizeof(s_vpm.why), "off for the run (self-test %s)", words);
    }
    stateLine();
}

/* the check could not get its pipelines (rd__vpm_selftest: its entries'
   keys made at once and its arms drawn a second time, and a replay still
   bound one not made): held, as before it ran, its modules released, its
   verdict left to the next start's checks; never "failed", never off for
   the run for it */
static void vpmHeldNotRun(const char *words)
{
    s_vpm.state = VPM_HELD;
    s_vpm.test = -1;
    for (int i = 0; i < RD_VPM_ENTRIES; i++) {
        s_vpm.entryOk[i] = false;
    }
    snprintf(s_vpm.why, sizeof(s_vpm.why),
             "held (self-test %s; tried again at the next start: nothing turned until it "
             "passes)",
             words);
    stateLine();
}

void rd__vpm_selftest_skip(const char *why)
{
    if (s_vpm.state != VPM_HELD) {
        return; /* off, or on without the self-test (=1): nothing to decide */
    }
    char w[240];
    snprintf(w, sizeof(w), "not run: %s", why ? why : "?");
    vpmVerdict(false, w);
}

/* the cell or band that holds texel i of SCENE t, or "outside the cells" */
static const char *vpmCellAt(const RdTargetRec *t, size_t i)
{
    static const char *const kCell[VPM_MESHES] = {"As add",
                                                  "FIX add without the test",
                                                  "FIX sub split",
                                                  "As sub split",
                                                  "levels FIX add",
                                                  "levels As add split",
                                                  "levels As add",
                                                  "levels FIX sub split",
                                                  "decal",
                                                  "levels FIX add band (code 36)",
                                                  "levels As add band (code 36)",
                                                  "the depth probe",
                                                  "FBA As add split",
                                                  "FBA As sub",
                                                  "FBA As add band (code 36)"};
    const double gx =
        2048.0 - (double)t->w / 2.0 + ((double)(i % t->tw) + 0.5) * (double)t->w / (double)t->tw;
    const double gy =
        2048.0 - (double)t->h / 2.0 + ((double)(i / t->tw) + 0.5) * (double)t->h / (double)t->th;
    for (int c = 0; c < VPM_MESHES; c++) {
        const double d = gy - (double)vpmBandY(c);
        if (vpmBand(c) && d >= -8.0 && d <= 8.0) {
            return kCell[c];
        }
    }
    for (int c = 0; c < VPM_MESHES; c++) {
        if (vpmBand(c) || c == VPM_PROBE) {
            continue;
        }
        const double d = gx - (double)vpmCellX(c);
        if (d >= -(double)VPM_HALF && d <= (double)VPM_HALF) {
            return kCell[c];
        }
    }
    return "outside the cells";
}

typedef struct VpmRun {
    bool okA, okB, okC;
    size_t differ, first, drawn, unsteady;
    int badArm;
    uint64_t ent[RD_VPM_ENTRIES], kept[RD_VPM_REASONS];
    uint32_t rounds; /* the replays that made its entries' pipelines (vpmGatherAll) */
    uint32_t tries;  /* its arms drawn (twice: a pass not made the first time) */
} VpmRun;

static void vpmArms(const RdFrame *f, RdTargetRec *t, uint8_t *a, uint8_t *b, uint8_t *c,
                    size_t size, bool native, VpmRun *r)
{
    const uint32_t rounds = r->rounds; /* kept over a run again */
    memset(r, 0, sizeof(*r));
    r->rounds = rounds;
    r->badArm = -1;
    const int nativeSelf = rd__native_self();
    const int arms = native ? 2 : 1;
    for (int arm = 0; arm < arms; arm++) {
        if (native) {
            rd__native_self_set(arm == 0 ? 2 : 1);
        }
        s_vpm.holding = true;
        s_vpm.testing = true; /* the on arm's keys gathered and made first */
        vpmGatherAll(f, &r->rounds);
        /* without the entries (vu_np_ps), with them, without again */
        s_vpm.testing = false;
        r->okC = vpmReplayRead(f, t, c, size);
        s_vpm.testing = true;
        memset(s_vpm.selfEntries, 0, sizeof(s_vpm.selfEntries));
        memset(s_vpm.selfKept, 0, sizeof(s_vpm.selfKept));
        r->okA = r->okC && vpmReplayRead(f, t, a, size);
        s_vpm.testing = false;
        r->okB = r->okA && vpmReplayRead(f, t, b, size);
        s_vpm.holding = false;
        for (int i = 0; i < RD_VPM_ENTRIES; i++) {
            r->ent[i] += s_vpm.selfEntries[i];
        }
        for (int i = 0; i < RD_VPM_REASONS; i++) {
            r->kept[i] += s_vpm.selfKept[i];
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
    if (native) {
        rd__native_self_set(nativeSelf);
    }
}

/* the passes through each entry that drew, ", "-joined; the total */
static uint64_t vpmEntryWords(const VpmRun *r, char *ew, size_t cap)
{
    uint64_t total = 0;
    size_t at = 0;
    ew[0] = '\0';
    for (int i = 0; i < RD_VPM_ENTRIES; i++) {
        total += r->ent[i];
        if (!r->ent[i]) {
            continue;
        }
        const int m = snprintf(ew + at, cap - at, "%s%s %llu", at ? ", " : "", rd_vpm_entry_name(i),
                               (unsigned long long)r->ent[i]);
        if (m < 0 || (size_t)m >= cap - at) {
            break;
        }
        at += (size_t)m;
    }
    return total;
}

/* "every entry drawn", or "not drawn (not used in play): <names>" */
static void vpmUndrawn(const VpmRun *r, char *out, size_t cap)
{
    size_t at = 0;
    int n = 0;
    out[0] = '\0';
    for (int i = 0; i < RD_VPM_ENTRIES; i++) {
        if (r->ent[i]) {
            continue;
        }
        const int m = snprintf(out + at, cap - at, "%s%s",
                               n++ ? ", " : "not drawn (not used in play): ", rd_vpm_entry_name(i));
        if (m < 0 || (size_t)m >= cap - at) {
            break;
        }
        at += (size_t)m;
    }
    if (n == 0) {
        snprintf(out, cap, "every entry drawn");
    }
}

static bool vpmRecorded(int v, const char *was, const char *detail);

void rd__vpm_selftest(RdTargetRec *t)
{
    if (!g_rd.inited || !g_rd.hasDevice || s_vpm.state != VPM_HELD) {
        return; /* off, or forced on: nothing to check */
    }
    if (t == NULL || !t->color.id || !t->withDepth || t->format != RHI_FMT_RGBA8_UNORM) {
        rd__vpm_selftest_skip("no SCENE target with a depth to run it on");
        return;
    }
    /* the record (rd_check_record.h): SCENE's size and scale, the blend's form and every unit its
       frame draws through before it (rd__ckr_vu_inputs); its detail the entries that drew */
    char ckIn[400], ckWas[120], ckDetail[64];
    rd__ckr_vu_inputs(ckIn, sizeof(ckIn));
    const int ckRec = rd__ckr_take("vu pm", ckIn, ckWas, sizeof(ckWas), ckDetail, sizeof(ckDetail));
    if (ckRec != RD_CKR_RUN && vpmRecorded(ckRec, ckWas, ckDetail)) {
        return;
    }
    const double t0 = rd__now_ms();
    RdMesh mesh[VPM_MESHES];
    bool meshes = true;
    for (int i = 0; i < VPM_MESHES; i++) {
        mesh[i] = vpmMesh(i);
        meshes = meshes && mesh[i].id;
    }
    const RdTex tex = vpmTexture(false), lv = vpmTexture(true);
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    const size_t size = (size_t)t->tw * t->th * 4u;
    uint8_t *a = malloc(size), *b = malloc(size), *c = malloc(size);
    static RdFrame f;
    /* its modules made here, after every check that runs before it */
    const bool made = makeModules();
    const bool built = made && meshes && tex.id && lv.id && a && b && c &&
                       vpmFrame(&f, scene, t->w, t->h, mesh, tex, lv);
    const uint32_t pipeMark = rd__pipeline_mark();
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true;
    const bool native = rd_native_draw_on() && !rd__native_held();
    const int arms = native ? 2 : 1;
    VpmRun r;
    memset(&r, 0, sizeof(r));
    r.badArm = -1;
    if (built) {
        vpmArms(&f, t, a, b, c, size, native, &r);
        r.tries = 1;
        if (r.okA && r.okB && r.okC && r.kept[RD_VPM_UNMADE] != 0u && !rhi_device_lost()) {
            /* a pass drew through vu_np_ps for want of its entry's pipeline:
               the queue made at once, the arms drawn again (never a verdict
               on a replay that bound a pipeline not made) */
            (void)rd__pipeline_twin_make_all();
            vpmArms(&f, t, a, b, c, size, native, &r);
            r.tries = 2;
        }
    }
    g_rd.msaaBlocked = wasBlocked;
    rd__pipeline_twin_forget_queued(); /* its frame's keys */
    char words[1500];
    bool pass = false, notMade = false;
    char ew[700];
    const uint64_t total = vpmEntryWords(&r, ew, sizeof(ew));
    if (!built || !r.okA || !r.okB || !r.okC) {
        snprintf(words, sizeof(words), "not run: %s",
                 !made               ? "its modules not in the shader table"
                 : !built            ? "its frame could not be built"
                 : rhi_device_lost() ? "the device was lost in its replays"
                                     : "a replay or the readback failed");
    } else if (r.unsteady != 0u) {
        snprintf(words, sizeof(words),
                 "not tested: its frame drawn twice without the entries gave %zu of %ux%u texels "
                 "apart in the %s arm (no verdict on the entries)",
                 r.unsteady, t->tw, t->th, native && r.badArm == 0 ? "native" : "reference");
    } else if (r.differ != 0u) {
        const uint8_t *x = a + r.first, *y = b + r.first;
        snprintf(words, sizeof(words),
                 "failed: %zu of %ux%u texels differ in the %s arm, the first at texel %zu (the "
                 "%s cell): %02X%02X%02X%02X for %02X%02X%02X%02X, %llu passes through the "
                 "entries%s",
                 r.differ, t->tw, t->th, native && r.badArm == 0 ? "native" : "reference",
                 r.first / 4u, vpmCellAt(t, r.first / 4u), x[0], x[1], x[2], x[3], y[0], y[1], y[2],
                 y[3], (unsigned long long)total, s_vpm.env == 2 ? ", ICO_RD_VU_PM=sabotage" : "");
    } else if (total == 0u && r.kept[RD_VPM_TEXTURE] == 0u && r.kept[RD_VPM_UNMADE] == 0u) {
        snprintf(words, sizeof(words),
                 "not run: no vu_np_ps pass in its frame (the native draw %s, SCENE at %gx%g): no "
                 "pass of play takes them here",
                 native ? "drawing" : "off", (double)t->sx, (double)t->sy);
    } else if (r.kept[RD_VPM_UNMADE] != 0u) {
        /* the entries' pipelines not made when the replays drew: no
           verdict on the entries, the unit held, never "failed" */
        notMade = true;
        snprintf(words, sizeof(words),
                 "not run: pipelines not made (%llu passes drew through vu_np_ps for want of "
                 "their entry's pipeline after %u replays that made them and %u draws of its "
                 "arms; %llu passes through the entries)",
                 (unsigned long long)r.kept[RD_VPM_UNMADE], r.rounds, r.tries,
                 (unsigned long long)total);
    } else if (r.drawn == 0u || total < 2u || r.kept[RD_VPM_TEXTURE] == 0u) {
        snprintf(words, sizeof(words),
                 "failed: not tested (%zu texels drawn, %llu passes through the entries, the "
                 "decal's refused %llu, not made %llu)",
                 r.drawn, (unsigned long long)total, (unsigned long long)r.kept[RD_VPM_TEXTURE],
                 (unsigned long long)r.kept[RD_VPM_UNMADE]);
    } else {
        pass = true;
        for (int i = 0; i < RD_VPM_ENTRIES; i++) {
            s_vpm.entryOk[i] = r.ent[i] != 0u;
        }
        char nd[400];
        vpmUndrawn(&r, nd, sizeof(nd));
        snprintf(words, sizeof(words),
                 "passed: the same bytes on %ux%u texels in %d arm%s, %zu drawn, the native draw "
                 "%s, passes %s, the decal's refused %llu, %s, its entries' pipelines made in %u "
                 "replays, in %.1f ms",
                 t->tw, t->th, arms, arms == 1 ? "" : "s", r.drawn, native ? "drawing" : "off", ew,
                 (unsigned long long)r.kept[RD_VPM_TEXTURE], nd, r.rounds, rd__now_ms() - t0);
    }
    rd__frame_free(&f);
    const uint32_t released = rd__pipeline_forget_since(pipeMark);
    for (int i = 0; i < VPM_MESHES; i++) {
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
        rd__vpm_shutdown(); /* held without its check: nothing of it on the device */
    }
    free(a);
    free(b);
    free(c);
    if (notMade) {
        vpmHeldNotRun(words);
        return;
    }
    if (pass || strncmp(words, "failed", 6) == 0) {
        unsigned long ok = 0;
        for (int i = 0; i < RD_VPM_ENTRIES; i++) {
            ok |= pass && s_vpm.entryOk[i] ? 1ul << i : 0ul;
        }
        snprintf(ckDetail, sizeof(ckDetail), "entries %lx", ok);
        rd__ckr_keep("vu pm", ckIn, pass, ckDetail);
    }
    vpmVerdict(pass, words);
}

/* a recorded verdict taken: the state the test leaves (its modules made, the entries that
   drew); false where the record's detail is not read (the test runs) */
static bool vpmRecorded(int v, const char *was, const char *detail)
{
    if (v == RD_CKR_FAILED) {
        vpmVerdict(false, was);
        return true;
    }
    unsigned long ok = 0;
    if (sscanf(detail, "entries %lx", &ok) != 1 || ok == 0) {
        return false;
    }
    if (!makeModules()) {
        rd__vpm_shutdown();
        return false;
    }
    for (int i = 0; i < RD_VPM_ENTRIES; i++) {
        s_vpm.entryOk[i] = (ok >> i) & 1ul;
    }
    vpmVerdict(true, was);
    return true;
}

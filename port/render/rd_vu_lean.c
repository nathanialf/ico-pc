/* rd_vu_lean.c: list 0's no-planes passes by lean pixel entries (rd_vu_lean.h
 * says what and why).
 *
 *   rd_vl_eligible     the gate, pure (rd_vu_lean_test calls it alone)
 *   rd__vl_pass        rd_replay_vu.c vuDraw: a pass of the set takes its
 *                      lean entry's pipeline once made
 *   rd__vl_selftest    the entries against vu_np_ps on the device, byte for
 *                      byte (the file's end)
 *
 * The modules are made here (rd__vl_init, from rd__lamps_init after
 * rd__gpu_init) into g_rd.fs[RD_FS_VU_LEAN] and [RD_FS_VU_LEAN_ND] with
 * dual-source blending, else g_rd.fsNoDual's (rd_pipeline.c pipelineDesc
 * takes the second for a key with gs.nodual), slots past the name table's
 * count (rd_internal.h RD_FS_SLOTS). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_vu_lean.h"
#include "rd_check_record.h" /* the self-test's verdict kept between starts */
#include "rd_l0_price.h"     /* the rc bench's list 0 price rows */
#include "rd_bench_pipes.h"  /* RD_BENCH_PIPES_FRESH, _CACHED: the diagnosis's */
#include "rd_check_apart.h"
#include "rd_ratecard.h"   /* rd_rc_stat: the middle of the timed replays */
#include "rd_check_diag.h" /* a failed check's passes and pipelines made again */
#include "rd_internal.h"
#include "rd_mesh.h"
#include "rd_native.h"
#include "rd_nodiscard.h"     /* RD_NODUAL_ON, the twins' queue */
#include "rd_onepass.h"       /* RD_NODUAL_ONEPASS */
#include "rd_start_checks.h"  /* rd__check_probe_begin: the two-way line's probes */
#include "rd_vu_compact.h"    /* rd__attempt_selftest_name: another start-up check runs */
#include "rd_vu_early.h"      /* the early twins of the entries with a discard */
#include "rd_vu_skin_check.h" /* rd__vu_prepass_selftest_running */
#include "shader_consts.h"
#include "shaders_gen.h"

/* ------------------------------------------------------------ the pure part */

int rd_vl_eligible(const RdVlPass *p, int *entry)
{
    if (entry) {
        *entry = -1;
    }
    /* vu_np_ps's plain build or its *_nodual pass (the one-pass blend's bit
       changes the blend state alone); not a destination read, nor a key the
       discard-free twins or the fast build took (the native draw takes
       their bits off: they read the planes) */
    const uint8_t nd = (uint8_t)(p->nodual & ~RD_NODUAL_ONEPASS);
    if (p->fs != RD_FS_VU_NP || (nd != 0u && nd != RD_NODUAL_ON) || p->dst != RHI_DST_READ_NONE) {
        return -1;
    }
    const uint32_t x = p->mode[0];
    /* the texture function (vu_texture_function_f): textured, MODULATE, TCC */
    const uint32_t tex = (uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_TCC_RGBA |
                         (p->skipDecal ? 0u : (uint32_t)ICO_DF_DECAL);
    if ((x & tex) != ((uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_TCC_RGBA)) {
        return RD_VL_TEXTURE;
    }
    /* vu_texa_expand_f's TEXFMT: RGBA32 (0) returns the texel as it is */
    if ((p->mode[1] >> 8) != 0u) {
        return RD_VL_TEXEL;
    }
    /* gs_sample's paths other than the sampler's own */
    if ((x & ((uint32_t)ICO_DF_GS_LOD | (uint32_t)ICO_DF_NEAREST |
              (uint32_t)ICO_DF_GS_BILINEAR_GRID)) != 0u) {
        return RD_VL_LEVELS;
    }
    /* vu_pixel_tests' DATE (and its DATM, DATE_DST words) */
    if ((x & ((uint32_t)ICO_DF_DATE | (uint32_t)ICO_DF_DATM | (uint32_t)ICO_DF_DATE_DST)) != 0u) {
        return RD_VL_DATE;
    }
    /* vu_pixel_tests' clip plane */
    if ((x & (uint32_t)ICO_DF_PLANE) != 0u) {
        return RD_VL_PLANE;
    }
    /* vu_uv: "g_scale.z != 0.0" its one read */
    if (p->scaleZ != 0.0f) {
        return RD_VL_CROP;
    }
    /* vu_dual_out_f's forms other than c0 = Cs, c1 = the As factor */
    if ((x & ((uint32_t)ICO_DF_PABE | (uint32_t)ICO_DF_FIX_FACTOR | (uint32_t)ICO_DF_PREMUL)) !=
        0u) {
        return RD_VL_BLEND;
    }
    /* the alpha test's form (gs_alpha_discard, mode.z = atst | ate << 8 |
       split << 16): off; or GREATER with the passing fragments kept (split
       1, or 0: AFAIL KEEP, the same discard) or the failing ones (split 2) */
    const uint32_t z = p->mode[2];
    int form;
    if ((z & 0x100u) == 0u) {
        /* no alpha test: the nd entry where the side band's flag is 0 at
           every pixel (a native draw of an exact command), else the s */
        form = p->exact ? RD_VL_FORM_ND : RD_VL_FORM_S;
    } else if ((z & 0xFFu) != 6u || ((z >> 16) & 3u) == 3u) {
        return RD_VL_TEST; /* ATST not GREATER (RD_ATST_GREATER 6) */
    } else {
        form = ((z >> 16) & 3u) == 2u ? RD_VL_FORM_B : RD_VL_FORM_A;
    }
    const int fba = (x & (uint32_t)ICO_DF_FBA) != 0u ? 1 : 0;
    int e = form * 2 + fba;
    if (nd != 0u) {
        /* the two-pass build: the role its DrawCB's words name, one module a
           role (common.hlsli ICO_VU_LEAN_ROLE): neither word the base
           slot's single pass, DF_NODUAL_FACTOR the colour pass's (the
           one-pass carry's too; FBA never read: one a form),
           DF_NODUAL_ALPHA_PASS the alpha pass's, whose RGB is not computed:
           only under a mask without R, G or B.  C1_DST is held 0 there. */
        const uint32_t fac = (uint32_t)ICO_DF_NODUAL_FACTOR;
        const uint32_t alp = (uint32_t)ICO_DF_NODUAL_ALPHA_PASS;
        if ((x & (uint32_t)ICO_DF_C1_DST) != 0u || (x & (fac | alp)) == (fac | alp) ||
            ((x & alp) != 0u && (p->mask & 7u) != 0u)) {
            return RD_VL_ROLE;
        }
        if ((x & fac) != 0u) {
            e = RD_VL_COL + form;
        } else if ((x & alp) != 0u) {
            e = RD_VL_ALP + e;
        }
    }
    if (entry) {
        *entry = e;
    }
    return RD_VL_ENTRY;
}

const char *rd_vl_reason_name(int why)
{
    static const char *const kNames[RD_VL_REASONS] = {"through an entry",
                                                      "texture",
                                                      "texel",
                                                      "levels",
                                                      "DATE",
                                                      "plane",
                                                      "crop",
                                                      "blend",
                                                      "alpha test",
                                                      "not made yet",
                                                      "its entry not tested",
                                                      "the nd entry off",
                                                      "two-pass role",
                                                      "its two-pass entry not made",
                                                      "the two-pass entries off"};
    return why >= 0 && why < RD_VL_REASONS ? kNames[why] : "?";
}

const char *rd_vl_entry_name(int entry)
{
    static const char *const kNames[RD_VL_ALL] = {
        "vu_np_lean_nd_ps",        "vu_np_lean_nd_fba_ps",     "vu_np_lean_s_ps",
        "vu_np_lean_s_fba_ps",     "vu_np_lean_a_ps",          "vu_np_lean_a_fba_ps",
        "vu_np_lean_b_ps",         "vu_np_lean_b_fba_ps",      "vu_np_lean_nd_col_ps",
        "vu_np_lean_s_col_ps",     "vu_np_lean_a_col_ps",      "vu_np_lean_b_col_ps",
        "vu_np_lean_nd_alp_ps",    "vu_np_lean_nd_fba_alp_ps", "vu_np_lean_s_alp_ps",
        "vu_np_lean_s_fba_alp_ps", "vu_np_lean_a_alp_ps",      "vu_np_lean_a_fba_alp_ps",
        "vu_np_lean_b_alp_ps",     "vu_np_lean_b_fba_alp_ps"};
    return entry >= 0 && entry < RD_VL_ALL ? kNames[entry] : "?";
}

int rd_vl_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_VU_LEAN"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    if (strcmp(e, "held") == 0) {
        return 3; /* held until the self-test, as the build's default */
    }
    if (strcmp(e, "leak") == 0) {
        return 4; /* the tests' mutant: taken during the other start-up checks */
    }
    return e[0] == '0' ? 0 : 1;
}

/* ------------------------------------------------------- the renderer's part */

enum { VL_OFF = 0, VL_HELD, VL_ON };

static struct {
    int env;
    long lost;
    int state;        /* VL_OFF, VL_HELD (until the self-test), VL_ON */
    bool forced;      /* ICO_RD_VU_LEAN=1: on without the self-test */
    int force;        /* the rc bench's rows: -1 none, 0 vu_np_ps, 2 the nd entries off */
    bool forceNoRole; /* the rc bench's row: two-pass passes on vu_np_ps_nodual */
    /* an entry drew in the self-test's replays (with dual-source blending
       where the device has it), and its two-pass module drew in a replay
       under the two-pass blend (the device's own, or the arm under
       g_rd.noDual set as the bench's rows set it) */
    bool entryOk[RD_VL_ALL];
    bool entryOkNd[RD_VL_ALL];
    bool ndMade;     /* the twenty two-pass modules made */
    bool ndArm;      /* the self-test's arm under the two-pass blend ran */
    bool ndOff;      /* a two-pass pipeline of them failed on a device with
                     dual-source blending: those off for the run alone */
    bool benchNd;    /* the rc bench's rows without dual-source blending run */
    char ndWhy[240]; /* that arm's verdict words */
    bool testing;    /* the self-test's on arm */
    bool holding;    /* the self-test's replays (both arms) */
    bool said[RD_VL_ALL];
    char why[1800]; /* the state's words for the lines */
    uint64_t entries[RD_VL_ALL], kept[RD_VL_REASONS];
    uint64_t selfEntries[RD_VL_ALL], selfKept[RD_VL_REASONS];
    /* passes through the entries while another start-up check drew (0
       unless the tests' mutant =leak): the line the order test reads */
    uint64_t otherTaken;
} s_vl = {.env = -1, .force = -1};

/* the 10 s block's counts (__atomic: the line runs on the window's thread) */
static struct {
    uint64_t entries[RD_VL_ALL], kept[RD_VL_REASONS], replays;
    uint64_t unmadePics; /* pictures with a pass not made yet */
    uint32_t unmadeAt;   /* the last such picture's replay */
} s_blk;

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

static void stateLine(void)
{
    /* without dual-source blending: the form it draws, so a release log of
       that device says it (no destination read; the carry is one pass) */
    const bool nd = g_rd.hasDevice && !rhi_limits()->dualSourceBlend;
    rd__log("vu lean: list 0's no-planes passes by lean entries (vu_np_lean_nd_ps without a "
            "discard and with early fragment tests, vu_np_lean_s_ps, vu_np_lean_a_ps and "
            "vu_np_lean_b_ps, each with its _fba form, one module a state%s): %s",
            nd ? "; no dual-source blending: their twenty _nodual role modules against "
                 "vu_np_ps_nodual, the single pass, the colour pass that is also the one-pass "
                 "blend's carry (one pass) and the alpha pass, no destination read"
               : "",
            s_vl.why);
}

void rd__vl_shutdown(void)
{
    s_vl.ndMade = false;
    for (int i = 0; i < RD_VL_ALL; i++) {
        const int fs = RD_FS_VU_LEAN_ND + i;
        if (g_rd.hasDevice && g_rd.fs[fs].id) {
            rhi_destroy_shader(g_rd.fs[fs]);
        }
        if (g_rd.hasDevice && g_rd.fsNoDual[fs].id) {
            rhi_destroy_shader(g_rd.fsNoDual[fs]);
        }
        g_rd.fs[fs] = (RhiShader){0};
        g_rd.fsNoDual[fs] = (RhiShader){0};
    }
}

/* the twenty two-pass modules (the eight's single pass, the four colour
   passes', the eight alpha passes'), into g_rd.fsNoDual; false (none kept)
   where one is missing */
static bool makeNoDual(void)
{
    if (s_vl.ndMade) {
        return true;
    }
    bool all = true;
    for (int i = 0; all && i < RD_VL_ALL; i++) {
        const int fs = RD_FS_VU_LEAN_ND + i;
        if (g_rd.fsNoDual[fs].id) {
            continue;
        }
        char n[64];
        snprintf(n, sizeof(n), "%s_nodual", rd_vl_entry_name(i));
        g_rd.fsNoDual[fs] = ico_find_shader(n) ? rd__make_shader(n) : (RhiShader){0};
        all = g_rd.fsNoDual[fs].id != 0;
    }
    if (!all) {
        for (int i = 0; i < RD_VL_ALL; i++) {
            const int fs = RD_FS_VU_LEAN_ND + i;
            if (g_rd.hasDevice && g_rd.fsNoDual[fs].id) {
                rhi_destroy_shader(g_rd.fsNoDual[fs]);
            }
            g_rd.fsNoDual[fs] = (RhiShader){0};
        }
    }
    s_vl.ndMade = all;
    return all;
}

/* the entries' modules: the eight dual-source builds where the device blends
   so, else the twenty two-pass ones (read from the device's limit: rd_core.c
   sets g_rd.noDual after rd__lamps_init); false (none kept) where one is
   missing */
static bool makeModules(void)
{
    const bool dual = rhi_limits()->dualSourceBlend;
    if (!dual) {
        const bool ok = makeNoDual();
        if (!ok) {
            rd__vl_shutdown();
        }
        return ok;
    }
    bool all = true;
    for (int i = 0; all && i < RD_VL_ENTRIES; i++) {
        const int fs = RD_FS_VU_LEAN_ND + i;
        if (g_rd.fs[fs].id) {
            continue;
        }
        const char *n = rd_vl_entry_name(i);
        g_rd.fs[fs] = ico_find_shader(n) ? rd__make_shader(n) : (RhiShader){0};
        all = g_rd.fs[fs].id != 0;
    }
    if (!all) {
        rd__vl_shutdown();
    }
    return all;
}

void rd__vl_init(void)
{
    rd__vl_shutdown(); /* a renderer made again without a shutdown */
    const int force = s_vl.force;
    memset(&s_vl, 0, sizeof(s_vl));
    memset(&s_blk, 0, sizeof(s_blk));
    s_vl.force = force;
    s_vl.env = rd_vl_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_vl.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_vl.lost = s_vl.lost > 0 ? s_vl.lost : 0;
    const bool asked = s_vl.env >= 1 || (s_vl.env < 0 && RD_VU_LEAN_DEFAULT);
    if (s_vl.lost > 0) {
        s_vl.state = VL_OFF;
        snprintf(s_vl.why, sizeof(s_vl.why),
                 "off for this start: the loss ladder, %ld start%s in a row before this one lost "
                 "the graphics device or hung its driver, ICO_LOSS_ROW %ld, nothing written to "
                 "the settings",
                 s_vl.lost, s_vl.lost == 1 ? "" : "s", s_vl.lost);
    } else if (!asked) {
        s_vl.state = VL_OFF;
        snprintf(s_vl.why, sizeof(s_vl.why), "off (%s)",
                 s_vl.env == 0 ? "ICO_RD_VU_LEAN=0" : "RD_VU_LEAN_DEFAULT 0");
    } else if (!g_rd.hasDevice) {
        s_vl.state = VL_OFF;
        snprintf(s_vl.why, sizeof(s_vl.why), "off (no device)");
    } else if (!rd__vu_np_made() || (rhi_limits()->dualSourceBlend && !g_rd.fs[RD_FS_VU_NP].id)) {
        /* vu_np_ps made in neither build (no pass for them), or a device
           with dual-source blending without its dual-source build.  Without
           the feature only vu_np_ps_nodual is made (rd_pixel_plan.c
           rd__vu_np_made): its passes are the two-pass ones, which the
           twenty two-pass modules take (makeModules), the one-pass blend's
           carry among them (the colour role's module, one pass) */
        s_vl.state = VL_OFF;
        snprintf(s_vl.why, sizeof(s_vl.why), "off (vu_np_ps not loaded: no pass for them)");
    } else if (s_vl.env == 1 || s_vl.env == 4) {
        /* the tests' words that need the modules now: =1 (on without the
           self-test) and =leak (the mutant) */
        if (!makeModules()) {
            s_vl.state = VL_OFF;
            snprintf(s_vl.why, sizeof(s_vl.why), "off (its modules not in the shader table)");
        } else if (s_vl.env == 1) {
            s_vl.state = VL_ON;
            s_vl.forced = true;
            /* the two-pass modules too on a device with dual-source blending
               (the bench's rows in the tests: rd_nodual_bench_ab) */
            const bool nd = makeNoDual();
            for (int i = 0; i < RD_VL_ALL; i++) {
                s_vl.entryOk[i] = true;
                s_vl.entryOkNd[i] = nd;
            }
            snprintf(s_vl.why, sizeof(s_vl.why),
                     "on (ICO_RD_VU_LEAN=1, the tests: no self-test, its pipelines made at the "
                     "next replay's start)");
        } else {
            s_vl.state = VL_HELD;
            snprintf(s_vl.why, sizeof(s_vl.why),
                     "held until its start-up self-test passes (ICO_RD_VU_LEAN=leak, the tests' "
                     "mutant: the entries taken during the other start-up checks)");
        }
    } else {
        /* held: nothing of it exists on the device (no module, no pipeline,
           no pass changed) until its own self-test, after the native draw's
           check has given its verdict */
        s_vl.state = VL_HELD;
        snprintf(s_vl.why, sizeof(s_vl.why),
                 "held until its start-up self-test passes (%s; its modules made there, after "
                 "the native draw's check)",
                 s_vl.env == 2   ? "ICO_RD_VU_LEAN=sabotage"
                 : s_vl.env == 3 ? "ICO_RD_VU_LEAN=held"
                                 : "the build's default");
    }
    stateLine();
}

bool rd__vl_on(void)
{
    return s_vl.state == VL_ON || s_vl.testing;
}

bool rd__vl_key_is_lean(uint8_t fs)
{
    return fs >= RD_FS_VU_LEAN_ND && fs < RD_FS_VU_LEAN_ND + RD_VL_ALL;
}

/* entry e is a discard-free (nd) form's: the base nd pair, the colour
   pass's nd, the alpha pass's nd pair */
static bool isNd(int e)
{
    return e < 2 || e == RD_VL_COL || e == RD_VL_ALP || e == RD_VL_ALP + 1;
}

/* the s form's entry of the same role and FBA as nd entry e */
static int ndToS(int e)
{
    return e == RD_VL_COL ? RD_VL_COL + RD_VL_FORM_S : e + 2;
}

/* a pass through entry e (>= 0), or kept for reason why (e < 0) */
static void count(int e, int why)
{
    if (!s_vl.holding && rd__vez_self()) {
        return; /* the early twins' start-up check (rd_vu_early.c): not play's */
    }
    if (s_vl.holding) {
        if (e >= 0) {
            s_vl.selfEntries[e]++;
        } else {
            s_vl.selfKept[why]++;
        }
        return;
    }
    if (e < 0) {
        s_vl.kept[why]++;
        blkAdd(&s_blk.kept[why], 1);
        const uint32_t at = __atomic_load_n(&s_blk.unmadeAt, __ATOMIC_RELAXED);
        if (why == RD_VL_UNMADE && at != g_rd.replayCounter) {
            __atomic_store_n(&s_blk.unmadeAt, g_rd.replayCounter, __ATOMIC_RELAXED);
            blkAdd(&s_blk.unmadePics, 1); /* a picture with a pass not made yet */
        }
        return;
    }
    s_vl.entries[e]++;
    blkAdd(&s_blk.entries[e], 1);
    if (!s_vl.said[e]) {
        s_vl.said[e] = true;
        rd__log("vu lean: a pass of a VU draw drawn by %s%s%s, frame %u (reported once an entry)",
                rd_vl_entry_name(e), g_rd.noDual ? "_nodual" : "",
                isNd(e) ? " (no discard, early fragment tests)" : "", g_rd.replayCounter);
    }
}

/* a start-up check other than this unit's own draws now */
static bool otherCheckRuns(void)
{
    /* (the early twins' check holds the native draw for its reference arm
       and draws its passes through these entries, rd_vu_early.c) */
    return rd__attempt_selftest_name() != NULL || rd__vu_prepass_selftest_running() ||
           (rd__native_self() != 0 && !rd__vez_self());
}

/* nodual: the pass is drawn by the entry's two-pass module (the key's
   gs.nodual): on a device with dual-source blending only where the
   self-test's arm under the two-pass blend tested it */
static bool entryUsable(int e, bool nodual)
{
    if (nodual) {
        return s_vl.ndMade && !s_vl.ndOff && (s_vl.forced || s_vl.testing || s_vl.entryOkNd[e]);
    }
    return s_vl.forced || s_vl.testing || s_vl.entryOk[e];
}

void rd__vl_pass(RdPipeKeyInt *key, RhiPipeline *pipe, IcoDrawCB *cb, bool exact, uint32_t tris)
{
    (void)tris;
    /* a failed check's diagnosis (rd_check_diag.h): every VU pass of a
       recorded replay, as given, then as bound below */
    const int rec = rd__cdiag_pass(key, *pipe, cb);
    /* another start-up check's replays (the VU pre-pass's, the native
       draw's, the depth-first split's, any attempt's): no pass of theirs is
       ever turned, whatever this unit's state (the rule: no other path draws
       in a path's start-up check); the tests' mutant =leak alone breaks it,
       so the order test sees a leak counted */
    const bool other = !s_vl.holding && otherCheckRuns();
    if (other && s_vl.env != 4) {
        return;
    }
    if (s_vl.state != VL_ON && !s_vl.holding && !other) {
        return; /* held or off: nothing asked, nothing counted */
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
    in.skipDecal = s_vl.env == 2;
    int e = -1;
    const int v = rd_vl_eligible(&in, &e);
    if (v < 0 || (s_vl.holding && !s_vl.testing)) {
        return; /* not vu_np_ps's, or the self-test's off arm */
    }
    if (other) {
        /* the mutant: the entry's pipeline made at once, the pass turned */
        if (v != RD_VL_ENTRY || gathering) {
            return;
        }
        RdPipeKeyInt t = *key;
        t.fs = (uint8_t)(RD_FS_VU_LEAN_ND + e);
        const RhiPipeline tp = rd__get_pipeline(&t);
        if (tp.id) {
            *key = t;
            *pipe = tp;
            rd__cdiag_pass_bound(rec, key, *pipe);
            s_vl.otherTaken++;
        }
        return;
    }
    if (v != RD_VL_ENTRY) {
        count(-1, v);
        return;
    }
    if (s_vl.force == 0) {
        return; /* the rc bench's row: vu_np_ps for every pass */
    }
    const bool nodual = key->gs.nodual != 0u;
    if (nodual && s_vl.forceNoRole && !s_vl.holding) {
        count(-1, RD_VL_OFF_ROLE); /* the rc bench's row: vu_np_ps_nodual */
        return;
    }
    if (nodual && !s_vl.ndMade) {
        /* a two-pass pass with no two-pass module made (a device with
           dual-source blending: the bench's rows, outside the self-test's
           arm): vu_np_ps_nodual, never the dual-source module */
        count(-1, RD_VL_NODUAL);
        return;
    }
    if (isNd(e) && (s_vl.force == 2 || !entryUsable(e, nodual))) {
        /* the nd entry off (the rc bench's row) or not tested: the s entry
           of the same role and FBA draws the pass (its side band's discard
           keeps nothing back where the flag is 0) */
        count(-1, s_vl.force == 2 ? RD_VL_OFF_ND : RD_VL_UNTESTED);
        e = ndToS(e);
    }
    if (!entryUsable(e, nodual)) {
        /* a device with dual-source blending whose arm under the two-pass
           blend did not run (not a release candidate): not made there */
        count(-1, nodual && !s_vl.ndArm && rhi_limits()->dualSourceBlend ? RD_VL_NODUAL
                                                                         : RD_VL_UNTESTED);
        return;
    }
    RdPipeKeyInt t = *key;
    t.fs = (uint8_t)(RD_FS_VU_LEAN_ND + e);
    const RhiPipeline tp = rd__pipeline_twin(&t); /* made, or asked for in the background */
    if (!tp.id || gathering) {
        count(-1, RD_VL_UNMADE);
        rd__vez_ask_lean(&t, e, s_vl.holding); /* its early twin's key asked for with it */
        return;
    }
    *key = t;
    *pipe = tp;
    count(e, 0);
    /* the s, a and b forms with no depth or stencil written: their early
       twins (rd_vu_early.h) */
    rd__vez_pass_lean(key, pipe, e, s_vl.holding);
    /* the rc bench's list 0 price rows (rd_l0_price.h): the entry bound turned to its price
       entry with the row's word, where a row is in force and no start-up check holds */
    if (!s_vl.holding) {
        rd__l0p_pass(key, pipe, cb);
    }
    rd__cdiag_pass_bound(rec, key, *pipe);
}

void rd__vl_replay_begin(void)
{
    rd__cdiag_replay_begin(); /* a recorded replay's passes from none (rd_check_diag.h) */
    if (!s_vl.holding) {
        blkAdd(&s_blk.replays, 1);
    }
    if ((s_vl.forced || (s_vl.benchNd && s_vl.ndMade)) && s_vl.state == VL_ON && g_rd.hasDevice) {
        /* the tests' =1, or the rc bench's rows without dual-source blending
           (their two-pass pipelines asked for in the replay before: the
           bench's untimed replay and warm-ups): made now, waited for */
        rd__pipeline_twin_tick(true);
    }
}

void rd__vl_fault(const char *what)
{
    if (s_vl.state == VL_OFF) {
        return;
    }
    s_vl.state = VL_OFF;
    snprintf(s_vl.why, sizeof(s_vl.why), "off for the run: %.280s", what ? what : "?");
    stateLine();
}

void rd__vl_fault_of(bool nodual, const char *what)
{
    if (nodual && g_rd.hasDevice && rhi_limits()->dualSourceBlend) {
        /* a two-pass pipeline on a device that draws with dual-source
           blending (the bench's rows): those entries off for the run, the
           dual-source ones as they are */
        if (!s_vl.ndOff) {
            s_vl.ndOff = true;
            rd__log("vu lean: its two-pass entries off for the run (the bench's rows draw "
                    "vu_np_ps_nodual): %.280s",
                    what ? what : "?");
        }
        return;
    }
    rd__vl_fault(what);
}

void rd__vl_force(int v)
{
    s_vl.force = v < 0 ? -1 : v;
}

void rd__vl_force_nodual_off(bool off)
{
    s_vl.forceNoRole = off;
}

void rd__vl_bench_nodual(bool on)
{
    s_vl.benchNd = on;
}

bool rd__vl_nodual_can(void)
{
    if (s_vl.state != VL_ON || !s_vl.ndMade || s_vl.ndOff) {
        return false;
    }
    for (int i = 0; i < RD_VL_ALL; i++) {
        if (s_vl.forced || s_vl.entryOkNd[i]) {
            return true;
        }
    }
    return false;
}

bool rd__vl_bench_can(bool nd)
{
    const bool a = s_vl.entryOk[2 * RD_VL_FORM_A] || s_vl.entryOk[2 * RD_VL_FORM_A + 1];
    const bool n = s_vl.entryOk[0] && s_vl.entryOk[2 * RD_VL_FORM_S];
    return s_vl.state == VL_ON && (nd ? n : a || n);
}

void rd__vl_counts(uint64_t entries[RD_VL_ALL], uint64_t kept[RD_VL_REASONS])
{
    memcpy(entries, s_vl.entries, sizeof(s_vl.entries));
    memcpy(kept, s_vl.kept, sizeof(s_vl.kept));
}

/* the kept reasons with a count, ", "-joined ("none" where none) */
static void keptText(const uint64_t *k, char *out, size_t cap)
{
    size_t at = 0;
    out[0] = '\0';
    for (int i = RD_VL_TEXTURE; i < RD_VL_REASONS; i++) {
        if (!k[i]) {
            continue;
        }
        const int m = snprintf(out + at, cap - at, "%s%s %llu", at ? ", " : "",
                               rd_vl_reason_name(i), (unsigned long long)k[i]);
        if (m < 0 || (size_t)m >= cap - at) {
            break;
        }
        at += (size_t)m;
    }
    if (at == 0u) {
        snprintf(out, cap, "none");
    }
}

/* the entries' counts "nd N, nd_fba N, s N, ..." (scaled by 1 / d), then,
   where a two-pass role entry drew, ", two-pass roles: col_nd N, ...,
   alp_b_fba N" */
static void entriesText(const uint64_t *e, double d, char *out, size_t cap)
{
    static const char *const kShort[RD_VL_ALL] = {
        "nd",    "nd_fba",    "s",     "s_fba",     "a",     "a_fba",    "b",
        "b_fba", "col_nd",    "col_s", "col_a",     "col_b", "alp_nd",   "alp_nd_fba",
        "alp_s", "alp_s_fba", "alp_a", "alp_a_fba", "alp_b", "alp_b_fba"};
    uint64_t roles = 0;
    for (int i = RD_VL_ENTRIES; i < RD_VL_ALL; i++) {
        roles += e[i];
    }
    const int n = roles != 0u ? RD_VL_ALL : RD_VL_ENTRIES;
    size_t at = 0;
    out[0] = '\0';
    for (int i = 0; i < n; i++) {
        const int m = snprintf(out + at, cap - at, "%s%s %.1f",
                               i == RD_VL_ENTRIES ? ", two-pass roles: " : (i ? ", " : ""),
                               kShort[i], (double)e[i] / d);
        if (m < 0 || (size_t)m >= cap - at) {
            break;
        }
        at += (size_t)m;
    }
}

void rd__vl_line(void)
{
    uint64_t e[RD_VL_ALL], k[RD_VL_REASONS];
    for (int i = 0; i < RD_VL_ALL; i++) {
        e[i] = __atomic_exchange_n(&s_blk.entries[i], 0, __ATOMIC_RELAXED);
    }
    for (int i = 0; i < RD_VL_REASONS; i++) {
        k[i] = __atomic_exchange_n(&s_blk.kept[i], 0, __ATOMIC_RELAXED);
    }
    const uint64_t n = __atomic_exchange_n(&s_blk.replays, 0, __ATOMIC_RELAXED);
    const uint64_t unmadePics = __atomic_exchange_n(&s_blk.unmadePics, 0, __ATOMIC_RELAXED);
    const uint32_t unmadeLast = __atomic_load_n(&s_blk.unmadeAt, __ATOMIC_RELAXED);
    if (s_vl.state != VL_ON || n == 0u) {
        return;
    }
    char kept[448], ent[512], late[96] = "";
    keptText(k, kept, sizeof(kept));
    entriesText(e, (double)n, ent, sizeof(ent));
    if (unmadePics != 0u) {
        /* how long the background queue left them on vu_np_ps */
        snprintf(late, sizeof(late), " | a pass not made yet in %llu pictures, the last replay %u",
                 (unsigned long long)unmadePics, unmadeLast);
    }
    fprintf(stderr,
            "window: vu lean: passes a picture through the lean entries over %llu replays: %s | "
            "kept on vu_np_ps or moved (passes): %s%s\n",
            (unsigned long long)n, ent, kept, late);
}

int rd__vl_stats_text(char *out, size_t cap)
{
    char kept[448], ent[512];
    keptText(s_vl.kept, kept, sizeof(kept));
    entriesText(s_vl.entries, 1.0, ent, sizeof(ent));
    uint64_t total = 0;
    for (int i = 0; i < RD_VL_ALL; i++) {
        total += s_vl.entries[i];
    }
    return snprintf(out, cap,
                    "vu lean: %s | %llu passes through the lean entries: %s | kept on vu_np_ps or "
                    "moved: %s | %llu during the other start-up checks",
                    s_vl.why, (unsigned long long)total, ent, kept,
                    (unsigned long long)s_vl.otherTaken);
}

/* ------------------------------------------------------------ the self-test
 * A frame of its own on SCENE at its real size and scale (the fast pixel
 * build's form, rd_fastps_selftest.c): SCENE cleared, Z GEQUAL with the Z
 * write, Gouraud, list 0's world state (MODULATE TCC, linear, REPEAT, an
 * 8 x 8 RGBA32 texture of random colours whose alphas lie in 0..128);
 * prelit meshes of two triangles at code 34, each in a cell of its own:
 *   opaque   ABE off, no alpha test (vu_np_lean_nd_ps where the native draw
 *            takes it: an exact command, else vu_np_lean_ps)
 *   split    ATE GREATER 0x60 AFAIL FB_ONLY: the texels' As on both sides,
 *            its two passes through vu_np_lean_ps
 *   lerp     (Cs - Cd) As + Cd, no alpha test
 *   fba      opaque with FBA
 *   splitfba the split with FBA
 *   decal    DECAL: the CPU must refuse it (texture)
 * then the depth probe: an untextured quad over every cell at GS Z 0 with
 * the Z write off, drawn only where the depth is still the clear's, so a
 * depth one arm wrote and the other did not shows in the colours.  The
 * frame is drawn in two arms: by the native draw where it is on (its own
 * check passed: its self-test word 2; the exact commands' nd entries), then
 * with it held (the reference's no-planes passes at a fractional scale: the
 * s entries).  Each arm replayed with the entries and without them (their
 * pipelines gathered and made first), SCENE read whole each time: the
 * bytes the same in every arm, at least two passes through the entries,
 * the decal and the probe refused, the picture not the clear; an entry that
 * drew nothing is not used in play (an nd pass then takes the s entry, an
 * s pass not tested keeps vu_np_ps).  ICO_RD_VU_LEAN=sabotage: the rule does not
 * look at DECAL, the decal case draws through the lean entry (which reads
 * MODULATE) and the pictures differ. */
enum { VL_OPAQUE, VL_SPLIT, VL_LERP, VL_FBA, VL_SPLIT_FBA, VL_DECAL, VL_PROBE, VL_CASES };

#define VL_VERTS 6
#define VL_HALF 12.0f

static float vlBits(uint32_t u)
{
    float f;
    memcpy(&f, &u, 4);
    return f;
}

static void vlQw(float *d, float x, float y, float z, float w)
{
    d[0] = x;
    d[1] = y;
    d[2] = z;
    d[3] = w;
}

static float vlCellX(int c)
{
    return 2048.0f + 40.0f * ((float)c - 2.0f);
}

static RdTex vlTexture(void)
{
    uint8_t px[8 * 8 * 4];
    for (uint32_t i = 0; i < sizeof(px); i++) {
        uint32_t x = i * 2654435761u + 0x2F6B1C35u;
        x ^= x >> 15;
        x *= 2246822519u;
        x ^= x >> 13;
        px[i] = (uint8_t)(x >> 24);
        if (i % 4u == 3u) {
            px[i] = (uint8_t)(px[i] % 129u);
        }
    }
    return rd_create_texture_src(8, 8, px, RD_TEXSRC_RGBA32, "rd vu lean self-test");
}

static RdMesh vlMesh(int c)
{
    static float q[1 + VL_VERTS * RD_VU_QW_PRELIT][4];
    static const float kCorner[VL_VERTS][2] = {{-1, -1}, {1, -1}, {-1, 1},
                                               {1, -1},  {1, 1},  {-1, 1}};
    vlQw(q[0], vlBits(0x8000u | VL_VERTS), vlBits(0x30064000u), vlBits(0x512u), 0);
    uint32_t at = 1;
    const bool probe = c == VL_PROBE;
    for (int v = 0; v < VL_VERTS; v++) {
        const float hx = probe ? 120.0f : VL_HALF, hy = probe ? 20.0f : VL_HALF;
        const float gx = (probe ? 2048.0f : vlCellX(c)) + hx * kCorner[v][0];
        const float gy = 2048.0f + hy * kCorner[v][1];
        const float z = probe ? 1.0f : 2.0f; /* GS X = 2048 + 16 x / z */
        vlQw(q[at++], (gx - 2048.0f) * z / 16.0f, (gy - 2048.0f) * z / 16.0f, z, 1.0f);
        vlQw(q[at++], kCorner[v][0] > 0.0f ? 2.0f : 0.0f, kCorner[v][1] > 0.0f ? 2.0f : 0.0f, 1.0f,
             v % 3 == 0 ? 0.0f : 1.0f);
        vlQw(q[at++], probe ? 30.0f : (float)(60 + 23 * c + 9 * v), (float)(200 - 15 * v),
             probe ? 240.0f : (float)(90 + 13 * c), 127.0f);
    }
    const RdVuBatchDesc batch = {0, 0, 0};
    const RdVuMeshDesc d = {(const float (*)[4])q,
                            at,
                            RD_VU_QW_PRELIT,
                            1,
                            &batch,
                            0,
                            "rd vu lean self-test",
                            NULL,
                            0,
                            0};
    return rd_create_vu_mesh(&d);
}

/* the fast pixel build's self-test's VU memory (rd_fastps_selftest.c
   sceneBlock: h = (16 x + 2048 z, 16 y + 2048 z, 3145728 (z - 1), z)) */
static void vlBlock(RdVuBlock *b)
{
    float (*m)[4] = b->mem;
    memset(b, 0, sizeof(*b));
    vlQw(m[0], 0, 0, 0, 1);
    vlQw(m[1], 4095, 4095, 0, 16777215);
    vlQw(m[3], vlBits(0x8000u), vlBits(0x302EC000u), vlBits(0x512u), 0);
    vlQw(m[4], 16, 0, 0, 0);
    vlQw(m[5], 0, 16, 0, 0);
    vlQw(m[6], 2048, 2048, 3145728, 1);
    vlQw(m[7], 0, 0, -3145728, 0);
    vlQw(m[8], 1024, 0, 0, 0);
    vlQw(m[9], 0, 1024, 0, 0);
    vlQw(m[10], 0, 0, 1048576, 0);
    vlQw(m[11], 2048, 2048, 1048576, 1);
    for (int i = 0; i < 4; i++) {
        m[12 + i][i] = 1.0f;
        m[24 + i][i] = 1.0f;
    }
    memcpy(m[16], m[4], 4 * sizeof(m[0]));
    vlQw(m[20], 0.015625f, 0, 0, 0);
    vlQw(m[21], 0, 0.015625f, 0, 0);
    vlQw(m[22], 0, 0, 2, 1);
    vlQw(m[23], 0, 0, -3, 0);
}

static bool vlPushMesh(RdFrame *f, RdMesh mesh, uint32_t key)
{
    uint8_t buf[sizeof(RdVuPayload) + sizeof(RdVuBlock)];
    RdVuPayload p;
    RdVuBlock vu;
    memset(&p, 0, sizeof(p));
    p.code = 34;
    p.clip = RD_VU_CLIP_NONE;
    p.prog = RD_PROG_PRELIT;
    p.batchCount = 1;
    p.qwPerVertex = RD_VU_QW_PRELIT;
    vlBlock(&vu);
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

/* a case's state: blend (abe, mode), FBA, the texture (tex.id 0: off) and
   its function, linear, REPEAT */
static bool vlState(RdFrame *f, bool abe, uint8_t fba, RdTex tex, uint8_t texFn)
{
    RdCmd *b = rd__st_push(f, 0, RDC_BLEND);
    if (!b) {
        return false;
    }
    b->b[0] = RD_BLEND_LERP_AS;
    b->b[1] = 0x80;
    b->b[2] = abe ? 1u : 0u;
    if (!rd__st_push1(f, 0, RDC_FBA, fba)) {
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
    c->u[0] = 0;
    c = rd__st_push(f, 0, RDC_WRAP);
    if (!c) {
        return false;
    }
    c->b[0] = RD_WRAP_REPEAT;
    c->b[1] = RD_WRAP_REPEAT;
    return true;
}

/* ATE GREATER 0x60 AFAIL FB_ONLY, ZTE, ZTST GEQUAL: list 0's world */
#define VL_TEST_WORLD 0x5160Du

static bool vlFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h, const RdMesh *mesh,
                    RdTex tex, bool probe)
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
    ok = ok && c && rd__st_test(f, 0, RD_TEST_Z_GEQUAL) &&
         rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_ON) && rd__st_push1(f, 0, RDC_PABE, 0) &&
         rd__st_push1(f, 0, RDC_COLCLAMP, 1) && rd__st_push1(f, 0, RDC_SHADE, 1) &&
         rd__st_push1(f, 0, RDC_TEXA, RD_TEXA_80_80);
    const RdTex none = {0};
    for (int k = 0; ok && k < VL_PROBE; k++) {
        switch (k) {
        case VL_OPAQUE:
            ok = vlState(f, false, 0, tex, RD_TEXFN_MODULATE);
            break;
        case VL_SPLIT:
            ok = vlState(f, false, 0, tex, RD_TEXFN_MODULATE) && rd__st_test(f, 0, VL_TEST_WORLD);
            break;
        case VL_LERP:
            ok = rd__st_test(f, 0, RD_TEST_Z_GEQUAL) && vlState(f, true, 0, tex, RD_TEXFN_MODULATE);
            break;
        case VL_FBA:
            ok = vlState(f, false, 1, tex, RD_TEXFN_MODULATE);
            break;
        case VL_SPLIT_FBA:
            ok = vlState(f, false, 1, tex, RD_TEXFN_MODULATE) && rd__st_test(f, 0, VL_TEST_WORLD);
            break;
        default: /* VL_DECAL */
            ok = rd__st_test(f, 0, RD_TEST_Z_GEQUAL) && vlState(f, false, 0, tex, RD_TEXFN_DECAL);
            break;
        }
        ok = ok && vlPushMesh(f, mesh[k], (uint32_t)k + 1u);
    }
    /* the depth probe: untextured, no blend, Z write off, GS Z 0 (left out
       of the diagnosis's frame: the cells as drawn) */
    ok = ok && vlState(f, false, 0, none, RD_TEXFN_MODULATE) &&
         rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_OFF) &&
         (!probe || vlPushMesh(f, mesh[VL_PROBE], (uint32_t)VL_PROBE + 1u));
    return ok;
}

static bool vlReplayRead(const RdFrame *f, RdTargetRec *t, uint8_t *px, size_t size)
{
    if (!rd__replay_frame(f, 0, false) || rhi_device_lost()) {
        return false;
    }
    return rd__read_rhi_texture(t->color, &t->colorState, t->tw, t->th, px, size) &&
           !rhi_device_lost();
}

/* the frame's pipelines made before its compared replays: the ordinary
   ones gathered and made on the workers, the lean ones by play's own path
   (asked for at a pass's DrawCB once the pass's own pipeline is made,
   queued) and the twins' queue made at once, waited for
   (rd__pipeline_twin_make_all), until a replay queues none (VL_MAKE_ROUNDS
   at most): every pipeline the compared replays bind is made before they
   draw.  The replays it took into *rounds */
#define VL_MAKE_ROUNDS 4

static void vlGatherAll(const RdFrame *f, uint32_t *rounds)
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
    for (int round = 0; round < VL_MAKE_ROUNDS && !rhi_device_lost(); round++) {
        (void)rd__replay_frame(f, 0, false);
        rhi_wait_idle();
        (*rounds)++;
        if (rd__pipeline_twin_queued() == 0u) {
            break; /* this replay bound nothing not made */
        }
        (void)rd__pipeline_twin_make_all();
    }
}

static void vlVerdict(bool pass, const char *words)
{
    if (pass) {
        s_vl.state = VL_ON;
        snprintf(s_vl.why, sizeof(s_vl.why), "on (self-test %s)", words);
    } else {
        s_vl.state = VL_OFF;
        for (int i = 0; i < RD_VL_ALL; i++) {
            s_vl.entryOk[i] = false;
            s_vl.entryOkNd[i] = false;
        }
        snprintf(s_vl.why, sizeof(s_vl.why), "off for the run (self-test %s)", words);
    }
    stateLine();
    /* the order's line (the tests' rd_vu_lean_order): the passes this unit
       turned while another start-up check drew, 0 but under the mutant */
    rd__log("vu lean: %llu passes through the entries during the other start-up checks (the "
            "native draw's among them)",
            (unsigned long long)s_vl.otherTaken);
}

/* the check could not get its pipelines (rd__vl_selftest: its entries' keys
   made at once and its arms drawn a second time, and a replay still bound
   one not made): held, as before it ran, its modules released, its verdict
   left to the next start's checks; never "failed", never off for the run
   for it */
static void vlHeldNotRun(const char *words)
{
    rd__vl_shutdown();
    s_vl.state = VL_HELD;
    for (int i = 0; i < RD_VL_ALL; i++) {
        s_vl.entryOk[i] = false;
        s_vl.entryOkNd[i] = false;
    }
    snprintf(s_vl.why, sizeof(s_vl.why),
             "held (self-test %s; tried again at the next start: nothing turned until it passes)",
             words);
    stateLine();
    rd__log("vu lean: %llu passes through the entries during the other start-up checks (the "
            "native draw's among them)",
            (unsigned long long)s_vl.otherTaken);
}

void rd__vl_selftest_skip(const char *why)
{
    if (s_vl.state != VL_HELD) {
        return; /* off, or on without the self-test (=1): nothing to decide */
    }
    char w[240];
    snprintf(w, sizeof(w), "not run: %s", why ? why : "?");
    vlVerdict(false, w);
}

/* the case whose cell holds texel i of SCENE t (GS X 2048 + 40 (c - 2),
   12 either side), or "outside the cells" */
static const char *vlCaseAt(const RdTargetRec *t, size_t i)
{
    static const char *const kCase[VL_CASES] = {"opaque",         "split", "lerp", "fba",
                                                "split with FBA", "decal", "probe"};
    const double gx =
        2048.0 - (double)t->w / 2.0 + ((double)(i % t->tw) + 0.5) * (double)t->w / (double)t->tw;
    for (int c = 0; c < VL_PROBE; c++) {
        const double d = gx - (double)vlCellX(c);
        if (d >= -(double)VL_HALF && d <= (double)VL_HALF) {
            return kCase[c];
        }
    }
    return "outside the cells";
}

/* the frame drawn in its arms, each without the entries, with them, without
   again (rd__vl_selftest): the results */
typedef struct VlRun {
    bool okA, okB, okC;
    size_t differ, first, drawn, unsteady;
    int badArm;
    uint64_t ent[RD_VL_ALL], kept[RD_VL_REASONS];
    uint32_t rounds; /* the replays that made its entries' pipelines (vlGatherAll) */
    uint32_t tries;  /* its arms drawn (twice: a pass not made the first time) */
} VlRun;

/* ------------------------------------------- a failed arm's diagnosis
 * (rd_check_diag.h): the arm's passes with the entries and without, the
 * first differing texel's two values in the frame drawn again without the
 * depth probe (the cell as drawn: the clear's colour where nothing was
 * drawn), and the frame without the entries again through pipelines made
 * again without the driver's cache and through it, each held to the
 * picture with the entries.  On a failure only; the arm's state (the native
 * draw's word) as the arm left it. */
static struct {
    const RdMesh *mesh; /* the self-test's meshes and texture (rd__vl_selftest) */
    RdTex tex;
    uint32_t scene;
    bool said; /* once a run: the two-pass arm's failure after it says nothing */
} s_vlDiag;

typedef struct VlDiagCtx {
    const RdFrame *f;
    RdTargetRec *t;
    bool with; /* the entries (the self-test's on arm) */
} VlDiagCtx;

static bool vlDiagReplay(void *ctx, uint8_t *px, size_t size)
{
    const VlDiagCtx *d = (const VlDiagCtx *)ctx;
    s_vl.holding = true;
    s_vl.testing = d->with;
    const bool ok = vlReplayRead(d->f, d->t, px, size);
    s_vl.testing = false;
    s_vl.holding = false;
    return ok;
}

static uint64_t vlApart(const uint8_t *x, const uint8_t *y, size_t size)
{
    uint64_t n = 0;
    for (size_t i = 0; i + 3u < size; i += 4u) {
        n += memcmp(x + i, y + i, 4u) != 0 ? 1u : 0u;
    }
    return n;
}

/* how far apart the two pictures are (rd_check_apart.h), and the frame with
 * its blend off, with the entries and without: 0 texels apart there says the
 * same numbers go into the blend, so a difference in the lerp cell is the
 * device's blend of them, and each texel's source gives the exact sum */
#define VL_PRICE 5 /* replays each way */

static void vlApartLine(const RdFrame *f, RdTargetRec *t, const uint8_t *a, const uint8_t *b,
                        size_t size, const char *armName)
{
    static const uint8_t kClear[4] = {0x20, 0x30, 0x40, 0x80}; /* vlFrame's */
    uint8_t *on = malloc(size), *off = malloc(size);
    static RdFrame g;
    bool drawn = false;
    if (on && off && vlFrame(&g, s_vlDiag.scene, t->w, t->h, s_vlDiag.mesh, s_vlDiag.tex, false)) {
        RdCmdList *l = &g.lists[0];
        for (uint32_t i = 0; i < l->count; i++) {
            if (l->cmds[i].type == RDC_BLEND) {
                l->cmds[i].b[2] = 0; /* ABE */
            }
        }
        VlDiagCtx cOn = {&g, t, true}, cOff = {&g, t, false};
        drawn = vlDiagReplay(&cOn, on, size) && vlDiagReplay(&cOff, off, size);
    }
    rd__frame_free(&g);
    /* the lerp cell's columns (vlCaseAt's rule) */
    uint32_t x0 = t->tw, x1 = 0;
    for (uint32_t x = 0; x < t->tw; x++) {
        if (strcmp(vlCaseAt(t, x), "lerp") == 0) {
            x0 = x < x0 ? x : x0;
            x1 = x + 1u;
        }
    }
    static char words[1400];
    RdCheckApart ap;
    (void)rd_check_apart_text(a, b, drawn ? off : NULL, kClear, t->tw, t->th, x0, x1, &ap, words,
                              sizeof(words));
    if (drawn) {
        rd__log("vu lean: self-test failed in the %s arm: apart: %s | with the frame's blend off "
                "%llu texels apart with the entries and without (0: the same numbers go into the "
                "blend, and the device's blend of them is what differs)",
                armName, words, (unsigned long long)vlApart(on, off, size));
    } else {
        rd__log("vu lean: self-test failed in the %s arm: apart: %s | the frame with its blend off "
                "not drawn",
                armName, words);
    }
    /* what the entries would save: the same frame's GPU time with them and
       without, in turn */
    if (drawn && rhi_timestamps_supported() && rd__perf_list_stamps_on()) {
        uint32_t id[2][VL_PRICE];
        double ms[2][VL_PRICE];
        uint32_t n[2] = {0, 0};
        bool ok = true;
        VlDiagCtx cx = {f, t, false};
        for (int k = 0; ok && k < 2 * VL_PRICE; k++) {
            cx.with = (k & 1) != 0;
            ok = vlDiagReplay(&cx, on, size);
            id[k & 1][k / 2] = g_rdPerf.replay;
        }
        cx.with = false;
        for (int k = 0; ok && k < RHI_FRAMES_IN_FLIGHT; k++) {
            ok = vlDiagReplay(&cx, on, size); /* the last ones' stamps come in */
        }
        for (int k = 0; ok && k < 2 * VL_PRICE; k++) {
            double v;
            if (rd__perf_gpu_ms_of(id[k & 1][k / 2], &v) && v > 0.0) {
                ms[k & 1][n[k & 1]++] = v;
            }
        }
        if (n[0] != 0u && n[1] != 0u) {
            rd__log("vu lean: the check's frame takes %.3f ms of the GPU with the entries, %.3f ms "
                    "without (the middle of %u and %u replays in turn): what they would save here",
                    rd_rc_stat(ms[1], n[1]).med, rd_rc_stat(ms[0], n[0]).med, n[1], n[0]);
        } else {
            rd__log("vu lean: the check's frame gave no GPU time: what the entries would save is "
                    "not known");
        }
    }
    free(on);
    free(off);
}

static void vlDiagnose(const RdFrame *f, RdTargetRec *t, const uint8_t *a, const uint8_t *b,
                       uint8_t *c, size_t size, const VlRun *r, bool nativeArm)
{
    if (s_vlDiag.said || s_vlDiag.mesh == NULL) {
        return;
    }
    s_vlDiag.said = true;
    const char *armName = nativeArm ? "native" : "reference";
    char cmp[256];
    rd__cdiag_compare_text(1, 2, cmp, sizeof(cmp));
    static char with[16384], without[16384];
    rd__cdiag_passes_text(1, with, sizeof(with));
    rd__cdiag_passes_text(2, without, sizeof(without));
    rd__log("vu lean: self-test failed in the %s arm: its replays' passes with the entries and "
            "without: %s | with: %s | without: %s",
            armName, cmp, with, without);
    vlApartLine(f, t, a, b, size, armName);
    /* the cells as drawn: the frame without the probe, both ways */
    char cells[320];
    static RdFrame g;
    const size_t at = r->first;
    if (vlFrame(&g, s_vlDiag.scene, t->w, t->h, s_vlDiag.mesh, s_vlDiag.tex, false)) {
        VlDiagCtx on = {&g, t, true}, off = {&g, t, false};
        uint8_t x[4] = {0}, y[4] = {0};
        const bool okX = vlDiagReplay(&on, c, size);
        if (okX) {
            memcpy(x, c + at, 4);
        }
        const bool okY = okX && vlDiagReplay(&off, c, size);
        if (okY) {
            memcpy(y, c + at, 4);
        }
        if (okY) {
            snprintf(cells, sizeof(cells),
                     "without the depth probe texel %zu is %02X%02X%02X%02X with the entries, "
                     "%02X%02X%02X%02X without (the clear 20304080: a texel at the clear's was "
                     "not drawn; drawn here and the probe's colour with it: drawn without its "
                     "depth)",
                     at / 4u, x[0], x[1], x[2], x[3], y[0], y[1], y[2], y[3]);
        } else {
            snprintf(cells, sizeof(cells), "without the depth probe: not run (a replay failed)");
        }
    } else {
        snprintf(cells, sizeof(cells), "without the depth probe: not run (its frame not built)");
    }
    rd__frame_free(&g);
    /* the frame without the entries again with its own pipelines (none
       turned), after the frame without the probe: the same picture as the
       arm's without (0 from it) says the pipelines made again are what
       differ below; another says a replay after another frame draws it
       otherwise, whatever its pipelines */
    VlDiagCtx off = {f, t, false};
    char own[192];
    if (vlDiagReplay(&off, c, size)) {
        snprintf(own, sizeof(own),
                 "with its own pipelines (after the frame without the probe): %llu from the "
                 "picture with the entries, %llu from the one without",
                 (unsigned long long)vlApart(c, a, size), (unsigned long long)vlApart(c, b, size));
    } else {
        snprintf(own, sizeof(own), "with its own pipelines: not run (a replay failed)");
    }
    /* the frame without the entries again through pipelines made again */
    char fresh[320], cached[320];
    for (int m = 0; m < 2; m++) {
        uint64_t differ = 0, turned = 0;
        uint32_t made = 0, failed = 0;
        const int mode = m == 0 ? RD_BENCH_PIPES_FRESH : RD_BENCH_PIPES_CACHED;
        const bool ran = rd__cdiag_remade(mode, vlDiagReplay, &off, c, a, size, &differ, &turned,
                                          &made, &failed);
        char *w = m == 0 ? fresh : cached;
        const size_t cap = m == 0 ? sizeof(fresh) : sizeof(cached);
        rd__cdiag_remade_text(m == 0, ran, differ, size / 4u, turned, made, failed,
                              "the picture with the entries", w, cap);
        if (ran) {
            const size_t at2 = strlen(w);
            snprintf(w + at2, cap - at2, ", %llu from the one without",
                     (unsigned long long)vlApart(c, b, size));
        }
    }
    rd__cdiag_remade_end();
    rd__log("vu lean: self-test failed in the %s arm: %zu of %ux%u texels apart, the first at "
            "texel %zu: %s | the frame without the entries again %s | %s | %s",
            armName, r->differ, t->tw, t->th, at / 4u, cells, own, fresh, cached);
}

static void vlArms(const RdFrame *f, RdTargetRec *t, uint8_t *a, uint8_t *b, uint8_t *c,
                   size_t size, bool native, VlRun *r)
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
        s_vl.holding = true;
        s_vl.testing = true; /* the on arm's keys gathered and made first */
        vlGatherAll(f, &r->rounds);
        /* without the entries (vu_np_ps), with them, without again: the
           same draws three times after every pipeline is made, so a frame
           that does not give its own bytes twice is told apart from an
           entry that differs */
        s_vl.testing = false;
        r->okC = vlReplayRead(f, t, c, size);
        s_vl.testing = true;
        memset(s_vl.selfEntries, 0, sizeof(s_vl.selfEntries));
        memset(s_vl.selfKept, 0, sizeof(s_vl.selfKept));
        rd__cdiag_record(true); /* the two replays' passes (rd_check_diag.h) */
        r->okA = r->okC && vlReplayRead(f, t, a, size); /* with the entries */
        rd__cdiag_keep(1);
        s_vl.testing = false;
        r->okB = r->okA && vlReplayRead(f, t, b, size); /* without: vu_np_ps */
        rd__cdiag_keep(2);
        rd__cdiag_record(false);
        s_vl.holding = false;
        for (int i = 0; i < RD_VL_ALL; i++) {
            r->ent[i] += s_vl.selfEntries[i];
        }
        for (int i = 0; i < RD_VL_REASONS; i++) {
            r->kept[i] += s_vl.selfKept[i];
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
            /* what the arm drew, said before its word is put back */
            vlDiagnose(f, t, a, b, c, size, r, native && arm == 0);
            break;
        }
    }
    if (native) {
        rd__native_self_set(nativeSelf);
    }
}

/* the passes through each entry of run r, ", "-joined (the twenty where
   any role entry drew, the eight else), and their total */
static uint64_t vlEntryWords(const VlRun *r, char *ew, size_t cap)
{
    uint64_t total = 0, roles = 0;
    for (int i = 0; i < RD_VL_ALL; i++) {
        total += r->ent[i];
        roles += i >= RD_VL_ENTRIES ? r->ent[i] : 0u;
    }
    const int n = roles != 0u ? RD_VL_ALL : RD_VL_ENTRIES;
    size_t at = 0;
    ew[0] = '\0';
    for (int i = 0; i < n; i++) {
        const int m = snprintf(ew + at, cap - at, "%s%s%s %llu", i ? ", " : "", rd_vl_entry_name(i),
                               i >= RD_VL_ENTRIES || g_rd.noDual ? "_nodual" : "",
                               (unsigned long long)r->ent[i]);
        if (m < 0 || (size_t)m >= cap - at) {
            break;
        }
        at += (size_t)m;
    }
    return total;
}

/* the arm under the two-pass blend on a device with dual-source blending
   (a release candidate, or the tests' ICO_RD_VU_LEAN_NODUAL=1): the frame's
   arms again with g_rd.noDual on (as the bench's rows set it), the twenty two-pass
   modules against vu_np_ps_nodual byte for byte, for the bench's rows alone
   (rd_nodual_bench.h); its verdict decides the two-pass entries
   (entryOkNd), never the dual-source ones */
static void vlNoDualArm(const RdFrame *f, RdTargetRec *t, uint8_t *a, uint8_t *b, uint8_t *c,
                        size_t size, bool native)
{
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
    const bool rc = true;
#else
    const bool rc = false;
#endif
    const char *e = getenv("ICO_RD_VU_LEAN_NODUAL"); /* the tests only: no config key */
    if (!(rc || (e && e[0] == '1')) || !g_rd.hasDevice || !rhi_limits()->dualSourceBlend ||
        g_rd.noDual || s_vl.state != VL_ON || g_rd.dstMode != RD_BLEND_EXACT_OFF) {
        return;
    }
    const double t0 = rd__now_ms();
    s_vl.ndArm = true;
    if (!makeNoDual()) {
        snprintf(s_vl.ndWhy, sizeof(s_vl.ndWhy), "not run: its modules not in the shader table");
    } else {
        /* the bench's rows' switch (rd_nodual_bench.c), not rd_set_no_dual:
           no "two-pass fallback" line for a start-up check */
        g_rd.noDual = true;
        VlRun r;
        vlArms(f, t, a, b, c, size, native, &r);
        g_rd.noDual = false;
        char ew[1024];
        const uint64_t total = vlEntryWords(&r, ew, sizeof(ew));
        uint64_t roles = 0;
        for (int i = RD_VL_ENTRIES; i < RD_VL_ALL; i++) {
            roles += r.ent[i];
        }
        if (!r.okA || !r.okB || !r.okC) {
            snprintf(s_vl.ndWhy, sizeof(s_vl.ndWhy), "not run: %s",
                     rhi_device_lost() ? "the device was lost in its replays"
                                       : "a replay or the readback failed");
        } else if (r.unsteady != 0u) {
            snprintf(s_vl.ndWhy, sizeof(s_vl.ndWhy),
                     "not tested: its frame drawn twice without the entries gave %zu texels apart",
                     r.unsteady);
        } else if (r.differ != 0u) {
            snprintf(s_vl.ndWhy, sizeof(s_vl.ndWhy),
                     "failed: %zu of %ux%u texels differ in the %s arm, the first in the %s cell",
                     r.differ, t->tw, t->th, native && r.badArm == 0 ? "native" : "reference",
                     vlCaseAt(t, r.first / 4u));
        } else if (roles == 0u || r.drawn == 0u || r.kept[RD_VL_UNMADE] != 0u) {
            snprintf(s_vl.ndWhy, sizeof(s_vl.ndWhy),
                     "failed: not tested (%zu texels drawn, %llu passes through the two-pass role "
                     "entries, not made %llu)",
                     r.drawn, (unsigned long long)roles, (unsigned long long)r.kept[RD_VL_UNMADE]);
        } else {
            for (int i = 0; i < RD_VL_ALL; i++) {
                s_vl.entryOkNd[i] = r.ent[i] != 0u;
            }
            snprintf(s_vl.ndWhy, sizeof(s_vl.ndWhy), "passed: the same bytes, %llu passes",
                     (unsigned long long)total);
        }
        rd__log("vu lean: two-pass arm (the bench's rows without dual-source blending alone; the "
                "dual-source entries as their own arms decided): %s; passes %s (in %.1f ms)",
                s_vl.ndWhy, ew, rd__now_ms() - t0);
    }
}

static bool vlRecorded(int v, const char *was, const char *detail);

void rd__vl_selftest(RdTargetRec *t)
{
    if (!g_rd.inited || !g_rd.hasDevice || s_vl.state != VL_HELD) {
        return; /* off, or forced on: nothing to check */
    }
    if (t == NULL || !t->color.id || !t->withDepth || t->format != RHI_FMT_RGBA8_UNORM) {
        rd__vl_selftest_skip("no SCENE target with a depth to run it on");
        return;
    }
    /* the record (rd_check_record.h): SCENE's size and scale, the blend's form and every unit its
       frame draws through before it (rd__ckr_vu_inputs); its detail the entries that drew (the
       two-pass arm's too, a release candidate's) */
    char ckIn[400], ckWas[120], ckDetail[96];
    rd__ckr_vu_inputs(ckIn, sizeof(ckIn));
    const int ckRec =
        rd__ckr_take("vu lean", ckIn, ckWas, sizeof(ckWas), ckDetail, sizeof(ckDetail));
    if (ckRec != RD_CKR_RUN && vlRecorded(ckRec, ckWas, ckDetail)) {
        return;
    }
    const double t0 = rd__now_ms();
    RdMesh mesh[VL_CASES];
    bool meshes = true;
    for (int i = 0; i < VL_CASES; i++) {
        mesh[i] = vlMesh(i);
        meshes = meshes && mesh[i].id;
    }
    const RdTex tex = vlTexture();
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    const size_t size = (size_t)t->tw * t->th * 4u;
    uint8_t *a = malloc(size), *b = malloc(size), *c = malloc(size);
    static RdFrame f;
    /* its modules made here, after every check that runs before it (the
       native draw's among them): nothing of it existed on the device before.
       The two-pass blend forced on a device with dual-source blending
       (ICO_RD_NO_DUAL=1, the tests' word; g_rd.noDual is set by now): every
       pass of the check's frame is a two-pass one, so its twenty two-pass
       modules too (makeModules reads the device's limit and made the eight
       alone, and the check drew no pass through an entry: "not tested") */
    const bool made = makeModules() && (!g_rd.noDual || makeNoDual());
    const bool built =
        made && meshes && tex.id && a && b && c && vlFrame(&f, scene, t->w, t->h, mesh, tex, true);
    /* the diagnosis's frame without the probe, built on a failure alone */
    s_vlDiag.mesh = mesh;
    s_vlDiag.tex = tex;
    s_vlDiag.scene = scene;
    const uint32_t pipeMark = rd__pipeline_mark();
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true;
    /* the native draw draws the frame where it is on for the run (its own
       check passed), though a self-test runs (rd_native_selftest.c's word 2),
       then held (1: the reference's passes) */
    const bool native = rd_native_draw_on() && !rd__native_held();
    const int arms = native ? 2 : 1;
    memset(s_vl.selfEntries, 0, sizeof(s_vl.selfEntries));
    memset(s_vl.selfKept, 0, sizeof(s_vl.selfKept));
    VlRun r;
    memset(&r, 0, sizeof(r));
    r.badArm = -1;
    if (built) {
        vlArms(&f, t, a, b, c, size, native, &r);
        r.tries = 1;
        if (r.okA && r.okB && r.okC && r.differ == 0u && r.unsteady == 0u &&
            r.kept[RD_VL_UNMADE] != 0u && !rhi_device_lost()) {
            /* a pass drew through vu_np_ps for want of its entry's pipeline:
               the queue made at once, the arms drawn again (never a verdict
               on a replay that bound a pipeline not made) */
            (void)rd__pipeline_twin_make_all();
            vlArms(&f, t, a, b, c, size, native, &r);
            r.tries = 2;
        }
    }
    const bool okA = r.okA, okB = r.okB, okC = r.okC;
    const size_t differ = r.differ, first = r.first, drawn = r.drawn, unsteady = r.unsteady;
    const int badArm = r.badArm;
    const uint64_t *ent = r.ent, *kept = r.kept;
    g_rd.msaaBlocked = wasBlocked;
    rd__pipeline_twin_forget_queued(); /* its frame's keys */
    char words[1600];
    if (!built || !okA || !okB || !okC) {
        s_vlDiag.mesh = NULL;
        rd__frame_free(&f);
        (void)rd__pipeline_forget_since(pipeMark);
        for (int i = 0; i < VL_CASES; i++) {
            if (mesh[i].id) {
                rd_destroy_vu_mesh(mesh[i]);
            }
        }
        if (tex.id) {
            rd_destroy_texture(tex);
        }
        t->clearPending = 1;
        snprintf(words, sizeof(words), "not run: %s",
                 !made               ? "its modules not in the shader table"
                 : !built            ? "its frame could not be built"
                 : rhi_device_lost() ? "the device was lost in its replays"
                                     : "a replay or the readback failed");
        free(a);
        free(b);
        free(c);
        vlVerdict(false, words);
        return;
    }
    char ew[1024];
    const uint64_t total = vlEntryWords(&r, ew, sizeof(ew));
    bool pass = false, notMade = false;
    if (unsteady != 0u) {
        snprintf(words, sizeof(words),
                 "not tested: its frame drawn twice without the entries gave %zu of %ux%u texels "
                 "apart in the %s arm (the frame does not give its own bytes again: no verdict on "
                 "the entries)",
                 unsteady, t->tw, t->th, native && badArm == 0 ? "native" : "reference");
    } else if (differ != 0u) {
        const uint8_t *x = a + first, *y = b + first;
        snprintf(words, sizeof(words),
                 "failed: %zu of %ux%u texels differ in the %s arm, the first at texel %zu (the "
                 "%s): %02X%02X%02X%02X for %02X%02X%02X%02X, %llu passes through the entries%s",
                 differ, t->tw, t->th, native && badArm == 0 ? "native" : "reference", first / 4u,
                 vlCaseAt(t, first / 4u), x[0], x[1], x[2], x[3], y[0], y[1], y[2], y[3],
                 (unsigned long long)total, s_vl.env == 2 ? ", ICO_RD_VU_LEAN=sabotage" : "");
    } else if (total == 0u && kept[RD_VL_TEXTURE] == 0u && kept[RD_VL_UNMADE] == 0u) {
        snprintf(words, sizeof(words),
                 "not run: no vu_np_ps pass in its frame (the native draw %s, SCENE at %gx%g): "
                 "no pass of play takes them here",
                 native ? "drawing" : "off", (double)t->sx, (double)t->sy);
    } else if (kept[RD_VL_UNMADE] != 0u) {
        /* the entries' pipelines not made when the replays drew: no
           verdict on the entries, the unit held, never "failed" */
        notMade = true;
        snprintf(words, sizeof(words),
                 "not run: pipelines not made (%llu passes drew through vu_np_ps for want of "
                 "their entry's pipeline after %u replays that made them and %u draws of its "
                 "arms; %llu passes through the entries)",
                 (unsigned long long)kept[RD_VL_UNMADE], r.rounds, r.tries,
                 (unsigned long long)total);
    } else if (drawn == 0u || total < 2u || kept[RD_VL_TEXTURE] < 2u) {
        snprintf(words, sizeof(words),
                 "failed: not tested (%zu texels drawn, %llu passes through the entries, the "
                 "texture's refused %llu, not made %llu)",
                 drawn, (unsigned long long)total, (unsigned long long)kept[RD_VL_TEXTURE],
                 (unsigned long long)kept[RD_VL_UNMADE]);
    } else {
        pass = true;
        /* an entry that drew nothing: not used in play; on a device without
           dual-source blending the replays drew the two-pass modules */
        for (int i = 0; i < RD_VL_ALL; i++) {
            s_vl.entryOk[i] = ent[i] != 0u;
            s_vl.entryOkNd[i] = g_rd.noDual && ent[i] != 0u;
        }
        snprintf(words, sizeof(words),
                 "passed: the same bytes on %ux%u texels in %d arm%s, %zu drawn, the native draw "
                 "%s, passes %s, the texture's refused %llu, its entries' pipelines made in %u "
                 "replays, in %.1f ms",
                 t->tw, t->th, arms, arms == 1 ? "" : "s", drawn, native ? "drawing" : "off", ew,
                 (unsigned long long)kept[RD_VL_TEXTURE], r.rounds, rd__now_ms() - t0);
    }
    if (pass) {
        s_vl.state = VL_ON; /* the two-pass arm's passes asked as play's */
        vlNoDualArm(&f, t, a, b, c, size, native);
    }
    free(c);
    rd__pipeline_twin_forget_queued(); /* the two-pass arm's keys */
    s_vlDiag.mesh = NULL;
    rd__frame_free(&f);
    const uint32_t released = rd__pipeline_forget_since(pipeMark);
    for (int i = 0; i < VL_CASES; i++) {
        if (mesh[i].id) {
            rd_destroy_vu_mesh(mesh[i]);
        }
    }
    if (tex.id) {
        rd_destroy_texture(tex);
    }
    t->clearPending = 1; /* the next replay starts SCENE from its clear */
    if (pass) {
        const size_t at = strlen(words);
        snprintf(words + at, sizeof(words) - at, ", its %u pipelines released", (unsigned)released);
    }
    if (notMade) {
        vlHeldNotRun(words);
    } else {
        if (pass || strncmp(words, "failed", 6) == 0) {
            unsigned long ok = 0, nd = 0;
            for (int i = 0; i < RD_VL_ALL; i++) {
                ok |= pass && s_vl.entryOk[i] ? 1ul << i : 0ul;
                nd |= pass && s_vl.entryOkNd[i] ? 1ul << i : 0ul;
            }
            snprintf(ckDetail, sizeof(ckDetail), "entries %lx two-pass %lx arm %d", ok, nd,
                     s_vl.ndArm ? 1 : 0);
            rd__ckr_keep("vu lean", ckIn, pass, ckDetail);
        }
        vlVerdict(pass, words);
    }
    free(a);
    free(b);
}

/* a recorded verdict taken: the state the test leaves (its modules made, the entries that drew;
   the two-pass arm's verdict where a release candidate's test ran it); false where the record's
   detail is not read (the test runs) */
static bool vlRecorded(int v, const char *was, const char *detail)
{
    if (v == RD_CKR_FAILED) {
        vlVerdict(false, was);
        return true;
    }
    unsigned long ok = 0, nd = 0;
    int arm = 0;
    if (sscanf(detail, "entries %lx two-pass %lx arm %d", &ok, &nd, &arm) != 3 || ok == 0) {
        return false;
    }
    if (!makeModules() || (g_rd.noDual && !makeNoDual()) || (nd != 0 && !makeNoDual())) {
        rd__vl_shutdown();
        return false;
    }
    for (int i = 0; i < RD_VL_ALL; i++) {
        s_vl.entryOk[i] = (ok >> i) & 1ul;
        s_vl.entryOkNd[i] = (nd >> i) & 1ul;
    }
    s_vl.ndArm = arm != 0;
    if (s_vl.ndArm) {
        snprintf(s_vl.ndWhy, sizeof(s_vl.ndWhy), "%s (its two-pass arm %s)", was,
                 nd != 0 ? "passed" : "not passed");
    }
    char words[200];
    snprintf(words, sizeof(words), "%s", was);
    vlVerdict(true, words);
    return true;
}

/* ------------------------------------------------------- the two-way line
 * Before the native draw's own start-up check (rd_vuprepass_selftest.c), in a
 * release candidate or under the tests' ICO_RD_VU_LEAN_TWOWAY=1, where this
 * unit is asked (held): the native draw's check drawn and judged twice
 * without giving its verdict (rd__native_selftest_probe), first as this
 * unit stands held (nothing of it on the device), then with its eight
 * modules made, as a held unit made them at its init in the builds before
 * (rc39: the native draw's check failed with the unit asked, passed with it
 * not asked in rc40); the modules released after, so the native draw's own
 * check runs on the state play has.  One line names both verdicts, so a
 * phone run says whether the modules' existence changes the check. */
void rd__vl_twoway(struct RdTargetRec *t)
{
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
    const bool rc = true;
#else
    const bool rc = false;
#endif
    const char *e = getenv("ICO_RD_VU_LEAN_TWOWAY"); /* the tests only: no config key */
    if (!(rc || (e && e[0] == '1')) || s_vl.state != VL_HELD || !g_rd.hasDevice ||
        !rd_native_draw_on() || !rd__native_held()) {
        return;
    }
    static char bare[640], made[640];
    const double t0 = rd__now_ms();
    /* each probe is the native draw's check drawn in its turn (rd_start_checks.h
       rd__check_probe_begin): what it makes and draws is its own, a lean entry
       taken meanwhile is a lean draw during the native draw's check */
    rd__check_probe_begin(RD_CHECK_NATIVE);
    const bool okBare = rd__native_selftest_probe(t, bare, sizeof(bare));
    rd__check_probe_end();
    const bool built = makeModules();
    rd__check_probe_begin(RD_CHECK_NATIVE);
    const bool okMade = built && rd__native_selftest_probe(t, made, sizeof(made));
    rd__check_probe_end();
    if (!built) {
        snprintf(made, sizeof(made), "not run (its modules not in the shader table)");
    }
    rd__vl_shutdown(); /* released: the native draw's own check sees none of them */
    const bool same = okBare && okMade && strcmp(bare, made) == 0;
    rd__log("vu lean: two-way: the native draw's start-up check drawn before its own run with this "
            "unit held, %s | without its modules made: %s | with its eight modules made: %s "
            "(in %.1f ms; the modules released)",
            same ? "the same words both ways" : "the words differ", bare, made, rd__now_ms() - t0);
}

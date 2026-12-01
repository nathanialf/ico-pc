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
#include "rd_internal.h"
#include "rd_mesh.h"
#include "rd_native.h"
#include "rd_nodiscard.h"     /* RD_NODUAL_ON, the twins' queue */
#include "rd_onepass.h"       /* RD_NODUAL_ONEPASS */
#include "rd_vu_compact.h"    /* rd__attempt_selftest_name: another start-up check runs */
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
    if (entry) {
        *entry = form * 2 + ((x & (uint32_t)ICO_DF_FBA) != 0u ? 1 : 0);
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
                                                      "the nd entry off"};
    return why >= 0 && why < RD_VL_REASONS ? kNames[why] : "?";
}

const char *rd_vl_entry_name(int entry)
{
    static const char *const kNames[RD_VL_ENTRIES] = {
        "vu_np_lean_nd_ps", "vu_np_lean_nd_fba_ps", "vu_np_lean_s_ps", "vu_np_lean_s_fba_ps",
        "vu_np_lean_a_ps",  "vu_np_lean_a_fba_ps",  "vu_np_lean_b_ps", "vu_np_lean_b_fba_ps"};
    return entry >= 0 && entry < RD_VL_ENTRIES ? kNames[entry] : "?";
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
    int state;   /* VL_OFF, VL_HELD (until the self-test), VL_ON */
    bool forced; /* ICO_RD_VU_LEAN=1: on without the self-test */
    int force;   /* the rc bench's rows: -1 none, 0 vu_np_ps, 2 the nd entries off */
    bool entryOk[RD_VL_ENTRIES];
    bool testing; /* the self-test's on arm */
    bool holding; /* the self-test's replays (both arms) */
    bool said[RD_VL_ENTRIES];
    char why[720]; /* the state's words for the lines */
    uint64_t entries[RD_VL_ENTRIES], kept[RD_VL_REASONS];
    uint64_t selfEntries[RD_VL_ENTRIES], selfKept[RD_VL_REASONS];
    /* passes through the entries while another start-up check drew (0
       unless the tests' mutant =leak): the line the order test reads */
    uint64_t otherTaken;
} s_vl = {.env = -1, .force = -1};

/* the 10 s block's counts (__atomic: the line runs on the window's thread) */
static struct {
    uint64_t entries[RD_VL_ENTRIES], kept[RD_VL_REASONS], replays;
} s_blk;

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

static void stateLine(void)
{
    rd__log("vu lean: list 0's no-planes passes by lean entries (vu_np_lean_nd_ps without a "
            "discard and with early fragment tests, vu_np_lean_s_ps, vu_np_lean_a_ps and "
            "vu_np_lean_b_ps, each with its _fba form, one module a state): %s",
            s_vl.why);
}

void rd__vl_shutdown(void)
{
    for (int i = 0; i < RD_VL_ENTRIES; i++) {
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

/* the eight entries' modules: the dual-source builds where the device blends
   so, else the _nodual ones (read from the device's limit: rd_core.c sets
   g_rd.noDual after rd__lamps_init); false (none kept) where one is missing */
static bool makeModules(void)
{
    const bool dual = rhi_limits()->dualSourceBlend;
    bool all = true;
    for (int i = 0; all && i < RD_VL_ENTRIES; i++) {
        const int fs = RD_FS_VU_LEAN_ND + i;
        if ((dual ? g_rd.fs[fs] : g_rd.fsNoDual[fs]).id) {
            continue;
        }
        char n[64];
        snprintf(n, sizeof(n), "%s%s", rd_vl_entry_name(i), dual ? "" : "_nodual");
        RhiShader m = ico_find_shader(n) ? rd__make_shader(n) : (RhiShader){0};
        if (dual) {
            g_rd.fs[fs] = m;
        } else {
            g_rd.fsNoDual[fs] = m;
        }
        all = m.id != 0;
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
    } else if (!g_rd.fs[RD_FS_VU_NP].id) {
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
            for (int i = 0; i < RD_VL_ENTRIES; i++) {
                s_vl.entryOk[i] = true;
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
    return fs >= RD_FS_VU_LEAN_ND && fs < RD_FS_VU_LEAN_ND + RD_VL_ENTRIES;
}

/* a pass through entry e (>= 0), or kept for reason why (e < 0) */
static void count(int e, int why)
{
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
        return;
    }
    s_vl.entries[e]++;
    blkAdd(&s_blk.entries[e], 1);
    if (!s_vl.said[e]) {
        s_vl.said[e] = true;
        rd__log("vu lean: a pass of a VU draw drawn by %s%s, frame %u (reported once an entry)",
                rd_vl_entry_name(e), e < 2 ? " (no discard, early fragment tests)" : "",
                g_rd.replayCounter);
    }
}

/* a start-up check other than this unit's own draws now */
static bool otherCheckRuns(void)
{
    return rd__attempt_selftest_name() != NULL || rd__vu_prepass_selftest_running() ||
           rd__native_self() != 0;
}

static bool entryUsable(int e)
{
    return s_vl.forced || s_vl.testing || s_vl.entryOk[e];
}

void rd__vl_pass(RdPipeKeyInt *key, RhiPipeline *pipe, const IcoDrawCB *cb, bool exact,
                 uint32_t tris)
{
    (void)tris;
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
    if (e < 2 && (s_vl.force == 2 || !entryUsable(e))) {
        /* the nd entry off (the rc bench's row) or not tested: the s entry
           of the same FBA draws the pass (its side band's discard keeps
           nothing back where the flag is 0) */
        count(-1, s_vl.force == 2 ? RD_VL_OFF_ND : RD_VL_UNTESTED);
        e += 2;
    }
    if (!entryUsable(e)) {
        count(-1, RD_VL_UNTESTED);
        return;
    }
    RdPipeKeyInt t = *key;
    t.fs = (uint8_t)(RD_FS_VU_LEAN_ND + e);
    const RhiPipeline tp = rd__pipeline_twin(&t); /* made, or asked for in the background */
    if (!tp.id || gathering) {
        count(-1, RD_VL_UNMADE);
        return;
    }
    *key = t;
    *pipe = tp;
    count(e, 0);
}

void rd__vl_replay_begin(void)
{
    if (!s_vl.holding) {
        blkAdd(&s_blk.replays, 1);
    }
    if (s_vl.forced && s_vl.state == VL_ON && g_rd.hasDevice) {
        rd__pipeline_twin_tick(true); /* the tests' =1: made now, waited for */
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

void rd__vl_force(int v)
{
    s_vl.force = v < 0 ? -1 : v;
}

bool rd__vl_bench_can(bool nd)
{
    const bool a = s_vl.entryOk[2 * RD_VL_FORM_A] || s_vl.entryOk[2 * RD_VL_FORM_A + 1];
    const bool n = s_vl.entryOk[0] && s_vl.entryOk[2 * RD_VL_FORM_S];
    return s_vl.state == VL_ON && (nd ? n : a || n);
}

void rd__vl_counts(uint64_t entries[RD_VL_ENTRIES], uint64_t kept[RD_VL_REASONS])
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

/* the entries' counts "nd N, nd_fba N, s N, ..." (scaled by 1 / d) */
static void entriesText(const uint64_t *e, double d, char *out, size_t cap)
{
    static const char *const kShort[RD_VL_ENTRIES] = {"nd", "nd_fba", "s", "s_fba",
                                                      "a",  "a_fba",  "b", "b_fba"};
    size_t at = 0;
    out[0] = '\0';
    for (int i = 0; i < RD_VL_ENTRIES; i++) {
        const int m =
            snprintf(out + at, cap - at, "%s%s %.1f", i ? ", " : "", kShort[i], (double)e[i] / d);
        if (m < 0 || (size_t)m >= cap - at) {
            break;
        }
        at += (size_t)m;
    }
}

void rd__vl_line(void)
{
    uint64_t e[RD_VL_ENTRIES], k[RD_VL_REASONS];
    for (int i = 0; i < RD_VL_ENTRIES; i++) {
        e[i] = __atomic_exchange_n(&s_blk.entries[i], 0, __ATOMIC_RELAXED);
    }
    for (int i = 0; i < RD_VL_REASONS; i++) {
        k[i] = __atomic_exchange_n(&s_blk.kept[i], 0, __ATOMIC_RELAXED);
    }
    const uint64_t n = __atomic_exchange_n(&s_blk.replays, 0, __ATOMIC_RELAXED);
    if (s_vl.state != VL_ON || n == 0u) {
        return;
    }
    char kept[384], ent[256];
    keptText(k, kept, sizeof(kept));
    entriesText(e, (double)n, ent, sizeof(ent));
    fprintf(stderr,
            "window: vu lean: passes a picture through the lean entries over %llu replays: %s | "
            "kept on vu_np_ps or moved (passes): %s\n",
            (unsigned long long)n, ent, kept);
}

int rd__vl_stats_text(char *out, size_t cap)
{
    char kept[384], ent[256];
    keptText(s_vl.kept, kept, sizeof(kept));
    entriesText(s_vl.entries, 1.0, ent, sizeof(ent));
    uint64_t total = 0;
    for (int i = 0; i < RD_VL_ENTRIES; i++) {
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
                    RdTex tex)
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
    /* the depth probe: untextured, no blend, Z write off, GS Z 0 */
    ok = ok && vlState(f, false, 0, none, RD_TEXFN_MODULATE) &&
         rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_OFF) &&
         vlPushMesh(f, mesh[VL_PROBE], (uint32_t)VL_PROBE + 1u);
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
   (asked for at a pass's DrawCB, queued) and the twins' queue made at once,
   twice (rd_fastps_selftest.c gatherAll's form) */
static void vlGatherAll(const RdFrame *f)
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
    for (int round = 0; round < 2 && !rhi_device_lost(); round++) {
        (void)rd__replay_frame(f, 0, false);
        rhi_wait_idle();
        rd__pipeline_twin_tick(true);
    }
}

static void vlVerdict(bool pass, const char *words)
{
    if (pass) {
        s_vl.state = VL_ON;
        snprintf(s_vl.why, sizeof(s_vl.why), "on (self-test %s)", words);
    } else {
        s_vl.state = VL_OFF;
        for (int i = 0; i < RD_VL_ENTRIES; i++) {
            s_vl.entryOk[i] = false;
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

void rd__vl_selftest(RdTargetRec *t)
{
    if (!g_rd.inited || !g_rd.hasDevice || s_vl.state != VL_HELD) {
        return; /* off, or forced on: nothing to check */
    }
    if (t == NULL || !t->color.id || !t->withDepth || t->format != RHI_FMT_RGBA8_UNORM) {
        rd__vl_selftest_skip("no SCENE target with a depth to run it on");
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
       native draw's among them): nothing of it existed on the device before */
    const bool made = makeModules();
    const bool built =
        made && meshes && tex.id && a && b && c && vlFrame(&f, scene, t->w, t->h, mesh, tex);
    const uint32_t pipeMark = rd__pipeline_mark();
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true;
    /* the native draw draws the frame where it is on for the run (its own
       check passed), though a self-test runs (rd_native_selftest.c's word 2),
       then held (1: the reference's passes) */
    const bool native = rd_native_draw_on() && !rd__native_held();
    const int nativeSelf = rd__native_self();
    const int arms = native ? 2 : 1;
    bool okA = false, okB = false, okC = false;
    size_t differ = 0, first = 0, drawn = 0, unsteady = 0;
    int badArm = -1;
    memset(s_vl.selfEntries, 0, sizeof(s_vl.selfEntries));
    memset(s_vl.selfKept, 0, sizeof(s_vl.selfKept));
    uint64_t ent[RD_VL_ENTRIES] = {0}, kept[RD_VL_REASONS] = {0};
    for (int arm = 0; built && arm < arms; arm++) {
        if (native) {
            rd__native_self_set(arm == 0 ? 2 : 1);
        }
        s_vl.holding = true;
        s_vl.testing = true; /* the on arm's keys gathered and made first */
        vlGatherAll(&f);
        /* without the entries (vu_np_ps), with them, without again: the
           same draws three times after every pipeline is made, so a frame
           that does not give its own bytes twice is told apart from an
           entry that differs */
        s_vl.testing = false;
        okC = vlReplayRead(&f, t, c, size);
        s_vl.testing = true;
        memset(s_vl.selfEntries, 0, sizeof(s_vl.selfEntries));
        memset(s_vl.selfKept, 0, sizeof(s_vl.selfKept));
        okA = okC && vlReplayRead(&f, t, a, size); /* with the entries */
        s_vl.testing = false;
        okB = okA && vlReplayRead(&f, t, b, size); /* without: vu_np_ps */
        s_vl.holding = false;
        for (int i = 0; i < RD_VL_ENTRIES; i++) {
            ent[i] += s_vl.selfEntries[i];
        }
        for (int i = 0; i < RD_VL_REASONS; i++) {
            kept[i] += s_vl.selfKept[i];
        }
        if (!okA || !okB || !okC) {
            break;
        }
        for (size_t k = 0; k < size; k += 4u) {
            unsteady += memcmp(b + k, c + k, 4) != 0;
        }
        if (unsteady != 0u) {
            badArm = arm;
            break;
        }
        for (size_t k = 0; k < size; k += 4u) {
            drawn += b[k] != 0x20u || b[k + 1] != 0x30u || b[k + 2] != 0x40u;
            if (memcmp(a + k, b + k, 4) != 0 && differ++ == 0u) {
                first = k;
                badArm = arm;
            }
        }
        if (differ != 0u) {
            break;
        }
    }
    if (native) {
        rd__native_self_set(nativeSelf);
    }
    g_rd.msaaBlocked = wasBlocked;
    rd__pipeline_twin_forget_queued(); /* its frame's keys */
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
    char words[600];
    if (!built || !okA || !okB || !okC) {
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
    free(c);
    uint64_t total = 0;
    char ew[256];
    {
        size_t at = 0;
        ew[0] = '\0';
        for (int i = 0; i < RD_VL_ENTRIES; i++) {
            total += ent[i];
            const int m = snprintf(ew + at, sizeof(ew) - at, "%s%s %llu", i ? ", " : "",
                                   rd_vl_entry_name(i), (unsigned long long)ent[i]);
            if (m < 0 || (size_t)m >= sizeof(ew) - at) {
                break;
            }
            at += (size_t)m;
        }
    }
    if (unsteady != 0u) {
        snprintf(words, sizeof(words),
                 "not tested: its frame drawn twice without the entries gave %zu of %ux%u texels "
                 "apart in the %s arm (the frame does not give its own bytes again: no verdict on "
                 "the entries)",
                 unsteady, t->tw, t->th, native && badArm == 0 ? "native" : "reference");
        vlVerdict(false, words);
    } else if (differ != 0u) {
        const uint8_t *x = a + first, *y = b + first;
        snprintf(words, sizeof(words),
                 "failed: %zu of %ux%u texels differ in the %s arm, the first at texel %zu (the "
                 "%s): %02X%02X%02X%02X for %02X%02X%02X%02X, %llu passes through the entries%s",
                 differ, t->tw, t->th, native && badArm == 0 ? "native" : "reference", first / 4u,
                 vlCaseAt(t, first / 4u), x[0], x[1], x[2], x[3], y[0], y[1], y[2], y[3],
                 (unsigned long long)total, s_vl.env == 2 ? ", ICO_RD_VU_LEAN=sabotage" : "");
        vlVerdict(false, words);
    } else if (total == 0u && kept[RD_VL_TEXTURE] == 0u && kept[RD_VL_UNMADE] == 0u) {
        snprintf(words, sizeof(words),
                 "not run: no vu_np_ps pass in its frame (the native draw %s, SCENE at %gx%g): "
                 "no pass of play takes them here",
                 native ? "drawing" : "off", (double)t->sx, (double)t->sy);
        vlVerdict(false, words);
    } else if (drawn == 0u || total < 2u || kept[RD_VL_TEXTURE] < 2u || kept[RD_VL_UNMADE] != 0u) {
        snprintf(words, sizeof(words),
                 "failed: not tested (%zu texels drawn, %llu passes through the entries, the "
                 "texture's refused %llu, not made %llu)",
                 drawn, (unsigned long long)total, (unsigned long long)kept[RD_VL_TEXTURE],
                 (unsigned long long)kept[RD_VL_UNMADE]);
        vlVerdict(false, words);
    } else {
        for (int i = 0; i < RD_VL_ENTRIES; i++) {
            s_vl.entryOk[i] = ent[i] != 0u; /* an entry that drew nothing: not used in play */
        }
        snprintf(words, sizeof(words),
                 "passed: the same bytes on %ux%u texels in %d arm%s, %zu drawn, the native draw "
                 "%s, passes %s, the texture's refused %llu, in %.1f ms, its %u pipelines "
                 "released",
                 t->tw, t->th, arms, arms == 1 ? "" : "s", drawn, native ? "drawing" : "off", ew,
                 (unsigned long long)kept[RD_VL_TEXTURE], rd__now_ms() - t0, (unsigned)released);
        vlVerdict(true, words);
    }
    free(a);
    free(b);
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
#ifdef ICO_RC_TOOLS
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
    const bool okBare = rd__native_selftest_probe(t, bare, sizeof(bare));
    const bool built = makeModules();
    const bool okMade = built && rd__native_selftest_probe(t, made, sizeof(made));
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

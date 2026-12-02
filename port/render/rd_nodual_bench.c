/* rd_nodual_bench.c: the rc bench's rows without dual-source blending
 * (rd_nodual_bench.h says what, why and what differs from a device without
 * the feature; docs/port/RENDER_PERF_2.md "The scene without dual-source
 * blending on the bench").  Called by rd_bench.c alone, so a release program
 * links none of it. */
#include "rd_nodual_bench.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_a1x_form.h"
#include "rd_alpha_drop.h"
#include "rd_fastps.h"
#include "rd_flat_hw.h"
#include "rd_internal.h"
#include "rd_nodiscard.h"
#include "rd_nodual_count.h"
#include "rd_onepass.h"
#include "rd_onepass_screen.h"
#include "rd_reduce_hw.h"
#include "rd_vu_lean.h"
#include "shaders_gen.h"

static const char *const kName[RD_NDB_COUNT] = {
    [RD_NDB_NONE] = "",
    [RD_NDB_PLAIN] = "the scene without dual-source blending: two passes, every alpha pass drawn",
    [RD_NDB_ONEPASS] = "the scene without dual-source blending, the one-pass blend on",
    [RD_NDB_ADROP] = "the scene without dual-source blending, the alpha passes not drawn where "
                     "proven",
    [RD_NDB_FASTPS] = "the scene without dual-source blending, the fast pixel build on",
    [RD_NDB_ALL] = "the scene without dual-source blending, the one-pass blend, alpha drop and "
                   "fast build on",
    [RD_NDB_NARROW] = "the scene without dual-source blending, the one-pass blend on without the "
                      "screen draws' and the fog's pairs",
    [RD_NDB_NOLEAN] = "the scene without dual-source blending, the one-pass blend, alpha drop and "
                      "fast build on, list 0's two-pass passes by vu_np_ps_nodual (not the lean "
                      "entries' two-pass role builds)",
    [RD_NDB_NOAPART] = "the scene without dual-source blending, the one-pass blend, alpha drop and "
                       "fast build on, code 36's cuts and kicks drawn apart in two passes",
    [RD_NDB_LEANOLD] = "the scene without dual-source blending, the one-pass blend, alpha drop and "
                       "fast build on, a screen pair a lean entry's form matches in two passes",
};

static struct {
    int form;                    /* in force, RD_NDB_NONE none */
    bool noDual;                 /* g_rd.noDual as the rows found it */
    bool made;                   /* the reduction's two-pass build tried (once a run) */
    bool saidLoss;               /* the loss ladder's line said */
    bool saidOn;                 /* the rows' first line said */
    RdNdcSnap at;                /* the counts when the form in force was set */
    uint64_t said[RD_NDB_COUNT]; /* the hash of each row's counts last said */
} s_nb;

int rd__ndb_form_of(int sw)
{
    return sw >= RD_BENCH_S_NO_DUAL && sw <= RD_BENCH_S_NO_DUAL_LEANOLD
               ? sw - RD_BENCH_S_NO_DUAL + RD_NDB_PLAIN
               : RD_NDB_NONE;
}

int rd__ndb_form(void)
{
    return s_nb.form;
}

static bool lost(void)
{
    const char *row = getenv("ICO_LOSS_ROW");
    const long n = row != NULL ? strtol(row, NULL, 10) : 0;
    if (n > 0 && !s_nb.saidLoss) {
        s_nb.saidLoss = true;
        rd__log("bench rows without dual-source blending: not offered for this start (the loss "
                "ladder: %ld start%s in a row before this one lost the graphics device or hung "
                "its driver, ICO_LOSS_ROW %ld)",
                n, n == 1 ? "" : "s", n);
    }
    return n > 0;
}

/* the device draws with dual-source blending now (the baseline's form) and
   the rows can draw it without */
static bool deviceOk(void)
{
    const bool baseNoDual = s_nb.form != RD_NDB_NONE ? s_nb.noDual : g_rd.noDual;
    return g_rd.hasDevice && rhi_backend() == RHI_BACKEND_VULKAN && rhi_limits()->dualSourceBlend &&
           !baseNoDual && g_rd.dstMode == RD_BLEND_EXACT_OFF && !lost();
}

static bool formOk(int form)
{
    switch (form) {
    case RD_NDB_PLAIN:
        return true;
    case RD_NDB_ONEPASS:
    case RD_NDB_NARROW:
        return rd__op_bench_can();
    case RD_NDB_ADROP:
        return rd__adrop_env(NULL) != 0;
    case RD_NDB_FASTPS:
        return rd__fps_bench_can();
    case RD_NDB_ALL:
    case RD_NDB_NOAPART:
    case RD_NDB_LEANOLD:
        return rd__op_bench_can() && rd__adrop_env(NULL) != 0 && rd__fps_bench_can();
    case RD_NDB_NOLEAN:
        return rd__op_bench_can() && rd__adrop_env(NULL) != 0 && rd__fps_bench_can() &&
               rd__vl_nodual_can();
    default:
        return false;
    }
}

/* the module rd__gpu_init and rd__reduce_hw_init leave out where the device
   has dual-source blending: the reduction's (and the softening's) own entry's
   two-pass build, where its dual-source build was made */
static void makeModules(void)
{
    if (s_nb.made) {
        return;
    }
    s_nb.made = true;
    if (g_rd.fs[RD_FS_SPRITE_REDUCE].id && !g_rd.fsNoDual[RD_FS_SPRITE_REDUCE].id &&
        ico_find_shader(RD_REDUCE_HW_NAME_NODUAL) != NULL) {
        g_rd.fsNoDual[RD_FS_SPRITE_REDUCE] = rd__make_shader(RD_REDUCE_HW_NAME_NODUAL);
        rd__log(
            "bench rows without dual-source blending: %s %s", RD_REDUCE_HW_NAME_NODUAL,
            g_rd.fsNoDual[RD_FS_SPRITE_REDUCE].id
                ? "made (the reduction's own entry under the two-pass blend, on the "
                  "self-test its dual-source build passed)"
                : "could not be made: the reduction draws through sprite_ps_nodual in the rows");
    }
    /* the untextured screen draws' entry, and the softening's SCENE into AA0
       (sprite_a1x_ps, its forms and aa0 rows' columns): without their
       _nodual builds the rows drew AA0 in one pass by sprite_ps_nodual where
       a device without the feature draws aa0 rows' two (fx-cards-189: one
       draw and one pass fewer than ICO_VK_FAKE_NO_DUAL=1, rd_nodual_bench_ab) */
    if (g_rd.fs[RD_FS_SPRITE_FLAT].id && !g_rd.fsNoDual[RD_FS_SPRITE_FLAT].id &&
        ico_find_shader(RD_FLAT_HW_NAME_NODUAL) != NULL) {
        g_rd.fsNoDual[RD_FS_SPRITE_FLAT] = rd__make_shader(RD_FLAT_HW_NAME_NODUAL);
        rd__log("bench rows without dual-source blending: %s %s", RD_FLAT_HW_NAME_NODUAL,
                g_rd.fsNoDual[RD_FS_SPRITE_FLAT].id
                    ? "made (the untextured screen draws' entry under the two-pass blend, on "
                      "the self-test its dual-source build passed)"
                    : "could not be made: the untextured screen draws through sprite_ps_nodual "
                      "in the rows");
    }
    static char made[512];
    if (rd__a1x_form_bench_nodual(made, sizeof(made)) > 0) {
        rd__log("bench rows without dual-source blending: %s made (the softening's SCENE into "
                "AA0 under the two-pass blend, on the self-tests their dual-source builds "
                "passed)",
                made);
    }
}

/* the form in force's counts since it was set, said once a row and frame
   (again where they change: another frame, or a replay that drew otherwise) */
static void sayCounts(void)
{
    RdNdcSnap b;
    rd__ndc_snap(&b);
    if (b.replay == s_nb.at.replay) {
        return; /* no replay drew under it */
    }
    static char text[4096];
    (void)rd__ndc_text(text, sizeof(text), &s_nb.at, &b);
    /* the counts a replay alone (not the replays' number) decide a repeat */
    const char *body = strstr(text, "a replay: ");
    uint64_t h = 1469598103934665603ull;
    for (const char *c = body != NULL ? body : text; *c != '\0'; c++) {
        h = (h ^ (uint8_t)*c) * 1099511628211ull;
    }
    if (h == s_nb.said[s_nb.form]) {
        return;
    }
    s_nb.said[s_nb.form] = h;
    rd__log("bench rows without dual-source blending: %s: %s", kName[s_nb.form], text);
}

void rd__ndb_force(int form)
{
    if (s_nb.form != RD_NDB_NONE) {
        sayCounts(); /* the row ending (or another set over it) */
    }
    if (form <= RD_NDB_NONE || form >= RD_NDB_COUNT) {
        if (s_nb.form == RD_NDB_NONE) {
            return;
        }
        rd__op_bench_count(0);
        rd__ops_bench_off(0);
        rd__op_bench_nodual(0);
        rd__fps_bench_nodual(0);
        rd__adrop_force(-1);
        rd__nd_bench_nodual(false);
        rd__vl_bench_nodual(false);
        rd__vl_force_nodual_off(false);
        rd__op_bench_apart_off(0);
        rd__ops_bench_lean_old(0);
        g_rd.noDual = s_nb.noDual;
        s_nb.form = RD_NDB_NONE;
        return;
    }
    if (s_nb.form == RD_NDB_NONE) {
        s_nb.noDual = g_rd.noDual;
    }
    makeModules();
    s_nb.form = form;
    g_rd.noDual = true;
    rd__nd_bench_nodual(true);
    /* the last three: ALL less one form each */
    const bool all = form == RD_NDB_ALL || form >= RD_NDB_NOLEAN;
    const bool op = form == RD_NDB_ONEPASS || all || form == RD_NDB_NARROW;
    const bool ad = form == RD_NDB_ADROP || all;
    const bool fp = form == RD_NDB_FASTPS || all;
    rd__vl_bench_nodual(true);
    rd__vl_force_nodual_off(form == RD_NDB_NOLEAN);
    rd__op_bench_apart_off(form == RD_NDB_NOAPART ? 1 : 0);
    rd__ops_bench_lean_old(form == RD_NDB_LEANOLD ? 1 : 0);
    rd__op_bench_nodual(op ? 1 : 0);
    rd__op_bench_count(1); /* the pairs counted where the row has the blend off */
    rd__ops_bench_off(form == RD_NDB_NARROW ? 1 : 0);
    rd__fps_bench_nodual(fp ? 1 : 0);
    rd__adrop_force(ad ? 1 : 0);
    rd__ndc_snap(&s_nb.at); /* the row's counts from here (sayCounts) */
    rd__ndc_mark();
    if (!s_nb.saidOn) {
        s_nb.saidOn = true;
        rd__log("bench rows without dual-source blending: the two-pass blend of a device without "
                "the feature drawn on this one, which has it (the one-pass blend, the alpha drop "
                "and the fast pixel build on without their start-up checks where a row names "
                "them; the picture check holds each row to the dual-source baseline's bytes)");
    }
}

int rd__ndb_candidates(RdBenchVariant *out, int max, int n)
{
    if (!deviceOk()) {
        return n;
    }
    for (int f = RD_NDB_PLAIN; f < RD_NDB_COUNT && n < max; f++) {
        if (!formOk(f)) {
            continue;
        }
        RdBenchVariant *v = &out[n++];
        memset(v, 0, sizeof(*v));
        snprintf(v->name, sizeof(v->name), "%s", kName[f]);
        v->sw = RD_BENCH_S_NO_DUAL + f - RD_NDB_PLAIN;
        v->exact = 1; /* the same bytes by design: a difference is the finding */
    }
    return n;
}

int rd__ndb_only(RdBenchVariant *out, int n)
{
    const char *e = getenv("ICO_RD_BENCH_NODUAL_ONLY"); /* the tests only: no config key */
    if (e == NULL || strcmp(e, "1") != 0 || n <= 1) {
        return n;
    }
    int m = 1; /* the baseline */
    for (int i = 1; i < n; i++) {
        if (rd__ndb_form_of(out[i].sw) != RD_NDB_NONE) {
            out[m++] = out[i];
        }
    }
    return m;
}

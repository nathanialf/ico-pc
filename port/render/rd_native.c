/* rd_native.c: the native draw of the world meshes: the env word, a
 * command's verdict, the region proof, the pixel shaders' no-planes builds,
 * the counts and their line (rd_native.h says what and why; the draw itself
 * is rd_replay_vu.c vuDraw's, the shader port/shaders/vu_native.hlsl). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "attempt_ledger.h" /* the row ICO_ATT_NATIVE_DRAW */
#include "rd_device_rows.h" /* the device table's NATIVE_DRAW */
#include "rd_internal.h"
#include "rd_mesh.h"
#include "rd_native.h"
#include "rd_native_share.h" /* the skinned and later-marked meshes' shared vertices */
#include "rd_vtx_pos.h"      /* the position-only stream, the grids' shared vertices */
#include "rd_arena_guard.h"  /* the arena's rewrites on the line */
#include "rd_live_pic.h"     /* RD_LIVE_PIC_BENCH_BASE: the fault by frames */
#include "rd_vis.h"
#include "rd_vu_share.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static struct {
    int mode; /* -1: not read */
    uint32_t max;
    bool maxSet;
    uint32_t taken;
    /* the run's counts */
    uint64_t draws, tris, values, invocations, joined, uniformBytes;
    uint64_t refused[RD_NATIVE_NO_N];
    uint64_t late[RD_NATIVE_NO_N];         /* late refusals by why (rd__native_late) */
    uint64_t verdictsDone, verdictsReused; /* rd__native_verdict_note */
    /* the draws kept on the reference path by kind and why, their
       triangles; the pre-pass's entries left, by kind and why, their
       vertices (rd__native_left) */
    uint64_t keptDraws[RD_NATIVE_KIND_N][RD_NATIVE_NO_N],
        keptTris[RD_NATIVE_KIND_N][RD_NATIVE_NO_N];
    uint64_t leftEnt[RD_NATIVE_LEFT_KINDS][RD_NATIVE_LEFT_WHYS];
    uint64_t leftVtx[RD_NATIVE_LEFT_KINDS][RD_NATIVE_LEFT_WHYS];
    uint64_t lists, listBytes;
    uint64_t marksDraws, marksTris, marksInv; /* the marks form's (RD_NATIVE_FORM_MARKS) */
    /* the exact cut form's (RD_NATIVE_FORM_CUT): its commands, cut and kick
       draws, their triangles and invocations; the commands proved uncut */
    uint64_t cutCmds, cutDraws, cutKicks, cutTris, cutInv, uncutCmds, cutTotal;
    /* code 36 by form (RD_NATIVE_C36_*): batches, triangles, invocations */
    uint64_t c36Cmds[RD_NATIVE_C36_N], c36Batches[RD_NATIVE_C36_N], c36Tris[RD_NATIVE_C36_N],
        c36Inv[RD_NATIVE_C36_N];
    uint64_t c36Total[RD_NATIVE_C36_N]; /* commands since the start (the start-up check's) */
    uint64_t fuseWhy[RD_NATIVE_FUSE_N]; /* rd__native_fuse_why */
    /* rd__native_extra, rd__native_made_in_play, rd__native_att_pass */
    uint64_t extraCmds, extraUncut, extraTris, playMade, playMadeRef, attPasses, attTexa;
    uint64_t split[RD_NATIVE_SPLIT_N]; /* rd__native_split */
    uint64_t order[RD_NATIVE_SPLIT_N]; /* rd__native_order */
    /* by kind (RD_NATIVE_KIND_*): drawn or counted; the commands seen */
    uint64_t kindDraws[RD_NATIVE_KIND_N], kindTris[RD_NATIVE_KIND_N], kindInv[RD_NATIVE_KIND_N];
    uint64_t kindSeen[RD_NATIVE_KIND_N];
    uint64_t litMarksInv; /* of marksInv, the lit kind's */
    uint64_t preEntries, preVerts, preBytes, dispatches, points, leftCmds, leftVerts;

    /* the replay being drawn's pre-pass figures (added to the run's when a
       draw of that replay counts it: a self-test's or gathering replay
       without one adds nothing) */
    struct {
        uint32_t replay;
        uint64_t entries, verts, bytes, dispatches, points, leftCmds, leftVerts;
    } cur;

    uint32_t replays, lastReplay;
    bool anyReplay;
    double cpuMs, pipeMs;
    /* the start-up check (rd_native_selftest.c): forced by the env word;
       held until it passes; its replays (rd__native_self) */
    bool forced, held;
    int self, lost;
} s_nd = {.mode = -1};

/* A release candidate (ICO_RC_TOOLS: an rc build alone) draws through the
 * native path on every device where neither the tests' word nor a row
 * decides, behind the same start-up check, held moments and loss rung, so
 * the owner checks its pictures on his own phone; a release has it off but
 * where a device-table row (mali) turns it on. */
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_NATIVE_DRAW_RC_DEFAULT 1
#define RD_NATIVE_DRAW_RC_WHY "a release candidate's default"
#else
#define RD_NATIVE_DRAW_RC_WHY "off" /* (never said: a release has no such default) */
#define RD_NATIVE_DRAW_RC_DEFAULT 0
#endif

/* Read once a run.  The first read must come after the device exists (the
 * device table's row is read through the live limits; before them
 * rd__device_value sees a bare identity and would cache off for the run):
 * today it is rd__gpu_init's shader loop, after the device (review L6). */
int rd_native_draw_mode(void)
{
    if (s_nd.mode < 0) {
        const char *e = getenv("ICO_RD_NATIVE_DRAW");
        /* without the tests' word: the device table's NATIVE_DRAW (the row
           mali, Arm's GPUs under Vulkan), else a release candidate's default
           (on), else off */
        const bool row = e == NULL && rd__device_value(RHI_DC_NATIVE_DRAW) != 0;
        const bool rc = e == NULL && !row && RD_NATIVE_DRAW_RC_DEFAULT;
        s_nd.mode = e == NULL                 ? (row || rc ? RD_NATIVE_DRAW_ON : RD_NATIVE_DRAW_OFF)
                    : strcmp(e, "1") == 0     ? RD_NATIVE_DRAW_ON
                    : strcmp(e, "count") == 0 ? RD_NATIVE_DRAW_COUNT
                    : strcmp(e, "held") == 0  ? RD_NATIVE_DRAW_ON
                                              : RD_NATIVE_DRAW_OFF;
        /* the tests' word forces the path; any other way on holds it until
           its own start-up check passes */
        s_nd.forced = e != NULL && strcmp(e, "held") != 0;
        const bool asked = s_nd.mode == RD_NATIVE_DRAW_ON;
        /* the loss ladder (port/rhi/rhi_tile_rule.h: a start after a lost
           one draws with every attempt off; the platform's count, nothing
           written) */
        const char *lr = getenv("ICO_LOSS_ROW");
        const long lost = lr != NULL ? strtol(lr, NULL, 10) : 0;
        s_nd.lost = lost > 0 ? (int)lost : 0;
        if (s_nd.lost > 0 && s_nd.mode != RD_NATIVE_DRAW_OFF) {
            s_nd.mode = RD_NATIVE_DRAW_OFF;
            rd__log("native draw: off for this start: the loss ladder (%d start%s in a row before "
                    "this one lost the graphics device or hung its driver, ICO_LOSS_ROW %d); "
                    "nothing written to the settings",
                    s_nd.lost, s_nd.lost == 1 ? "" : "s", s_nd.lost);
        }
        s_nd.held = s_nd.mode == RD_NATIVE_DRAW_ON && !s_nd.forced;
        const char *m = getenv("ICO_RD_NATIVE_DRAW_MAX");
        if (m != NULL && m[0] != '\0') {
            s_nd.max = (uint32_t)strtoul(m, NULL, 10);
            s_nd.maxSet = true;
        }
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
        if (rc && s_nd.mode == RD_NATIVE_DRAW_ON) {
            rd__log("native draw: on: release candidate default (no test word, no device-table "
                    "row on this GPU), held until its start-up check passes");
        }
#endif
        if (s_nd.mode != RD_NATIVE_DRAW_OFF) {
            rd__log("native draw: %s (%s): every prelit, lit, skinned and grid draw (normal_c, "
                    "normal_l, cluster, mesh) of codes 34 and 36, and of the region test's codes "
                    "proved inside the region window, %s",
                    s_nd.mode == RD_NATIVE_DRAW_COUNT ? "counted"
                    : s_nd.held                       ? "on, held until its start-up check passes"
                                                      : "on",
                    e != NULL ? e
                    : row     ? "on by the device table's row mali (NATIVE_DRAW)"
                              : RD_NATIVE_DRAW_RC_WHY,
                    s_nd.mode == RD_NATIVE_DRAW_ON
                        ? "drawn from the mesh's own stream through vu_native_prelit_vs, "
                          "vu_native_lit_vs, their marks forms, vu_native_skin_vs and "
                          "vu_native_grid_vs and the pixel shaders' no-planes builds"
                        : "counted, drawn through the reference path");
        }
        /* the skinned and later-marked meshes' shared vertices' start line
           (rd_native_share.h; the loss ladder's rung said there too) */
        rd__native_share_start(asked);
        rd__vtx_pos_start(asked); /* the position-only stream's (rd_vtx_pos.h) */
        (void)ico_attempt_decide_native(asked, s_nd.forced, s_nd.held ? -1 : 1, s_nd.lost, NULL);
    }
    return s_nd.mode;
}

bool rd_native_draw_on(void)
{
    return rd_native_draw_mode() == RD_NATIVE_DRAW_ON;
}

bool rd__native_held(void)
{
    (void)rd_native_draw_mode();
    return s_nd.held;
}

int rd__native_self(void)
{
    return s_nd.self;
}

void rd__native_self_set(int self)
{
    s_nd.self = self;
}

bool rd__native_forced(void)
{
    (void)rd_native_draw_mode();
    return s_nd.forced;
}

void rd__native_verdict(bool pass, const char *why)
{
    (void)ico_attempt_decide_native(1, s_nd.forced, pass ? 1 : 0, s_nd.lost, why);
    if (s_nd.forced) {
        return; /* the tests' word keeps it on whatever the check says */
    }
    s_nd.held = false;
    if (!pass) {
        s_nd.mode = RD_NATIVE_DRAW_OFF; /* only the native path, for the run */
    }
}

uint64_t rd__native_drawn_total(void)
{
    return s_nd.draws;
}

void rd__native_refused_copy(uint64_t *out)
{
    memcpy(out, s_nd.refused, sizeof(s_nd.refused));
}

size_t rd__native_refused_since(const uint64_t *before, char *out, size_t cap)
{
    size_t k = 0;
    out[0] = '\0';
    for (int i = 0; i < RD_NATIVE_NO_N; i++) {
        const uint64_t d = s_nd.refused[i] - before[i];
        if (d == 0u) {
            continue;
        }
        const int w = snprintf(out + k, k < cap ? cap - k : 0, "%s%s %llu", k ? ", " : "",
                               rd__native_refusal_name(i), (unsigned long long)d);
        k += w > 0 ? (size_t)w : 0u;
    }
    return k;
}

uint64_t rd__native_marks_total(void)
{
    return s_nd.marksDraws;
}

uint64_t rd__native_kind_total(int kind)
{
    return kind >= 0 && kind < RD_NATIVE_KIND_N ? s_nd.kindDraws[kind] : 0u;
}

void rd__native_counts_reset(void)
{
    rd__native_share_reset();
    rd__vtx_pos_reset();
    s_nd.taken = 0;
    s_nd.draws = s_nd.tris = s_nd.values = s_nd.invocations = s_nd.joined = 0;
    s_nd.uniformBytes = 0;
    s_nd.marksDraws = s_nd.marksTris = s_nd.marksInv = s_nd.litMarksInv = 0;
    s_nd.cutCmds = s_nd.cutDraws = s_nd.cutKicks = s_nd.cutTris = s_nd.cutInv = 0;
    s_nd.uncutCmds = 0;
    memset(s_nd.c36Cmds, 0, sizeof(s_nd.c36Cmds));
    memset(s_nd.fuseWhy, 0, sizeof(s_nd.fuseWhy));
    s_nd.extraCmds = s_nd.extraUncut = s_nd.extraTris = s_nd.attPasses = s_nd.attTexa = 0;
    memset(s_nd.split, 0, sizeof(s_nd.split));
    memset(s_nd.order, 0, sizeof(s_nd.order));
    memset(s_nd.c36Batches, 0, sizeof(s_nd.c36Batches));
    memset(s_nd.c36Tris, 0, sizeof(s_nd.c36Tris));
    memset(s_nd.c36Inv, 0, sizeof(s_nd.c36Inv));
    memset(s_nd.kindDraws, 0, sizeof(s_nd.kindDraws));
    memset(s_nd.kindTris, 0, sizeof(s_nd.kindTris));
    memset(s_nd.kindInv, 0, sizeof(s_nd.kindInv));
    memset(s_nd.kindSeen, 0, sizeof(s_nd.kindSeen));
    memset(s_nd.refused, 0, sizeof(s_nd.refused));
    memset(s_nd.late, 0, sizeof(s_nd.late));
    s_nd.verdictsDone = s_nd.verdictsReused = 0;
    memset(s_nd.keptDraws, 0, sizeof(s_nd.keptDraws));
    memset(s_nd.keptTris, 0, sizeof(s_nd.keptTris));
    memset(s_nd.leftEnt, 0, sizeof(s_nd.leftEnt));
    memset(s_nd.leftVtx, 0, sizeof(s_nd.leftVtx));
    s_nd.replays = 0;
    s_nd.anyReplay = false;
    s_nd.preEntries = s_nd.preVerts = s_nd.preBytes = s_nd.dispatches = s_nd.points = 0;
    s_nd.leftCmds = s_nd.leftVerts = 0;
    memset(&s_nd.cur, 0, sizeof(s_nd.cur));
    s_nd.cpuMs = s_nd.pipeMs = 0.0;
}

bool rd_native_gate(const uint8_t *a, const uint8_t *b, uint32_t w, uint32_t h, uint32_t stride,
                    RdNativeGate *out)
{
    memset(out, 0, sizeof(*out));
    out->pixels = (uint64_t)w * h;
    if (a == NULL || b == NULL || w == 0 || h == 0 || stride < w * 4u) {
        return false;
    }
    /* the wide pixels of the row above, one bit a pixel */
    uint8_t *prev = calloc(w, 1), *cur = calloc(w, 1);
    if (prev == NULL || cur == NULL) {
        free(prev);
        free(cur);
        return false;
    }
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *ra = a + (size_t)y * stride, *rb = b + (size_t)y * stride;
        memset(cur, 0, w);
        if (memcmp(ra, rb, (size_t)w * 4u) != 0) {
            for (uint32_t x = 0; x < w; x++) {
                uint32_t d = 0;
                for (uint32_t c = 0; c < 4u; c++) {
                    const int u = ra[x * 4u + c], v = rb[x * 4u + c];
                    const uint32_t k = (uint32_t)(u > v ? u - v : v - u);
                    d = k > d ? k : d;
                }
                if (d == 0u) {
                    continue;
                }
                out->differ++;
                out->largest = d > out->largest ? d : out->largest;
                if (d > RD_NATIVE_GATE_LEVELS) {
                    out->wide++;
                    cur[x] = 1;
                    if (x > 0 && cur[x - 1] && prev[x] && prev[x - 1]) {
                        out->block = true;
                    }
                }
            }
        }
        uint8_t *t = prev;
        prev = cur;
        cur = t;
    }
    free(prev);
    free(cur);
    const bool wideOk = out->wide * 1000000u <= (uint64_t)RD_NATIVE_GATE_WIDE_PPM * out->pixels ||
                        out->wide <= RD_NATIVE_GATE_WIDE_MIN;
    const bool anyOk = out->differ * 1000000u <= (uint64_t)RD_NATIVE_GATE_ANY_PPM * out->pixels;
    out->holds = wideOk && !out->block && anyOk;
    out->holdsShown = out->wide <= RD_NATIVE_GATE_SHOWN_WIDE && anyOk;
    return true;
}

const char *rd__native_refusal_name(int why)
{
    static const char *const names[RD_NATIVE_NO_N] = {"region",
                                                      "marks",
                                                      "selftest",
                                                      "held",
                                                      "gather",
                                                      "window",
                                                      "skin",
                                                      "fused",
                                                      "probe",
                                                      "pass",
                                                      "pipe",
                                                      "late",
                                                      "cut-blend",
                                                      "cut-vertex-alpha",
                                                      "cut-texel-alpha",
                                                      "cut-formula",
                                                      "max"};
    return why >= 0 && why < RD_NATIVE_NO_N ? names[why] : "?";
}

/* ------------------------------------------------------- the region proof */

static bool finite4(const float v[4])
{
    return isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]) && isfinite(v[3]);
}

static double absMax(float a, float b)
{
    const double x = fabs((double)a), y = fabs((double)b);
    return x > y ? x : y;
}

/* the region window (vu_common.hlsli VU_HI4094): X and Y below 4094, w
 * below 16777214; X and Y held a quarter GS pixel inside it, past any
 * rounding of the divide (Vulkan's 2.5 ulp on 1 / w and the product's
 * half: under 2^-21 of 4094, a five-hundredth of a GS pixel) */
#define RD_NATIVE_HI_XY 4094.0
#define RD_NATIVE_HI_W 16777214.0
#define RD_NATIVE_XY_MARGIN 0.25

/* the region test's inside (vu_common.hlsli vu_inside: lo < X, Y < hi
 * after the divide, lo.w < w < hi.w) for every point whose clip position is
 * a convex combination of the n corners h, each lane within tol of the
 * shader's: the minima and maxima of the linear functions whose signs the
 * test needs (w, X - lo.x w, hi.x w - X and the same for Y), each clear of
 * its tolerance.  w above max(lo.w, 0) by twice its tolerance (the float w
 * and 1 / w positive), below hi.w by it; X and Y held a quarter GS pixel
 * inside a bound (the divide's rounding) but at a lower bound of 0 (a
 * positive float h.x times a positive q is positive: the normal programs'
 * bounds, VU_LO0) */
static bool regionSigns(const double (*h)[4], uint32_t n, const double tol[4], const float lo[4],
                        const float hi[4])
{
    if (n == 0) {
        return false;
    }
    const double lw = lo[3] > 0.0f ? (double)lo[3] : 0.0;
    double l[2], u[2];
    for (int c = 0; c < 2; c++) {
        l[c] = (double)lo[c] + (lo[c] != 0.0f ? RD_NATIVE_XY_MARGIN : 0.0);
        u[c] = (double)hi[c] - RD_NATIVE_XY_MARGIN;
    }
    double minW = 0.0, maxW = 0.0, minL[2] = {0.0, 0.0}, minU[2] = {0.0, 0.0};
    for (uint32_t k = 0; k < n; k++) {
        if (!isfinite(h[k][0]) || !isfinite(h[k][1]) || !isfinite(h[k][3])) {
            return false;
        }
        const double w = h[k][3];
        minW = k == 0 || w < minW ? w : minW;
        maxW = k == 0 || w > maxW ? w : maxW;
        for (int c = 0; c < 2; c++) {
            const double fl = h[k][c] - l[c] * w, fu = u[c] * w - h[k][c];
            minL[c] = k == 0 || fl < minL[c] ? fl : minL[c];
            minU[c] = k == 0 || fu < minU[c] ? fu : minU[c];
        }
    }
    bool ok = minW - lw > 2.0 * tol[3] && maxW + tol[3] < (double)hi[3];
    for (int c = 0; c < 2; c++) {
        ok = ok && minL[c] > tol[c] + fabs(l[c]) * tol[3] && minU[c] > tol[c] + fabs(u[c]) * tol[3];
    }
    return ok;
}

bool rd__native_region_proof(const float (*m)[4], const RdVisBox *b)
{
    static const float kLo[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    static const float kHi[4] = {(float)RD_NATIVE_HI_XY, (float)RD_NATIVE_HI_XY, 0.0f,
                                 (float)RD_NATIVE_HI_W};
    if (m == NULL || b == NULL || b->n == 0) {
        return false;
    }
    for (int i = 0; i < 4; i++) {
        if (!finite4(m[i])) {
            return false;
        }
    }
    for (int c = 0; c < 3; c++) {
        if (!isfinite(b->lo[c]) || !isfinite(b->hi[c]) || b->lo[c] > b->hi[c]) {
            return false;
        }
    }
    const double ax = absMax(b->lo[0], b->hi[0]), ay = absMax(b->lo[1], b->hi[1]);
    const double az = absMax(b->lo[2], b->hi[2]);
    /* each lane's tolerance: the shader's float h (vu_mat: four products
       and three sums, each rounded) against the exact one, RD_VIS_TOL of
       the sum of the absolute products, as the culler's proofs */
    double tol[4];
    for (int c = 0; c < 4; c++) {
        tol[c] = RD_VIS_TOL * (fabs((double)m[0][c]) * ax + fabs((double)m[1][c]) * ay +
                               fabs((double)m[2][c]) * az + fabs((double)m[3][c]));
    }
    /* h is linear in the position: the box's eight corners bound it */
    double h[8][4];
    for (int k = 0; k < 8; k++) {
        const double x = (double)(k & 1 ? b->hi[0] : b->lo[0]);
        const double y = (double)(k & 2 ? b->hi[1] : b->lo[1]);
        const double z = (double)(k & 4 ? b->hi[2] : b->lo[2]);
        for (int c = 0; c < 4; c++) {
            h[k][c] =
                (double)m[0][c] * x + (double)m[1][c] * y + (double)m[2][c] * z + (double)m[3][c];
        }
    }
    return regionSigns((const double (*)[4])h, 8u, tol, kLo, kHi);
}

bool rd__native_skin_proof(const float (*mem)[4], const float (*bones)[4], uint32_t boneQw,
                           const RdVisSkin *s)
{
    if (mem == NULL || bones == NULL || s == NULL || !s->ok || s->qwEnd == 0u ||
        s->qwEnd > (boneQw < 240u ? boneQw : 240u) || !(s->emax < 0.5)) {
        return false;
    }
    for (int i = 0; i < 8; i++) {
        if (!finite4(mem[i])) {
            return false;
        }
    }
    const float (*m4)[4] = &mem[4];
    /* the blended position's bound per lane, twice the largest |B| (|p|,
       1) of the slots (the culler's, rd_vis.c rd__vis_test_skin), and the
       clip position's magnitude from it */
    double pb[3] = {0.0, 0.0, 0.0};
    uint32_t used = 0;
    for (uint32_t i = 0; i < RD_VIS_SLOTS; i++) {
        if (!(s->used[i >> 5] & (1u << (i & 31u)))) {
            continue;
        }
        const float (*bm)[4] = &bones[i];
        for (int r = 0; r < 4; r++) {
            if (!finite4(bm[r])) {
                return false;
            }
        }
        const RdVisBox *b = &s->box[i];
        for (int c = 0; c < 3; c++) {
            if (!isfinite(b->lo[c]) || !isfinite(b->hi[c]) || b->lo[c] > b->hi[c]) {
                return false;
            }
        }
        const double ab[3] = {absMax(b->lo[0], b->hi[0]), absMax(b->lo[1], b->hi[1]),
                              absMax(b->lo[2], b->hi[2])};
        for (int k = 0; k < 3; k++) {
            const double v = fabs((double)bm[0][k]) * ab[0] + fabs((double)bm[1][k]) * ab[1] +
                             fabs((double)bm[2][k]) * ab[2] + fabs((double)bm[3][k]);
            pb[k] = 2.0 * v > pb[k] ? 2.0 * v : pb[k];
        }
        used++;
    }
    if (used == 0u || used > RD_VIS_SLOTS) {
        return false;
    }
    /* each lane's tolerance: the two products' float rounding (bone, then
       world to GS screen; RD_VIS_TOL each of the magnitude) and the
       weights' sum off 1 by emax (the blend's point that far from the
       segment between the two bones' points) */
    double tol[4];
    for (int c = 0; c < 4; c++) {
        const double mag = fabs((double)m4[0][c]) * pb[0] + fabs((double)m4[1][c]) * pb[1] +
                           fabs((double)m4[2][c]) * pb[2] + fabs((double)m4[3][c]);
        tol[c] = (4.0 * RD_VIS_TOL + s->emax) * mag;
    }
    /* weights in [0, 1] summing to 1: the blended point is on the segment
       between B0 (p, 1) and B1 (p, 1), each in its slot's box through its
       bone, so the boxes' corners through their bones, then mem 4..7,
       bound every vertex's clip position (linear in the point) */
    /* the corners (the render thread's alone: no allocation a command) */
    static double h[RD_VIS_SLOTS * 8u][4];
    uint32_t n = 0;
    for (uint32_t i = 0; i < RD_VIS_SLOTS; i++) {
        if (!(s->used[i >> 5] & (1u << (i & 31u)))) {
            continue;
        }
        const float (*bm)[4] = &bones[i];
        const RdVisBox *b = &s->box[i];
        for (int k = 0; k < 8; k++) {
            const double x = (double)(k & 1 ? b->hi[0] : b->lo[0]);
            const double y = (double)(k & 2 ? b->hi[1] : b->lo[1]);
            const double z = (double)(k & 4 ? b->hi[2] : b->lo[2]);
            double xb[3];
            for (int c = 0; c < 3; c++) {
                xb[c] = (double)bm[0][c] * x + (double)bm[1][c] * y + (double)bm[2][c] * z +
                        (double)bm[3][c];
            }
            for (int c = 0; c < 4; c++) {
                h[n][c] = (double)m4[0][c] * xb[0] + (double)m4[1][c] * xb[1] +
                          (double)m4[2][c] * xb[2] + (double)m4[3][c];
            }
            n++;
        }
    }
    return regionSigns((const double (*)[4])h, n, tol, mem[0], mem[1]);
}

/* code 36's clip window (vu_common.hlsli vu_clipw: a flag where x, y or z
 * passes |w|): no flag at any vertex of the box, its pos.w range and 1
 * (as rd_vis.c rd__vis_gs_proof) */
bool rd__native_scissor_proof(const float (*c)[4], const RdVisBox *b)
{
    if (c == NULL || b == NULL || b->n == 0) {
        return false;
    }
    for (int i = 0; i < 4; i++) {
        if (!finite4(c[i])) {
            return false;
        }
    }
    for (int k = 0; k < 4; k++) {
        if (!isfinite(b->lo[k]) || !isfinite(b->hi[k]) || b->lo[k] > b->hi[k]) {
            return false;
        }
    }
    const double ws[2] = {b->lo[3] < 1.0f ? (double)b->lo[3] : 1.0,
                          b->hi[3] > 1.0f ? (double)b->hi[3] : 1.0};
    const double ax = absMax(b->lo[0], b->hi[0]), ay = absMax(b->lo[1], b->hi[1]);
    const double az = absMax(b->lo[2], b->hi[2]);
    const double aw = fabs(ws[0]) > fabs(ws[1]) ? fabs(ws[0]) : fabs(ws[1]);
    /* each lane's tolerance: the shader's float product (vu_mat: four
       products and three sums, each rounded) against the exact one */
    double tol[4];
    for (int k = 0; k < 4; k++) {
        tol[k] = RD_VIS_TOL * (fabs((double)c[0][k]) * ax + fabs((double)c[1][k]) * ay +
                               fabs((double)c[2][k]) * az + fabs((double)c[3][k]) * aw);
    }
    /* linear in (x, y, z, w): the sixteen corners' minima of w, w - x,
       w + x and the same for y and z bound every vertex's */
    for (int k = 0; k < 16; k++) {
        const double x = (double)(k & 1 ? b->hi[0] : b->lo[0]);
        const double y = (double)(k & 2 ? b->hi[1] : b->lo[1]);
        const double z = (double)(k & 4 ? b->hi[2] : b->lo[2]);
        const double w = ws[k >> 3];
        double g[4];
        for (int l = 0; l < 4; l++) {
            g[l] = (double)c[0][l] * x + (double)c[1][l] * y + (double)c[2][l] * z +
                   (double)c[3][l] * w;
            if (!isfinite(g[l])) {
                return false;
            }
        }
        /* w > 0 in float too (twice its tolerance), so |w| is w */
        if (!(g[3] > 2.0 * tol[3])) {
            return false;
        }
        for (int l = 0; l < 3; l++) {
            const double need = tol[3] + tol[l];
            if (!(g[3] - g[l] > need) || !(g[3] + g[l] > need)) {
                return false;
            }
        }
    }
    return true;
}

void rd__native_cut_others(uint32_t kick, uint32_t corner, uint32_t out[2])
{
    /* vu_native_common.hlsli vu_native_cut_fate: the same arithmetic */
    out[0] = kick - 2u + (corner == 0u ? 1u : 0u);
    out[1] = kick - (corner == 2u ? 1u : 0u);
}

int rd__native_cut_fate(uint32_t f0, uint32_t f1, uint32_t f2, uint32_t drawFlags)
{
    const uint32_t fOr = f0 | f1 | f2, fAnd = f0 & f1 & f2;
    /* both flags: the one draw under one plan (every triangle, no mark) */
    const bool one = (drawFlags & ICO_VU_CUT_ONLY) != 0u && (drawFlags & ICO_VU_KICK_ONLY) != 0u;
    const bool cutOnly = !one && (drawFlags & ICO_VU_CUT_ONLY) != 0u;
    const bool kickOnly = !one && (drawFlags & ICO_VU_KICK_ONLY) != 0u;
    if (fOr == 0u) {
        return cutOnly ? RD_NATIVE_CUT_NONE : RD_NATIVE_CUT_KICKED;
    }
    return kickOnly || fAnd != 0u ? RD_NATIVE_CUT_NONE : RD_NATIVE_CUT_CUT;
}

/* ------------------------------------------------------ a command's verdict */

/* code 32's proof (code 34 needs none): the culler's kept box of the stream
   (made once a stream version) through the command's matrix, eight corners */
static bool regionOk(uint32_t id, const RdMeshRec *m, const float (*mem)[4], uint32_t clip)
{
    if (clip != RD_VU_CLIP_REGION) {
        return true;
    }
    RdVisBox box;
    return rd__vis_mesh_box(id, m, &box) && rd__native_region_proof(&mem[16], &box);
}

int rd__native_command(uint32_t id, const RdMeshRec *m, const float (*mem)[4], uint32_t drawFlags,
                       uint32_t clip, uint32_t chain, uint32_t first, uint32_t last,
                       uint32_t firstIndex, uint32_t end, int *form, uint32_t *saved)
{
    (void)drawFlags;
    (void)chain; /* the chain plane's distance is the vertex's own */
    *form = RD_NATIVE_FORM_OWN;
    *saved = 0;
    if (m == NULL || mem == NULL) {
        return RD_NATIVE_NO_MARKS;
    }
    if (!regionOk(id, m, mem, clip)) {
        return RD_NATIVE_NO_REGION;
    }
    /* the hide and later marks, decided per batch at the shared list's
       build (rd_vu_share.h): without a later mark the shared list (a hidden
       triangle's values one: zero area); with one, or marks and no shared
       list (a sheet of the content table), the marks form; a mesh without
       marks needs neither */
    const bool batches = m->batches != NULL && first < last && last <= m->batchCount &&
                         m->batches[first].firstIndex == firstIndex &&
                         m->batches[last - 1u].firstIndex + m->batches[last - 1u].indexCount == end;
    if (m->indexShared != NULL && m->shareUnique != NULL && batches) {
        uint32_t distinct = 0;
        for (uint32_t b = first; b < last; b++) {
            if ((m->shareUnique[b] & RD_VU_SHARE_LATER) != 0u) {
                /* the marks form, through the shared list's later form
                   where it is on (rd_native_share.h: drawn so only through
                   the command's own VuCB, rd_replay_vu.c doVuDraw) */
                *form = RD_NATIVE_FORM_MARKS;
                if (rd__native_share_later(m, first, last, firstIndex, end, saved)) {
                    *form |= (int)RD_NATIVE_FORM_SHARE_NEW;
                }
                return -1;
            }
            distinct += m->shareUnique[b] & RD_VU_SHARE_COUNT;
        }
        const uint32_t count = end - firstIndex;
        *form = RD_NATIVE_FORM_SHARED;
        *saved = count > distinct ? count - distinct : 0u;
        return -1;
    }
    *form = m->kickMark != NULL ? RD_NATIVE_FORM_MARKS : RD_NATIVE_FORM_OWN;
    return -1;
}

/* The lerp's worst difference at one As (rd_native.h), max over d = Cs - Cd
   in -255..255 of |floor(d As / 128) - d|, in closed form: 255 at As 0, and
   2 |As - 128| at every other As (d = +-255 the worst), falling to 0 at 128
   and rising after it.  rd__native_lerp_worst_one is the loop over every d;
   the tests compare the two at every As (rd_native_proof_test.c "c"). */
static uint32_t lerpWorstAt(uint32_t as)
{
    return as == 0u ? 255u : as > 128u ? 2u * (as - 128u) : 2u * (128u - as);
}

/* the cut rule's look-ups and the steps the loop form took for them
   (rd__native_lerp_take; the render thread's) */
static uint64_t s_lerpAsks, s_lerpSteps;

uint32_t rd__native_lerp_worst_one(uint32_t as)
{
    uint32_t worst = 0;
    for (int d = -255; d <= 255; d++) {
        const int prod = d * (int)as;
        /* floor(prod / 128): the GS's arithmetic shift */
        const int q = prod >= 0 ? prod / 128 : -((-prod + 127) / 128);
        const uint32_t e = (uint32_t)(q > d ? q - d : d - q);
        worst = e > worst ? e : worst;
    }
    return worst;
}

uint32_t rd__native_lerp_worst(uint32_t asLo, uint32_t asHi)
{
    /* the loop form's value, the maximum of rd__native_lerp_worst_one over
       As in asLo .. min(asHi, 255), 0 for none: lerpWorstAt falls to As 128
       and rises after it, so a range's maximum is at one of its ends (the
       tests compare every range with the loop's maximum taken As by As) */
    const uint32_t hi = asHi < 255u ? asHi : 255u;
    s_lerpAsks++;
    if (asLo > hi) {
        return 0u;
    }
    s_lerpSteps += (uint64_t)(hi - asLo + 1u) * 511u; /* the loop form's (rd__native_lerp_take) */
    const uint32_t a = lerpWorstAt(asLo), b = lerpWorstAt(hi);
    return a > b ? a : b;
}

void rd__native_lerp_take(uint64_t *asks, uint64_t *steps)
{
    *asks = s_lerpAsks;
    *steps = s_lerpSteps;
    s_lerpAsks = 0;
    s_lerpSteps = 0;
}

int rd__native_cut_verdict(bool abe, uint8_t blend, uint8_t asLo, uint8_t asHi, uint8_t vLo,
                           uint8_t vHi, bool ate, uint8_t atst, uint8_t aref, uint8_t afail,
                           bool zwrite)
{
    if (abe) {
        const bool orderFree = blend == RD_BLEND_CS_AS_ADD_CD || blend == RD_BLEND_CS_FIX_ADD_CD ||
                               blend == RD_BLEND_CD_SUB_CS_AS || blend == RD_BLEND_CD_SUB_CS_FIX;
        /* with Z write on, which of two overlapping triangles passes the Z
           test depends on their order */
        return orderFree && !zwrite ? -1 : RD_NATIVE_NO_CUT;
    }
    if (blend != RD_BLEND_LERP_AS && blend != RD_BLEND_LERP_AS_ALT) {
        return RD_NATIVE_NO_CUT_FORMULA;
    }
    /* the values the alpha test lets through, where it discards */
    uint32_t lo = asLo, vlo = vLo;
    if (ate && afail == RD_AFAIL_KEEP && (atst == RD_ATST_GEQUAL || atst == RD_ATST_GREATER)) {
        const uint32_t pass = (uint32_t)aref + (atst == RD_ATST_GREATER ? 1u : 0u);
        lo = lo > pass ? lo : pass;
        vlo = vlo > pass ? vlo : pass;
    }
    if (lo > asHi) {
        return -1; /* nothing drawn */
    }
    if (rd__native_lerp_worst(lo, asHi) <= RD_NATIVE_GATE_LEVELS) {
        return -1;
    }
    /* the vertices alone past the bound, or the texels */
    return vlo <= vHi && rd__native_lerp_worst(vlo, vHi) > RD_NATIVE_GATE_LEVELS
               ? RD_NATIVE_NO_CUT_VALPHA
               : RD_NATIVE_NO_CUT_TALPHA;
}

bool rd__native_one_plan_free(bool abe, uint8_t blend, bool zwrite)
{
    return abe ? rd__native_cut_verdict(true, blend, 0, 255, 0, 255, false, 0, 0, 0, zwrite) < 0
               : zwrite;
}

bool rd__native_split_b_empty(uint8_t atst, uint8_t aref, uint8_t asLo, uint8_t asHi)
{
    if (asLo > asHi) {
        return true;
    }
    return atst == RD_ATST_GREATER ? asLo > aref : atst == RD_ATST_GEQUAL ? asLo >= aref : false;
}

static int32_t lerpGs(int32_t c, int32_t d, int32_t as)
{
    /* the GS's ((A - B) C >> 7) + D, an arithmetic shift (a floor) */
    const int32_t p = (c - d) * as;
    return (p >= 0 ? p / 128 : -((-p + 127) / 128)) + d;
}

uint32_t rd__native_lerp_order_worst(uint32_t ctLo, uint32_t ctHi, uint32_t kv, uint32_t cv,
                                     uint32_t as, uint32_t b)
{
    uint32_t worst = 0;
    for (uint32_t ct = ctLo; ct <= ctHi && ct < 256u; ct++) {
        const uint32_t k = (ct * kv) >> 7, cc = (ct * cv) >> 7;
        const int32_t K = (int32_t)(k > 255u ? 255u : k), C = (int32_t)(cc > 255u ? 255u : cc);
        const int32_t d = lerpGs(C, K, (int32_t)as) - lerpGs(C, (int32_t)b, (int32_t)as);
        const uint32_t ad = (uint32_t)(d < 0 ? -d : d);
        worst = ad > worst ? ad : worst;
    }
    return worst;
}

uint32_t rd__native_lerp_blend_order_worst(uint32_t ctLo, uint32_t ctHi, uint32_t kv, uint32_t cv,
                                           uint32_t as, uint32_t b)
{
    uint32_t worst = 0;
    for (uint32_t ct = ctLo; ct <= ctHi && ct < 256u; ct++) {
        const uint32_t k = (ct * kv) >> 7, cc = (ct * cv) >> 7;
        const int32_t K = (int32_t)(k > 255u ? 255u : k), C = (int32_t)(cc > 255u ? 255u : cc);
        const int32_t kb = lerpGs(K, (int32_t)b, (int32_t)as);
        const int32_t d = lerpGs(C, kb, (int32_t)as) - lerpGs(C, (int32_t)b, (int32_t)as);
        const uint32_t ad = (uint32_t)(d < 0 ? -d : d);
        worst = ad > worst ? ad : worst;
    }
    return worst;
}

int rd__native_grid_command(uint32_t drawFlags, const float (*mem)[4], const float (*stream)[4],
                            uint32_t streamQw, uint32_t strips, uint32_t stripLen, uint32_t qpv)
{
    /* a two-sided draw under the camera rule draws every triangle its
       region rule drops, clipped (vu_common.hlsli vu_rule_beside,
       vu_drop_fate): the GPU's clipping is the whole rule */
    if ((drawFlags & ICO_VU_CAMERA) != 0u && (drawFlags & ICO_VU_TWO_SIDED) != 0u) {
        return -1;
    }
    RdVisBox b;
    return mem != NULL && rd__vis_grid_box(stream, streamQw, strips, stripLen, qpv, &b) &&
                   rd__native_region_proof(&mem[16], &b)
               ? -1
               : RD_NATIVE_NO_REGION;
}

uint8_t rd__native_fs(uint8_t fs)
{
    switch (fs) {
    case RD_FS_VU:
    case RD_FS_VU_NP:
        return RD_FS_VU_NP;
    case RD_FS_VU_TEXA:
    case RD_FS_VU_TEXA_NP:
        return RD_FS_VU_TEXA_NP;
    default:
        return RD_NATIVE_FS_NONE;
    }
}

/* ---------------------------------------------- the one fused draw's proof */

static bool passEqual(const RdDrawPass *a, const RdDrawPass *b)
{
    /* rd_replay_vu.c vuPassEqual */
    return memcmp(&a->key, &b->key, sizeof(a->key)) == 0 && a->flags == b->flags &&
           a->modeZ == b->modeZ && a->aref == b->aref && a->fix == b->fix && a->fixGs == b->fixGs &&
           a->dstWant == b->dstWant && a->csOnly == b->csOnly;
}

int rd__native_fuse_passes(const RdDrawPass *cut, int nc, const RdDrawPass *kick, int nk,
                           bool dateSt, uint8_t blendFix)
{
    /* without dual-source blending each blended pass is its colour pass
       (ICO_DF_NODUAL_FACTOR) and, its mask with A, the alpha pass after it
       (rd__expand_no_dual): each such pair joined into the pass as planned
       before the split (rd_replay_vu.c vuNoDualJoin's rule, pair by pair:
       an alpha pass whose Z test is not its colour pass's keeps the pair
       apart), so the kick's passes compare one to one.  The kicked pixel then
       rides both passes of its pair: the colour pass at factor 1.0 (its c0.a
       1, vu_common.hlsli vu_dual_out_f's unblended arm under ICO_NO_DUAL:
       (Cs - Cd) x 1 + Cd = Cs), the alpha pass writing its As (with FBA's
       MSB) as the kick's own one pass does */
    RdDrawPass joined[8];
    int nj = 0;
    for (int i = 0; i < nc && nj < 8; i++) {
        if (!(cut[i].flags & ICO_DF_NODUAL_FACTOR)) {
            joined[nj++] = cut[i];
            continue;
        }
        joined[nj] = cut[i];
        joined[nj].flags &= ~(uint32_t)ICO_DF_NODUAL_FACTOR;
        if (i + 1 < nc && rd__no_dual_second(cut, i + 1)) {
            if (cut[i + 1].key.gs.ztst != cut[i].key.gs.ztst) {
                return RD_VU_FUSE_PASSES;
            }
            joined[nj].key.gs.colorMask |= cut[i + 1].key.gs.colorMask;
            i++;
        }
        nj++;
    }
    if (nj != nk || nj < 1) {
        return RD_VU_FUSE_PASSES;
    }
    if (dateSt) {
        return RD_VU_FUSE_DST;
    }
    for (int i = 0; i < nj; i++) {
        const RdDrawPass *c0 = &joined[i];
        const bool uber = rd__uber_on() && c0->key.dst == RHI_DST_READ_ATTACHMENT &&
                          kick[i].key.dst == RHI_DST_READ_ATTACHMENT;
        if (!uber && (c0->key.dst != RHI_DST_READ_NONE || kick[i].key.dst != RHI_DST_READ_NONE)) {
            return RD_VU_FUSE_DST;
        }
        const RdBlendPath bp =
            c0->key.colorFmt == RHI_FMT_RGBA8_UINT ? RD_BP_NONE : rd__blend_path(c0->key.gs.blend);
        if (!uber && bp != RD_BP_LERP && bp != RD_BP_DST_FIX) {
            return RD_VU_FUSE_BLEND;
        }
        /* the native draw takes a no-planes twin, which reads the plane
           distance's sign: no clip plane */
        if (rd__native_fs(c0->key.fs) == RD_NATIVE_FS_NONE || (c0->flags & ICO_DF_PLANE)) {
            return RD_VU_FUSE_PLANES;
        }
        RdDrawPass off = *c0;
        if (uber) {
            off.csOnly = 1;
        } else {
            off.key.gs.blend = RD_BLEND_COUNT;
            off.flags &= ~(uint32_t)(ICO_DF_FIX_FACTOR | ICO_DF_PREMUL | ICO_DF_C1_DST);
            off.fix = blendFix;
            off.dstWant = 0;
        }
        if (!passEqual(&off, &kick[i])) {
            return RD_VU_FUSE_PLANS;
        }
    }
    return -1;
}

/* ------------------------------------------------------------ the counts */

/* the current replay's figures, started again at a new replay */
static void curReplay(void)
{
    if (s_nd.cur.replay != g_rd.replayCounter) {
        memset(&s_nd.cur, 0, sizeof(s_nd.cur));
        s_nd.cur.replay = g_rd.replayCounter;
    }
}

static void replaySeen(void)
{
    if (s_nd.mode == RD_NATIVE_DRAW_ON && s_nd.self == 0) {
        /* the path's numbers every 10 s while it draws (the run's so far) */
        static double s_lastSaid;
        const double now = rd__now_ms();
        if (now - s_lastSaid >= 10000.0) {
            static char text[8192];
            s_lastSaid = now;
            if (rd_native_draw_stats_text(text, sizeof(text)) > 0) {
                rd__log("%s", text);
            }
        }
    }
    if (!s_nd.anyReplay || s_nd.lastReplay != g_rd.replayCounter) {
        s_nd.anyReplay = true;
        s_nd.lastReplay = g_rd.replayCounter;
        s_nd.replays++;
        curReplay();
        s_nd.preEntries += s_nd.cur.entries;
        s_nd.preVerts += s_nd.cur.verts;
        s_nd.preBytes += s_nd.cur.bytes;
        s_nd.dispatches += s_nd.cur.dispatches;
        s_nd.points += s_nd.cur.points;
        s_nd.leftCmds += s_nd.cur.leftCmds;
        s_nd.leftVerts += s_nd.cur.leftVerts;
    }
}

/* the native draws taken since rd__native_seen_reset (the live check's
   bisect: the one command left native, rd_native.h RdNativeSeen) */
static RdNativeSeen s_seen;

bool rd__native_take(uint32_t pass, int list, const char *mesh, uint32_t tris, const char *vs)
{
    if (s_seen.takes++ == 0u) {
        snprintf(s_seen.mesh, sizeof(s_seen.mesh), "%s", mesh != NULL && mesh[0] ? mesh : "?");
        snprintf(s_seen.vs, sizeof(s_seen.vs), "%s", vs != NULL ? vs : "?");
    }
    s_seen.tris += tris;
    const uint32_t n = s_nd.taken++;
    if (s_nd.maxSet && n >= s_nd.max) {
        s_nd.refused[RD_NATIVE_NO_MAX]++;
        return false;
    }
    if (s_nd.maxSet && n + 1u == s_nd.max) {
        rd__log("native draw: draw %u (the last ICO_RD_NATIVE_DRAW_MAX takes): replay %u, pass "
                "%u, list %d, mesh %s, %u triangles, through %s",
                n, g_rd.replayCounter, pass, list, mesh != NULL && mesh[0] ? mesh : "?", tris,
                vs != NULL ? vs : "?");
    }
    return true;
}

void rd__native_drawn(bool joined, uint32_t tris, uint32_t values, uint32_t invocations,
                      uint32_t uniformBytes)
{
    replaySeen();
    s_nd.draws++;
    s_nd.tris += tris;
    s_nd.values += values;
    s_nd.invocations += invocations;
    s_nd.joined += joined ? 1u : 0u;
    s_nd.uniformBytes += uniformBytes;
    if (uniformBytes != 0u) {
        ico_attempt_fire(ICO_ATT_NATIVE_DRAW, 1); /* the ledger's row (drawn, not counted) */
    }
}

void rd__native_seen(int kind)
{
    if (kind >= 0 && kind < RD_NATIVE_KIND_N) {
        s_nd.kindSeen[kind]++;
    }
}

void rd__native_kind(int kind, uint32_t tris, uint32_t invocations)
{
    const int k = kind >= 0 && kind < RD_NATIVE_KIND_N ? kind : RD_NATIVE_KIND_PRELIT;
    s_seen.kind = k;
    s_nd.kindDraws[k]++;
    s_nd.kindTris[k] += tris;
    s_nd.kindInv[k] += invocations;
}

void rd__native_marks(bool lit, uint32_t tris, uint32_t invocations)
{
    s_nd.litMarksInv += lit ? invocations : 0u;
    s_nd.marksDraws++;
    s_nd.marksTris += tris;
    s_nd.marksInv += invocations;
}

void rd__native_cut_command(bool uncut)
{
    if (uncut) {
        s_nd.uncutCmds++;
    } else {
        s_nd.cutCmds++;
    }
}

void rd__native_cut_draw(bool cut, uint32_t tris, uint32_t invocations)
{
    if (cut) {
        s_nd.cutDraws++;
    } else {
        s_nd.cutKicks++;
    }
    s_nd.cutTris += tris;
    s_nd.cutInv += invocations;
    s_nd.cutTotal++;
}

uint64_t rd__native_cut_total(void)
{
    return s_nd.cutTotal;
}

void rd__native_c36_command(int form)
{
    if (form > RD_NATIVE_C36_NONE && form < RD_NATIVE_C36_N) {
        s_nd.c36Cmds[form]++;
        s_nd.c36Total[form]++;
    }
}

void rd__native_fuse_why(int why)
{
    if (why >= 0 && why < RD_NATIVE_FUSE_N) {
        s_nd.fuseWhy[why]++;
    }
}

uint64_t rd__native_c36_total(int form)
{
    return form > RD_NATIVE_C36_NONE && form < RD_NATIVE_C36_N ? s_nd.c36Total[form] : 0u;
}

void rd__native_c36_batches(int form, uint32_t batches)
{
    if (form > RD_NATIVE_C36_NONE && form < RD_NATIVE_C36_N) {
        s_nd.c36Batches[form] += batches;
    }
}

void rd__native_c36_draw(int form, uint32_t tris, uint32_t invocations)
{
    s_seen.c36 |= form > RD_NATIVE_C36_NONE && form < RD_NATIVE_C36_N ? 1u << form : 0u;
    if (form > RD_NATIVE_C36_NONE && form < RD_NATIVE_C36_N) {
        s_nd.c36Tris[form] += tris;
        s_nd.c36Inv[form] += invocations;
    }
}

void rd__native_counted(bool joined, uint32_t tris, uint32_t values, uint32_t invocations)
{
    rd__native_drawn(joined, tris, values, invocations, 0u);
}

void rd__native_verdict_note(bool computed)
{
    if (computed) {
        s_nd.verdictsDone++;
    } else {
        s_nd.verdictsReused++;
    }
}

void rd__native_late(int why)
{
    s_nd.late[why >= 0 && why < RD_NATIVE_NO_N ? why : RD_NATIVE_NO_PASS]++;
}

void rd__native_split(int how)
{
    if (how >= 0 && how < RD_NATIVE_SPLIT_N) {
        s_nd.split[how]++;
    }
}

void rd__native_order(int how)
{
    if (how >= 0 && how < RD_NATIVE_SPLIT_N) {
        s_nd.order[how]++;
    }
}

void rd__native_extra(uint32_t uncutBatches, uint32_t tris)
{
    s_nd.extraCmds++;
    s_nd.extraUncut += uncutBatches;
    s_nd.extraTris += tris;
}

/* the first pipelines made in play with the path on, by their shaders (the
   10 s line names them) */
static char s_made[RD_NATIVE_MADE_NAMED][72];

void rd__native_made_in_play(uint8_t vs, uint8_t fs, uint8_t msaa, uint8_t blend, uint8_t zwrite)
{
    if (rd_native_draw_mode() != RD_NATIVE_DRAW_ON || s_nd.self != 0) {
        return; /* (the start-up check's own replays are at the start) */
    }
    if (s_nd.playMade < RD_NATIVE_MADE_NAMED) {
        snprintf(s_made[s_nd.playMade], sizeof(s_made[0]), "%s + %s%s blend %u zwrite %u",
                 rd__vs_name(vs), rd__fs_name(fs), msaa > 1u ? " 4 samples" : "", blend, zwrite);
        if (msaa > 1u && msaa != 4u) {
            snprintf(s_made[s_nd.playMade], sizeof(s_made[0]), "%s + %s %u samples blend %u",
                     rd__vs_name(vs), rd__fs_name(fs), msaa, blend);
        }
    }
    s_nd.playMade++;
    s_nd.playMadeRef += vs == RD_VS_VU_MAIN || (vs >= RD_VS_VU_PRELIT && vs <= RD_VS_VU_GRID_SPEC);
}

void rd__native_att_pass(bool texa)
{
    s_nd.attPasses++;
    s_nd.attTexa += texa ? 1u : 0u;
}

void rd__native_left(int kind, int why, uint32_t vertices)
{
    if (kind >= 0 && kind < RD_NATIVE_LEFT_KINDS && why >= 0 && why < RD_NATIVE_LEFT_WHYS) {
        s_nd.leftEnt[kind][why]++;
        s_nd.leftVtx[kind][why] += vertices;
    }
}

void rd__native_refuse(int why, int kind, uint32_t tris)
{
    if (kind >= 0 && kind < RD_NATIVE_KIND_N && why >= 0 && why < RD_NATIVE_NO_N) {
        s_nd.keptDraws[kind][why]++;
        s_nd.keptTris[kind][why] += tris;
    }
    if (s_nd.self == 0 && s_nd.mode == RD_NATIVE_DRAW_ON) {
        ico_attempt_fire2(ICO_ATT_NATIVE_DRAW, 1); /* kept on the reference path */
    }
    s_nd.refused[why >= 0 && why < RD_NATIVE_NO_N ? why : RD_NATIVE_NO_PASS]++;
}

void rd__native_cpu(double ms)
{
    s_nd.cpuMs += ms;
}

void rd__native_pipe_ms(double ms)
{
    s_nd.pipeMs += ms;
}

void rd__native_prepass(uint32_t entries, uint64_t vertices, uint64_t bytes)
{
    curReplay();
    s_nd.cur.entries += entries;
    s_nd.cur.verts += vertices;
    s_nd.cur.bytes += bytes;
}

void rd__native_prepass_left(uint32_t vertices)
{
    curReplay();
    s_nd.cur.leftCmds++;
    s_nd.cur.leftVerts += vertices;
}

void rd__native_dispatch(uint32_t points)
{
    curReplay();
    s_nd.cur.dispatches++;
    s_nd.cur.points += points;
}

void rd__native_list_made(uint64_t bytes)
{
    s_nd.lists++;
    s_nd.listBytes += bytes;
}

static uint32_t words(const char *name)
{
    const IcoShaderBlob *b = ico_find_shader(name);
    return b != NULL ? (uint32_t)(b->spirv_len / 4u) : 0u;
}

static void listed(char *out, size_t cap, const uint64_t *v, int n, const char *(*name)(int),
                   uint64_t *sum)
{
    size_t k = 0;
    *sum = 0;
    out[0] = '\0';
    for (int i = 0; i < n; i++) {
        if (v[i] == 0u) {
            continue;
        }
        *sum += v[i];
        const int w = snprintf(out + k, k < cap ? cap - k : 0, "%s%s %llu", k ? ", " : "", name(i),
                               (unsigned long long)v[i]);
        k += w > 0 ? (size_t)w : 0u;
    }
}

static const char *leftWhyName(int why)
{
    static const char *const names[RD_NATIVE_LEFT_NO] = {"velocity", "held", "counted", "program"};
    return why < RD_NATIVE_LEFT_NO ? names[why] : rd__native_refusal_name(why - RD_NATIVE_LEFT_NO);
}

/* the coverage parts: what the pre-pass still records a replay, and the
   draws kept on the reference path, by kind and why (only kinds and whys
   with any) */
static void coverageText(char *out, size_t cap, uint32_t r)
{
    static const char *const kinds[RD_NATIVE_LEFT_KINDS] = {"prelit", "lit", "skinned", "grid",
                                                            "particles"};
    size_t k = 0;
#define CAT(...)                                                                                   \
    do {                                                                                           \
        const int w_ = snprintf(out + k, k < cap ? cap - k : 0, __VA_ARGS__);                      \
        k += w_ > 0 ? (size_t)w_ : 0u;                                                             \
    } while (0)
    CAT("the pre-pass left a replay:");
    bool any = false;
    for (int g = 0; g < RD_NATIVE_LEFT_KINDS; g++) {
        uint64_t e = 0, v = 0;
        for (int w = 0; w < RD_NATIVE_LEFT_WHYS; w++) {
            e += s_nd.leftEnt[g][w];
            v += s_nd.leftVtx[g][w];
        }
        if (e == 0u) {
            continue;
        }
        CAT("%s %s %llu entries %llu vertices (", any ? "," : "", kinds[g],
            (unsigned long long)(e / r), (unsigned long long)(v / r));
        bool first = true;
        for (int w = 0; w < RD_NATIVE_LEFT_WHYS; w++) {
            if (s_nd.leftEnt[g][w] == 0u) {
                continue;
            }
            CAT("%s%s %llu %llu", first ? "" : ", ", leftWhyName(w),
                (unsigned long long)(s_nd.leftEnt[g][w] / r),
                (unsigned long long)(s_nd.leftVtx[g][w] / r));
            first = false;
        }
        CAT(")");
        any = true;
    }
    if (!any) {
        CAT(" nothing");
    }
    CAT(" | kept on the reference path:");
    any = false;
    for (int g = 0; g < RD_NATIVE_KIND_N; g++) {
        uint64_t d = 0, t = 0;
        for (int w = 0; w < RD_NATIVE_NO_N; w++) {
            d += s_nd.keptDraws[g][w];
            t += s_nd.keptTris[g][w];
        }
        if (d == 0u) {
            continue;
        }
        CAT("%s %s %llu draws %llu triangles (", any ? "," : "", kinds[g], (unsigned long long)d,
            (unsigned long long)t);
        bool first = true;
        for (int w = 0; w < RD_NATIVE_NO_N; w++) {
            if (s_nd.keptDraws[g][w] == 0u) {
                continue;
            }
            CAT("%s%s %llu %llu", first ? "" : ", ", rd__native_refusal_name(w),
                (unsigned long long)s_nd.keptDraws[g][w], (unsigned long long)s_nd.keptTris[g][w]);
            first = false;
        }
        CAT(")");
        any = true;
    }
    if (!any) {
        CAT(" nothing");
    }
#undef CAT
}

/* "vu_merge_main_vs + vu_ps 4 samples blend 12 zwrite 0, ..." (the first
   RD_NATIVE_MADE_NAMED, then "and N more") */
static const char *madeText(void)
{
    static char t[RD_NATIVE_MADE_NAMED * 76 + 32];
    size_t k = 0;
    t[0] = '\0';
    const uint64_t named =
        s_nd.playMade < RD_NATIVE_MADE_NAMED ? s_nd.playMade : RD_NATIVE_MADE_NAMED;
    for (uint64_t i = 0; i < named && k < sizeof(t); i++) {
        const int w = snprintf(t + k, sizeof(t) - k, "%s%s", i ? ", " : "", s_made[i]);
        k += w > 0 ? (size_t)w : 0u;
    }
    if (s_nd.playMade > named && k < sizeof(t)) {
        snprintf(t + k, sizeof(t) - k, " and %llu more",
                 (unsigned long long)(s_nd.playMade - named));
    }
    return t;
}

size_t rd_native_draw_stats_text(char *out, size_t cap)
{
    const int mode = rd_native_draw_mode();
    if (mode == RD_NATIVE_DRAW_OFF) {
        const int w = snprintf(out, cap, "native draw: off");
        return w > 0 ? (size_t)w : 0u;
    }
    char why[512];
    uint64_t kept;
    listed(why, sizeof(why), s_nd.refused, RD_NATIVE_NO_N, rd__native_refusal_name, &kept);
    const uint32_t r = s_nd.replays ? s_nd.replays : 1u;
    /* the pre-pass a replay (replays the line counts: those with a native
       or counted draw; the pre-pass runs once a replay) */
    char pre[256];
    (void)snprintf(pre, sizeof(pre),
                   "the pre-pass %llu entries, %llu vertices, %llu record bytes, %llu dispatches "
                   "of %llu points a replay",
                   (unsigned long long)(s_nd.preEntries / r),
                   (unsigned long long)(s_nd.preVerts / r), (unsigned long long)(s_nd.preBytes / r),
                   (unsigned long long)(s_nd.dispatches / r),
                   (unsigned long long)(s_nd.points / r));
    const unsigned long long asked = s_nd.draws + kept;
    char marks[192];
    (void)snprintf(marks, sizeof(marks),
                   "%llu draws in the marks form (%llu triangles, %llu vertex invocations, each "
                   "reading its hide and later marks: vu_native_prelit_marks_vs %u SPIR-V words)",
                   (unsigned long long)s_nd.marksDraws, (unsigned long long)s_nd.marksTris,
                   (unsigned long long)s_nd.marksInv, words("vu_native_prelit_marks_vs"));
    /* the exact cut form (RD_NATIVE_FORM_CUT) and the uncut commands */
    char cut[1024];
    const uint64_t *cc = s_nd.c36Cmds, *cb = s_nd.c36Batches, *ct = s_nd.c36Tris, *ci = s_nd.c36Inv;
    (void)snprintf(cut, sizeof(cut),
                   "%llu code 36 commands in the exact cut form (%llu cut draws and %llu kick "
                   "draws, %llu triangles, %llu vertex invocations, each corner reading its two "
                   "neighbours' clip flags), %llu proved uncut (every vertex inside the clip "
                   "window: drawn once at its GS positions) | code 36 by form (commands, "
                   "batches, triangles, vertex invocations): once by proof %llu %llu %llu %llu, "
                   "once within the gate %llu %llu %llu %llu, once fused %llu %llu %llu %llu, "
                   "twice %llu %llu %llu %llu, kept %llu commands | the one fused draw's "
                   "verdicts (commands): marked %llu, one plan %llu, velocity %llu, off %llu, "
                   "build %llu, passes %llu, dst %llu, blend %llu, planes %llu, plans %llu, "
                   "split %llu, forced %llu",
                   (unsigned long long)s_nd.cutCmds, (unsigned long long)s_nd.cutDraws,
                   (unsigned long long)s_nd.cutKicks, (unsigned long long)s_nd.cutTris,
                   (unsigned long long)s_nd.cutInv, (unsigned long long)s_nd.uncutCmds,
                   (unsigned long long)cc[1], (unsigned long long)cb[1], (unsigned long long)ct[1],
                   (unsigned long long)ci[1], (unsigned long long)cc[2], (unsigned long long)cb[2],
                   (unsigned long long)ct[2], (unsigned long long)ci[2], (unsigned long long)cc[3],
                   (unsigned long long)cb[3], (unsigned long long)ct[3], (unsigned long long)ci[3],
                   (unsigned long long)cc[4], (unsigned long long)cb[4], (unsigned long long)ct[4],
                   (unsigned long long)ci[4], (unsigned long long)cc[5],
                   (unsigned long long)s_nd.fuseWhy[0], (unsigned long long)s_nd.fuseWhy[1],
                   (unsigned long long)s_nd.fuseWhy[2], (unsigned long long)s_nd.fuseWhy[3],
                   (unsigned long long)s_nd.fuseWhy[4], (unsigned long long)s_nd.fuseWhy[5],
                   (unsigned long long)s_nd.fuseWhy[6], (unsigned long long)s_nd.fuseWhy[7],
                   (unsigned long long)s_nd.fuseWhy[8], (unsigned long long)s_nd.fuseWhy[9],
                   (unsigned long long)s_nd.fuseWhy[RD_NATIVE_FUSE_SPLIT],
                   (unsigned long long)s_nd.fuseWhy[RD_NATIVE_FUSE_FORCED]);
    char kinds[768];
    const uint64_t *kd = s_nd.kindDraws, *kt = s_nd.kindTris, *ki = s_nd.kindInv,
                   *ks = s_nd.kindSeen;
    (void)snprintf(
        kinds, sizeof(kinds),
        "by kind (draws, triangles, vertex invocations): prelit %llu %llu %llu, lit %llu %llu "
        "%llu, skinned %llu %llu %llu, grid %llu %llu %llu | the lit kind: %llu vertex "
        "invocations in the marks form, vu_native_lit_vs %u SPIR-V words, vu_native_lit_marks_vs "
        "%u, vu_lit_vs %u | the skinned kind: vu_native_skin_vs %u SPIR-V words, vu_skin_vs %u | "
        "the grid kind: vu_native_grid_vs %u SPIR-V words, vu_grid_vs %u | "
        "commands seen by kind: prelit %llu, lit %llu, skinned %llu, grid %llu",
        (unsigned long long)kd[0], (unsigned long long)kt[0], (unsigned long long)ki[0],
        (unsigned long long)kd[1], (unsigned long long)kt[1], (unsigned long long)ki[1],
        (unsigned long long)kd[2], (unsigned long long)kt[2], (unsigned long long)ki[2],
        (unsigned long long)kd[3], (unsigned long long)kt[3], (unsigned long long)ki[3],
        (unsigned long long)s_nd.litMarksInv, words("vu_native_lit_vs"),
        words("vu_native_lit_marks_vs"), words("vu_lit_vs"), words("vu_native_skin_vs"),
        words("vu_skin_vs"), words("vu_native_grid_vs"), words("vu_grid_vs"),
        (unsigned long long)ks[0], (unsigned long long)ks[1], (unsigned long long)ks[2],
        (unsigned long long)ks[3]);
    char cov[3072];
    coverageText(cov, sizeof(cov), r);
    {
        /* the late refusals (rd__native_late) */
        char lw[256];
        uint64_t nl = 0;
        listed(lw, sizeof(lw), s_nd.late, RD_NATIVE_NO_N, rd__native_refusal_name, &nl);
        const size_t k = strlen(cov);
        (void)snprintf(
            cov + k, sizeof(cov) - k,
            " | %llu late refusals (%s) | verdicts: %llu computed, %llu reused a "
            "replay | %llu pipelines made in play with the path on (%llu of the "
            "reference's VU entries%s%s) | the one fused draw's extra passes: %llu "
            "commands with more cut passes than kick passes, %llu of their batches "
            "proved uncut drawn apart, %llu triangles through the cut's passes | "
            "%llu native passes through the attachment read (%llu textured TEXA) | split plans "
            "(commands): joined exact by proof %llu, joined within the gate %llu, a batch at a "
            "time %llu | one plan's order (commands): joined exact by proof %llu, joined "
            "within the gate %llu",
            (unsigned long long)nl, nl ? lw : "none", (unsigned long long)(s_nd.verdictsDone / r),
            (unsigned long long)(s_nd.verdictsReused / r), (unsigned long long)s_nd.playMade,
            (unsigned long long)s_nd.playMadeRef, s_nd.playMade ? "; " : "", madeText(),
            (unsigned long long)s_nd.extraCmds, (unsigned long long)s_nd.extraUncut,
            (unsigned long long)s_nd.extraTris, (unsigned long long)s_nd.attPasses,
            (unsigned long long)s_nd.attTexa, (unsigned long long)s_nd.split[0],
            (unsigned long long)s_nd.split[1], (unsigned long long)s_nd.split[2],
            (unsigned long long)s_nd.order[0], (unsigned long long)s_nd.order[1]);
    }
    int w;
    if (mode == RD_NATIVE_DRAW_COUNT) {
        w = snprintf(out, cap,
                     "native draw: counted: %llu draws of mesh commands over %u replays "
                     "through the reference path: %llu triangles submitted, %llu index values, "
                     "%llu vertex invocations at most, 148 varying bytes a vertex | %llu code 36 "
                     "batches the native path draws once | %s | %s | %s | %s | %llu draws the "
                     "native path keeps (%s) | %s",
                     (unsigned long long)s_nd.draws, s_nd.replays, (unsigned long long)s_nd.tris,
                     (unsigned long long)s_nd.values, (unsigned long long)s_nd.invocations,
                     (unsigned long long)s_nd.joined, cut, marks, kinds, pre,
                     (unsigned long long)kept, kept ? why : "none", cov);
    } else {
        w = snprintf(
            out, cap,
            "native draw: on: %llu draws of mesh commands over %u replays from the "
            "meshes' own streams: %llu triangles submitted, %llu index values, %llu vertex "
            "invocations at most, 36 varying bytes a vertex (148 on the reference) | %llu code "
            "36 commands drawn once (the reference's cut and kick draws of every batch) | %s | "
            "%s | %s | %s, "
            "%llu commands and %llu vertices left out for the native draw | 0 stream or index "
            "bytes uploaded a picture (%llu bytes of VuCB), %llu shared lists made for it (%llu "
            "bytes once) | vu_native_prelit_vs %u SPIR-V words (vu_main_vs %u, vu_merge_main_vs "
            "%u, vu_prelit_vs %u) | %llu draws kept on the reference path (%s) | the decisions "
            "%.3f ms of the render thread a replay, %.0f ns a draw | its pipeline lookups %.3f "
            "ms a replay (first uses make them) | %s",
            (unsigned long long)s_nd.draws, s_nd.replays, (unsigned long long)s_nd.tris,
            (unsigned long long)s_nd.values, (unsigned long long)s_nd.invocations,
            (unsigned long long)s_nd.joined, cut, marks, kinds, pre,
            (unsigned long long)(s_nd.leftCmds / r), (unsigned long long)(s_nd.leftVerts / r),
            (unsigned long long)(s_nd.uniformBytes / r), (unsigned long long)s_nd.lists,
            (unsigned long long)s_nd.listBytes, words("vu_native_prelit_vs"), words("vu_main_vs"),
            words("vu_merge_main_vs"), words("vu_prelit_vs"), (unsigned long long)kept,
            kept ? why : "none", s_nd.cpuMs / (double)r,
            asked ? s_nd.cpuMs * 1.0e6 / (double)asked : 0.0, s_nd.pipeMs / (double)r, cov);
    }
    if (w > 0 && (size_t)w < cap) {
        /* the meshes written again: into fresh ranges, none in place over a
           range a picture not yet past its fence drew (rd_arena_guard.h);
           then the skinned and later-marked meshes' shared vertices
           (rd_native_share.h) */
        char ar[512], sv[400], vp[768];
        (void)rd__arena_text(ar, sizeof(ar));
        (void)rd__native_share_text(sv, sizeof(sv));
        /* the position-only stream and the grids' shared vertices
           (rd_vtx_pos.h): the position stage's reads a picture */
        (void)rd__vtx_pos_text(vp, sizeof(vp), s_nd.replays);
        const int w2 = snprintf(out + w, cap - (size_t)w, " | %s | %s | %s", ar, sv, vp);
        w += w2 > 0 ? w2 : 0;
    }
    return w > 0 ? (size_t)w : 0u;
}

/* ------------------------------ the live check's and the bench's own hold
 * (rd_native.h, "The native draw against the reference in play"): which
 * commands may draw natively, by their payload offset; the bench's on and
 * off; the tests' fault; what the native draws taken since a reset were */
static struct {
    int n; /* -1: every command (no hold); else the allowed count */
    uint32_t *allowed, cap;
    bool forcedOn;
    int savedMode;
    bool savedHeld;
    int fault; /* ICO_RD_NATIVE_FAULT: -1 not read, 0 off, else the least triangles */
    /* the flicker watch's test (rd__native_fault_frames): the least
       triangles (0 off) and the frames it draws wrong */
    uint32_t winTris, winFirst, winLast;
} s_nb = {.n = -1, .fault = -1};

static int cmpU32(const void *a, const void *b)
{
    const uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

bool rd__native_hold_only(const uint32_t *allowed, int n)
{
    if (n < 0) {
        s_nb.n = -1;
        return true;
    }
    if ((uint32_t)n > s_nb.cap) {
        uint32_t *p = realloc(s_nb.allowed, (size_t)n * sizeof(uint32_t));
        if (p == NULL) {
            return false;
        }
        s_nb.allowed = p;
        s_nb.cap = (uint32_t)n;
    }
    if (n > 0) {
        memcpy(s_nb.allowed, allowed, (size_t)n * sizeof(uint32_t));
        qsort(s_nb.allowed, (size_t)n, sizeof(uint32_t), cmpU32);
    }
    s_nb.n = n;
    return true;
}

bool rd__native_cmd_held(uint32_t payloadOff)
{
    if (s_nb.n < 0) {
        return false;
    }
    return s_nb.n == 0 ||
           bsearch(&payloadOff, s_nb.allowed, (size_t)s_nb.n, sizeof(uint32_t), cmpU32) == NULL;
}

int rd__native_bench_on(int on)
{
    (void)rd_native_draw_mode();
    if (on < 0) {
        if (s_nb.forcedOn) {
            s_nd.mode = s_nb.savedMode;
            s_nd.held = s_nb.savedHeld;
            s_nb.forcedOn = false;
        }
        return 0;
    }
    if (s_nd.mode != RD_NATIVE_DRAW_OFF || s_nd.lost > 0 || !g_rd.vs[RD_VS_VU_NATIVE].id) {
        return s_nd.mode == RD_NATIVE_DRAW_ON ? 1 : 0;
    }
    s_nb.savedMode = s_nd.mode;
    s_nb.savedHeld = s_nd.held;
    s_nb.forcedOn = true;
    s_nd.mode = RD_NATIVE_DRAW_ON;
    s_nd.held = false;
    return 1;
}

bool rd__native_bench_can_on(void)
{
    (void)rd_native_draw_mode();
    return s_nd.mode == RD_NATIVE_DRAW_OFF && s_nd.lost == 0 && g_rd.vs[RD_VS_VU_NATIVE].id != 0;
}

void rd__native_fault_frames(uint32_t tris, uint32_t first, uint32_t last)
{
    s_nb.winTris = tris;
    s_nb.winFirst = first;
    s_nb.winLast = last;
}

bool rd__native_fault(uint32_t tris)
{
    if (s_nb.winTris > 0u && s_nd.self == 0 && tris >= s_nb.winTris) {
        /* a bench replay's frame is its own number past the bench's base */
        const uint32_t f = g_rdPerf.frame >= RD_LIVE_PIC_BENCH_BASE
                               ? g_rdPerf.frame - RD_LIVE_PIC_BENCH_BASE
                               : g_rdPerf.frame;
        if (f >= s_nb.winFirst && f <= s_nb.winLast) {
            return true;
        }
    }
    if (s_nb.fault < 0) {
        const char *e = getenv("ICO_RD_NATIVE_FAULT");
        const long v = e != NULL ? strtol(e, NULL, 10) : 0;
        s_nb.fault = v > 0 && v < 0x7FFFFFFF ? (int)v : 0;
        if (s_nb.fault > 0) {
            rd__log("native draw: the tests' fault (ICO_RD_NATIVE_FAULT=%d): every native draw "
                    "of %d triangles or more draws nothing",
                    s_nb.fault, s_nb.fault);
        }
    }
    return s_nb.fault > 0 && s_nd.self == 0 && tris >= (uint32_t)s_nb.fault;
}

void rd__native_seen_reset(void)
{
    memset(&s_seen, 0, sizeof(s_seen));
    s_seen.kind = -1;
}

void rd__native_seen_get(RdNativeSeen *out)
{
    *out = s_seen;
}

/* rd_fx_box.c: the glow's WORK2 into WORK0 above 1x by the area box over a
 * fixed window of taps, fx_box9x13_ps (rd_fx_box.h says what and why;
 * docs/port/RENDER_PERF.md, "The glow's reduction at fixed taps").
 *
 *   rd__fx_box_why, rd__fx_box_inside, rd__fx_box_rest  the gate and the
 *                         split, pure
 *   rd__fx_box_draw       rd_replay.c doBlurSpriteDraw: the inside by
 *                         fx_box9x13_ps, the rest by fx_plain_ps
 *   rd__fx_box_selftest   fx_plain_ps whole against the split, byte for
 *                         byte on the device (the file's end)
 *
 * The module is made here (rd__fx_box_init, from rd__lamps_init after
 * rd__gpu_init) into g_rd.fs[RD_FS_FX_BOX], an entry past the name table's
 * count (rd_internal.h RD_FS_SLOTS), as rd_fx_plain.c's, on every backend
 * whose shader table holds it and fx_plain_ps. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fx_box.h"
#include "rd_fx_plain.h"
#include "rd_replay.h"
#include "rd_start_checks.h" /* rd__above1x_now */
#include "rd_thread.h"       /* rd__stats_here */
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_FX_BOX_WHY_COUNT] = {
    [RD_FX_BOX_WHY_NONE] = "its inside drawn by fx_box9x13_ps",
    [RD_FX_BOX_WHY_OFF] = ("off (ICO_RD_FX_BOX=0, the build's RD_FX_BOX_DEFAULT 0, the bench's "
                           "variant or the loss ladder)"),
    [RD_FX_BOX_WHY_MODULE] = "no fx_box9x13_ps module in the shader table",
    [RD_FX_BOX_WHY_TEST] = "its self-test has not passed",
    [RD_FX_BOX_WHY_KEY] = "not drawn by fx_plain_ps, or a multisampled pass",
    [RD_FX_BOX_WHY_FLAGS] = "not textured above 1x, or a flag the module holds clear",
    [RD_FX_BOX_WHY_TEXA] = "not an RGBA32 source",
    [RD_FX_BOX_WHY_STEPS] = "an axis not the area box, or its taps past the 9 x 13 window",
    [RD_FX_BOX_WHY_TARGET] = "the destination scaled or cropped",
    [RD_FX_BOX_WHY_INSIDE] = "no destination texel whose window lies inside the source",
    [RD_FX_BOX_WHY_PIPE] = "its pipeline not made",
};

const char *rd__fx_box_why_text(int why)
{
    return why >= 0 && why < RD_FX_BOX_WHY_COUNT ? kWhy[why] : "?";
}

static struct {
    int env;   /* rd__fx_box_env, read at init */
    long lost; /* ICO_LOSS_ROW */
    int test;  /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[240];
    uint64_t taken, seen, inTexels, restTexels;
    int lastWhy;
    bool said[RD_FX_BOX_WHY_COUNT], firstSaid;
    char stateSaid[480];
} s_xb = {.env = -1};

static struct {
    uint64_t taken, seen, inTexels, restTexels, why[RD_FX_BOX_WHY_COUNT];
} s_blk;

static int s_xbForce = -1; /* the bench's variant, kept apart from s_xb (init clears it) */

int rd__fx_box_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_FX_BOX"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    return e[0] == '0' ? 0 : 1;
}

static bool wanted(void)
{
    if (s_xb.lost > 0) {
        return false;
    }
    if (s_xbForce >= 0) {
        return s_xbForce == 1;
    }
    return s_xb.env >= 1 || (s_xb.env < 0 && RD_FX_BOX_DEFAULT);
}

static void stateNote(void);

void rd__fx_box_force(int v)
{
    s_xbForce = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

/* ------------------------------------------------------------- pure parts */

/* common.hlsli GS_RS_BOX_MIN32 and GS_RS_BOX_MAX32: the box above 2 texels a
 * destination texel, at most 32 wide (rd_fx_box_test checks them against
 * the shader's text) */
#define GS_RS_BOX_MIN32_C 64
#define GS_RS_BOX_MAX32_C 1024

/* floor(a / 32), a signed (common.hlsli's >> 5 on an int) */
static int32_t floor32(int32_t a)
{
    return a >= 0 ? a / 32 : -((-a + 31) / 32);
}

int rd__fx_box_taps(int step32)
{
    const int s = step32 < GS_RS_BOX_MAX32_C ? step32 : GS_RS_BOX_MAX32_C;
    /* gs_rs_count: ((lo + s - 1) >> 5) - (lo >> 5) + 1, largest at lo & 31 = 31 */
    return (31 + s - 1) / 32 + 1;
}

int rd__fx_box_why(const IcoDrawCB *cb, const RdPipeKeyInt *use)
{
    if (!use || use->fs != RD_FS_FX_PLAIN || use->gs.msaa > 1u) {
        return RD_FX_BOX_WHY_KEY;
    }
    const uint32_t m = cb->mode[0];
    if ((m & RD_FX_BOX_FIXED) != RD_FX_BOX_FIXED ||
        (m & ~(RD_FX_BOX_FREE | RD_FX_BOX_FIXED)) != 0u) {
        return RD_FX_BOX_WHY_FLAGS;
    }
    if ((cb->mode[1] >> 8) != 0u) { /* TEXFMT_RGBA32 (gs_math.hlsli): TEXA leaves it */
        return RD_FX_BOX_WHY_TEXA;
    }
    const uint32_t steps = (uint32_t)cb->scale[3];
    const int sx = (int)(steps >> 12), sy = (int)(steps & 4095u);
    if (sx <= GS_RS_BOX_MIN32_C || sy <= GS_RS_BOX_MIN32_C || rd__fx_box_taps(sx) > RD_FX_BOX_NX ||
        rd__fx_box_taps(sy) > RD_FX_BOX_NY) {
        return RD_FX_BOX_WHY_STEPS;
    }
    return RD_FX_BOX_WHY_NONE;
}

/* one axis's run of destination texels p (0 .. n - 1, GS 12.4 position org16
 * + 16 p, drawn where it lies in [p0, p1)) whose window of win taps from
 * first(su) lies in [0, asz) and, with the crop's k whole texels added, in
 * [0, lsz): su over U = uv0 + (X - p0) (uv1 - uv0) / (p1 - p0) truncated,
 * round(U s) less the crop (crop16 in [cLo, cHi]) widened by a texel's
 * sixteenth either way for the float steps; *a .. *b, false when none or
 * not one run */
static bool axisRun(int32_t org16, int32_t p0, int32_t p1, int32_t uv0, int32_t uv1, double s,
                    int32_t cLo, int32_t cHi, int32_t step32, int32_t win, int32_t lsz, int32_t asz,
                    uint32_t n, int32_t *a, int32_t *b)
{
    if (p1 <= p0 || uv1 < uv0 || lsz < 1 || asz < 1) {
        return false;
    }
    const int32_t half = (step32 < GS_RS_BOX_MAX32_C ? step32 : GS_RS_BOX_MAX32_C) >> 1;
    const int32_t kLo = floor32(cLo * 2), kHi = floor32(cHi * 2); /* crop16 >> 4: floor(c / 16) */
    int32_t lo = -1, hi = -1, count = 0;
    for (uint32_t p = 0; p < n; p++) {
        const int64_t X = (int64_t)org16 + 16 * (int64_t)p;
        if (X < p0 || X >= p1) {
            continue;
        }
        const int64_t U = uv0 + ((X - p0) * (int64_t)(uv1 - uv0)) / (int64_t)(p1 - p0);
        const double f = (double)U * s;
        const int32_t suLo = (int32_t)floor(f) - 1 - cHi, suHi = (int32_t)ceil(f) + 1 - cLo;
        const int32_t t0 = floor32(2 * suLo - half), t1 = floor32(2 * suHi - half) + win - 1;
        if (t0 < 0 || t1 > asz - 1 || t0 + kLo < 0 || t1 + kHi > lsz - 1) {
            continue;
        }
        lo = lo < 0 ? (int32_t)p : lo;
        hi = (int32_t)p;
        count++;
    }
    if (count == 0 || count != hi - lo + 1) {
        return false;
    }
    *a = lo;
    *b = hi;
    return true;
}

bool rd__fx_box_inside(const IcoDrawCB *cb, int32_t ox16, int32_t oy16, uint32_t dw, uint32_t dh,
                       RhiRect *in)
{
    const uint32_t steps = (uint32_t)cb->scale[3];
    const double sx = cb->scale[0] > 0.0f ? (double)cb->scale[0] : 1.0;
    const double sy = cb->scale[1] > 0.0f ? (double)cb->scale[1] : 1.0;
    /* fx_src_crop16: round(scale.z tex.z 16) in float, either neighbour */
    int32_t cLo = 0, cHi = 0;
    if (cb->scale[2] != 0.0f) {
        const double c = (double)cb->scale[2] * (double)cb->tex[2] * 16.0;
        cLo = (int32_t)floor(c) - 1;
        cHi = (int32_t)ceil(c) + 1;
    }
    int32_t x0, x1, y0, y1;
    if (!axisRun(ox16, (int32_t)cb->param[0], (int32_t)cb->param[2], (int32_t)cb->uvRect[0],
                 (int32_t)cb->uvRect[2], sx, cLo, cHi, (int32_t)(steps >> 12), RD_FX_BOX_NX,
                 (int32_t)cb->aux1[2], (int32_t)cb->tex[2], dw, &x0, &x1) ||
        !axisRun(oy16, (int32_t)cb->param[1], (int32_t)cb->param[3], (int32_t)cb->uvRect[1],
                 (int32_t)cb->uvRect[3], sy, 0, 0, (int32_t)(steps & 4095u), RD_FX_BOX_NY,
                 (int32_t)cb->aux1[3], (int32_t)cb->tex[3], dh, &y0, &y1)) {
        return false;
    }
    *in = (RhiRect){x0, y0, (uint32_t)(x1 - x0 + 1), (uint32_t)(y1 - y0 + 1)};
    return true;
}

uint32_t rd__fx_box_rest(RhiRect sc, RhiRect in, RhiRect out[4])
{
    const int32_t sx1 = sc.x + (int32_t)sc.w, sy1 = sc.y + (int32_t)sc.h;
    const int32_t ix0 = in.x > sc.x ? in.x : sc.x, iy0 = in.y > sc.y ? in.y : sc.y;
    int32_t ix1 = in.x + (int32_t)in.w, iy1 = in.y + (int32_t)in.h;
    ix1 = ix1 < sx1 ? ix1 : sx1;
    iy1 = iy1 < sy1 ? iy1 : sy1;
    uint32_t n = 0;
    if (ix1 <= ix0 || iy1 <= iy0) {
        if (sc.w && sc.h) {
            out[n++] = sc;
        }
        return n;
    }
    if (iy0 > sc.y) { /* above, the whole width */
        out[n++] = (RhiRect){sc.x, sc.y, sc.w, (uint32_t)(iy0 - sc.y)};
    }
    if (sy1 > iy1) { /* below */
        out[n++] = (RhiRect){sc.x, iy1, sc.w, (uint32_t)(sy1 - iy1)};
    }
    if (ix0 > sc.x) { /* left, the inside's rows */
        out[n++] = (RhiRect){sc.x, iy0, (uint32_t)(ix0 - sc.x), (uint32_t)(iy1 - iy0)};
    }
    if (sx1 > ix1) { /* right */
        out[n++] = (RhiRect){ix1, iy0, (uint32_t)(sx1 - ix1), (uint32_t)(iy1 - iy0)};
    }
    return n;
}

static RhiRect clipTo(RhiRect a, RhiRect b)
{
    const int32_t x0 = a.x > b.x ? a.x : b.x, y0 = a.y > b.y ? a.y : b.y;
    const int32_t ax1 = a.x + (int32_t)a.w, bx1 = b.x + (int32_t)b.w;
    const int32_t ay1 = a.y + (int32_t)a.h, by1 = b.y + (int32_t)b.h;
    const int32_t x1 = ax1 < bx1 ? ax1 : bx1, y1 = ay1 < by1 ? ay1 : by1;
    if (x1 <= x0 || y1 <= y0) {
        return (RhiRect){0, 0, 0, 0};
    }
    return (RhiRect){x0, y0, (uint32_t)(x1 - x0), (uint32_t)(y1 - y0)};
}

RdPipeKeyInt rd__fx_box_twin(const RdPipeKeyInt *k)
{
    RdPipeKeyInt t = *k;
    t.fs = RD_FS_FX_BOX;
    return t;
}

uint32_t rd__fx_box_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0)
{
    if (!g_rd.fs[RD_FS_FX_BOX].id || !g_rd.fs[RD_FS_FX_PLAIN].id || !wanted() ||
        !rd__above1x_now()) {
        return n;
    }
    for (uint32_t i = 0; i < n0 && i < max; i++) {
        if (out[i].fs == RD_FS_FX_PLAIN) { /* rd__fx_plain_keys' twins */
            const RdPipeKeyInt t = rd__fx_box_twin(&out[i]);
            n = rd__add_pipe_key(out, max, n, &t);
        }
    }
    return n;
}

bool rd__fx_box_on(void)
{
    return g_rd.fs[RD_FS_FX_BOX].id && wanted() && s_xb.test == 1;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

/* the rects drawn: the inside by box (pb, kb), the rest by plain (pp, kp),
 * each under its scissor; the draws made */
static uint32_t splitDraw(RhiCommandList cl, RhiPipeline pb, const RdPipeKeyInt *kb, RhiPipeline pp,
                          const RdPipeKeyInt *kp, RdUniform frame, RdUniform draw, RhiBindGroup g2,
                          RhiRect inside, const RhiRect *rest, uint32_t nRest)
{
    uint32_t draws = 0;
    for (uint32_t k = 0; k < 1u + nRest; k++) {
        const RhiRect sc = k == 0 ? inside : rest[k - 1u];
        if (!sc.w || !sc.h) {
            continue;
        }
        if (k <= 1u) { /* the box, then plain for every rect after it */
            rd__set_pipeline(cl, k == 0 ? pb : pp, k == 0 ? kb : kp);
            rd__bind_uniform(cl, 0, frame);
            rd__bind_uniform(cl, 1, draw);
            rhi_cmd_set_bind_group(cl, 2, g2);
        }
        rhi_cmd_set_scissor(cl, &sc);
        rd__replay_draw(cl, 3, 0, 1);
        draws++;
    }
    return draws;
}

bool rd__fx_box_draw(Replay *r, RhiCommandList cl, const IcoDrawCB *cb, const RdPipeKeyInt *use,
                     RhiPipeline pipe, const RdTargetRec *tc, RdUniform draw, RhiBindGroup g2)
{
    if (!use || use->fs != RD_FS_FX_PLAIN) {
        return false; /* only fx_plain_ps's sprites are counted */
    }
    s_xb.seen++;
    blkAdd(&s_blk.seen, 1);
    int why = RD_FX_BOX_WHY_NONE;
    RhiRect inside = {0, 0, 0, 0};
    if (!wanted()) {
        why = RD_FX_BOX_WHY_OFF;
    } else if (!g_rd.fs[RD_FS_FX_BOX].id) {
        why = RD_FX_BOX_WHY_MODULE;
    } else if (s_xb.test != 1) {
        why = RD_FX_BOX_WHY_TEST;
    } else if (g_rd.passSamples > 1) {
        why = RD_FX_BOX_WHY_KEY;
    } else if ((why = rd__fx_box_why(cb, use)) != RD_FX_BOX_WHY_NONE) {
        /* why set */
    } else if (!tc || tc->sx != 1.0f || tc->sy != 1.0f || tc->ox != 0.0f) {
        why = RD_FX_BOX_WHY_TARGET;
    } else {
        /* the FrameCB's XYOFFSET (rd_replay.c frameRefresh): r->frameKey
         * holds the gsW, gsH and offset bits it was made with */
        const int32_t ox16 = 16 * (2048 - (int32_t)(r->frameKey[1] >> 1));
        const int32_t oy16 = 16 * (2048 - (int32_t)(r->frameKey[2] >> 1)) +
                             ((r->frameKey[3] & RD_TARGET_HALF_Y) ? 8 : 0);
        if (!rd__fx_box_inside(cb, ox16, oy16, tc->tw, tc->th, &inside) ||
            !(inside = clipTo(inside, r->sc)).w) {
            why = RD_FX_BOX_WHY_INSIDE;
        }
    }
    RdPipeKeyInt kb;
    RhiPipeline pb = {0};
    if (why == RD_FX_BOX_WHY_NONE) {
        kb = rd__fx_box_twin(use);
        pb = rd__get_pipeline(&kb);
        why = pb.id ? RD_FX_BOX_WHY_NONE : RD_FX_BOX_WHY_PIPE;
    }
    if (why != RD_FX_BOX_WHY_NONE) {
        s_xb.lastWhy = why;
        blkAdd(&s_blk.why[why], 1);
        if (why != RD_FX_BOX_WHY_OFF && !s_xb.said[why]) {
            s_xb.said[why] = true;
            rd__log("box: the glow's reduction kept fx_plain_ps whole: %s (frame %u, flags 0x%X, "
                    "steps %u x %u; reported once for this reason)",
                    kWhy[why], g_rd.replayCounter, cb->mode[0], (uint32_t)cb->scale[3] >> 12,
                    (uint32_t)cb->scale[3] & 4095u);
        }
        return false;
    }
    RhiRect rest[4];
    const uint32_t nRest = rd__fx_box_rest(r->sc, inside, rest);
    const uint32_t draws =
        splitDraw(cl, pb, &kb, pipe, use, r->frameBG, draw, g2, inside, rest, nRest);
    rhi_cmd_set_scissor(cl, &r->sc); /* the replay's own again */
    rd__stats_here()->draws += draws;
    const uint64_t inT = (uint64_t)inside.w * inside.h;
    uint64_t restT = 0;
    for (uint32_t k = 0; k < nRest; k++) {
        restT += (uint64_t)rest[k].w * rest[k].h;
    }
    s_xb.taken++;
    s_xb.inTexels += inT;
    s_xb.restTexels += restT;
    blkAdd(&s_blk.taken, 1);
    blkAdd(&s_blk.inTexels, inT);
    blkAdd(&s_blk.restTexels, restT);
    if (!s_xb.firstSaid) {
        s_xb.firstSaid = true;
        rd__log("box: the glow's reduction drawn by fx_box9x13_ps over %ux%u at %d,%d of %ux%u "
                "(%llu texels; %u rects beside it by fx_plain_ps, %llu texels), frame %u (flags "
                "0x%X, steps %u x %u; reported once)",
                inside.w, inside.h, inside.x, inside.y, r->sc.w, r->sc.h, (unsigned long long)inT,
                nRest, (unsigned long long)restT, g_rd.replayCounter, cb->mode[0],
                (uint32_t)cb->scale[3] >> 12, (uint32_t)cb->scale[3] & 4095u);
    }
    return true;
}

static void stateNote(void)
{
    char line[sizeof(s_xb.stateSaid)];
    char lostWords[192];
    snprintf(lostWords, sizeof(lostWords),
             "for this start: the loss ladder, %ld start%s in a row before this one lost the "
             "graphics device or hung its driver, ICO_LOSS_ROW %ld; nothing written to the "
             "settings",
             s_xb.lost, s_xb.lost == 1 ? "" : "s", s_xb.lost);
    const char *how = s_xb.lost > 0    ? lostWords
                      : s_xbForce == 0 ? "the bench's variant: off"
                      : s_xbForce == 1 ? "the bench's variant: on"
                      : s_xb.env == 0  ? "ICO_RD_FX_BOX=0"
                      : s_xb.env == 1  ? "ICO_RD_FX_BOX=1"
                      : s_xb.env == 2
                          ? "ICO_RD_FX_BOX=sabotage"
                          : (RD_FX_BOX_DEFAULT ? "the build's default" : "RD_FX_BOX_DEFAULT 0");
    if (!wanted()) {
        snprintf(line, sizeof(line), "off (%s)", how);
    } else if (!g_rd.fs[RD_FS_FX_BOX].id) {
        snprintf(line, sizeof(line), "off (%s): %s", how,
                 !g_rd.hasDevice ? "no device"
                                 : "no fx_box9x13_ps or fx_plain_ps module in the shader table; "
                                   "fx_plain_ps draws it whole");
    } else if (s_xb.test == 1) {
        snprintf(line, sizeof(line), "on (%s; self-test %s)", how, s_xb.words);
    } else {
        snprintf(line, sizeof(line), "off until its self-test passes (%s; self-test %s)", how,
                 s_xb.words[0] ? s_xb.words : "not run yet");
    }
    if (strcmp(line, s_xb.stateSaid) != 0) {
        snprintf(s_xb.stateSaid, sizeof(s_xb.stateSaid), "%s", line);
        rd__log("box: the glow's reduction at fixed taps (fx_box9x13_ps: the area box over 9 x 13 "
                "taps at immediate offsets where the source's addressing is the identity, "
                "fx_plain_ps beside it): %s",
                line);
    }
}

void rd__fx_box_init(void)
{
    rd__fx_box_shutdown(); /* a renderer made again without a shutdown */
    memset(&s_xb, 0, sizeof(s_xb));
    s_xb.env = rd__fx_box_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_xb.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_xb.lost = s_xb.lost > 0 ? s_xb.lost : 0;
    if (g_rd.hasDevice && wanted() && g_rd.fs[RD_FS_FX_PLAIN].id &&
        ico_find_shader(RD_FX_BOX_NAME)) {
        g_rd.fs[RD_FS_FX_BOX] = rd__make_shader(RD_FX_BOX_NAME);
    }
    stateNote();
}

void rd__fx_box_shutdown(void)
{
    if (g_rd.fs[RD_FS_FX_BOX].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fs[RD_FS_FX_BOX]);
    }
    g_rd.fs[RD_FS_FX_BOX] = (RhiShader){0};
}

int rd__fx_box_test_state(const char **words)
{
    if (words) {
        *words = s_xb.words[0] ? s_xb.words : "not run";
    }
    return s_xb.test;
}

void rd__fx_box_counts(uint64_t *taken, uint64_t *seen, uint64_t *inTexels, uint64_t *restTexels,
                       int *lastWhy)
{
    *taken = s_xb.taken;
    *seen = s_xb.seen;
    *inTexels = s_xb.inTexels;
    *restTexels = s_xb.restTexels;
    *lastWhy = s_xb.lastWhy;
}

void rd__fx_box_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    const uint64_t inT = __atomic_exchange_n(&s_blk.inTexels, 0, __ATOMIC_RELAXED);
    const uint64_t restT = __atomic_exchange_n(&s_blk.restTexels, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_FX_BOX_WHY_COUNT];
    for (int i = 0; i < RD_FX_BOX_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (seen == 0) {
        return;
    }
    char why[768] = "";
    size_t at = 0;
    for (int i = 1; i < RD_FX_BOX_WHY_COUNT; i++) {
        if (!w[i]) {
            continue;
        }
        const int m = snprintf(why + at, sizeof(why) - at, "%s%llu %s", at ? ", " : " (",
                               (unsigned long long)w[i], kWhy[i]);
        if (m < 0 || (size_t)m >= sizeof(why) - at) {
            break;
        }
        at += (size_t)m;
    }
    fprintf(stderr,
            "window: box: %llu glow reductions at fixed taps of %llu by fx_plain_ps (%llu "
            "texels by fx_box9x13_ps, %llu beside them by fx_plain_ps), %llu kept whole%s%s\n",
            (unsigned long long)taken, (unsigned long long)seen, (unsigned long long)inT,
            (unsigned long long)restT, (unsigned long long)(seen > taken ? seen - taken : 0u), why,
            at ? ")" : "");
}

/* ------------------------------------------------------------ the self-test
 * Three forms of the glow's reduction drawn both ways (fx_plain_ps over the
 * whole destination; the split: rd__fx_box_inside's texels by fx_box9x13_ps,
 * the rest by fx_plain_ps) from a random RGBA8 source at the case's scale
 * into a random RGBA8 destination at scale 1, read back and compared byte
 * for byte; the inside must hold texels.  The sprite covers the destination
 * and reads 2 GS columns and 3.5 GS rows of the source a texel (the glow's
 * WORK2 816 x 448 into WORK0 408 x 128).  Each band a DrawCB form:
 *   0  the glow's: TCC, LINEAR, PABE, the clamps, RGBAQ 128 (flags 0x2179)
 *   1  REPEAT both ways (no clamp), FBA, another RGBAQ under MODULATE
 *   2  DECAL with an alpha test GREATER 50 AFAIL FB_ONLY
 * The cases: p4xl (the source at 3.75 x 3.214: steps 240 x 360, the window's
 * own; 204 x 64), 2x (2 x 2: steps 128 x 224; 96 x 56). */
#define XB_BANDS 3u

static uint8_t xbLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x7F4A7C15u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

typedef struct XbCase {
    const char *name;
    uint32_t w, h;   /* the destination's texels and GS frame (scale 1) */
    float sx, sy;    /* the source's scale: its GS frame 2w x 3.5h */
    uint32_t sw, sh; /* its texels */
} XbCase;

static void xbCb(IcoDrawCB *cb, uint32_t b, const XbCase *c, bool sabotage)
{
    static const struct {
        uint32_t flags;
        uint8_t rgba[4];
        uint32_t test, aref;
    } kBand[XB_BANDS] = {
        {RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_CLAMP_S | RD_FXF_CLAMP_T |
             RD_FXF_PABE | RD_FXF_ABOVE1X,
         {128, 128, 128, 128},
         0u,
         0u},
        {RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_FBA | RD_FXF_ABOVE1X, {100, 140, 60, 128}, 0u, 0u},
        {RD_FXF_TEXTURED | (1u << RD_FXF_TFX_SHIFT) | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_ABOVE1X,
         {200, 30, 90, 70},
         6u | (1u << 8) | (1u << 16),
         50u},
    };

    memset(cb, 0, sizeof(*cb));
    const int32_t ox = (int32_t)(2048u - (c->w >> 1)), oy = (int32_t)(2048u - (c->h >> 1));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = kBand[b].rgba[k];
    }
    if (sabotage && b == 0) {
        cb->col[0] = 127u; /* another RGBAQ: MODULATE changes the colour */
    }
    cb->mode[0] = kBand[b].flags;
    cb->mode[1] = 0u; /* TEXFMT RGBA32 */
    cb->mode[2] = kBand[b].test;
    cb->mode[3] = kBand[b].aref;
    cb->blend[0] = rd__alpha_register(RD_BLEND_LERP_AS);
    cb->blend[2] = 1u;
    cb->param[0] = (float)(16 * ox);
    cb->param[1] = (float)(16 * oy);
    cb->param[2] = (float)(16 * ox + 16 * (int32_t)c->w);
    cb->param[3] = (float)(16 * oy + 16 * (int32_t)c->h);
    cb->uvRect[0] = 8.0f;
    cb->uvRect[1] = 8.0f;
    cb->uvRect[2] = 8.0f + 32.0f * (float)c->w;
    cb->uvRect[3] = 8.0f + 56.0f * (float)c->h;
    cb->tex[0] = 1024.0f; /* TEX0's size, the source's GS frame within it */
    cb->tex[1] = 512.0f;
    cb->tex[2] = (float)c->sw;
    cb->tex[3] = (float)c->sh;
    cb->scale[0] = c->sx;
    cb->scale[1] = c->sy;
    const uint32_t stx = (uint32_t)(64.0f * c->sx + 0.5f), sty = (uint32_t)(112.0f * c->sy + 0.5f);
    cb->scale[3] = (float)(stx * 4096u + sty);
    rd__replay_blur_aux1(cb);
}

/* fx_plain_ps's start-up key (rd_fx_plain.c's twin of the fx_sprite_ps key
 * without a blend at Z ALWAYS without the Z write) */
static RdPipeKeyInt xbPlainKey(void)
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.colorMask = 0xF;
    s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    s.ds.test.ztst = RD_ZTST_ALWAYS;
    s.ds.zwrite = RD_ZWRITE_OFF;
    const RdPipeKeyInt g = rd__blur_key(&s, RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, NULL, 0);
    return rd__fx_plain_twin(&g);
}

static bool xbRun(const XbCase *c, bool sabotage, const char **why, int *bad, uint8_t got[4],
                  uint8_t want[4], uint64_t *texels, uint64_t *inside)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (c->w * 4u + a - 1u) / a * a, sPitch = (c->sw * 4u + a - 1u) / a * a;
    const uint64_t dBytes = (uint64_t)dPitch * c->h, sBytes = (uint64_t)sPitch * c->sh;
    RhiTexture src = rhi_create_texture(
        &(RhiTextureDesc){c->sw, c->sh, 1, fmt, usage, "rd fx box test source", 0});
    RhiTexture dst[2];
    for (int k = 0; k < 2; k++) {
        dst[k] =
            rhi_create_texture(&(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd fx box test", 0});
    }
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){dBytes + sBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd fx box test"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(c->w * 4u + 1024u) * c->h + 4096u;
    uint8_t *back[2] = {(uint8_t *)malloc(backSize), (uint8_t *)malloc(backSize)};
    *why = NULL;
    *bad = -1;
    const RdPipeKeyInt kp = xbPlainKey(), kb = rd__fx_box_twin(&kp);
    const RhiPipeline pp = rd__get_pipeline(&kp), pb = rd__get_pipeline(&kb);
    if (!src.id || !dst[0].id || !dst[1].id || !m || !back[0] || !back[1]) {
        *why = "no memory for its textures";
    } else if (!pp.id || !pb.id) {
        *why = "its pipelines missing";
    } else {
        for (uint32_t y = 0; y < c->h; y++) {
            for (uint32_t x = 0; x < c->w * 4u; x++) {
                m[(size_t)y * dPitch + x] = xbLevel(y * c->w * 4u + x, 11u);
            }
        }
        for (uint32_t y = 0; y < c->sh; y++) {
            for (uint32_t x = 0; x < c->sw * 4u; x++) {
                m[dBytes + (size_t)y * sPitch + x] = xbLevel(y * c->sw * 4u + x, 12u);
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            *why = "no command list";
        } else {
            rd__upload_textures(cl);
            RhiState ss = RHI_STATE_UNDEFINED, ds[2] = {RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED};
            rd__transition(cl, src, &ss, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, dBytes, sPitch, src, 0,
                                           (RhiRect){0, 0, c->sw, c->sh});
            rd__transition(cl, src, &ss, RHI_STATE_SHADER_READ);
            const int32_t ox = (int32_t)(2048u - (c->w >> 1)), oy = (int32_t)(2048u - (c->h >> 1));
            const RdUniform frame = rd__frame_group_ex(c->w, c->h, (float)ox, (float)oy,
                                                       1.0f / 16777216.0f, 1.0f, 1.0f, 1.0f);
            const RhiViewport vp = {0.0f, 0.0f, (float)c->w, (float)c->h, 0.0f, 1.0f};
            RhiBinding bd[3];
            memset(bd, 0, sizeof(bd));
            bd[0].slot = 1;
            bd[0].type = RHI_BIND_SAMPLED_TEXTURE;
            bd[0].texture = src;
            bd[0].aspect = RHI_ASPECT_COLOR;
            bd[1].slot = 1;
            bd[1].type = RHI_BIND_SAMPLER;
            bd[1].sampler =
                rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
            bd[2].slot = 2;
            bd[2].type = RHI_BIND_SAMPLED_TEXTURE;
            bd[2].texture = g_rd.dummy; /* no destination read */
            bd[2].aspect = RHI_ASPECT_COLOR;
            const RhiBindGroup g = rd__replay_bind_group(g_rd.layoutTex, bd, 3);
            if (!g.id || !frame.group.id) {
                *why = "no bind group";
            }
            for (int k = 0; k < 2; k++) {
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_COPY_DST);
                rhi_cmd_copy_buffer_to_texture(cl, up, 0, dPitch, dst[k], 0,
                                               (RhiRect){0, 0, c->w, c->h});
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_RENDER_TARGET);
                RhiRenderPassDesc p;
                memset(&p, 0, sizeof(p));
                p.color[0].texture = dst[k];
                p.color[0].load = RHI_LOAD_LOAD;
                p.color[0].store = RHI_STORE_STORE;
                p.colorCount = 1;
                p.width = c->w;
                p.height = c->h;
                rhi_cmd_begin_render_pass(cl, &p);
                rhi_cmd_set_viewport(cl, &vp);
                for (uint32_t b = 0; !*why && b < XB_BANDS; b++) {
                    const uint32_t y0 = c->h * b / XB_BANDS, y1 = c->h * (b + 1u) / XB_BANDS;
                    const RhiRect band = {0, (int32_t)y0, c->w, y1 - y0};
                    IcoDrawCB cb;
                    xbCb(&cb, b, c, sabotage && k == 1);
                    const RdUniform du = rd__draw_group(&cb);
                    if (k == 0) {
                        rhi_cmd_set_scissor(cl, &band);
                        rd__set_pipeline(cl, pp, &kp);
                        rd__bind_uniform(cl, 0, frame);
                        rd__bind_uniform(cl, 1, du);
                        rhi_cmd_set_bind_group(cl, 2, g);
                        rhi_cmd_draw(cl, 3, 0, 1);
                        continue;
                    }
                    RhiRect in = {0, 0, 0, 0};
                    if (!rd__fx_box_inside(&cb, 16 * ox, 16 * oy, c->w, c->h, &in)) {
                        *why = "no inside in a band";
                        break;
                    }
                    in = clipTo(in, band);
                    *inside += (uint64_t)in.w * in.h;
                    RhiRect rest[4];
                    const uint32_t nRest = rd__fx_box_rest(band, in, rest);
                    (void)splitDraw(cl, pb, &kb, pp, &kp, frame, du, g, in, rest, nRest);
                }
                rhi_cmd_end_render_pass(cl);
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_COPY_SRC);
            }
            rhi_end_commands(cl);
            rhi_submit(cl);
            rhi_wait_idle();
        }
        uint32_t rp[2] = {0, 0};
        for (int k = 0; k < 2 && !*why; k++) {
            if (!rhi_readback_texture(dst[k], RHI_ASPECT_COLOR, back[k], backSize, &rp[k]) ||
                rp[k] < c->w * 4u || (size_t)rp[k] * c->h > backSize) {
                *why = "its readback failed";
            }
        }
        for (uint32_t i = 0; !*why && i < c->w * c->h && *bad < 0; i++) {
            const uint32_t x = i % c->w, y = i / c->w;
            memcpy(want, back[0] + (size_t)y * rp[0] + x * 4u, 4);
            memcpy(got, back[1] + (size_t)y * rp[1] + x * 4u, 4);
            if (memcmp(got, want, 4) != 0) {
                *bad = (int)i;
            }
        }
        if (!*why) {
            *texels += (uint64_t)c->w * c->h;
        }
    }
    if (m) {
        rhi_unmap_buffer(up);
    }
    rhi_wait_idle();
    if (src.id) {
        rhi_destroy_texture(src);
    }
    for (int k = 0; k < 2; k++) {
        if (dst[k].id) {
            rhi_destroy_texture(dst[k]);
        }
    }
    if (up.id) {
        rhi_destroy_buffer(up);
    }
    free(back[0]);
    free(back[1]);
    return *why == NULL;
}

bool rd__fx_box_selftest(void)
{
    s_xb.test = 0;
    s_xb.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !g_rd.fs[RD_FS_FX_BOX].id ||
        !g_rd.fs[RD_FS_FX_PLAIN].id || !wanted()) {
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    s_xb.test = 2;
    static const XbCase cases[2] = {
        {"p4xl", 204, 64, 3.75f, 3.214f, 1530, 720},
        {"2x", 96, 56, 2.0f, 2.0f, 384, 392},
    };
    const RdPipeKeyInt kp = xbPlainKey();
    for (uint32_t i = 0; i < 2u; i++) {
        for (uint32_t b = 0; b < XB_BANDS; b++) {
            IcoDrawCB cb;
            xbCb(&cb, b, &cases[i], false);
            if (rd__fx_box_why(&cb, &kp) != RD_FX_BOX_WHY_NONE) {
                snprintf(s_xb.words, sizeof(s_xb.words),
                         "not run: band %u of case %s refused by the gate", b, cases[i].name);
                stateNote();
                return false;
            }
        }
    }
    const bool sabotage = s_xb.env == 2;
    uint64_t texels = 0, inside = 0;
    const char *why = NULL;
    int bad = -1;
    uint32_t badCase = 0;
    uint8_t got[4] = {0}, want[4] = {0};
    for (uint32_t i = 0; i < 2u && !why && bad < 0; i++) {
        badCase = i;
        (void)xbRun(&cases[i], sabotage, &why, &bad, got, want, &texels, &inside);
    }
    if (!why && bad < 0 && inside == 0) {
        why = "no texel inside: the path did not run";
    }
    /* no brackets in the words: the tests read them up to the next ')' */
    if (!why && bad < 0) {
        s_xb.test = 1;
        snprintf(s_xb.words, sizeof(s_xb.words),
                 "passed: %llu texels the same, %llu of them by the fixed taps, from sources at "
                 "3.75x3.214 and 2x, three forms each",
                 (unsigned long long)texels, (unsigned long long)inside);
        rd__log("box: the glow's reduction at fixed taps (fx_box9x13_ps; self-test: %llu texels "
                "the same, %llu of them by the fixed taps, the glow's form, REPEAT with FBA, DECAL "
                "with an alpha test): the same bytes",
                (unsigned long long)texels, (unsigned long long)inside);
    } else if (why) {
        snprintf(s_xb.words, sizeof(s_xb.words), "not run: %s, case %s", why, cases[badCase].name);
        rd__log("box: self-test not run (%s, case %s): fx_plain_ps draws it whole", why,
                cases[badCase].name);
    } else {
        const XbCase *c = &cases[badCase];
        snprintf(s_xb.words, sizeof(s_xb.words), "failed at texel %d of case %s", bad, c->name);
        rd__log("box: self-test failed at texel %d (%u, %u) of case %s (%ux%u): "
                "%02X%02X%02X%02X for %02X%02X%02X%02X%s: fx_plain_ps draws it whole",
                bad, (uint32_t)bad % c->w, (uint32_t)bad / c->w, c->name, c->w, c->h, got[0],
                got[1], got[2], got[3], want[0], want[1], want[2], want[3],
                sabotage ? " (ICO_RD_FX_BOX=sabotage)" : "");
    }
    stateNote();
    return s_xb.test == 1;
}

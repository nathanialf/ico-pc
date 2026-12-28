/* rd_glow_straight.c: the glow's paste, the glow's mask and the constant
 * fold by straight-line entries over their inside (rd_glow_straight.h says
 * what, why and how exact; port/shaders/glow_straight.hlsl).
 *
 *   rd__glow_straight_why, rd__glow_straight_cover  the gate and the
 *                         constant fold's split, pure (the textured ones'
 *                         split is rd_fx_straight.c rd__fx_straight_inside)
 *   rd__glow_straight_draw  rd_fx_plan.c fxDraw: the rest by the replaced
 *                         entry, the inside by the straight-line one
 *   rd__glow_straight_selftest  the replaced entry whole against the split,
 *                         byte for byte on the device (the file's end)
 *
 * The modules are made by the self-test (nothing of them exists on the
 * device before it) into g_rd.fs[RD_FS_GLS_PASTE .. RD_FS_GLS_CONST],
 * entries past the name table's count (rd_internal.h RD_FS_SLOTS). */
#include "rd_glow_straight.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_const_spec.h"
#include "rd_fx_box.h" /* rd__fx_box_rest: the rects beside the inside */
#include "rd_fx_plain.h"
#include "rd_fx_straight.h" /* rd__fx_straight_inside, rd__fx_straight_view */
#include "rd_mask_spec.h"
#include "rd_paste_spec.h"
#include "rd_post_lean.h" /* the paste's inside by its lean entry */
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_GLS_WHY_COUNT] = {
    [RD_GLS_WHY_NONE] = "its inside drawn by its straight-line entry",
    [RD_GLS_WHY_OFF] = ("off (ICO_RD_GLOW_STRAIGHT=0, the build's RD_GLOW_STRAIGHT_DEFAULT 0, the "
                        "bench's variant or the loss ladder)"),
    [RD_GLS_WHY_TEST] = "its self-test has not passed",
    [RD_GLS_WHY_KEY] = "a multisampled pass, the local read or another pipeline state",
    [RD_GLS_WHY_TFX] = "not MODULATE with TCC and LINEAR",
    [RD_GLS_WHY_TEXFMT] = "its source not RGBA32",
    [RD_GLS_WHY_BLEND] = "another ALPHA register",
    [RD_GLS_WHY_ATEST] = "another alpha test",
    [RD_GLS_WHY_SCALE] = "a source scale unset, or the target below 1x on an axis",
    [RD_GLS_WHY_TEST1] = "its self-test at 1x has not passed",
    [RD_GLS_WHY_FRAME] = "the bound frame constants not among the last 16 made",
    [RD_GLS_WHY_INSIDE] = "no destination texel inside in one run",
    [RD_GLS_WHY_SMALL] = "its inside no larger than the rest",
    [RD_GLS_WHY_PIPE] = "its pipeline not made",
};

static const char *const kName[RD_GLS_COUNT] = {RD_GLS_PASTE_NAME, RD_GLS_MASK_NAME,
                                                RD_GLS_CONST_NAME, RD_GLS_PASTE_NAME};
static const char *const kTag[RD_GLS_COUNT] = {"paste", "mask", "const", "blur"};
static const char *const kWhat[RD_GLS_COUNT] = {"the glow's paste", "the glow's mask",
                                                "the constant fold", "the blur's steps"};
static const char *const kOld[RD_GLS_COUNT] = {"fx_paste_ps", "fx_mask_ps", "fx_const_ps",
                                               "fx_plain_ps"};

const char *rd__glow_straight_why_text(int why)
{
    return why >= 0 && why < RD_GLS_WHY_COUNT ? kWhy[why] : "?";
}

const char *rd__glow_straight_entry_name(int e)
{
    return e >= 0 && e < RD_GLS_COUNT ? kName[e] : "?";
}

int rd__glow_straight_fs(int e)
{
    return e == RD_GLS_PASTE  ? RD_FS_GLS_PASTE
           : e == RD_GLS_BLUR ? RD_FS_GLS_PASTE /* the paste's module */
           : e == RD_GLS_MASK ? RD_FS_GLS_MASK
                              : RD_FS_GLS_CONST;
}

const char *rd__glow_straight_fs_name(int fs)
{
    return fs == RD_FS_GLS_PASTE   ? RD_GLS_PASTE_NAME
           : fs == RD_FS_GLS_MASK  ? RD_GLS_MASK_NAME
           : fs == RD_FS_GLS_CONST ? RD_GLS_CONST_NAME
                                   : NULL;
}

typedef struct GlsEntry {
    int test;  /* 0 not run, 1 passed, 2 failed or not run with a reason */
    int test1; /* the same at 1x (run where test passed) */
    char words[320];
    uint64_t taken, seen, inTexels, restTexels;
    int lastWhy;
    bool said[RD_GLS_WHY_COUNT], firstSaid;
} GlsEntry;

static struct {
    int env;
    long lost;
    GlsEntry e[RD_GLS_COUNT];
    char stateSaid[1900];
} s_gl = {.env = -1};

static struct {
    uint64_t taken, seen, inTexels, restTexels, why[RD_GLS_WHY_COUNT];
} s_blk[RD_GLS_COUNT];

static int s_force[RD_GLS_COUNT] = {-1, -1, -1, -1};

int rd__glow_straight_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_GLOW_STRAIGHT"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    return e[0] == '0' ? 0 : 1;
}

static bool wanted(int e)
{
    if (s_gl.lost > 0) {
        return false;
    }
    if (s_force[e] >= 0) {
        return s_force[e] == 1;
    }
    return s_gl.env >= 1 || (s_gl.env < 0 && RD_GLOW_STRAIGHT_DEFAULT);
}

static void stateNote(void);

void rd__glow_straight_force(int e, int v)
{
    if (e < 0 || e >= RD_GLS_COUNT) {
        return;
    }
    s_force[e] = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

bool rd__glow_straight_on(int e)
{
    return e >= 0 && e < RD_GLS_COUNT && g_rd.fs[rd__glow_straight_fs(e)].id && wanted(e) &&
           s_gl.e[e].test == 1;
}

int rd__glow_straight_test_state(int e, const char **words)
{
    if (e < 0 || e >= RD_GLS_COUNT) {
        return 0;
    }
    if (words) {
        *words = s_gl.e[e].words[0] ? s_gl.e[e].words : "not run";
    }
    return s_gl.e[e].test;
}

/* ------------------------------------------------------------- pure parts */

int rd__glow_straight_entry_of(int fs)
{
    return fs == RD_FS_FX_PASTE   ? RD_GLS_PASTE
           : fs == RD_FS_FX_MASK  ? RD_GLS_MASK
           : fs == RD_FS_FX_CONST ? RD_GLS_CONST
           : fs == RD_FS_FX_PLAIN ? RD_GLS_BLUR
                                  : -1;
}

int rd__glow_straight_why(int e, const IcoDrawCB *cb)
{
    const uint32_t fl = cb->mode[0];
    if (e == RD_GLS_PASTE) {
        /* fx_paste_ps's free bits: TFX MODULATE, TCC and LINEAR wanted */
        if (((fl >> RD_FXF_TFX_SHIFT) & 3u) != 0u || (fl & RD_FXF_TCC) == 0u ||
            (fl & RD_FXF_LINEAR) == 0u) {
            return RD_GLS_WHY_TFX;
        }
        if (cb->blend[0] != RD_GLS_PASTE_REG) {
            return RD_GLS_WHY_BLEND;
        }
        return RD_GLS_WHY_NONE;
    }
    if (e == RD_GLS_MASK) {
        /* fx_alpha_only reads TCC and LINEAR alone of the texture's bits */
        if ((fl & RD_FXF_TCC) == 0u || (fl & RD_FXF_LINEAR) == 0u) {
            return RD_GLS_WHY_TFX;
        }
        if ((cb->mode[1] >> 8) != 0u) {
            return RD_GLS_WHY_TEXFMT; /* TEXFMT_RGBA32 is 0 */
        }
        if (((cb->mode[2] >> 8) & 1u) == 0u || (cb->mode[2] & 0xFFu) != RD_ATST_LESS ||
            ((cb->mode[2] >> 16) & 3u) != RD_AFAIL_KEEP) {
            return RD_GLS_WHY_ATEST;
        }
        if (!(cb->scale[0] > 0.0f) || !(cb->scale[1] > 0.0f)) {
            return RD_GLS_WHY_SCALE;
        }
        return RD_GLS_WHY_NONE;
    }
    if (e == RD_GLS_BLUR) {
        /* fx_plain_ps's free bits: a textured sprite by the GS bilinear, its
           colour MODULATE's (HIGHLIGHT adds an A of 0) */
        const uint32_t tfx = (fl >> RD_FXF_TFX_SHIFT) & 3u;
        if ((fl & RD_FXF_TEXTURED) == 0u || (fl & RD_FXF_TCC) == 0u || (fl & RD_FXF_LINEAR) == 0u ||
            (fl & RD_FXF_ABOVE1X) != 0u || !(tfx == 0u || (tfx == 2u && cb->col[3] == 0u))) {
            return RD_GLS_WHY_TFX;
        }
        if ((cb->mode[1] >> 8) != 0u) {
            return RD_GLS_WHY_TEXFMT;
        }
        if (((cb->mode[2] >> 8) & 1u) != 0u) {
            return RD_GLS_WHY_ATEST;
        }
        /* the paste's build reads no source scale and no crop */
        if (cb->scale[0] != 1.0f || cb->scale[1] != 1.0f || cb->scale[2] != 0.0f) {
            return RD_GLS_WHY_SCALE;
        }
        return RD_GLS_WHY_NONE;
    }
    return e == RD_GLS_CONST ? RD_GLS_WHY_NONE : RD_GLS_WHY_KEY;
}

void rd__glow_straight_blur_cb(const IcoDrawCB *cb, IcoDrawCB *out)
{
    *out = *cb;
    if (((cb->mode[0] >> RD_FXF_TFX_SHIFT) & 3u) == 2u) {
        /* HIGHLIGHT's At + 0 is MODULATE's (At 128) >> 7 */
        out->mode[0] &= ~(3u << RD_FXF_TFX_SHIFT);
        out->col[3] = 128u;
    }
    out->blend[0] = RD_GLS_PASTE_REG;
    out->blend[1] = 128u; /* (Cs 128) >> 7 */
}

/* one axis's run of destination texels p (0 .. n - 1) the sprite covers for
 * certain: fx_sprite_ps's block round(origin 16) + 16 floor((p + vpo) /
 * ts) in [p0, p1), the rounding and the divide each over its reach */
static bool coverRun(double origin, double ts, double vpo, int32_t p0, int32_t p1, uint32_t n,
                     int32_t *a, int32_t *b)
{
    if (p1 <= p0 || !(ts > 0.0)) {
        return false;
    }
    const double oc = origin * 16.0;
    const int64_t oLo = (int64_t)floor(oc + 0.5 - 0.01), oHi = (int64_t)floor(oc + 0.5 + 0.01);
    int32_t lo = -1, hi = -1, count = 0;
    for (uint32_t p = 0; p < n; p++) {
        const double w = ((double)p + vpo) / ts;
        const int64_t gbLo = 16 * (int64_t)floor(w - 0.01), gbHi = 16 * (int64_t)floor(w + 0.01);
        if (oLo + gbLo < p0 || oHi + gbHi >= p1) {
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

bool rd__glow_straight_cover(const IcoDrawCB *cb, const RdFxsView *v, uint32_t dw, uint32_t dh,
                             RhiRect *in)
{
    int32_t x0, x1, y0, y1;
    if (!coverRun((double)v->originX, (double)v->sx, (double)v->vpo, (int32_t)cb->param[0],
                  (int32_t)cb->param[2], dw, &x0, &x1) ||
        !coverRun((double)v->originY, (double)v->sy, 0.0, (int32_t)cb->param[1],
                  (int32_t)cb->param[3], dh, &y0, &y1)) {
        return false;
    }
    *in = (RhiRect){x0, y0, (uint32_t)(x1 - x0 + 1), (uint32_t)(y1 - y0 + 1)};
    return true;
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

/* entry e's inside of a dw x dh target under the view v, clipped to sc */
static bool insideOf(int e, const IcoDrawCB *cb, const RdFxsView *v, uint32_t dw, uint32_t dh,
                     RhiRect sc, RhiRect *in)
{
    bool ok;
    if (e == RD_GLS_CONST) {
        ok = rd__glow_straight_cover(cb, v, dw, dh, in);
    } else {
        ok = rd__fx_straight_inside(RD_FXS_AURA, cb, v, dw, dh, in);
    }
    if (!ok) {
        return false;
    }
    *in = clipTo(*in, sc);
    return in->w > 0 && in->h > 0;
}

/* --------------------------------------------------------- the fx plan's draw */

/* the split runs where the target is above 1x on both axes, or at exactly 1x
 * on both (Original's own size), each behind its own cases of the self-test:
 * at 1x the entry's divide by the scale returns its dividend, as the replaced
 * entry's branch around it does */
static int scaleWhy(const GlsEntry *x, const RdFxsView *v)
{
    if (v->sx > 1.0f && v->sy > 1.0f) {
        return RD_GLS_WHY_NONE;
    }
    if (v->sx != 1.0f || v->sy != 1.0f) {
        return RD_GLS_WHY_SCALE;
    }
    return x->test1 == 1 ? RD_GLS_WHY_NONE : RD_GLS_WHY_TEST1;
}

static RdPipeKeyInt twin(int e, const RdPipeKeyInt *k)
{
    RdPipeKeyInt t = *k;
    t.fs = (uint8_t)rd__glow_straight_fs(e);
    return t;
}

static RdPipeKeyInt refKey(int e);

uint32_t rd__glow_straight_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0)
{
    const RdPipeKeyInt blur = refKey(RD_GLS_BLUR); /* one twin, its self-test's */
    for (uint32_t i = 0; i < n0 && i < max; i++) {
        const int e = rd__glow_straight_entry_of(out[i].fs);
        if (e >= 0 && rd__glow_straight_on(e) &&
            (e != RD_GLS_BLUR || memcmp(&out[i], &blur, sizeof(blur)) == 0)) {
            const RdPipeKeyInt t = twin(e, &out[i]);
            n = rd__add_pipe_key(out, max, n, &t);
        }
    }
    return n;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

/* the rest by the bound pipeline, then the inside by the entry (pb, kb),
 * each under its scissor */
static void splitDraw(RhiCommandList cl, RhiPipeline pb, const RdPipeKeyInt *kb, RdUniform frame,
                      RdUniform draw, RhiBindGroup g2, RhiRect inside, const RhiRect *rest,
                      uint32_t nRest, bool replayDraw)
{
    for (uint32_t k = 0; k < nRest; k++) {
        if (!rest[k].w || !rest[k].h) {
            continue;
        }
        rhi_cmd_set_scissor(cl, &rest[k]);
        if (replayDraw) {
            rd__replay_draw(cl, 3, 0, 1);
        } else {
            rhi_cmd_draw(cl, 3, 0, 1);
        }
    }
    rd__set_pipeline(cl, pb, kb);
    rd__bind_uniform(cl, 0, frame);
    rd__bind_uniform(cl, 1, draw);
    rhi_cmd_set_bind_group(cl, 2, g2);
    rhi_cmd_set_scissor(cl, &inside);
    if (replayDraw) {
        rd__replay_draw(cl, 3, 0, 1);
    } else {
        rhi_cmd_draw(cl, 3, 0, 1);
    }
}

/* the blur's steps have one pipeline: the key its self-test drew */
static bool blurKeyOk(int e, const RdPipeKeyInt *k)
{
    if (e != RD_GLS_BLUR) {
        return true;
    }
    const RdPipeKeyInt want = refKey(e);
    return memcmp(k, &want, sizeof(want)) == 0;
}

bool rd__glow_straight_blur_draw(Replay *r, RhiCommandList cl, const IcoDrawCB *cb,
                                 const RdPipeKeyInt *k, RhiPipeline pipe, const RdTargetRec *tc,
                                 RdUniform draw, RhiBindGroup g2)
{
    if (!k || k->fs != RD_FS_FX_PLAIN) {
        return false;
    }
    /* the caller has bound nothing yet: the rest needs the replaced entry */
    rd__set_pipeline(cl, pipe, k);
    rd__bind_uniform(cl, 0, r->frameBG);
    rd__bind_uniform(cl, 1, draw);
    rhi_cmd_set_bind_group(cl, 2, g2);
    return rd__glow_straight_draw(r, cl, cb, k, tc, r->sc, draw, g2);
}

bool rd__glow_straight_draw(Replay *r, RhiCommandList cl, const IcoDrawCB *cb,
                            const RdPipeKeyInt *k, const RdTargetRec *tc, RhiRect sc,
                            RdUniform draw, RhiBindGroup g2)
{
    const int e = k ? rd__glow_straight_entry_of(k->fs) : -1;
    if (e < 0) {
        return false; /* only the replaced entries' sprites are counted */
    }
    GlsEntry *x = &s_gl.e[e];
    x->seen++;
    blkAdd(&s_blk[e].seen, 1);
    int why = RD_GLS_WHY_NONE;
    RhiRect inside = {0, 0, 0, 0};
    RdFxsView view;
    memset(&view, 0, sizeof(view));
    if (!wanted(e)) {
        why = RD_GLS_WHY_OFF;
    } else if (!g_rd.fs[rd__glow_straight_fs(e)].id || x->test != 1) {
        why = RD_GLS_WHY_TEST;
    } else if (g_rd.passSamples > 1 || k->gs.msaa > 1u || k->dst != 0u || !blurKeyOk(e, k)) {
        why = RD_GLS_WHY_KEY;
    } else if ((why = rd__glow_straight_why(e, cb)) != RD_GLS_WHY_NONE) {
        /* why set */
    } else if (!tc || !rd__fx_straight_view(r->frameBG, &view)) {
        why = RD_GLS_WHY_FRAME;
    } else if ((why = scaleWhy(x, &view)) != RD_GLS_WHY_NONE) {
        /* why set */
    } else if (!insideOf(e, cb, &view, tc->tw, tc->th, sc, &inside)) {
        why = RD_GLS_WHY_INSIDE;
    } else if (e == RD_GLS_BLUR && 2u * (uint64_t)inside.w * inside.h <= (uint64_t)sc.w * sc.h) {
        why = RD_GLS_WHY_SMALL;
    }
    RdPipeKeyInt kb;
    RhiPipeline pb = {0};
    if (why == RD_GLS_WHY_NONE) {
        kb = twin(e, k);
        pb = rd__get_pipeline(&kb);
        why = pb.id ? RD_GLS_WHY_NONE : RD_GLS_WHY_PIPE;
    }
    if (why != RD_GLS_WHY_NONE) {
        x->lastWhy = why;
        blkAdd(&s_blk[e].why[why], 1);
        if (why != RD_GLS_WHY_OFF && !x->said[why]) {
            x->said[why] = true;
            rd__log("glow straight: %s kept by %s whole: %s (frame %u, flags 0x%X, TEXA word 0x%X, "
                    "alpha test word 0x%X, ALPHA register 0x%X; reported once for this reason)",
                    kWhat[e], kOld[e], kWhy[why], g_rd.replayCounter, cb->mode[0], cb->mode[1],
                    cb->mode[2], cb->blend[0]);
        }
        return false;
    }
    /* the paste's inside by its lean entry where that takes it (rd_post_lean.c:
       its self-test's cases are above 1x) */
    if (e == RD_GLS_PASTE && view.sx > 1.0f) {
        (void)rd__post_lean_pick(RD_PL_PASTE, cb, (uint64_t)inside.w * inside.h, &kb, &pb);
    }
    RhiRect rest[4];
    const uint32_t nRest = rd__fx_box_rest(sc, inside, rest);
    RdUniform drawIn = draw;
    if (e == RD_GLS_BLUR) {
        IcoDrawCB in;
        rd__glow_straight_blur_cb(cb, &in);
        drawIn = rd__draw_group(&in);
    }
    splitDraw(cl, pb, &kb, r->frameBG, drawIn, g2, inside, rest, nRest, true);
    rhi_cmd_set_scissor(cl, &sc); /* the caller's again */
    const uint64_t inT = (uint64_t)inside.w * inside.h;
    uint64_t restT = 0;
    for (uint32_t i = 0; i < nRest; i++) {
        restT += (uint64_t)rest[i].w * rest[i].h;
    }
    x->taken++;
    x->inTexels += inT;
    x->restTexels += restT;
    blkAdd(&s_blk[e].taken, 1);
    blkAdd(&s_blk[e].inTexels, inT);
    blkAdd(&s_blk[e].restTexels, restT);
    if (!x->firstSaid) {
        x->firstSaid = true;
        rd__log("glow straight: %s drawn by %s over %ux%u at %d,%d of %ux%u (%llu texels; %u rects "
                "beside it by %s, %llu texels), frame %u (flags 0x%X; reported once)",
                kWhat[e], kName[e], inside.w, inside.h, inside.x, inside.y, sc.w, sc.h,
                (unsigned long long)inT, nRest, kOld[e], (unsigned long long)restT,
                g_rd.replayCounter, cb->mode[0]);
    }
    return true;
}

/* ------------------------------------------------------------ state, lines */

static void stateNote(void)
{
    char line[sizeof(s_gl.stateSaid)];
    size_t at = 0;
    line[0] = '\0';
    for (int e = 0; e < RD_GLS_COUNT; e++) {
        const GlsEntry *x = &s_gl.e[e];
        const char *how = s_gl.lost > 0              ? "the loss ladder: off for this start"
                          : s_force[e] == 0          ? "the bench's variant: off"
                          : s_force[e] == 1          ? "the bench's variant: on"
                          : s_gl.env == 0            ? "ICO_RD_GLOW_STRAIGHT=0"
                          : s_gl.env == 1            ? "ICO_RD_GLOW_STRAIGHT=1"
                          : s_gl.env == 2            ? "ICO_RD_GLOW_STRAIGHT=sabotage"
                          : RD_GLOW_STRAIGHT_DEFAULT ? "the build's default"
                                                     : "RD_GLOW_STRAIGHT_DEFAULT 0";
        const char *state = !wanted(e)                ? "off"
                            : rd__glow_straight_on(e) ? "on"
                            : x->test == 2            ? "off, its self-test refused"
                            : !g_rd.hasDevice         ? "off, no device"
                                                      : "held until its self-test passes";
        const int m =
            snprintf(line + at, sizeof(line) - at, "%s%s %s (%s; self-test %s)", e ? "; " : "",
                     kTag[e], state, how, x->words[0] ? x->words : "not run yet");
        if (m < 0 || (size_t)m >= sizeof(line) - at) {
            break;
        }
        at += (size_t)m;
    }
    if (strcmp(line, s_gl.stateSaid) != 0) {
        snprintf(s_gl.stateSaid, sizeof(s_gl.stateSaid), "%s", line);
        rd__log(
            "glow straight: the glow's paste, its mask, the constant fold and the blur's steps by "
            "straight-line entries (fx_paste_straight_ps, fx_mask_straight_ps, "
            "fx_const_straight_ps; the steps by the paste's) over "
            "their inside, their own entries beside them: %s",
            line);
    }
}

void rd__glow_straight_init(void)
{
    rd__glow_straight_shutdown(); /* a renderer made again without a shutdown */
    memset(&s_gl, 0, sizeof(s_gl));
    memset(s_blk, 0, sizeof(s_blk));
    s_gl.env = rd__glow_straight_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_gl.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_gl.lost = s_gl.lost > 0 ? s_gl.lost : 0;
    /* nothing made here: the modules are made by the self-test */
    stateNote();
}

void rd__glow_straight_shutdown(void)
{
    for (int e = 0; e < RD_GLS_COUNT; e++) {
        const int fs = rd__glow_straight_fs(e);
        if (g_rd.fs[fs].id && g_rd.hasDevice) {
            rhi_destroy_shader(g_rd.fs[fs]);
        }
        g_rd.fs[fs] = (RhiShader){0};
    }
}

void rd__glow_straight_text(int e, char *out, size_t size)
{
    const int k = e >= 0 && e < RD_GLS_COUNT ? e : 0;
    const GlsEntry *x = &s_gl.e[k];
    snprintf(out, size,
             "glow straight %s %s (self-test %s): %llu of %llu split, %llu texels by %s, %llu "
             "beside it%s%s",
             kTag[k], rd__glow_straight_on(k) ? "on" : "off", x->words[0] ? x->words : "not run",
             (unsigned long long)x->taken, (unsigned long long)x->seen,
             (unsigned long long)x->inTexels, kName[k], (unsigned long long)x->restTexels,
             x->taken < x->seen ? "; last kept whole: " : "",
             x->taken < x->seen ? kWhy[x->lastWhy] : "");
}

void rd__glow_straight_line(void)
{
    char text[1536];
    size_t at = 0;
    text[0] = '\0';
    for (int e = 0; e < RD_GLS_COUNT; e++) {
        const uint64_t taken = __atomic_exchange_n(&s_blk[e].taken, 0, __ATOMIC_RELAXED);
        const uint64_t seen = __atomic_exchange_n(&s_blk[e].seen, 0, __ATOMIC_RELAXED);
        const uint64_t inT = __atomic_exchange_n(&s_blk[e].inTexels, 0, __ATOMIC_RELAXED);
        const uint64_t restT = __atomic_exchange_n(&s_blk[e].restTexels, 0, __ATOMIC_RELAXED);
        uint64_t w[RD_GLS_WHY_COUNT];
        for (int i = 0; i < RD_GLS_WHY_COUNT; i++) {
            w[i] = __atomic_exchange_n(&s_blk[e].why[i], 0, __ATOMIC_RELAXED);
        }
        if (seen == 0) {
            continue;
        }
        char why[512] = "";
        size_t wa = 0;
        for (int i = 1; i < RD_GLS_WHY_COUNT; i++) {
            if (!w[i]) {
                continue;
            }
            const int m = snprintf(why + wa, sizeof(why) - wa, "%s%llu %s", wa ? ", " : " (",
                                   (unsigned long long)w[i], kWhy[i]);
            if (m < 0 || (size_t)m >= sizeof(why) - wa) {
                break;
            }
            wa += (size_t)m;
        }
        const int m =
            snprintf(text + at, sizeof(text) - at,
                     "%s%s: %llu of %llu with its inside by %s (%llu texels, %llu beside "
                     "it by %s), %llu kept whole%s%s",
                     at ? "; " : "", kWhat[e], (unsigned long long)taken, (unsigned long long)seen,
                     kName[e], (unsigned long long)inT, (unsigned long long)restT, kOld[e],
                     (unsigned long long)(seen > taken ? seen - taken : 0u), why, wa ? ")" : "");
        if (m < 0 || (size_t)m >= sizeof(text) - at) {
            break;
        }
        at += (size_t)m;
    }
    if (at) {
        fprintf(stderr, "window: glow straight: %s\n", text);
    }
}

/* ------------------------------------------------------------ the self-test
 * Per entry, the sprite drawn three times into one random RGBA8 destination
 * re-filled before each arm (arm 0 the replaced entry whole, arm 1 the split
 * by the FrameCB this process saw made, arm 2 the replaced entry whole
 * again), read back and compared byte for byte: arm 0 against arm 2, arm 1
 * against arm 0; the inside must hold texels.  Three bands, each a DrawCB
 * form the gate admits:
 *   paste  0 the fixtures' (FIX 128, CLAMP both), 1 FIX 100 with FBA over
 *          REPEAT, 2 FIX 77 with CLAMP_S; the source at scale 1, a quarter
 *          of the frame each way (WORK3's form: the GS bilinear magnifying)
 *   mask   0 the fixtures' (AREF 0x80, PABE, CLAMP both, A 128), 1 AREF
 *          0x40 with FBA over REPEAT, A 200, 2 AREF 0x30, A 90; the source
 *          at the target's size and scale (SCENE into WORK2)
 *   blur   0 the glow's (HIGHLIGHT, A 0, CLAMP both), 1 MODULATE with FBA
 *          over REPEAT, 2 HIGHLIGHT with PABE; the source at scale 1, the
 *          frame's GS size (WORK0 into WORK1)
 *   const  0 RGBAQ 30 60 90 0x40, 1 with FBA, 2 another colour; the rect
 *          a few GS pixels inside the frame (the coverage's edges in the
 *          split)
 * The cases: p4xl (3.75 x 3.214, a GS frame of 204 x 112), 2x (96 x 56) and
 * crop (p4xl's under Full pixel's crop, 9 texels a side: the FrameCB of the
 * lists' passes, vpo.z 9 and the exact viewport, and the mask's source
 * crop, DrawCB scale.z; the third render review's L3: the phone's play is
 * cropped, the other two cases are not).
 * Sabotage (ICO_RD_GLOW_STRAIGHT=sabotage): the split's band 0 at another
 * RGBAQ. */
#define GLS_BANDS 3u
#define GLS_CASES 3u

typedef struct GlsCase {
    const char *name;
    uint32_t gw, gh;
    float tx, ty;
    uint32_t crop; /* Full pixel's texels left out a side (RdTargetRec.ox), 0 none */
} GlsCase;

static const GlsCase kCase1 = {"1x", 312, 224, 1.0f, 1.0f, 0};
static const GlsCase kCases[GLS_CASES] = {
    {"p4xl", 204, 112, 3.75f, 3.214f, 0},
    {"2x", 96, 56, 2.0f, 2.0f, 0},
    {"crop", 204, 112, 3.75f, 3.214f, 9},
};

static uint8_t glLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x6A09E667u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

static uint32_t pow2At(uint32_t v)
{
    uint32_t t = 1u;
    while (t < v && t < 4096u) {
        t <<= 1u;
    }
    return t;
}

static void srcSize(int e, const GlsCase *c, uint32_t w, uint32_t h, uint32_t *sw, uint32_t *sh)
{
    if (e == RD_GLS_BLUR) {
        *sw = c->gw;
        *sh = c->gh;
    } else if (e == RD_GLS_PASTE) {
        *sw = c->gw / 4u;
        *sh = c->gh / 4u;
    } else {
        *sw = w;
        *sh = h;
    }
}

static void glCb(int e, IcoDrawCB *cb, uint32_t b, const GlsCase *c, uint32_t w, uint32_t h,
                 bool sabotage)
{
    const uint32_t bi = b < GLS_BANDS ? b : 0u;
    memset(cb, 0, sizeof(*cb));
    const int32_t ox = (int32_t)(2048u - (c->gw >> 1)), oy = (int32_t)(2048u - (c->gh >> 1));
    uint32_t sw, sh;
    srcSize(e, c, w, h, &sw, &sh);
    cb->param[0] = (float)(16 * ox - 4);
    cb->param[1] = (float)(16 * oy - 4);
    cb->param[2] = (float)(16 * ox - 4 + 16 * (int32_t)c->gw);
    cb->param[3] = (float)(16 * oy - 4 + 16 * (int32_t)c->gh);
    if (e == RD_GLS_PASTE) {
        static const uint32_t kMore[GLS_BANDS] = {RD_FXF_CLAMP_S | RD_FXF_CLAMP_T, RD_FXF_FBA,
                                                  RD_FXF_CLAMP_S};
        static const uint32_t kFix[GLS_BANDS] = {128u, 100u, 77u};
        static const uint8_t kCol[GLS_BANDS][4] = {
            {128, 128, 128, 128}, {100, 140, 60, 90}, {200, 30, 128, 128}};
        cb->mode[0] = RD_FXF_TEXTURED | RD_FXF_OUT_PREMUL | RD_FXF_TCC | RD_FXF_LINEAR | kMore[bi];
        for (int k = 0; k < 4; k++) {
            cb->col[k] = kCol[bi][k];
        }
        cb->blend[0] = RD_GLS_PASTE_REG;
        cb->blend[1] = kFix[bi];
        cb->blend[2] = 1u;
        cb->uvRect[0] = 8.0f;
        cb->uvRect[1] = 8.0f;
        cb->uvRect[2] = (float)(16 * (int32_t)sw - 8);
        cb->uvRect[3] = (float)(16 * (int32_t)sh - 8);
        cb->tex[0] = (float)pow2At(sw);
        cb->tex[1] = (float)pow2At(sh);
        cb->scale[0] = 1.0f;
        cb->scale[1] = 1.0f;
        if (sabotage && b == 0u) {
            cb->col[0] = 129u; /* another RGBAQ: MODULATE changes the colour */
        }
    } else if (e == RD_GLS_BLUR) {
        static const uint32_t kMore[GLS_BANDS] = {
            (2u << RD_FXF_TFX_SHIFT) | RD_FXF_CLAMP_S | RD_FXF_CLAMP_T, RD_FXF_FBA,
            (2u << RD_FXF_TFX_SHIFT) | RD_FXF_PABE | RD_FXF_CLAMP_S};
        static const uint8_t kCol[GLS_BANDS][4] = {
            {139, 136, 132, 0}, {100, 200, 60, 90}, {128, 255, 30, 0}};
        cb->mode[0] = RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR | kMore[bi];
        for (int k = 0; k < 4; k++) {
            cb->col[k] = kCol[bi][k];
        }
        if (sabotage && b == 0u) {
            cb->col[0] = 140u;
        }
        cb->blend[0] = 0x44u; /* ABE off: not read */
        cb->blend[2] = 1u;
        cb->uvRect[0] = 8.0f;
        cb->uvRect[1] = 8.0f;
        cb->uvRect[2] = 16.0f * (float)sw - 13.0f;
        cb->uvRect[3] = 16.0f * (float)sh - 13.0f;
        cb->tex[0] = (float)pow2At(sw);
        cb->tex[1] = (float)pow2At(sh);
        cb->scale[0] = 1.0f;
        cb->scale[1] = 1.0f;
    } else if (e == RD_GLS_MASK) {
        static const uint32_t kMore[GLS_BANDS] = {RD_FXF_CLAMP_S | RD_FXF_CLAMP_T, RD_FXF_FBA,
                                                  RD_FXF_CLAMP_T};
        static const uint32_t kRef[GLS_BANDS] = {0x80u, 0x40u, 0x30u};
        static const uint32_t kA[GLS_BANDS] = {128u, 200u, 90u};
        cb->mode[0] = RD_FXF_TEXTURED | RD_FXF_ALPHA_ONLY | RD_FXF_TCC | RD_FXF_LINEAR |
                      RD_FXF_PABE | kMore[bi];
        cb->mode[1] = 0u; /* RGBA32, TEXA mode 0 */
        cb->mode[2] = (uint32_t)RD_ATST_LESS | (1u << 8) | ((uint32_t)RD_AFAIL_KEEP << 16);
        cb->mode[3] = kRef[bi];
        cb->col[3] = kA[bi];
        if (sabotage && b == 0u) {
            cb->col[3] = 127u; /* another A: the alpha differs */
        }
        cb->blend[0] = 0x44u;
        cb->blend[2] = 1u;
        cb->uvRect[0] = 4.0f;
        cb->uvRect[1] = 4.0f;
        cb->uvRect[2] = 4.0f + 16.0f * (float)c->gw;
        cb->uvRect[3] = 4.0f + 16.0f * (float)c->gh;
        cb->tex[0] = (float)pow2At(c->gw);
        cb->tex[1] = (float)pow2At(c->gh);
        cb->scale[0] = c->tx;
        cb->scale[1] = c->ty;
        if (c->crop) {
            cb->scale[2] = (float)c->crop / (float)sw; /* doBlurSpriteDraw's: src->ox / tw */
        }
    } else {
        static const uint8_t kCol[GLS_BANDS][4] = {
            {30, 60, 90, 0x40}, {200, 10, 70, 0x10}, {5, 250, 128, 0x7F}};
        cb->mode[0] = bi == 1u ? RD_FXF_FBA : 0u;
        for (int k = 0; k < 4; k++) {
            cb->col[k] = kCol[bi][k];
        }
        if (sabotage && b == 0u) {
            cb->col[3] = 0x41u;
        }
        /* a few GS pixels inside the frame: the coverage's edges inside the target */
        cb->param[0] += 16.0f * 3.0f + 5.0f;
        cb->param[1] += 16.0f * 2.0f + 9.0f;
        cb->param[2] -= 16.0f * 4.0f + 3.0f;
        cb->param[3] -= 16.0f * 3.0f + 1.0f;
    }
    cb->tex[2] = (float)sw;
    cb->tex[3] = (float)sh;
    rd__replay_blur_aux1(cb);
}

/* the replaced entry's start-up key (its own unit's) */
static RdPipeKeyInt refKey(int e)
{
    if (e == RD_GLS_PASTE) {
        return rd__paste_spec_key();
    }
    if (e == RD_GLS_CONST) {
        const RdPipeKeyInt g = rd__const_spec_general_key();
        return rd__const_spec_twin(&g);
    }
    RdStateBlock s; /* rd_mask_spec.c msGeneralKey */
    rd__reset_state_block(&s);
    s.ds.colorMask = 0xF;
    s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    s.ds.test.ztst = RD_ZTST_ALWAYS;
    s.ds.zwrite = RD_ZWRITE_OFF;
    RdPipeKeyInt k = rd__blur_key(&s, RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, NULL, 0);
    if (e == RD_GLS_BLUR) {
        return rd__fx_plain_twin(&k); /* no depth, no blend: the work buffers' */
    }
    k.fs = RD_FS_FX_FRAME;
    return rd__mask_spec_twin(&k);
}

static RhiBinding texBinding(uint32_t slot, RhiTexture t)
{
    RhiBinding b;
    memset(&b, 0, sizeof(b));
    b.slot = slot;
    b.type = RHI_BIND_SAMPLED_TEXTURE;
    b.texture = t;
    b.aspect = RHI_ASPECT_COLOR;
    return b;
}

typedef struct GlsOut {
    const char *why;
    int bad, badArm;
    uint8_t got[4], want[4];
} GlsOut;

static bool glRun(int e, const GlsCase *c, bool sabotage, GlsOut *o, uint64_t *texels,
                  uint64_t *inside)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    /* Full pixel: the texture holds the frame's width less the crop a side */
    const uint32_t w = (uint32_t)((float)c->gw * c->tx + 0.5f) - 2u * c->crop;
    const uint32_t h = (uint32_t)((float)c->gh * c->ty + 0.5f);
    uint32_t sw, sh;
    srcSize(e, c, w, h, &sw, &sh);
    RdTargetRec crop; /* the cropped target frameGroupOf reads */
    memset(&crop, 0, sizeof(crop));
    crop.w = c->gw;
    crop.h = c->gh;
    crop.tw = w;
    crop.th = h;
    crop.sx = c->tx;
    crop.sy = c->ty;
    crop.ox = (float)c->crop;
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (w * 4u + a - 1u) / a * a, sPitch = (sw * 4u + a - 1u) / a * a;
    const uint64_t dBytes = (uint64_t)dPitch * h, sBytes = (uint64_t)sPitch * sh;
    RhiTexture src =
        rhi_create_texture(&(RhiTextureDesc){sw, sh, 1, fmt, usage, "rd glow straight source", 0});
    RhiTexture dst =
        rhi_create_texture(&(RhiTextureDesc){w, h, 1, fmt, usage, "rd glow straight test", 0});
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){dBytes + sBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd glow straight"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(w * 4u + 1024u) * h + 4096u;
    uint8_t *back[3] = {malloc(backSize), malloc(backSize), malloc(backSize)};
    uint32_t pitch[3] = {0, 0, 0};
    const RdPipeKeyInt kr = refKey(e), ks = twin(e, &kr);
    const RhiPipeline pr = rd__get_pipeline(&kr), ps = rd__get_pipeline(&ks);
    o->why = NULL;
    if (!src.id || !dst.id || !m || !back[0] || !back[1] || !back[2]) {
        o->why = "no memory for its textures";
    } else if (!pr.id || !ps.id) {
        o->why = "its pipelines missing";
    } else {
        for (uint32_t y = 0; y < h; y++) {
            for (uint32_t x = 0; x < w * 4u; x++) {
                m[(size_t)y * dPitch + x] = glLevel(y * w * 4u + x, 41u + (uint32_t)e);
            }
        }
        for (uint32_t y = 0; y < sh; y++) {
            for (uint32_t x = 0; x < sw * 4u; x++) {
                m[dBytes + (size_t)y * sPitch + x] = glLevel(y * sw * 4u + x, 51u + (uint32_t)e);
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
    }
    RhiState ss = RHI_STATE_UNDEFINED, ds = RHI_STATE_UNDEFINED;
    const int32_t ox = (int32_t)(2048u - (c->gw >> 1)), oy = (int32_t)(2048u - (c->gh >> 1));
    for (uint32_t arm = 0; !o->why && arm < 3u; arm++) {
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            o->why = "no command list";
            break;
        }
        rd__upload_textures(cl);
        if (arm == 0u) {
            rd__transition(cl, src, &ss, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, dBytes, sPitch, src, 0, (RhiRect){0, 0, sw, sh});
            rd__transition(cl, src, &ss, RHI_STATE_SHADER_READ);
        }
        const RdUniform frame =
            c->crop
                ? rd__replay_frame_of_target(&crop, (float)ox, (float)oy, 1.0f / 16777216.0f, true)
                : rd__frame_group_ex(c->gw, c->gh, (float)ox, (float)oy, 1.0f / 16777216.0f, 1.0f,
                                     c->tx, c->ty);
        RdFxsView view;
        memset(&view, 0, sizeof(view));
        if (!rd__fx_straight_view(frame, &view)) {
            o->why = "its frame constants not seen made";
        }
        const RhiViewport vp = c->crop ? rd__replay_exact_viewport(w, h)
                                       : (RhiViewport){0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f};
        RhiBinding bd[3];
        bd[0] = texBinding(1, src);
        memset(&bd[1], 0, sizeof(bd[1]));
        bd[1].slot = 1;
        bd[1].type = RHI_BIND_SAMPLER;
        bd[1].sampler =
            rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
        bd[2] = texBinding(2, g_rd.dummy); /* no destination read in any of the three */
        const RhiBindGroup g = rd__replay_bind_group(g_rd.layoutTex, bd, 3);
        if (!g.id || !frame.group.id) {
            o->why = "no bind group";
        }
        rd__transition(cl, dst, &ds, RHI_STATE_COPY_DST);
        rhi_cmd_copy_buffer_to_texture(cl, up, 0, dPitch, dst, 0, (RhiRect){0, 0, w, h});
        rd__transition(cl, dst, &ds, RHI_STATE_RENDER_TARGET);
        RhiRenderPassDesc p;
        memset(&p, 0, sizeof(p));
        p.color[0].texture = dst;
        p.color[0].load = RHI_LOAD_LOAD; /* the random destination */
        p.color[0].store = RHI_STORE_STORE;
        p.colorCount = 1;
        p.width = w;
        p.height = h;
        rhi_cmd_begin_render_pass(cl, &p);
        rhi_cmd_set_viewport(cl, &vp);
        for (uint32_t b = 0; !o->why && b < GLS_BANDS; b++) {
            const uint32_t y0 = h * b / GLS_BANDS, y1 = h * (b + 1u) / GLS_BANDS;
            const RhiRect band = {0, (int32_t)y0, w, y1 - y0};
            IcoDrawCB cb;
            glCb(e, &cb, b, c, w, h, false);
            if (rd__glow_straight_why(e, &cb) != RD_GLS_WHY_NONE) {
                o->why = "a band refused by the gate";
                break;
            }
            rd__set_pipeline(cl, pr, &kr);
            rd__bind_uniform(cl, 0, frame);
            rd__bind_uniform(cl, 1, rd__draw_group(&cb));
            rhi_cmd_set_bind_group(cl, 2, g);
            if (arm != 1u) {
                rhi_cmd_set_scissor(cl, &band);
                rhi_cmd_draw(cl, 3, 0, 1);
                continue;
            }
            RhiRect in = {0, 0, 0, 0};
            if (!insideOf(e, &cb, &view, w, h, band, &in)) {
                o->why = "no inside in a band";
                break;
            }
            *inside += (uint64_t)in.w * in.h;
            RhiRect rest[4];
            const uint32_t nRest = rd__fx_box_rest(band, in, rest);
            IcoDrawCB cbIn;
            glCb(e, &cbIn, b, c, w, h, sabotage);
            const RdUniform du = rd__draw_group(&cb);
            const bool other = sabotage || e == RD_GLS_BLUR;
            if (e == RD_GLS_BLUR) {
                const IcoDrawCB plain = cbIn;
                rd__glow_straight_blur_cb(&plain, &cbIn);
            }
            const RdUniform duIn = other ? rd__draw_group(&cbIn) : du;
            rd__bind_uniform(cl, 1, du);
            splitDraw(cl, ps, &ks, frame, duIn, g, in, rest, nRest, false);
        }
        rhi_cmd_end_render_pass(cl);
        rd__transition(cl, dst, &ds, RHI_STATE_COPY_SRC);
        rhi_end_commands(cl);
        rhi_submit(cl);
        rhi_wait_idle();
        if (!o->why &&
            (!rhi_readback_texture(dst, RHI_ASPECT_COLOR, back[arm], backSize, &pitch[arm]) ||
             pitch[arm] < w * 4u || (size_t)pitch[arm] * h > backSize)) {
            o->why = "its readback failed";
        }
    }
    for (uint32_t k = 2u; !o->why && k >= 1u && o->bad < 0; k--) {
        for (uint32_t i = 0; i < w * h; i++) {
            const uint32_t x = i % w, y = i / w;
            const uint8_t *r0 = back[0] + (size_t)y * pitch[0] + x * 4u;
            const uint8_t *rk = back[k] + (size_t)y * pitch[k] + x * 4u;
            if (memcmp(r0, rk, 4) != 0) {
                o->bad = (int)i;
                o->badArm = (int)k;
                memcpy(o->want, r0, 4);
                memcpy(o->got, rk, 4);
                break;
            }
        }
    }
    if (!o->why) {
        *texels += (uint64_t)w * h;
    }
    if (m) {
        rhi_unmap_buffer(up);
    }
    rhi_wait_idle();
    if (src.id) {
        rhi_destroy_texture(src);
    }
    if (dst.id) {
        rhi_destroy_texture(dst);
    }
    if (up.id) {
        rhi_destroy_buffer(up);
    }
    for (int k = 0; k < 3; k++) {
        free(back[k]);
    }
    return o->why == NULL;
}

static void selftestOne(int e)
{
    GlsEntry *x = &s_gl.e[e];
    x->test = x->test1 = 0;
    x->words[0] = '\0';
    if (!wanted(e)) {
        return;
    }
    const bool refOn = e == RD_GLS_PASTE  ? rd__paste_spec_on()
                       : e == RD_GLS_MASK ? rd__mask_spec_on()
                       : e == RD_GLS_BLUR ? rd__fx_plain_on()
                                          : rd__const_spec_on();
    if (!refOn) {
        x->test = 2;
        snprintf(x->words, sizeof(x->words), "not run: %s not in force", kOld[e]);
        return;
    }
    const int fs = rd__glow_straight_fs(e);
    /* its module made here, in its own check: nothing of it existed on the
       device before */
    if (!g_rd.fs[fs].id && ico_find_shader(kName[e])) {
        g_rd.fs[fs] = rd__make_shader(kName[e]);
    }
    if (!g_rd.fs[fs].id) {
        x->test = 2;
        snprintf(x->words, sizeof(x->words), "not run: no %s module in the shader table", kName[e]);
        return;
    }
    x->test = 2;
    const bool sabotage = s_gl.env == 2;
    uint64_t texels = 0, inside = 0;
    GlsOut o;
    memset(&o, 0, sizeof(o));
    o.bad = -1;
    uint32_t at = 0;
    for (uint32_t i = 0; i < GLS_CASES && !o.why && o.bad < 0; i++) {
        at = i;
        (void)glRun(e, &kCases[i], sabotage, &o, &texels, &inside);
    }
    if (!o.why && o.bad < 0 && inside == 0) {
        o.why = "no texel inside: the path did not run";
    }
    /* no brackets in the words: the tests read them up to the next ')' */
    if (!o.why && o.bad < 0) {
        x->test = 1;
        snprintf(
            x->words, sizeof(x->words),
            "passed: %llu texels the same, %llu of them by %s, at 3.75x3.214, 2x and 3.75x3.214 "
            "cropped 9 a side, three "
            "forms each",
            (unsigned long long)texels, (unsigned long long)inside, kName[e]);
    } else if (o.why) {
        snprintf(x->words, sizeof(x->words), "not run: %s, case %s", o.why, kCases[at].name);
    } else {
        snprintf(x->words, sizeof(x->words),
                 "failed at texel %d of case %s, %s: %02X%02X%02X%02X for %02X%02X%02X%02X%s",
                 o.bad, kCases[at].name,
                 o.badArm == 2 ? "the replaced entry not steady" : "the split apart", o.got[0],
                 o.got[1], o.got[2], o.got[3], o.want[0], o.want[1], o.want[2], o.want[3],
                 sabotage ? ", ICO_RD_GLOW_STRAIGHT=sabotage" : "");
    }
    if (x->test == 1) {
        /* at 1x, a verdict of its own: the entry stays in force above 1x
           whatever this one says */
        texels = inside = 0;
        memset(&o, 0, sizeof(o));
        o.bad = -1;
        (void)glRun(e, &kCase1, sabotage, &o, &texels, &inside);
        x->test1 = !o.why && o.bad < 0 && inside != 0 ? 1 : 2;
        const size_t n = strlen(x->words);
        if (x->test1 == 1) {
            snprintf(x->words + n, sizeof(x->words) - n, "; at 1x %llu the same, %llu by it",
                     (unsigned long long)texels, (unsigned long long)inside);
        } else {
            snprintf(x->words + n, sizeof(x->words) - n, "; at 1x its own entry kept: %s, texel %d",
                     o.why ? o.why : (o.bad >= 0 ? "bytes apart" : "no texel inside"), o.bad);
        }
    }
    rd__log("glow straight: self-test of %s against %s whole: %s", kName[e], kOld[e], x->words);
}

bool rd__glow_straight_selftest(void)
{
    bool ok = true;
    if (g_rd.inited && g_rd.hasDevice && s_gl.lost == 0) {
        for (int e = 0; e < RD_GLS_COUNT; e++) {
            selftestOne(e);
            ok = ok && s_gl.e[e].test != 2;
        }
    }
    stateNote();
    return ok;
}

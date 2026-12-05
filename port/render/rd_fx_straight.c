/* rd_fx_straight.c: the aura's paste drawn whole and the motion blur by
 * straight-line entries over their inside (rd_fx_straight.h says what, why
 * and how exact; port/shaders/fx_straight.hlsl).
 *
 *   rd__fx_straight_why, rd__fx_straight_inside  the gate and the split, pure
 *   rd__fx_straight_draw  rd_replay.c doBlurSpriteDraw: the inside by the
 *                         entry, the rest by the entry that took the sprite
 *   rd__fx_straight_selftest  the replaced entry whole against the split,
 *                         byte for byte on the device (the file's end)
 *
 * The modules are made by the self-test (nothing of this file exists on the
 * device before it) into g_rd.fs[RD_FS_FX_STRAIGHT_AURA] and
 * g_rd.fs[RD_FS_FX_STRAIGHT_MBLUR], entries past the name table's count
 * (rd_internal.h RD_FS_SLOTS). */
#include "rd_fx_straight.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_adreno_rows.h"
#include "rd_aura_lean.h" /* the aura's inside in floats */
#include "rd_fx_blend.h"
#include "rd_fx_box.h" /* rd__fx_box_rest: the rects beside the inside */
#include "rd_mblur_forms.h"
#include "rd_mblur_spec.h"
#include "rd_post_lean.h"  /* the motion blur's inside by its lean entry */
#include "rd_mblur_axis.h" /* the motion blur's inside by its table */
#include "rd_replay.h"
#include "rd_thread.h" /* rd__stats_here */
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_FXS_WHY_COUNT] = {
    [RD_FXS_WHY_NONE] = "its inside drawn by its straight-line entry",
    [RD_FXS_WHY_OFF] = ("off (ICO_RD_FX_STRAIGHT=0, the build's RD_FX_STRAIGHT_DEFAULT 0, the "
                        "bench's variant or the loss ladder)"),
    [RD_FXS_WHY_TEST] = "its self-test has not passed",
    [RD_FXS_WHY_KEY] = "a multisampled pass",
    [RD_FXS_WHY_FLAGS] = "a flag the entry holds otherwise",
    [RD_FXS_WHY_TEXA] = "another texel format or TEXA word",
    [RD_FXS_WHY_BLEND] = "another ALPHA register, or COLCLAMP off",
    [RD_FXS_WHY_ATEST] = "the alpha test on",
    [RD_FXS_WHY_SCALE] = "the source's scale not set, or the target not above 1x on both axes",
    [RD_FXS_WHY_FRAME] = "the bound frame constants not among the last 16 made",
    [RD_FXS_WHY_INSIDE] = "no destination texel with every tap inside the source in one run",
    [RD_FXS_WHY_PIPE] = "its pipeline not made",
};

static const char *const kName[RD_FXS_COUNT] = {RD_FXS_AURA_NAME, RD_FXS_MBLUR_NAME};
static const char *const kWhat[RD_FXS_COUNT] = {"the aura's paste drawn whole", "the motion blur"};
static const char *const kTag[RD_FXS_COUNT] = {"aura", "motion blur"};

const char *rd__fx_straight_why_text(int why)
{
    return why >= 0 && why < RD_FXS_WHY_COUNT ? kWhy[why] : "?";
}

const char *rd__fx_straight_entry_name(int e)
{
    return e >= 0 && e < RD_FXS_COUNT ? kName[e] : "?";
}

int rd__fx_straight_fs(int e)
{
    return e == RD_FXS_AURA ? RD_FS_FX_STRAIGHT_AURA : RD_FS_FX_STRAIGHT_MBLUR;
}

const char *rd__fx_straight_fs_name(int fs)
{
    return fs == RD_FS_FX_STRAIGHT_AURA    ? RD_FXS_AURA_NAME
           : fs == RD_FS_FX_STRAIGHT_MBLUR ? RD_FXS_MBLUR_NAME
                                           : NULL;
}

#define FXS_FRAMES 16u

typedef struct FxsEntry {
    int test; /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[200];
    uint64_t taken, seen, inTexels, restTexels;
    int lastWhy;
    bool said[RD_FXS_WHY_COUNT], firstSaid;
} FxsEntry;

static struct {
    int env;   /* rd__fx_straight_env, read at init */
    long lost; /* ICO_LOSS_ROW */
    FxsEntry e[RD_FXS_COUNT];
    /* the FrameCBs last made (newest at frameAt - 1), and what fx_straight.hlsl
       reads of each: a uniform's group and offset name one FrameCB within a
       frame, so the replay's bound one is found here while it is among them */
    RdUniform frame[FXS_FRAMES];
    RdFxsView view[FXS_FRAMES];
    uint32_t frameAt, frames;
    char stateSaid[640];
} s_fs = {.env = -1};

static struct {
    uint64_t taken, seen, inTexels, restTexels, why[RD_FXS_WHY_COUNT];
} s_blk[RD_FXS_COUNT];

static int s_force[RD_FXS_COUNT] = {-1, -1}; /* the bench's, kept apart (init clears s_fs) */

int rd__fx_straight_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_FX_STRAIGHT"); /* the tests only: no config key */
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
    if (s_fs.lost > 0) {
        return false;
    }
    if (s_force[e] >= 0) {
        return s_force[e] == 1;
    }
    return s_fs.env >= 1 || (s_fs.env < 0 && RD_FX_STRAIGHT_DEFAULT);
}

static void stateNote(void);

void rd__fx_straight_force(int e, int v)
{
    if (e < 0 || e >= RD_FXS_COUNT) {
        return;
    }
    s_force[e] = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

bool rd__fx_straight_on(int e)
{
    return e >= 0 && e < RD_FXS_COUNT && g_rd.fs[rd__fx_straight_fs(e)].id && wanted(e) &&
           s_fs.e[e].test == 1;
}

int rd__fx_straight_test_state(int e, const char **words)
{
    if (e < 0 || e >= RD_FXS_COUNT) {
        return 0;
    }
    if (words) {
        *words = s_fs.e[e].words[0] ? s_fs.e[e].words : "not run";
    }
    return s_fs.e[e].test;
}

/* ------------------------------------------------------------- pure parts */

int rd__fx_straight_entry_of(int fs, uint32_t formWord, uint32_t mbfDirect)
{
    if (fs == RD_FS_FX_BLEND) {
        return RD_FXS_AURA;
    }
    if (fs == RD_FS_FX_MBLUR || fs == RD_FS_FX_MBLUR_GATHER || fs == RD_FS_FX_MB_DIRECT ||
        (fs == RD_FS_FX_MBLUR_FORMS && formWord == mbfDirect)) {
        return RD_FXS_MBLUR;
    }
    return -1;
}

int rd__fx_straight_why(int e, const IcoDrawCB *cb)
{
    const uint32_t m = cb->mode[0] & ~RD_FXS_FREE;
    if (m != (e == RD_FXS_AURA ? RD_FXS_AURA_FLAGS : RD_FXS_MBLUR_FLAGS)) {
        return RD_FXS_WHY_FLAGS;
    }
    if (e == RD_FXS_AURA ? (cb->mode[1] >> 8) != 0u /* TEXFMT RGBA32: TEXA leaves it */
                         : cb->mode[1] != RD_FXS_MBLUR_TEXA) {
        return RD_FXS_WHY_TEXA;
    }
    if (cb->blend[0] != (e == RD_FXS_AURA ? RD_FXS_AURA_REG : RD_FXS_MBLUR_REG) ||
        cb->blend[2] == 0u) {
        return RD_FXS_WHY_BLEND;
    }
    /* fx_blend_ps reads the alpha test's enable bit (fx_mblur_ps holds no
       alpha test: the word is unread there and here) */
    if (e == RD_FXS_AURA && ((cb->mode[2] >> 8) & 1u) != 0u) {
        return RD_FXS_WHY_ATEST;
    }
    if (!(cb->scale[0] > 0.0f) || !(cb->scale[1] > 0.0f)) {
        return RD_FXS_WHY_SCALE;
    }
    return RD_FXS_WHY_NONE;
}

/* floor(a / 16), a signed (HLSL's >> 4 on an int) */
static int32_t floor16(int64_t a)
{
    return (int32_t)(a >= 0 ? a / 16 : -((-a + 15) / 16));
}

/* One axis's run of destination texels p (0 .. n - 1) entry e draws: the
 * texel's GS position X = round(origin 16) + floor(((p + 0.5 + vpo) / ts -
 * 0.5) 16 + 0.5) and its coverage block round(origin 16) + 16 floor((p +
 * vpo) / ts) in [p0, p1); U = uv0 + (X - p0) (uv1 - uv0) / (p1 - p0)
 * truncated; su = round(U s) less the crop (crop16 in [cLo, cHi]); the
 * window's first tap ((su - 8) >> 4) + off, win taps, inside [0, asz) and
 * with the crop's whole texels inside [0, lsz).  Each float step is taken
 * over its reach either way (the rounding of origin 16 both ways, the
 * divides 0.05 of a sixteenth, the product a whole unit); *a .. *b, false
 * when none or not one run */
static bool axisRun(double origin, double ts, double vpo, int32_t p0, int32_t p1, int32_t uv0,
                    int32_t uv1, double s, int32_t cLo, int32_t cHi, int32_t off, int32_t win,
                    int32_t lsz, int32_t asz, uint32_t n, int32_t *a, int32_t *b)
{
    if (p1 <= p0 || uv1 < uv0 || lsz < 1 || asz < 1 || !(ts > 0.0) || !(s > 0.0)) {
        return false;
    }
    const double oc = origin * 16.0;
    const int64_t oLo = (int64_t)floor(oc + 0.5 - 0.01), oHi = (int64_t)floor(oc + 0.5 + 0.01);
    const int32_t kLo = floor16(cLo), kHi = floor16(cHi);
    int32_t lo = -1, hi = -1, count = 0;
    for (uint32_t p = 0; p < n; p++) {
        const double g = (((double)p + 0.5 + vpo) / ts - 0.5) * 16.0 + 0.5;
        const double w = ((double)p + vpo) / ts;
        const int64_t gpLo = (int64_t)floor(g - 0.05), gpHi = (int64_t)floor(g + 0.05);
        const int64_t gbLo = 16 * (int64_t)floor(w - 0.01), gbHi = 16 * (int64_t)floor(w + 0.01);
        if (oLo + gbLo < p0 || oHi + gbHi >= p1) {
            continue; /* not covered for certain */
        }
        const int64_t xLo = oLo + gpLo, xHi = oHi + gpHi;
        if (xLo < p0) {
            continue;
        }
        const int64_t uLo = uv0 + ((xLo - p0) * (int64_t)(uv1 - uv0)) / (int64_t)(p1 - p0);
        const int64_t uHi = uv0 + ((xHi - p0) * (int64_t)(uv1 - uv0)) / (int64_t)(p1 - p0);
        const int64_t suLo = (int64_t)floor((double)uLo * s) - 1 - cHi;
        const int64_t suHi = (int64_t)ceil((double)uHi * s) + 1 - cLo;
        const int32_t t0 = floor16(suLo - 8) + off, t1 = floor16(suHi - 8) + off + win - 1;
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

bool rd__fx_straight_inside(int e, const IcoDrawCB *cb, const RdFxsView *v, uint32_t dw,
                            uint32_t dh, RhiRect *in)
{
    if (!(v->sx > 1.0f) || !(v->sy > 1.0f)) {
        return false; /* fx_straight.hlsl divides by the scale unconditionally */
    }
    /* fx_src_crop16: round(scale.z tex.z 16) in float, either neighbour */
    int32_t cLo = 0, cHi = 0;
    if (cb->scale[2] != 0.0f) {
        const double c = (double)cb->scale[2] * (double)cb->tex[2] * 16.0;
        cLo = (int32_t)floor(c) - 1;
        cHi = (int32_t)ceil(c) + 1;
    }
    (void)e; /* both entries: the GS bilinear's two taps an axis from (su - 8) >> 4 */
    const int32_t off = 0, win = 2;
    int32_t x0, x1, y0, y1;
    if (!axisRun((double)v->originX, (double)v->sx, (double)v->vpo, (int32_t)cb->param[0],
                 (int32_t)cb->param[2], (int32_t)cb->uvRect[0], (int32_t)cb->uvRect[2],
                 (double)cb->scale[0], cLo, cHi, off, win, (int32_t)cb->aux1[2],
                 (int32_t)cb->tex[2], dw, &x0, &x1) ||
        !axisRun((double)v->originY, (double)v->sy, 0.0, (int32_t)cb->param[1],
                 (int32_t)cb->param[3], (int32_t)cb->uvRect[1], (int32_t)cb->uvRect[3],
                 (double)cb->scale[1], 0, 0, off, win, (int32_t)cb->aux1[3], (int32_t)cb->tex[3],
                 dh, &y0, &y1)) {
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

/* --------------------------------------------------------- the replay's draw */

void rd__fx_straight_frame_note(RdUniform u, const RdFxsView *v)
{
    const uint32_t i = s_fs.frameAt % FXS_FRAMES;
    s_fs.frame[i] = u;
    s_fs.view[i] = *v;
    s_fs.frameAt = i + 1u;
    s_fs.frames += s_fs.frames < FXS_FRAMES;
}

/* the view of the FrameCB u, the newest made with its group and offset; false
 * when it is not among the last FXS_FRAMES made */
static bool frameView(RdUniform u, RdFxsView *v)
{
    for (uint32_t k = 0; k < s_fs.frames; k++) {
        const uint32_t i = (s_fs.frameAt + FXS_FRAMES - 1u - k) % FXS_FRAMES;
        if (u.group.id == s_fs.frame[i].group.id && u.offset == s_fs.frame[i].offset) {
            *v = s_fs.view[i];
            return true;
        }
    }
    return false;
}

bool rd__fx_straight_view(RdUniform u, RdFxsView *v)
{
    return frameView(u, v);
}

static RdPipeKeyInt twin(int e, const RdPipeKeyInt *k)
{
    RdPipeKeyInt t = *k;
    t.fs = (uint8_t)rd__fx_straight_fs(e);
    return t;
}

uint32_t rd__fx_straight_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0)
{
    for (int e = 0; e < RD_FXS_COUNT; e++) {
        if (!rd__fx_straight_on(e)) {
            continue; /* made only once its self-test passed */
        }
        for (uint32_t i = 0; i < n0 && i < max; i++) {
            if (rd__fx_straight_entry_of(out[i].fs, RD_MBF_DIRECT, RD_MBF_DIRECT) == e) {
                const RdPipeKeyInt t = twin(e, &out[i]);
                n = rd__add_pipe_key(out, max, n, &t);
            }
        }
    }
    return n;
}

/* the replaced entry's name, for the lines */
static void keyName(const RdPipeKeyInt *k, char *out, size_t size)
{
    snprintf(out, size, "%s",
             k->fs == RD_FS_FX_BLEND          ? "fx_blend_ps"
             : k->fs == RD_FS_FX_MBLUR        ? "fx_mblur_ps"
             : k->fs == RD_FS_FX_MBLUR_GATHER ? "fx_mblur_gather_ps"
             : k->fs == RD_FS_FX_MB_DIRECT    ? "fx_mblur_direct_ps"
             : k->fs == RD_FS_FX_MBLUR_FORMS  ? "fx_mblur_forms_ps"
                                              : "its entry");
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

/* the inside by the entry (pb, kb, its group gIn), the rest by the replaced
 * one (pp, kp, g2), each under its scissor; the draws made */
static uint32_t splitDraw(RhiCommandList cl, RhiPipeline pb, const RdPipeKeyInt *kb, RhiPipeline pp,
                          const RdPipeKeyInt *kp, RdUniform frame, RdUniform draw, RhiBindGroup gIn,
                          RhiBindGroup g2, RhiRect inside, const RhiRect *rest, uint32_t nRest)
{
    uint32_t draws = 0;
    bool restBound = false; /* the replaced entry bound for the rects beside */
    for (uint32_t k = 0; k < 1u + nRest; k++) {
        const RhiRect sc = k == 0 ? inside : rest[k - 1u];
        if (!sc.w || !sc.h) {
            continue;
        }
        if (k == 0u || !restBound) { /* the entry, then the replaced one for every rect after it */
            rd__set_pipeline(cl, k == 0 ? pb : pp, k == 0 ? kb : kp);
            rd__bind_uniform(cl, 0, frame);
            rd__bind_uniform(cl, 1, draw);
            rhi_cmd_set_bind_group(cl, 2, k == 0 ? gIn : g2);
            restBound = k != 0u;
        }
        rhi_cmd_set_scissor(cl, &sc);
        rd__replay_draw(cl, 3, 0, 1);
        draws++;
    }
    return draws;
}

bool rd__fx_straight_draw(Replay *r, RhiCommandList cl, const IcoDrawCB *cb,
                          const RdPipeKeyInt *use, RhiPipeline pipe, const RdTargetRec *tc,
                          RdUniform draw, RhiBindGroup g2)
{
    const int e = use ? rd__fx_straight_entry_of(use->fs, cb->aux0[0], RD_MBF_DIRECT) : -1;
    if (e < 0) {
        return false; /* only the replaced entries' sprites are counted */
    }
    FxsEntry *x = &s_fs.e[e];
    x->seen++;
    blkAdd(&s_blk[e].seen, 1);
    int why = RD_FXS_WHY_NONE;
    RhiRect inside = {0, 0, 0, 0};
    RdFxsView view;
    memset(&view, 0, sizeof(view));
    if (!wanted(e)) {
        why = RD_FXS_WHY_OFF;
    } else if (!g_rd.fs[rd__fx_straight_fs(e)].id || x->test != 1) {
        why = RD_FXS_WHY_TEST;
    } else if (g_rd.passSamples > 1 || use->gs.msaa > 1u) {
        why = RD_FXS_WHY_KEY;
    } else if ((why = rd__fx_straight_why(e, cb)) != RD_FXS_WHY_NONE) {
        /* why set */
    } else if (!tc || !frameView(r->frameBG, &view)) {
        why = RD_FXS_WHY_FRAME;
    } else if (!(view.sx > 1.0f) || !(view.sy > 1.0f)) {
        why = RD_FXS_WHY_SCALE;
    } else if (!rd__fx_straight_inside(e, cb, &view, tc->tw, tc->th, &inside) ||
               !(inside = clipTo(inside, r->sc)).w) {
        why = RD_FXS_WHY_INSIDE;
    }
    RdPipeKeyInt kb;
    RhiPipeline pb = {0};
    if (why == RD_FXS_WHY_NONE) {
        kb = twin(e, use);
        pb = rd__get_pipeline(&kb);
        why = pb.id ? RD_FXS_WHY_NONE : RD_FXS_WHY_PIPE;
    }
    if (why != RD_FXS_WHY_NONE) {
        x->lastWhy = why;
        blkAdd(&s_blk[e].why[why], 1);
        if (why != RD_FXS_WHY_OFF && !x->said[why]) {
            x->said[why] = true;
            rd__log("fx straight: %s kept its entry whole: %s (frame %u, flags 0x%X, TEXA word "
                    "0x%X, ALPHA register 0x%X, steps %u x %u; reported once for this reason)",
                    kWhat[e], kWhy[why], g_rd.replayCounter, cb->mode[0], cb->mode[1], cb->blend[0],
                    (uint32_t)cb->scale[3] >> 12, (uint32_t)cb->scale[3] & 4095u);
        }
        return false;
    }
    /* the motion blur's inside by its lean entry where that takes it (rd_post_lean.c),
       then by its table where that is in AXIS (rd_mblur_axis.c: its own group) */
    RhiBindGroup gIn = g2;
    if (e == RD_FXS_AURA) {
        (void)rd__aura_lean_pick((uint64_t)inside.w * inside.h, &kb, &pb); /* rd_aura_lean.c */
    }
    if (e == RD_FXS_MBLUR) {
        (void)rd__post_lean_pick(RD_PL_MBLUR, cb, (uint64_t)inside.w * inside.h, &kb, &pb);
        (void)rd__mblur_axis_pick(cb, &view, inside, tc, &kb, &pb, &gIn);
    }
    RhiRect rest[4];
    const uint32_t nRest =
        rd__adreno_mb_rest(e == RD_FXS_MBLUR, rd__fx_box_rest(r->sc, inside, rest));
    const uint32_t draws =
        splitDraw(cl, pb, &kb, pipe, use, r->frameBG, draw, gIn, g2, inside, rest, nRest);
    rhi_cmd_set_scissor(cl, &r->sc); /* the replay's own again */
    rd__stats_here()->draws += draws;
    const uint64_t inT = (uint64_t)inside.w * inside.h;
    uint64_t restT = 0;
    for (uint32_t k = 0; k < nRest; k++) {
        restT += (uint64_t)rest[k].w * rest[k].h;
    }
    x->taken++;
    x->inTexels += inT;
    x->restTexels += restT;
    blkAdd(&s_blk[e].taken, 1);
    blkAdd(&s_blk[e].inTexels, inT);
    blkAdd(&s_blk[e].restTexels, restT);
    if (!x->firstSaid) {
        x->firstSaid = true;
        char beside[48];
        keyName(use, beside, sizeof(beside));
        rd__log("fx straight: %s drawn by %s over %ux%u at %d,%d of %ux%u (%llu texels; %u rects "
                "beside it by %s, %llu texels), frame %u (flags 0x%X, TEXA word 0x%X; reported "
                "once)",
                kWhat[e], kName[e], inside.w, inside.h, inside.x, inside.y, r->sc.w, r->sc.h,
                (unsigned long long)inT, nRest, beside, (unsigned long long)restT,
                g_rd.replayCounter, cb->mode[0], cb->mode[1]);
    }
    return true;
}

/* ------------------------------------------------------------ state, lines */

static void stateNote(void)
{
    char line[sizeof(s_fs.stateSaid)];
    size_t at = 0;
    line[0] = '\0';
    for (int e = 0; e < RD_FXS_COUNT; e++) {
        const FxsEntry *x = &s_fs.e[e];
        char lostWords[192];
        snprintf(lostWords, sizeof(lostWords),
                 "for this start: the loss ladder, %ld start%s in a row before this one lost the "
                 "graphics device or hung its driver, ICO_LOSS_ROW %ld",
                 s_fs.lost, s_fs.lost == 1 ? "" : "s", s_fs.lost);
        const char *how = s_fs.lost > 0            ? lostWords
                          : s_force[e] == 0        ? "the bench's variant: off"
                          : s_force[e] == 1        ? "the bench's variant: on"
                          : s_fs.env == 0          ? "ICO_RD_FX_STRAIGHT=0"
                          : s_fs.env == 1          ? "ICO_RD_FX_STRAIGHT=1"
                          : s_fs.env == 2          ? "ICO_RD_FX_STRAIGHT=sabotage"
                          : RD_FX_STRAIGHT_DEFAULT ? "the build's default"
                                                   : "RD_FX_STRAIGHT_DEFAULT 0";
        const char *state = !wanted(e)              ? "off"
                            : rd__fx_straight_on(e) ? "on"
                            : x->test == 2          ? "off, its self-test refused"
                            : !g_rd.hasDevice       ? "off, no device"
                                                    : "held until its self-test passes";
        const int m =
            snprintf(line + at, sizeof(line) - at, "%s%s %s (%s; self-test %s)", e ? "; " : "",
                     kTag[e], state, how, x->words[0] ? x->words : "not run yet");
        if (m < 0 || (size_t)m >= sizeof(line) - at) {
            break;
        }
        at += (size_t)m;
    }
    if (strcmp(line, s_fs.stateSaid) != 0) {
        snprintf(s_fs.stateSaid, sizeof(s_fs.stateSaid), "%s", line);
        rd__log("fx straight: the aura's paste drawn whole and the motion blur by straight-line "
                "entries (fx_straight_aura_ps, fx_straight_mblur_ps: one block, no loop, no "
                "branch, every tap a load at a constant offset) over the texels whose taps lie "
                "inside the source, their own entries beside them: %s",
                line);
    }
}

void rd__fx_straight_init(void)
{
    rd__fx_straight_shutdown(); /* a renderer made again without a shutdown */
    memset(&s_fs, 0, sizeof(s_fs));
    memset(s_blk, 0, sizeof(s_blk));
    s_fs.env = rd__fx_straight_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_fs.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_fs.lost = s_fs.lost > 0 ? s_fs.lost : 0;
    /* nothing made here: the modules are made by the self-test */
    stateNote();
}

void rd__fx_straight_shutdown(void)
{
    for (int e = 0; e < RD_FXS_COUNT; e++) {
        const int fs = rd__fx_straight_fs(e);
        if (g_rd.fs[fs].id && g_rd.hasDevice) {
            rhi_destroy_shader(g_rd.fs[fs]);
        }
        g_rd.fs[fs] = (RhiShader){0};
    }
}

void rd__fx_straight_counts(int e, uint64_t *taken, uint64_t *seen, uint64_t *inTexels,
                            uint64_t *restTexels, int *lastWhy)
{
    const FxsEntry *x = &s_fs.e[e >= 0 && e < RD_FXS_COUNT ? e : 0];
    *taken = x->taken;
    *seen = x->seen;
    *inTexels = x->inTexels;
    *restTexels = x->restTexels;
    *lastWhy = x->lastWhy;
}

void rd__fx_straight_text(int e, char *out, size_t size)
{
    const int k = e >= 0 && e < RD_FXS_COUNT ? e : 0;
    const FxsEntry *x = &s_fs.e[k];
    snprintf(out, size,
             "fx straight %s %s (self-test %s): %llu of %llu split, %llu texels by %s, %llu "
             "beside it%s%s",
             k == RD_FXS_AURA ? "aura" : "mblur", rd__fx_straight_on(k) ? "on" : "off",
             x->words[0] ? x->words : "not run", (unsigned long long)x->taken,
             (unsigned long long)x->seen, (unsigned long long)x->inTexels, kName[k],
             (unsigned long long)x->restTexels, x->taken < x->seen ? "; last kept whole: " : "",
             x->taken < x->seen ? kWhy[x->lastWhy] : "");
}

void rd__fx_straight_line(void)
{
    char text[1536];
    size_t at = 0;
    text[0] = '\0';
    for (int e = 0; e < RD_FXS_COUNT; e++) {
        const uint64_t taken = __atomic_exchange_n(&s_blk[e].taken, 0, __ATOMIC_RELAXED);
        const uint64_t seen = __atomic_exchange_n(&s_blk[e].seen, 0, __ATOMIC_RELAXED);
        const uint64_t inT = __atomic_exchange_n(&s_blk[e].inTexels, 0, __ATOMIC_RELAXED);
        const uint64_t restT = __atomic_exchange_n(&s_blk[e].restTexels, 0, __ATOMIC_RELAXED);
        uint64_t w[RD_FXS_WHY_COUNT];
        for (int i = 0; i < RD_FXS_WHY_COUNT; i++) {
            w[i] = __atomic_exchange_n(&s_blk[e].why[i], 0, __ATOMIC_RELAXED);
        }
        if (seen == 0) {
            continue;
        }
        char why[640] = "";
        size_t wa = 0;
        for (int i = 1; i < RD_FXS_WHY_COUNT; i++) {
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
                     "it by its own entry), %llu kept whole%s%s",
                     at ? "; " : "", kWhat[e], (unsigned long long)taken, (unsigned long long)seen,
                     kName[e], (unsigned long long)inT, (unsigned long long)restT,
                     (unsigned long long)(seen > taken ? seen - taken : 0u), why, wa ? ")" : "");
        if (m < 0 || (size_t)m >= sizeof(text) - at) {
            break;
        }
        at += (size_t)m;
    }
    if (at) {
        fprintf(stderr, "window: fx straight: %s\n", text);
    }
}

/* ------------------------------------------------------------ the self-test
 * Per entry, the sprite drawn three times into one random RGBA8 destination
 * re-filled before each arm (arm 0 the replaced entry whole, arm 1 the
 * split: rd__fx_straight_inside's texels by the straight-line entry, the
 * rest by the replaced one, arm 2 the replaced entry whole again), the
 * destination read from a snapshot holding its own bytes (as the swap or
 * the copy leaves it), read back and compared byte for byte: arm 0 against
 * arm 2 (the reference steady), arm 1 against arm 0; the inside must hold
 * texels.  The split takes its rect from the FrameCB this file saw made
 * (rd__fx_straight_frame_note), as the replay does.  The sprite covers the
 * target's GS frame (its corners a quarter pixel before pixel 0).  The
 * replaced entries: fx_blend_ps (the aura) and fx_mblur_ps (the motion
 * blur; the motion blur's other entries are held to it by their own
 * self-tests).  Three bands, each a DrawCB form the gate admits:
 *   aura   0 the paste's (MODULATE by 64, 64, 64, 128; both clamps), 1 PABE
 *          over REPEAT with As 200 and the source's U offset, 2 FBA with
 *          CLAMP_S and As 77; the source at scale 1, a quarter of the frame
 *          on each axis (FEED128's form: the GS bilinear magnifying)
 *   mblur  0 the motion blur's (128s, FIX 36, REPEAT), 1 both clamps with
 *          FIX 100, 2 PABE and FBA with As 77 and FIX 64; DISPLAY two
 *          texels narrower than the target, V over half its rows
 * The cases: p4xl (the target at 3.75 x 3.214, the Pixel 4 XL's SCENE
 * scale, a GS frame of 204 x 112) and 2x (96 x 56).  Sabotage
 * (ICO_RD_FX_STRAIGHT=sabotage): the split's band 0 with another RGBAQ. */
#define FXS_BANDS 3u
#define FXS_CASES 2u

typedef struct FxsCase {
    const char *name;
    uint32_t gw, gh; /* the target's GS frame */
    float tx, ty;    /* its texels per GS pixel */
} FxsCase;

static const FxsCase kCases[FXS_CASES] = {
    {"p4xl", 204, 112, 3.75f, 3.214f},
    {"2x", 96, 56, 2.0f, 2.0f},
};

static uint8_t fsLevel(uint32_t i, uint32_t seed)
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

/* the source's texels for entry e at case c */
static void srcSize(int e, const FxsCase *c, uint32_t w, uint32_t h, uint32_t *sw, uint32_t *sh)
{
    if (e == RD_FXS_AURA) {
        *sw = c->gw / 4u;
        *sh = c->gh / 4u;
    } else {
        *sw = w - 2u;
        *sh = h;
    }
}

static void fsCb(int e, IcoDrawCB *cb, uint32_t b, const FxsCase *c, uint32_t w, uint32_t h,
                 bool sabotage)
{
    static const struct {
        uint32_t more;
        uint8_t rgba[4];
        uint32_t fix;
        int32_t du;
    } kAura[FXS_BANDS] =
        {
            {RD_FXF_CLAMP_S | RD_FXF_CLAMP_T, {64, 64, 64, 128}, 0u, 0},
            {RD_FXF_PABE, {128, 100, 90, 200}, 0u, 5},
            {RD_FXF_FBA | RD_FXF_CLAMP_S, {100, 140, 60, 77}, 0u, 3},
        },
      kMblur[FXS_BANDS] = {
          {0u, {128, 128, 128, 128}, 36u, 0},
          {RD_FXF_CLAMP_S | RD_FXF_CLAMP_T, {100, 128, 60, 128}, 100u, 0},
          {RD_FXF_PABE | RD_FXF_FBA, {200, 30, 90, 77}, 64u, 0},
      };

    const bool aura = e == RD_FXS_AURA;
    const uint32_t bi = b < FXS_BANDS ? b : 0u;
    const uint32_t more = aura ? kAura[bi].more : kMblur[bi].more;
    const uint8_t *rgba = aura ? kAura[bi].rgba : kMblur[bi].rgba;
    uint32_t sw, sh;
    srcSize(e, c, w, h, &sw, &sh);
    memset(cb, 0, sizeof(*cb));
    const int32_t ox = (int32_t)(2048u - (c->gw >> 1)), oy = (int32_t)(2048u - (c->gh >> 1));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = rgba[k];
    }
    if (sabotage && b == 0u) {
        cb->col[0] = rgba[0] == 64u ? 65u : 64u; /* another RGBAQ: MODULATE changes the colour */
    }
    cb->mode[0] = (aura ? RD_FXS_AURA_FLAGS : RD_FXS_MBLUR_FLAGS) | more;
    cb->mode[1] = aura ? 0u : RD_FXS_MBLUR_TEXA; /* RGBA32; RGB24 under TEXA mode 0 */
    cb->blend[0] = aura ? RD_FXS_AURA_REG : RD_FXS_MBLUR_REG;
    cb->blend[1] = aura ? kAura[bi].fix : kMblur[bi].fix;
    cb->blend[2] = 1u;
    cb->param[0] = (float)(16 * ox - 4);
    cb->param[1] = (float)(16 * oy - 4);
    cb->param[2] = (float)(16 * ox - 4 + 16 * (int32_t)c->gw);
    cb->param[3] = (float)(16 * oy - 4 + 16 * (int32_t)c->gh);
    if (aura) {
        const int32_t du = kAura[bi].du;
        cb->uvRect[0] = (float)(8 + du);
        cb->uvRect[1] = 8.0f;
        cb->uvRect[2] = (float)(16 * (int32_t)sw - 8 - du);
        cb->uvRect[3] = (float)(16 * (int32_t)sh - 8);
        cb->tex[0] = (float)pow2At(sw);
        cb->tex[1] = (float)pow2At(sh);
        cb->scale[0] = 1.0f;
        cb->scale[1] = 1.0f;
    } else {
        cb->uvRect[0] = 4.0f;
        cb->uvRect[1] = 4.0f;
        cb->uvRect[2] = 4.0f + 16.0f * (float)c->gw;
        cb->uvRect[3] = 4.0f + 16.0f * (float)(c->gh / 2u);
        cb->tex[0] = (float)pow2At(c->gw);
        cb->tex[1] = 512.0f;
        cb->scale[0] = (float)sw / (float)c->gw;
        cb->scale[1] = (float)sh / (float)(c->gh / 2u);
    }
    cb->tex[2] = (float)sw;
    cb->tex[3] = (float)sh;
    rd__replay_blur_aux1(cb);
}

/* the replaced entry's start-up key: fx_blend_ps's twin of the blur key at
   Z ALWAYS without the Z write (rd_fx_blend.c's self-test's), fx_mblur_ps's */
static RdPipeKeyInt refKey(int e)
{
    if (e == RD_FXS_MBLUR) {
        return rd__mblur_spec_key();
    }
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.colorMask = 0xF;
    s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    s.ds.test.ztst = RD_ZTST_ALWAYS;
    s.ds.zwrite = RD_ZWRITE_OFF;
    const RdPipeKeyInt g = rd__blur_key(&s, RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, NULL, 0);
    return rd__fx_blend_twin(&g);
}

/* rd__fx_straight_check_inside: the slot the split's inside is drawn by,
   -1 the straight-line entry's own */
static int s_insideFs = -1;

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

typedef struct FxsOut {
    const char *why; /* not run */
    int bad;         /* the first texel apart, -1 none */
    int badArm;      /* 1 the split, 2 the reference again */
    uint8_t got[4], want[4];
} FxsOut;

/* one case of entry e, its three arms; false with o->why when it could not run */
static bool fsRun(int e, const FxsCase *c, bool sabotage, FxsOut *o, uint64_t *texels,
                  uint64_t *inside)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t w = (uint32_t)((float)c->gw * c->tx + 0.5f);
    const uint32_t h = (uint32_t)((float)c->gh * c->ty + 0.5f);
    uint32_t sw, sh;
    srcSize(e, c, w, h, &sw, &sh);
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (w * 4u + a - 1u) / a * a, sPitch = (sw * 4u + a - 1u) / a * a;
    const uint64_t dBytes = (uint64_t)dPitch * h, sBytes = (uint64_t)sPitch * sh;
    RhiTexture src =
        rhi_create_texture(&(RhiTextureDesc){sw, sh, 1, fmt, usage, "rd fx straight source", 0});
    RhiTexture snap =
        rhi_create_texture(&(RhiTextureDesc){w, h, 1, fmt, usage, "rd fx straight snapshot", 0});
    RhiTexture dst =
        rhi_create_texture(&(RhiTextureDesc){w, h, 1, fmt, usage, "rd fx straight test", 0});
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){dBytes + sBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd fx straight"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(w * 4u + 1024u) * h + 4096u;
    uint8_t *back[3] = {malloc(backSize), malloc(backSize), malloc(backSize)};
    uint32_t pitch[3] = {0, 0, 0};
    const RdPipeKeyInt kr = refKey(e);
    RdPipeKeyInt ks = twin(e, &kr);
    if (s_insideFs >= 0) {
        ks.fs = (uint8_t)s_insideFs; /* rd__fx_straight_check_inside: another entry inside */
    }
    const RhiPipeline pr = rd__get_pipeline(&kr), ps = rd__get_pipeline(&ks);
    o->why = NULL;
    if (!src.id || !snap.id || !dst.id || !m || !back[0] || !back[1] || !back[2]) {
        o->why = "no memory for its textures";
    } else if (!pr.id || !ps.id) {
        o->why = "its pipelines missing";
    } else {
        for (uint32_t y = 0; y < h; y++) {
            for (uint32_t x = 0; x < w * 4u; x++) {
                m[(size_t)y * dPitch + x] = fsLevel(y * w * 4u + x, 21u + (uint32_t)e);
            }
        }
        for (uint32_t y = 0; y < sh; y++) {
            for (uint32_t x = 0; x < sw * 4u; x++) {
                m[dBytes + (size_t)y * sPitch + x] = fsLevel(y * sw * 4u + x, 31u + (uint32_t)e);
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
    }
    RhiState ss = RHI_STATE_UNDEFINED, cs = RHI_STATE_UNDEFINED, ds = RHI_STATE_UNDEFINED;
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
            rd__transition(cl, snap, &cs, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, 0, dPitch, snap, 0, (RhiRect){0, 0, w, h});
            rd__transition(cl, snap, &cs, RHI_STATE_SHADER_READ);
        }
        const RdUniform frame = rd__frame_group_ex(c->gw, c->gh, (float)ox, (float)oy,
                                                   1.0f / 16777216.0f, 1.0f, c->tx, c->ty);
        RdFxsView view; /* the FrameCB just made, as the replay finds it */
        memset(&view, 0, sizeof(view));
        if (!frameView(frame, &view)) {
            o->why = "its frame constants not seen made";
        }
        const RhiViewport vp = {0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f};
        RhiBinding bd[3];
        bd[0] = texBinding(1, src);
        memset(&bd[1], 0, sizeof(bd[1]));
        bd[1].slot = 1;
        bd[1].type = RHI_BIND_SAMPLER;
        bd[1].sampler =
            rd__sampler(RD_FILTER_LINEAR, RD_FILTER_NEAREST, RD_WRAP_REPEAT, RD_WRAP_REPEAT);
        bd[2] = texBinding(2, snap);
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
        for (uint32_t b = 0; !o->why && b < FXS_BANDS; b++) {
            const uint32_t y0 = h * b / FXS_BANDS, y1 = h * (b + 1u) / FXS_BANDS;
            const RhiRect band = {0, (int32_t)y0, w, y1 - y0};
            IcoDrawCB cb;
            fsCb(e, &cb, b, c, w, h, sabotage && arm == 1u);
            if (rd__fx_straight_why(e, &cb) != RD_FXS_WHY_NONE) {
                o->why = "a band refused by the gate";
                break;
            }
            const RdUniform du = rd__draw_group(&cb);
            if (arm != 1u) {
                rhi_cmd_set_scissor(cl, &band);
                rd__set_pipeline(cl, pr, &kr);
                rd__bind_uniform(cl, 0, frame);
                rd__bind_uniform(cl, 1, du);
                rhi_cmd_set_bind_group(cl, 2, g);
                rhi_cmd_draw(cl, 3, 0, 1);
                continue;
            }
            RhiRect in = {0, 0, 0, 0};
            if (!rd__fx_straight_inside(e, &cb, &view, w, h, &in)) {
                o->why = "no inside in a band";
                break;
            }
            in = clipTo(in, band);
            *inside += (uint64_t)in.w * in.h;
            RhiRect rest[4];
            const uint32_t nRest = rd__fx_box_rest(band, in, rest);
            (void)splitDraw(cl, ps, &ks, pr, &kr, frame, du, g, g, in, rest, nRest);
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
    /* arm 0 against arm 2 first (a reference that does not give its own
       bytes twice is no verdict), then the split against arm 0 */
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
    if (snap.id) {
        rhi_destroy_texture(snap);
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

/* entry e's self-test; its words and state set */
static void selftestOne(int e)
{
    FxsEntry *x = &s_fs.e[e];
    x->test = 0;
    x->words[0] = '\0';
    const bool refOn = e == RD_FXS_AURA ? g_rd.fs[RD_FS_FX_BLEND].id && rd__fx_blend_on()
                                        : g_rd.fs[RD_FS_FX_MBLUR].id && rd__mblur_spec_on();
    if (!wanted(e)) {
        return; /* not asked here: nothing made, nothing to check */
    }
    if (!refOn) {
        x->test = 2;
        snprintf(x->words, sizeof(x->words), "not run: %s not in force",
                 e == RD_FXS_AURA ? "fx_blend_ps" : "fx_mblur_ps");
        return;
    }
    const int fs = rd__fx_straight_fs(e);
    /* its module made here, after every check that runs before it: nothing
       of it existed on the device before */
    if (!g_rd.fs[fs].id && ico_find_shader(kName[e])) {
        g_rd.fs[fs] = rd__make_shader(kName[e]);
    }
    if (!g_rd.fs[fs].id) {
        x->test = 2;
        snprintf(x->words, sizeof(x->words), "not run: no %s module in the shader table", kName[e]);
        return;
    }
    x->test = 2;
    const bool sabotage = s_fs.env == 2;
    uint64_t texels = 0, inside = 0;
    FxsOut o;
    memset(&o, 0, sizeof(o));
    o.bad = -1;
    uint32_t at = 0;
    for (uint32_t i = 0; i < FXS_CASES && !o.why && o.bad < 0; i++) {
        at = i;
        (void)fsRun(e, &kCases[i], sabotage, &o, &texels, &inside);
    }
    if (!o.why && o.bad < 0 && inside == 0) {
        o.why = "no texel inside: the path did not run";
    }
    /* no brackets in the words: the tests read them up to the next ')' */
    if (!o.why && o.bad < 0) {
        x->test = 1;
        snprintf(x->words, sizeof(x->words),
                 "passed: %llu texels the same, %llu of them by %s, at 3.75x3.214 and 2x, three "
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
                 sabotage ? ", ICO_RD_FX_STRAIGHT=sabotage" : "");
    }
    rd__log("fx straight: self-test of %s against %s whole: %s", kName[e],
            e == RD_FXS_AURA ? "fx_blend_ps" : "fx_mblur_ps", x->words);
}

bool rd__fx_straight_selftest(void)
{
    bool ok = true;
    if (g_rd.inited && g_rd.hasDevice && s_fs.lost == 0) {
        for (int e = 0; e < RD_FXS_COUNT; e++) {
            selftestOne(e);
            ok = ok && (s_fs.e[e].test != 2);
        }
        ok = rd__aura_lean_selftest() && ok; /* rd_aura_lean.c: this check's cases */
    }
    stateNote();
    return ok;
}

bool rd__fx_straight_check_inside(int e, int fs, bool sabotage, char *words, size_t size)
{
    words[0] = '\0';
    const bool refOn = e == RD_FXS_AURA ? g_rd.fs[RD_FS_FX_BLEND].id && rd__fx_blend_on()
                                        : g_rd.fs[RD_FS_FX_MBLUR].id && rd__mblur_spec_on();
    if (e < 0 || e >= RD_FXS_COUNT || fs < 0 || fs >= RD_FS_SLOTS || !g_rd.fs[fs].id) {
        snprintf(words, size, "not run: no module for the inside");
        return false;
    }
    if (!refOn) {
        snprintf(words, size, "not run: %s not in force",
                 e == RD_FXS_AURA ? "fx_blend_ps" : "fx_mblur_ps");
        return false;
    }
    uint64_t texels = 0, inside = 0;
    FxsOut o;
    memset(&o, 0, sizeof(o));
    o.bad = -1;
    uint32_t at = 0;
    s_insideFs = fs;
    for (uint32_t i = 0; i < FXS_CASES && !o.why && o.bad < 0; i++) {
        at = i;
        (void)fsRun(e, &kCases[i], sabotage, &o, &texels, &inside);
    }
    s_insideFs = -1;
    if (!o.why && o.bad < 0 && inside == 0) {
        o.why = "no texel inside: the path did not run";
    }
    /* no brackets in the words: the tests read them up to the next ')' */
    if (!o.why && o.bad < 0) {
        snprintf(words, size,
                 "passed: %llu texels the same, %llu of them inside, at 3.75x3.214 and 2x, three "
                 "forms each",
                 (unsigned long long)texels, (unsigned long long)inside);
        return true;
    }
    if (o.why) {
        snprintf(words, size, "not run: %s, case %s", o.why, kCases[at].name);
    } else {
        snprintf(words, size,
                 "failed at texel %d of case %s, %s: %02X%02X%02X%02X for %02X%02X%02X%02X%s",
                 o.bad, kCases[at].name,
                 o.badArm == 2 ? "the replaced entry not steady" : "the split apart", o.got[0],
                 o.got[1], o.got[2], o.got[3], o.want[0], o.want[1], o.want[2], o.want[3],
                 sabotage ? ", sabotage" : "");
    }
    return false;
}

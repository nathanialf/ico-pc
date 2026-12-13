/* rd_mblur_axis.c: the motion blur's inside with its texel's sample point
 * read from a table the CPU proves (rd_mblur_axis.h says what, why and how
 * exact; port/shaders/mblur_axis.hlsl).
 *
 *   rd__mblur_axis_c, _table  the table, pure (the arithmetic fx_mblur_ps
 *                       does at each texel, one axis at a time, each float
 *                       step proven)
 *   rd__mblur_axis_pick rd_fx_straight.c: the inside's pipeline and group
 *                       swapped where the table is in AXIS
 *   rd__mblur_axis_upload  rd_upload.c: a new table into AXIS, outside
 *                       every pass, with the picture's uploads
 *   rd__mblur_axis_selftest  fx_mblur_ps whole against the split with this
 *                       entry inside, byte for byte (the file's end)
 *
 * The module and AXIS are made by the self-test (nothing of them exists on
 * the device before it): g_rd.fs[RD_FS_MBLUR_AXIS], an entry past the name
 * table's count (rd_internal.h RD_FS_SLOTS). */
#include "rd_mblur_axis.h"
#include "rd_check_record.h" /* the self-test's verdict kept between starts */

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fx_box.h"      /* rd__fx_box_rest: the rects beside the inside */
#include "rd_fx_straight.h" /* rd__fx_straight_inside, _view */
#include "rd_mblur_spec.h"  /* fx_mblur_ps: the self-test's reference */
#include "rd_post_lean.h"   /* rd__post_lean_why: the gate this entry shares */
#include "rd_replay.h"
#include "rd_start_checks.h" /* rd__checks_quiet: another unit's check replaying */
#include "shader_consts.h"
#include "shaders_gen.h"
#include "rd_rc_words.h" /* RD_RC_DEFAULT_WORDS */

static const char *const kWhy[RD_MBA_WHY_COUNT] = {
    [RD_MBA_WHY_NONE] = "its inside drawn by fx_mblur_axis_ps",
    [RD_MBA_WHY_OFF] = ("off (ICO_RD_MBLUR_AXIS=0, a release's default, the bench's variant or the "
                        "loss ladder)"),
    [RD_MBA_WHY_TEST] = "its self-test has not passed",
    [RD_MBA_WHY_GATE] = "fx_mblur_lean_ps's gate refused the DrawCB",
    [RD_MBA_WHY_FRAME] = "the bound frame constants not seen made",
    [RD_MBA_WHY_PROOF] = "a step of the table not proven",
    [RD_MBA_WHY_SIZE] = "the table past 4096 texels or 65535",
    [RD_MBA_WHY_WAIT] = "its table goes up with the next picture's uploads",
    [RD_MBA_WHY_SOURCE] = "its source not noted or no group of three textures",
    [RD_MBA_WHY_PIPE] = "its pipeline not made",
};

const char *rd__mblur_axis_why_text(int why)
{
    return why >= 0 && why < RD_MBA_WHY_COUNT ? kWhy[why] : "?";
}

const char *rd__mblur_axis_fs_name(int fs)
{
    return fs == RD_FS_MBLUR_AXIS ? RD_MBA_NAME : NULL;
}

/* the words a table is made of: equal words, equal tables */
typedef struct MbaKey {
    float param[4], uv[4], scale[3], texZ;
    RdFxsView view;
    RhiRect in;
} MbaKey;

static struct {
    int env;
    long lost;
    int force; /* the bench's: -1 none */
    int test;  /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[240];
    RhiTexture axis; /* AXIS, made by the self-test */
    RhiState axisState;
    RhiTexture src; /* the motion blur's t1, noted before its draw */
    uint64_t taken, seen, inTexels, uploads;
    int lastWhy;
    bool said[RD_MBA_WHY_COUNT], firstSaid;
    char stateSaid[400];
} s_ax = {.env = -1, .force = -1};

/* the tables: the one in AXIS (res), the one waiting for the next picture's
 * uploads (pend), the last refused (bad).  Kept over a renderer made again
 * (rd__mblur_axis_init clears s_ax alone): the table in AXIS goes back to
 * waiting when AXIS is destroyed or the self-test writes its own into it,
 * so a renderer made again (the tool's present context, a settings change)
 * draws by it from its first picture with the same words */
static struct {
    MbaKey resKey, pendKey, badKey;
    bool resValid, pendValid, badValid;
    int badWhy;
    uint8_t res[RD_MBA_W * 2u * 4u], pend[RD_MBA_W * 2u * 4u];
} s_tab;

/* AXIS's table back to waiting (its bytes in pend) */
static void tableBackToWaiting(void)
{
    if (s_tab.resValid && !s_tab.pendValid) {
        memcpy(s_tab.pend, s_tab.res, sizeof(s_tab.pend));
        s_tab.pendKey = s_tab.resKey;
        s_tab.pendValid = true;
    }
    s_tab.resValid = false;
}

static struct {
    uint64_t taken, seen, inTexels, uploads, why[RD_MBA_WHY_COUNT];
} s_blk;

int rd__mblur_axis_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_MBLUR_AXIS"); /* the tests only: no config key */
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
    if (s_ax.lost > 0) {
        return false;
    }
    if (s_ax.force >= 0) {
        return s_ax.force == 1;
    }
    return s_ax.env >= 1 || (s_ax.env < 0 && RD_MBLUR_AXIS_DEFAULT);
}

static void stateNote(void);

void rd__mblur_axis_force(int v)
{
    s_ax.force = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

bool rd__mblur_axis_on(void)
{
    return g_rd.fs[RD_FS_MBLUR_AXIS].id && s_ax.axis.id && wanted() && s_ax.test == 1;
}

int rd__mblur_axis_test_state(const char **words)
{
    if (words) {
        *words = s_ax.words[0] ? s_ax.words : "not run";
    }
    return s_ax.test;
}

/* ------------------------------------------------------------- pure parts */

/* a float's unit in the last place at |x| (the next float up less it) */
static double ulpf(double x)
{
    const float a = fabsf((float)x);
    return (double)nextafterf(a, FLT_MAX) - (double)a;
}

/* RoundEven of the float product of a (an integer below 2^24 in magnitude)
 * and s, as the GPU computes round(float(a) * s): the product is exact in a
 * double; where it is a float too the GPU's product is it and RoundEven of
 * it is nearbyint's (the default rounding, to nearest even); else its float
 * is within half an ulp (2^-8 below 65536), so it must lie a 128th or more
 * from a half */
static bool roundProduct(int64_t a, float s, int64_t *r)
{
    if (a <= -(1 << 24) || a >= (1 << 24) || !isfinite(s)) {
        return false;
    }
    const double prod = (double)a * (double)s;
    if ((double)(float)prod != prod) {
        const double fr = prod - floor(prod);
        if (!(fabs(prod) < 65536.0) || fabs(fr - 0.5) < 1.0 / 128.0) {
            return false;
        }
    } else if (!(fabs(prod) < 16777216.0)) {
        return false;
    }
    *r = (int64_t)nearbyint(prod);
    return true;
}

bool rd__mblur_axis_crop16(float scaleZ, float texZ, int32_t *crop16)
{
    /* round(scale.z tex.z 16): the float product of the two (16 is exact
       either side of it), then RoundEven; a 128th from a half */
    const float pz = scaleZ * texZ;
    const double prod = (double)pz * 16.0;
    if (!isfinite(prod) || !(fabs(prod) < 65536.0)) {
        return false;
    }
    const double fr = prod - floor(prod);
    const double exact = (double)scaleZ * (double)texZ * 16.0;
    if (fabs(fr - 0.5) < 1.0 / 128.0 || fabs(exact - prod) > 1.0 / 256.0) {
        return false;
    }
    *crop16 = (int32_t)nearbyint(prod);
    return true;
}

bool rd__mblur_axis_c(const RdMbaAxis *a, uint32_t p, int32_t *c)
{
    if (!(a->ts > 0.0f) || p >= (1u << 22) || !isfinite(a->vpo) || !isfinite(a->origin)) {
        return false;
    }
    /* fp = pos + vpo (pos = p + 0.5 exactly), a correctly rounded add */
    const float fp = ((float)p + 0.5f) + a->vpo;
    /* fc = fp / ts within 2.5 ulp, (fc - 0.5) 16 + 0.5 one ulp a step: the
       floor's input g within 16 (4 ulp(fc)) + 4 ulp(g) of the double's */
    const double fc = (double)fp / (double)a->ts;
    const double g = (fc - 0.5) * 16.0 + 0.5;
    const double m = 16.0 * 4.0 * ulpf(fc) + 4.0 * ulpf(g);
    if (!(fabs(g) < 1048576.0) || floor(g - m) != floor(g + m)) {
        return false;
    }
    /* round(origin 16): 16 is exact, so RoundEven of an exact value */
    const double oc = (double)a->origin * 16.0;
    if (!(fabs(oc) < 16777216.0)) {
        return false;
    }
    const int64_t X = (int64_t)nearbyint(oc) + (int64_t)floor(g);
    /* gs_div_trunc_rcp is OpSDiv's truncation for d in 1..2^24 and |n| <
       d 2^21 (gs_math.hlsli); the product in int32 */
    const int64_t d = (int64_t)a->p1 - (int64_t)a->p0;
    const int64_t n = (X - (int64_t)a->p0) * ((int64_t)a->t1 - (int64_t)a->t0);
    if (d < 1 || d > (1 << 24) || n > INT32_MAX || n < -INT32_MAX ||
        (n < 0 ? -n : n) >= d * ((int64_t)1 << 21)) {
        return false;
    }
    const int64_t u = (int64_t)a->t0 + n / d; /* C's division truncates, as OpSDiv */
    int64_t su;
    if (!roundProduct(u, a->s, &su)) {
        return false;
    }
    const int64_t v = su - (int64_t)a->crop16 - 8;
    if (v < INT32_MIN || v > INT32_MAX) {
        return false;
    }
    *c = (int32_t)v;
    return true;
}

bool rd__mblur_axis_axes(const IcoDrawCB *cb, const RdFxsView *v, RdMbaAxis *x, RdMbaAxis *y)
{
    int32_t crop16 = 0;
    if (!rd__mblur_axis_crop16(cb->scale[2], cb->tex[2], &crop16)) {
        return false;
    }
    /* int(g_param.x) and int(g_uvRect.x): OpConvertFToS truncates, as C */
    *x = (RdMbaAxis){v->originX,
                     v->sx,
                     v->vpo,
                     (int32_t)cb->param[0],
                     (int32_t)cb->param[2],
                     (int32_t)cb->uvRect[0],
                     (int32_t)cb->uvRect[2],
                     cb->scale[0],
                     crop16};
    *y = (RdMbaAxis){v->originY,
                     v->sy,
                     0.0f,
                     (int32_t)cb->param[1],
                     (int32_t)cb->param[3],
                     (int32_t)cb->uvRect[1],
                     (int32_t)cb->uvRect[3],
                     cb->scale[1],
                     0};
    return true;
}

int rd__mblur_axis_table(const IcoDrawCB *cb, const RdFxsView *v, RhiRect in, int32_t shiftX,
                         uint8_t *out, int *axis, int32_t *at)
{
    memset(out, 0, (size_t)RD_MBA_W * 2u * 4u);
    *axis = 0;
    *at = 0;
    RdMbaAxis ax[2];
    if (!rd__mblur_axis_axes(cb, v, &ax[0], &ax[1])) {
        return RD_MBA_WHY_PROOF;
    }
    for (int k = 0; k < 2; k++) {
        const int32_t a0 = k ? in.y : in.x;
        const uint32_t n = k ? in.h : in.w;
        if (a0 < 0 || (uint64_t)a0 + n > RD_MBA_W) {
            *axis = k;
            *at = a0;
            return RD_MBA_WHY_SIZE;
        }
        for (uint32_t i = 0; i < n; i++) {
            const uint32_t p = (uint32_t)a0 + i;
            int32_t c;
            if (!rd__mblur_axis_c(&ax[k], p, &c)) {
                *axis = k;
                *at = (int32_t)p;
                return RD_MBA_WHY_PROOF;
            }
            c += k ? 0 : shiftX;
            if (c < 0 || c > 65535) {
                *axis = k;
                *at = (int32_t)p;
                return RD_MBA_WHY_SIZE;
            }
            uint8_t *t = out + ((size_t)k * RD_MBA_W + p) * 4u;
            t[0] = (uint8_t)(c & 255);
            t[1] = (uint8_t)(c >> 8);
        }
    }
    return RD_MBA_WHY_NONE;
}

/* --------------------------------------------------------- the inside's pick */

static RdPipeKeyInt twin(const RdPipeKeyInt *k)
{
    RdPipeKeyInt t = *k;
    t.fs = (uint8_t)RD_FS_MBLUR_AXIS;
    return t;
}

uint32_t rd__mblur_axis_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0)
{
    if (!rd__mblur_axis_on()) {
        return n; /* made only once its self-test passed */
    }
    for (uint32_t i = 0; i < n0 && i < max; i++) {
        if (out[i].fs == RD_FS_FX_STRAIGHT_MBLUR) {
            const RdPipeKeyInt t = twin(&out[i]);
            n = rd__add_pipe_key(out, max, n, &t);
        }
    }
    return n;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

void rd__mblur_axis_note_src(RhiTexture src)
{
    s_ax.src = src;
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

/* rd's group of three textures: t1 the source, s1 (unread), t2 the
 * snapshot, t3 AXIS */
static RhiBindGroup tex3Group(RhiTexture src, RhiTexture snap, RhiTexture axis)
{
    RhiBinding bd[4];
    bd[0] = texBinding(1, src);
    memset(&bd[1], 0, sizeof(bd[1]));
    bd[1].slot = 1;
    bd[1].type = RHI_BIND_SAMPLER;
    bd[1].sampler = rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
    bd[2] = texBinding(2, snap);
    bd[3] = texBinding(3, axis);
    return rd__replay_bind_group(g_rd.layoutTex3, bd, 4);
}

static void keyOf(MbaKey *k, const IcoDrawCB *cb, const RdFxsView *v, RhiRect in)
{
    memset(k, 0, sizeof(*k));
    memcpy(k->param, cb->param, sizeof(k->param));
    memcpy(k->uv, cb->uvRect, sizeof(k->uv));
    memcpy(k->scale, cb->scale, sizeof(k->scale));
    k->texZ = cb->tex[2];
    k->view = *v;
    k->in = in;
}

/* the table of key k: in AXIS (NONE), waiting (WAIT, made now when new), or
 * refused (PROOF, SIZE) */
static int tableState(const MbaKey *k, const IcoDrawCB *cb)
{
    if (s_tab.resValid && memcmp(k, &s_tab.resKey, sizeof(*k)) == 0) {
        return RD_MBA_WHY_NONE;
    }
    if (s_tab.badValid && memcmp(k, &s_tab.badKey, sizeof(*k)) == 0) {
        return s_tab.badWhy;
    }
    if (s_tab.pendValid && memcmp(k, &s_tab.pendKey, sizeof(*k)) == 0) {
        return RD_MBA_WHY_WAIT;
    }
    int axis = 0;
    int32_t at = 0;
    const int why = rd__mblur_axis_table(cb, &k->view, k->in, 0, s_tab.pend, &axis, &at);
    if (why != RD_MBA_WHY_NONE) {
        s_tab.pendValid = false;
        s_tab.badKey = *k;
        s_tab.badValid = true;
        s_tab.badWhy = why;
        rd__log("mblur axis: the motion blur's table refused: %s (%s %d; frame %u, inside %ux%u at "
                "%d,%d, scale %.4fx%.4f; reported once a set of words)",
                kWhy[why], axis ? "row" : "column", at, g_rd.replayCounter, k->in.w, k->in.h,
                k->in.x, k->in.y, (double)k->view.sx, (double)k->view.sy);
        return why;
    }
    s_tab.pendKey = *k;
    s_tab.pendValid = true;
    return RD_MBA_WHY_WAIT;
}

bool rd__mblur_axis_pick(const IcoDrawCB *cb, const RdFxsView *v, RhiRect in, const RdTargetRec *tc,
                         RdPipeKeyInt *kb, RhiPipeline *pb, RhiBindGroup *gIn)
{
    if (!cb || !kb || !pb || !gIn) {
        return false;
    }
    /* another unit's start-up check replaying: its draws are not play's
       (rd_start_checks.h rd__checks_quiet): nothing counted or said */
    const bool quiet = rd__checks_quiet(RD_CHECK_MBLUR_AXIS);
    if (!quiet) {
        s_ax.seen++;
        blkAdd(&s_blk.seen, 1);
    }
    int why = RD_MBA_WHY_NONE;
    MbaKey k;
    if (!wanted()) {
        why = RD_MBA_WHY_OFF;
    } else if (!rd__mblur_axis_on()) {
        why = RD_MBA_WHY_TEST;
    } else if (rd__post_lean_why(RD_PL_MBLUR, cb) != RD_PL_WHY_NONE) {
        why = RD_MBA_WHY_GATE;
    } else if (!v) {
        why = RD_MBA_WHY_FRAME;
    } else if (!s_ax.src.id || !tc || !tc->snap.id || !g_rd.layoutTex3.id) {
        why = RD_MBA_WHY_SOURCE;
    } else {
        keyOf(&k, cb, v, in);
        why = tableState(&k, cb);
    }
    RdPipeKeyInt ka;
    RhiPipeline pa = {0};
    RhiBindGroup ga = {0};
    if (why == RD_MBA_WHY_NONE) {
        ka = twin(kb);
        pa = rd__get_pipeline(&ka);
        why = pa.id ? RD_MBA_WHY_NONE : RD_MBA_WHY_PIPE;
    }
    if (why == RD_MBA_WHY_NONE) {
        ga = tex3Group(s_ax.src, tc->snap, s_ax.axis);
        why = ga.id ? RD_MBA_WHY_NONE : RD_MBA_WHY_SOURCE;
    }
    s_ax.src = (RhiTexture){0}; /* a note serves one draw */
    if (why != RD_MBA_WHY_NONE) {
        if (quiet) {
            return false;
        }
        s_ax.lastWhy = why;
        blkAdd(&s_blk.why[why], 1);
        if (why != RD_MBA_WHY_OFF && why != RD_MBA_WHY_WAIT && !s_ax.said[why]) {
            s_ax.said[why] = true;
            rd__log(
                "mblur axis: the motion blur's inside kept its entry: %s (frame %u, flags 0x%X, "
                "RGBAQ %u %u %u %u, FIX %u; reported once for this reason)",
                kWhy[why], g_rd.replayCounter, cb->mode[0], cb->col[0], cb->col[1], cb->col[2],
                cb->col[3], cb->blend[1]);
        }
        return false;
    }
    *kb = ka;
    *pb = pa;
    *gIn = ga;
    const uint64_t texels = (uint64_t)in.w * in.h;
    if (quiet) {
        return true;
    }
    s_ax.taken++;
    s_ax.inTexels += texels;
    blkAdd(&s_blk.taken, 1);
    blkAdd(&s_blk.inTexels, texels);
    if (!s_ax.firstSaid) {
        s_ax.firstSaid = true;
        rd__log("mblur axis: the motion blur's inside drawn by %s (%llu texels, %ux%u at %d,%d; "
                "its sample points from AXIS, the table proven for scale %.4fx%.4f), frame %u "
                "(flags 0x%X, FIX %u; reported once)",
                RD_MBA_NAME, (unsigned long long)texels, in.w, in.h, in.x, in.y, (double)v->sx,
                (double)v->sy, g_rd.replayCounter, cb->mode[0], cb->blend[1]);
    }
    return true;
}

/* the ring bytes of the waiting table's upload (rd_upload.c's estimate) */
static uint64_t uploadPitch(void)
{
    const uint64_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    return ((uint64_t)RD_MBA_W * 4u + a - 1u) / a * a;
}

uint64_t rd__mblur_axis_ring_bytes(void)
{
    const uint64_t offA = rhi_limits()->copyOffsetAlign ? rhi_limits()->copyOffsetAlign : 4u;
    return s_tab.pendValid ? uploadPitch() * 2u + offA : 0u;
}

void rd__mblur_axis_upload(void)
{
    if (!s_tab.pendValid || !s_ax.axis.id || !g_rd.hasDevice) {
        return;
    }
    const uint64_t offA = rhi_limits()->copyOffsetAlign ? rhi_limits()->copyOffsetAlign : 4u;
    const uint64_t pitch = uploadPitch();
    const uint64_t off = rd__ring_alloc(pitch * 2u, offA > 4u ? offA : 4u);
    if (off == ~0ull) {
        return; /* the ring full: the next picture's uploads take it */
    }
    uint8_t *m = g_rd.ringMap[rd__ring_slot()] + off;
    for (uint32_t row = 0; row < 2u; row++) {
        memcpy(m + row * pitch, s_tab.pend + (size_t)row * RD_MBA_W * 4u, (size_t)RD_MBA_W * 4u);
    }
    const RhiCommandList cl = rd__replay_cl();
    rd__transition(cl, s_ax.axis, &s_ax.axisState, RHI_STATE_COPY_DST);
    rhi_cmd_copy_buffer_to_texture(cl, g_rd.ring[rd__ring_slot()], off, (uint32_t)pitch, s_ax.axis,
                                   0, (RhiRect){0, 0, RD_MBA_W, 2u});
    rd__transition(cl, s_ax.axis, &s_ax.axisState, RHI_STATE_SHADER_READ);
    memcpy(s_tab.res, s_tab.pend, sizeof(s_tab.res));
    s_tab.resKey = s_tab.pendKey;
    s_tab.resValid = true;
    s_tab.pendValid = false;
    s_ax.uploads++;
    blkAdd(&s_blk.uploads, 1);
}

/* ------------------------------------------------------------ state, lines */

static void stateNote(void)
{
    const char *how = s_ax.lost > 0           ? "the loss ladder: off for this start"
                      : s_ax.force == 0       ? "the bench's variant: off"
                      : s_ax.force == 1       ? "the bench's variant: on"
                      : s_ax.env == 0         ? "ICO_RD_MBLUR_AXIS=0"
                      : s_ax.env == 1         ? "ICO_RD_MBLUR_AXIS=1"
                      : s_ax.env == 2         ? "ICO_RD_MBLUR_AXIS=sabotage"
                      : RD_MBLUR_AXIS_DEFAULT ? RD_RC_DEFAULT_WORDS
                                              : "a release's default: off";
    const char *state = !wanted()             ? "off"
                        : rd__mblur_axis_on() ? "on"
                        : s_ax.test == 2      ? "off, its self-test refused"
                        : !g_rd.hasDevice     ? "off, no device"
                                              : "held until its self-test passes";
    char line[sizeof(s_ax.stateSaid)];
    snprintf(line, sizeof(line), "%s (%s; self-test %s)", state, how,
             s_ax.words[0] ? s_ax.words : "not run yet");
    if (strcmp(line, s_ax.stateSaid) != 0) {
        snprintf(s_ax.stateSaid, sizeof(s_ax.stateSaid), "%s", line);
        rd__log("mblur axis: the motion blur's inside with its sample points from a table the CPU "
                "proves (fx_mblur_axis_ps: fx_mblur_lean_ps without the position's divide, "
                "integer multiplies and rounds; AXIS 4096x2): %s",
                line);
    }
}

void rd__mblur_axis_init(void)
{
    rd__mblur_axis_shutdown(); /* a renderer made again without a shutdown */
    const int force = s_ax.force;
    memset(&s_ax, 0, sizeof(s_ax));
    memset(&s_blk, 0, sizeof(s_blk));
    s_ax.force = force;
    s_ax.env = rd__mblur_axis_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_ax.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_ax.lost = s_ax.lost > 0 ? s_ax.lost : 0;
    /* nothing made here: the module and AXIS are made by the self-test */
    stateNote();
}

void rd__mblur_axis_shutdown(void)
{
    if (g_rd.fs[RD_FS_MBLUR_AXIS].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fs[RD_FS_MBLUR_AXIS]);
    }
    g_rd.fs[RD_FS_MBLUR_AXIS] = (RhiShader){0};
    if (s_ax.axis.id && g_rd.hasDevice) {
        rhi_destroy_texture(s_ax.axis);
    }
    s_ax.axis = (RhiTexture){0};
    s_ax.axisState = RHI_STATE_UNDEFINED;
    tableBackToWaiting(); /* AXIS gone: its table goes up again in the next one */
}

void rd__mblur_axis_text(char *out, size_t size)
{
    snprintf(out, size,
             "mblur axis %s (self-test %s): %llu of %llu by %s, %llu texels, %llu tables up%s%s",
             rd__mblur_axis_on() ? "on" : "off", s_ax.words[0] ? s_ax.words : "not run",
             (unsigned long long)s_ax.taken, (unsigned long long)s_ax.seen, RD_MBA_NAME,
             (unsigned long long)s_ax.inTexels, (unsigned long long)s_ax.uploads,
             s_ax.taken < s_ax.seen ? "; last kept: " : "",
             s_ax.taken < s_ax.seen ? kWhy[s_ax.lastWhy] : "");
}

void rd__mblur_axis_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    const uint64_t inT = __atomic_exchange_n(&s_blk.inTexels, 0, __ATOMIC_RELAXED);
    const uint64_t up = __atomic_exchange_n(&s_blk.uploads, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_MBA_WHY_COUNT];
    for (int i = 0; i < RD_MBA_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (seen == 0) {
        return;
    }
    char why[600] = "";
    size_t wa = 0;
    for (int i = 1; i < RD_MBA_WHY_COUNT; i++) {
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
    fprintf(stderr,
            "window: mblur axis: the motion blur: %llu of %llu insides by %s (%llu texels), %llu "
            "kept by their entry%s%s; %llu tables up\n",
            (unsigned long long)taken, (unsigned long long)seen, RD_MBA_NAME,
            (unsigned long long)inT, (unsigned long long)(seen > taken ? seen - taken : 0u), why,
            wa ? ")" : "", (unsigned long long)up);
}

/* ------------------------------------------------------------ the self-test
 * Per case, the motion blur drawn three times into one random RGBA8
 * destination re-filled before each arm (arm 0 fx_mblur_ps whole; arm 1 the
 * split: fx_mblur_axis_ps over the straight-line entry's inside with the
 * table of the case's words in AXIS, fx_mblur_ps beside it, by the FrameCB
 * this process saw made; arm 2 fx_mblur_ps whole again), read back and
 * compared byte for byte: arm 0 against arm 2, arm 1 against arm 0; the
 * inside must hold texels.  Three bands, each a DrawCB form the gate admits
 * (RGBAQ 128 128 128 128 in all): 0 the phone's (FIX 36, REPEAT), 1 FIX 128
 * with CLAMP both, 2 FIX 24 with PABE and FBA; the sprite MotionBlur's
 * (corners a quarter pixel before pixel 0, U and V from a quarter texel, V
 * over half the rows), the source DISPLAY's form, the snapshot a random
 * picture.  The cases:
 *   own    SCENE's own size, GS size and scale with DISPLAY's (when both are
 *          made, neither cropped)
 *   play   3060 x 1440 for the GS's 816 x 448 at 3.75 x 3.214, DISPLAY 3060 x
 *          1440 for its 816 x 224 (the play's scale on the Pixel 4 XL, which
 *          crops 10 texels a side of it to 3040: the crop's arithmetic is the
 *          CPU test's, rd_mblur_axis_test)
 * A case whose table the CPU does not prove (a float step within its margin,
 * as at 3040 / 816) is skipped and named; the replay refuses such a table
 * the same way, so that skip loses no texel the replay would draw.
 *   2x     a 2x target, DISPLAY at its scale
 * Sabotage (ICO_RD_MBLUR_AXIS=sabotage): the table's c.x one DISPLAY texel
 * on (16 sixteenths), so the split must differ. */
#define MBA_BANDS 3u

typedef struct MbaCase {
    const char *name;
    uint32_t w, h;     /* the target's texels */
    uint32_t gsW, gsH; /* its GS frame */
    float sx, sy;      /* the target's texels per GS pixel */
    uint32_t sw, sh;   /* the source's texels */
    float ssx, ssy;    /* the source's texels per GS texel */
} MbaCase;

static uint8_t mbaLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x510E527Fu;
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

static void mbaCb(IcoDrawCB *cb, uint32_t b, const MbaCase *c)
{
    static const uint32_t kMore[MBA_BANDS] = {0u, RD_FXF_CLAMP_S | RD_FXF_CLAMP_T,
                                              RD_FXF_PABE | RD_FXF_FBA};
    static const uint32_t kFix[MBA_BANDS] = {36u, 128u, 24u};
    const uint32_t bi = b < MBA_BANDS ? b : 0u;
    memset(cb, 0, sizeof(*cb));
    const int32_t ox = (int32_t)(2048u - (c->gsW >> 1)), oy = (int32_t)(2048u - (c->gsH >> 1));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = 128u;
    }
    cb->mode[0] = RD_FXS_MBLUR_FLAGS | kMore[bi];
    cb->mode[1] = RD_FXS_MBLUR_TEXA; /* RGB24 under TEXA mode 0 */
    cb->blend[0] = RD_FXS_MBLUR_REG;
    cb->blend[1] = kFix[bi];
    cb->blend[2] = 1u;
    cb->param[0] = (float)(16 * ox - 4);
    cb->param[1] = (float)(16 * oy - 4);
    cb->param[2] = (float)(16 * ox - 4 + 16 * (int32_t)c->gsW);
    cb->param[3] = (float)(16 * oy - 4 + 16 * (int32_t)c->gsH);
    cb->uvRect[0] = 4.0f;
    cb->uvRect[1] = 4.0f;
    cb->uvRect[2] = 4.0f + 16.0f * (float)c->gsW;
    cb->uvRect[3] = 4.0f + 16.0f * (float)(c->gsH / 2u);
    cb->tex[0] = (float)pow2At(c->gsW);
    cb->tex[1] = (float)pow2At(c->gsH / 2u > 512u ? c->gsH / 2u : 512u);
    cb->tex[2] = (float)c->sw;
    cb->tex[3] = (float)c->sh;
    cb->scale[0] = c->ssx;
    cb->scale[1] = c->ssy;
    rd__replay_blur_aux1(cb);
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

typedef struct MbaOut {
    const char *why; /* not run */
    bool skip;       /* not run because its table is not proven: the next case */
    int bad;         /* the first texel apart, -1 none */
    int badArm;      /* 1 the split, 2 the reference again */
    uint8_t got[4], want[4];
} MbaOut;

/* one case, its three arms; false with o->why when it could not run */
static bool mbaRun(const MbaCase *c, bool sabotage, uint8_t *table, MbaOut *o, uint64_t *texels,
                   uint64_t *inside)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t w = c->w, h = c->h, sw = c->sw, sh = c->sh;
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (w * 4u + a - 1u) / a * a, sPitch = (sw * 4u + a - 1u) / a * a;
    const uint32_t tPitch = (RD_MBA_W * 4u + a - 1u) / a * a;
    const uint64_t dBytes = (uint64_t)dPitch * h, sBytes = (uint64_t)sPitch * sh;
    const uint64_t tBytes = (uint64_t)tPitch * 2u;
    RhiTexture src =
        rhi_create_texture(&(RhiTextureDesc){sw, sh, 1, fmt, usage, "rd mblur axis source", 0});
    RhiTexture snap =
        rhi_create_texture(&(RhiTextureDesc){w, h, 1, fmt, usage, "rd mblur axis snapshot", 0});
    RhiTexture dst =
        rhi_create_texture(&(RhiTextureDesc){w, h, 1, fmt, usage, "rd mblur axis test", 0});
    RhiBuffer up = rhi_create_buffer(&(RhiBufferDesc){dBytes + sBytes + tBytes, RHI_BUF_COPY_SRC,
                                                      RHI_MEM_UPLOAD, "rd mblur axis"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(w * 4u + 1024u) * h + 4096u;
    uint8_t *back[3] = {malloc(backSize), malloc(backSize), malloc(backSize)};
    uint32_t pitch[3] = {0, 0, 0};
    const RdPipeKeyInt kr = rd__mblur_spec_key(), ka = twin(&kr);
    const RhiPipeline pr = rd__get_pipeline(&kr), pa = rd__get_pipeline(&ka);
    o->why = NULL;
    const int32_t ox = (int32_t)(2048u - (c->gsW >> 1)), oy = (int32_t)(2048u - (c->gsH >> 1));
    RhiRect inAll = {0, 0, 0, 0};
    if (!src.id || !snap.id || !dst.id || !m || !back[0] || !back[1] || !back[2]) {
        o->why = "no memory for its textures";
    } else if (!pr.id || !pa.id) {
        o->why = "its pipelines missing";
    } else {
        for (uint32_t y = 0; y < h; y++) {
            for (uint32_t x = 0; x < w * 4u; x++) {
                m[(size_t)y * dPitch + x] = mbaLevel(y * w * 4u + x, 91u);
            }
        }
        for (uint32_t y = 0; y < sh; y++) {
            for (uint32_t x = 0; x < sw * 4u; x++) {
                m[dBytes + (size_t)y * sPitch + x] = mbaLevel(y * sw * 4u + x, 92u);
            }
        }
    }
    RhiState ss = RHI_STATE_UNDEFINED, cs = RHI_STATE_UNDEFINED, ds = RHI_STATE_UNDEFINED;
    for (uint32_t arm = 0; !o->why && arm < 3u; arm++) {
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            o->why = "no command list";
            break;
        }
        rd__upload_textures(cl);
        const RdUniform frame = rd__frame_group_ex(c->gsW, c->gsH, (float)ox, (float)oy,
                                                   1.0f / 16777216.0f, 1.0f, c->sx, c->sy);
        RdFxsView view; /* the FrameCB just made, as the replay finds it */
        memset(&view, 0, sizeof(view));
        if (!rd__fx_straight_view(frame, &view)) {
            o->why = "its frame constants not seen made";
        }
        if (arm == 0u && !o->why) {
            /* the inside of the whole target (every band's words give the
               same: the geometry is one), its table, the textures */
            IcoDrawCB cb0;
            mbaCb(&cb0, 0, c);
            int axis = 0;
            int32_t at = 0;
            if (!rd__fx_straight_inside(RD_FXS_MBLUR, &cb0, &view, w, h, &inAll) || !inAll.w) {
                o->why = "no inside";
            } else if (rd__mblur_axis_table(&cb0, &view, inAll, sabotage ? 16 : 0, table, &axis,
                                            &at) != RD_MBA_WHY_NONE) {
                o->why =
                    axis ? "its table not proven at a row" : "its table not proven at a column";
                o->skip = true;
            } else {
                for (uint32_t row = 0; row < 2u; row++) {
                    memcpy(m + dBytes + sBytes + (size_t)row * tPitch,
                           table + (size_t)row * RD_MBA_W * 4u, (size_t)RD_MBA_W * 4u);
                }
                rhi_unmap_buffer(up);
                m = NULL;
                rd__transition(cl, src, &ss, RHI_STATE_COPY_DST);
                rhi_cmd_copy_buffer_to_texture(cl, up, dBytes, sPitch, src, 0,
                                               (RhiRect){0, 0, sw, sh});
                rd__transition(cl, src, &ss, RHI_STATE_SHADER_READ);
                rd__transition(cl, snap, &cs, RHI_STATE_COPY_DST);
                rhi_cmd_copy_buffer_to_texture(cl, up, 0, dPitch, snap, 0, (RhiRect){0, 0, w, h});
                rd__transition(cl, snap, &cs, RHI_STATE_SHADER_READ);
                rd__transition(cl, s_ax.axis, &s_ax.axisState, RHI_STATE_COPY_DST);
                rhi_cmd_copy_buffer_to_texture(cl, up, dBytes + sBytes, tPitch, s_ax.axis, 0,
                                               (RhiRect){0, 0, RD_MBA_W, 2u});
                rd__transition(cl, s_ax.axis, &s_ax.axisState, RHI_STATE_SHADER_READ);
            }
        }
        const RhiViewport vp = {0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f};
        RhiBinding bd[3];
        bd[0] = texBinding(1, src);
        memset(&bd[1], 0, sizeof(bd[1]));
        bd[1].slot = 1;
        bd[1].type = RHI_BIND_SAMPLER;
        bd[1].sampler =
            rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
        bd[2] = texBinding(2, snap); /* the destination before the sprite (the snapshot) */
        const RhiBindGroup g =
            o->why ? (RhiBindGroup){0} : rd__replay_bind_group(g_rd.layoutTex, bd, 3);
        const RhiBindGroup g3 =
            o->why || arm != 1u ? (RhiBindGroup){0} : tex3Group(src, snap, s_ax.axis);
        if (!o->why && (!g.id || !frame.group.id || (arm == 1u && !g3.id))) {
            o->why = "no bind group";
        }
        rd__transition(cl, dst, &ds, RHI_STATE_COPY_DST);
        if (!o->why) {
            rhi_cmd_copy_buffer_to_texture(cl, up, 0, dPitch, dst, 0, (RhiRect){0, 0, w, h});
        }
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
        for (uint32_t b = 0; !o->why && b < MBA_BANDS; b++) {
            const uint32_t y0 = h * b / MBA_BANDS, y1 = h * (b + 1u) / MBA_BANDS;
            const RhiRect band = {0, (int32_t)y0, w, y1 - y0};
            IcoDrawCB cb;
            mbaCb(&cb, b, c);
            if (rd__post_lean_why(RD_PL_MBLUR, &cb) != RD_PL_WHY_NONE) {
                o->why = "a band refused by the gate";
                break;
            }
            const RdUniform du = rd__draw_group(&cb);
            rd__set_pipeline(cl, pr, &kr);
            rd__bind_uniform(cl, 0, frame);
            rd__bind_uniform(cl, 1, du);
            rhi_cmd_set_bind_group(cl, 2, g);
            if (arm != 1u) {
                rhi_cmd_set_scissor(cl, &band);
                rhi_cmd_draw(cl, 3, 0, 1);
                continue;
            }
            const RhiRect in = clipTo(inAll, band);
            RhiRect rest[4];
            const uint32_t nRest = rd__fx_box_rest(band, in, rest);
            for (uint32_t k = 0; k < nRest; k++) {
                if (rest[k].w && rest[k].h) {
                    rhi_cmd_set_scissor(cl, &rest[k]);
                    rhi_cmd_draw(cl, 3, 0, 1);
                }
            }
            if (!in.w || !in.h) {
                continue;
            }
            *inside += (uint64_t)in.w * in.h;
            rd__set_pipeline(cl, pa, &ka);
            rd__bind_uniform(cl, 0, frame);
            rd__bind_uniform(cl, 1, du);
            rhi_cmd_set_bind_group(cl, 2, g3);
            rhi_cmd_set_scissor(cl, &in);
            rhi_cmd_draw(cl, 3, 0, 1);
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

bool rd__mblur_axis_selftest(void)
{
    s_ax.test = 0;
    s_ax.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || s_ax.lost > 0 || !wanted()) {
        stateNote();
        return true; /* not asked here: nothing made, nothing to check */
    }
    s_ax.test = 2;
    if (!rd__mblur_spec_on()) {
        snprintf(s_ax.words, sizeof(s_ax.words), "not run: fx_mblur_ps not in force");
    } else if (!g_rd.layoutTex3.id) {
        snprintf(s_ax.words, sizeof(s_ax.words), "not run: no group of three textures here");
    } else {
        /* its module and AXIS made here, in its own check: nothing of them
           existed on the device before */
        if (!g_rd.fs[RD_FS_MBLUR_AXIS].id && ico_find_shader(RD_MBA_NAME)) {
            g_rd.fs[RD_FS_MBLUR_AXIS] = rd__make_shader(RD_MBA_NAME);
        }
        if (!s_ax.axis.id) {
            s_ax.axis = rhi_create_texture(&(RhiTextureDesc){RD_MBA_W, 2u, 1, RHI_FMT_RGBA8_UNORM,
                                                             RHI_TEX_SAMPLED | RHI_TEX_COPY_DST,
                                                             "rd mblur axis", 0});
            s_ax.axisState = RHI_STATE_UNDEFINED;
        }
        if (!g_rd.fs[RD_FS_MBLUR_AXIS].id) {
            snprintf(s_ax.words, sizeof(s_ax.words), "not run: no %s module in the shader table",
                     RD_MBA_NAME);
        } else if (!s_ax.axis.id) {
            snprintf(s_ax.words, sizeof(s_ax.words), "not run: no memory for AXIS");
        }
    }
    if (s_ax.words[0]) {
        rd__log("mblur axis: self-test of %s against fx_mblur_ps whole: %s", RD_MBA_NAME,
                s_ax.words);
        stateNote();
        return false;
    }
    /* the record (rd_check_record.h): the own case's SCENE and DISPLAY sizes (its scale, which
       cases the CPU proves), the blend's form; a verdict taken keeps the module and AXIS made
       above, as a test leaves them */
    char ckIn[160];
    rd__ckr_targets(ckIn, sizeof(ckIn));
    const int ckRec = rd__ckr_front("mblur axis", ckIn, s_ax.words, sizeof(s_ax.words), NULL, 0);
    if (ckRec != RD_CKR_RUN) {
        tableBackToWaiting();
        s_ax.test = ckRec == RD_CKR_PASSED ? 1 : 2;
        stateNote();
        return s_ax.test == 1;
    }
    MbaCase cases[3] = {
        {"own", 0, 0, 0, 0, 1.0f, 1.0f, 0, 0, 1.0f, 1.0f},
        {"play", 3060, 1440, 816, 448, 3.75f, 1440.0f / 448.0f, 3060, 1440, 3.75f,
         1440.0f / 224.0f},
        {"2x", 192, 112, 96, 56, 2.0f, 2.0f, 192, 56, 2.0f, 2.0f},
    };
    const RdTargetRec *sc = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    const RdTargetRec *dc = rd__target_rec(rd_target(RD_TARGET_DISPLAY).id);
    const bool own = sc && dc && sc->color.id && dc->color.id && sc->tw && sc->th && sc->w &&
                     sc->h && dc->tw && dc->th && sc->sx > 1.0f && sc->sy > 1.0f && dc->sx > 0.0f &&
                     dc->sy > 0.0f && sc->ox == 0.0f && dc->ox == 0.0f && sc->tw <= RD_MBA_W &&
                     sc->th <= RD_MBA_W;
    if (own) {
        cases[0] = (MbaCase){"own",  sc->tw, sc->th, sc->w,  sc->h, sc->sx,
                             sc->sy, dc->tw, dc->th, dc->sx, dc->sy};
    }
    const bool sabotage = s_ax.env == 2;
    uint8_t *table = malloc((size_t)RD_MBA_W * 2u * 4u);
    uint64_t texels = 0, inside = 0;
    MbaOut o;
    memset(&o, 0, sizeof(o));
    o.bad = -1;
    uint32_t at = 0;
    char skipped[64] = "";
    if (!table) {
        o.why = "no memory for its table";
    }
    for (uint32_t i = own ? 0u : 1u; i < 3u && !o.why && o.bad < 0; i++) {
        at = i;
        (void)mbaRun(&cases[i], sabotage, table, &o, &texels, &inside);
        if (o.why && o.skip) {
            const size_t l = strlen(skipped);
            snprintf(skipped + l, sizeof(skipped) - l, "%s%s", l ? " and " : "", cases[i].name);
            rd__log("mblur axis: self-test case %s skipped: %s", cases[i].name, o.why);
            o.why = NULL;
            o.skip = false;
        }
    }
    free(table);
    if (!o.why && o.bad < 0 && inside == 0) {
        o.why = "no texel inside: the path did not run";
    }
    /* AXIS holds the test's table: a picture's table goes up again */
    tableBackToWaiting();
    /* no brackets in the words: the tests read them up to the next ')' */
    if (!o.why && o.bad < 0) {
        s_ax.test = 1;
        snprintf(s_ax.words, sizeof(s_ax.words),
                 "passed: %llu texels the same, %llu of them by %s, at %ux%u, %s, at the "
                 "play's 3.75x3.214 and at 2x, three forms each%s%s",
                 (unsigned long long)texels, (unsigned long long)inside, RD_MBA_NAME,
                 own ? cases[0].w : 0u, own ? cases[0].h : 0u,
                 own ? "SCENE's own size" : "SCENE not made yet",
                 skipped[0] ? "; its table not proven at " : "", skipped);
    } else if (o.why) {
        snprintf(s_ax.words, sizeof(s_ax.words), "not run: %s, case %s", o.why, cases[at].name);
    } else {
        const MbaCase *c = &cases[at];
        snprintf(s_ax.words, sizeof(s_ax.words),
                 "failed at texel %d of case %s %ux%u, %s: %02X%02X%02X%02X for "
                 "%02X%02X%02X%02X%s",
                 o.bad, c->name, c->w, c->h,
                 o.badArm == 2 ? "the reference not steady" : "the split apart", o.got[0], o.got[1],
                 o.got[2], o.got[3], o.want[0], o.want[1], o.want[2], o.want[3],
                 sabotage ? ", ICO_RD_MBLUR_AXIS=sabotage" : "");
    }
    rd__log("mblur axis: self-test of %s against fx_mblur_ps whole: %s", RD_MBA_NAME, s_ax.words);
    if (s_ax.test == 1 || strncmp(s_ax.words, "failed", 6) == 0) {
        rd__ckr_keep("mblur axis", ckIn, s_ax.test == 1, "-");
    }
    stateNote();
    return s_ax.test == 1;
}

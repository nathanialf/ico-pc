/* rd_plain_eval.c: the plain path's CPU mirror of the prelit vertex
 * evaluation (rd_plain_eval.h says what is mirrored and why).  Every
 * function cites the shader function it follows; the order of each
 * product and sum is the shader's, and the file is built with
 * -ffp-contract=off (ICO_SEMANTIC_OPTIONS, and the pragma for the
 * compilers that read it). */
#include <fenv.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "rd_plain_eval.h"

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

static float bitsF(uint32_t u)
{
    float f;
    memcpy(&f, &u, sizeof(f));
    return f;
}

static uint32_t fBits(float f)
{
    uint32_t u;
    memcpy(&u, &f, sizeof(u));
    return u;
}

/* vu_ftoi: (int)x, then x >= 2^31 to 0x7FFFFFFF, and every x the ordered
   compare x >= -2^31 fails (below it, NaN) to 0x80000000; the C conversion
   only on the values in range (out of range it is undefined in C) */
int32_t rd_plain_ftoi(float x)
{
    if (x >= 2147483648.0f) {
        return INT32_MAX;
    }
    if (!(x >= -2147483648.0f)) {
        return INT32_MIN;
    }
    return (int32_t)x;
}

/* vu_ftoi4: vu_ftoi(x * 16.0) */
int32_t rd_plain_ftoi4(float x)
{
    const float s = x * 16.0f;
    return rd_plain_ftoi(s);
}

/* vu_rcp: precise 1.0 / x; a zero or denormal x (exponent 0) gives Fmax
   with x's sign */
float rd_plain_rcp(float x)
{
    const float q = 1.0f / x;
    const uint32_t u = fBits(x);
    const float fmax = bitsF((u & 0x80000000u) | 0x7F7FFFFFu);
    return (u & 0x7F800000u) == 0u ? fmax : q;
}

void rd_plain_stream_u(const uint32_t (*stream)[4], uint32_t streamQw, uint32_t qw, uint32_t out[4])
{
    if (stream == NULL || qw >= streamQw) {
        out[0] = out[1] = out[2] = out[3] = 0u;
        return;
    }
    memcpy(out, stream[qw], 16);
}

void rd_plain_stream_f(const uint32_t (*stream)[4], uint32_t streamQw, uint32_t qw, float out[4])
{
    uint32_t u[4];
    rd_plain_stream_u(stream, streamQw, qw, u);
    for (int i = 0; i < 4; i++) {
        out[i] = bitsF(u[i]);
    }
}

/* vu_batch_qw, vu_vertex_qw (32-bit wrapping, as the shader's uint) */
uint32_t rd_plain_vertex_qw(const IcoVuCB *cb, uint32_t v)
{
    const uint32_t vpb = cb->draw[3];
    const uint32_t b = vpb != 0u ? v / vpb : 0u;
    const uint32_t batch = cb->draw[0] + b * (cb->batch[0] + vpb * cb->draw[1] + cb->batch[1]);
    const uint32_t k = vpb != 0u ? v % vpb : v;
    return batch + cb->batch[0] + k * cb->draw[1];
}

/* vu_mat with VU_MEM(at .. at + 3): c0 * v.x, + c1 * v.y, + c2 * v.z,
   + c3 * w, each product and sum rounded on its own */
static void matm(const IcoVuCB *cb, uint32_t at, const float v[4], float w, float out[4])
{
    const float *c0 = cb->mem[at], *c1 = cb->mem[at + 1u], *c2 = cb->mem[at + 2u],
                *c3 = cb->mem[at + 3u];
    for (int i = 0; i < 4; i++) {
        float a = c0[i] * v[0];
        const float b = c1[i] * v[1];
        a = a + b;
        const float c = c2[i] * v[2];
        a = a + c;
        const float d = c3[i] * w;
        a = a + d;
        out[i] = a;
    }
}

/* vu_clipw: bit 0 +x (x > |w|), 1 -x, 2 +y, 3 -y, 4 +z, 5 -z */
static uint32_t clipw(const float v[4])
{
    const float w = fabsf(v[3]);
    uint32_t f = 0;
    f |= v[0] > w ? 1u : 0u;
    f |= v[0] < -w ? 2u : 0u;
    f |= v[1] > w ? 4u : 0u;
    f |= v[1] < -w ? 8u : 0u;
    f |= v[2] > w ? 16u : 0u;
    f |= v[2] < -w ? 32u : 0u;
    return f;
}

/* vu_gs_ok */
static uint32_t gsOk(float w, int32_t gx, int32_t gy, int32_t gz)
{
    return w > 0.0f && gz >= 0 && gz != INT32_MAX && gx != INT32_MAX && gx != INT32_MIN &&
                   gy != INT32_MAX && gy != INT32_MIN
               ? 1u
               : 0u;
}

/* vu_divide: q = vu_rcp(h.w), p.xyz = h.xyz * q, the ftoi4s, gsOk */
float rd_plain_divide(RdPlainVtx *o)
{
    const float q = rd_plain_rcp(o->h[3]);
    const float px = o->h[0] * q, py = o->h[1] * q, pz = o->h[2] * q;
    o->p[0] = px;
    o->p[1] = py;
    o->gx = rd_plain_ftoi4(px);
    o->gy = rd_plain_ftoi4(py);
    o->gz = rd_plain_ftoi4(pz);
    o->gsOk = gsOk(o->h[3], o->gx, o->gy, o->gz);
    return q;
}

uint32_t rd_plain_inside(const float p[2], float w, const float lo[4], const float hi[4])
{
    return lo[0] < p[0] && lo[1] < p[1] && lo[3] < w && p[0] < hi[0] && p[1] < hi[1] && w < hi[3]
               ? 1u
               : 0u;
}

/* vu_inside with VU_LO0 and VU_HI4094 (the pre-pass's prelit bounds) */
static uint32_t insideLoHi(const float p[2], float w)
{
    const float lo[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    const float hi[4] = {4094.0f, 4094.0f, 0.0f, 16777214.0f};
    return lo[0] < p[0] && lo[1] < p[1] && lo[3] < w && p[0] < hi[0] && p[1] < hi[1] && w < hi[3]
               ? 1u
               : 0u;
}

void rd_plain_prelit_vertex(const IcoVuCB *cb, const uint32_t (*stream)[4], uint32_t streamQw,
                            uint32_t v, uint32_t mode, RdPlainVtx *o)
{
    /* vu_vtx_init */
    memset(o, 0, sizeof(*o));
    o->h[3] = 1.0f;
    o->inside = 1u;
    o->gsOk = 1u;
    const uint32_t at = rd_plain_vertex_qw(cb, v);
    float pos[4], st[4], col[4];
    rd_plain_stream_f(stream, streamQw, at, pos);
    rd_plain_stream_f(stream, streamQw, at + 1u, st);
    rd_plain_stream_f(stream, streamQw, at + 2u, col);
    /* :152-155 M * pos with vf00.w; the scissor loop uses pos.w (:337) */
    const float w = mode == ICO_VU_CLIP_SCISSOR ? pos[3] : 1.0f;
    matm(cb, 16u, pos, w, o->h);
    if (mode == ICO_VU_CLIP_SCISSOR) {
        float c[4];
        matm(cb, 20u, pos, pos[3], c);
        o->clipf = clipw(c);
    }
    const float q = rd_plain_divide(o);
    if (mode == ICO_VU_CLIP_REGION) {
        o->inside = insideLoHi(o->p, o->h[3]);
    }
    /* :157 add.xyz vf21 = ST + (UV offset xy, 0); :172 mulq.xyz (precise:
       the sums first, then the products; st.z + 0.0 kept: -0 + 0 is +0) */
    const float s0 = st[0] + cb->mem[2][0], s1 = st[1] + cb->mem[2][1], s2 = st[2] + 0.0f;
    o->stq[0] = s0 * q;
    o->stq[1] = s1 * q;
    o->stq[2] = s2 * q;
    /* :173 ftoi0 of the colour as sent (vu_rgba) */
    for (int i = 0; i < 4; i++) {
        o->rgba[i] = (uint32_t)rd_plain_ftoi(col[i]) & 255u;
    }
}

void rd_plain_record_words(const RdPlainVtx *v, uint32_t out[RD_PLAIN_REC_WORDS])
{
    for (int i = 0; i < 4; i++) {
        out[i] = fBits(v->h[i]);
    }
    out[4] = fBits(v->p[0]);
    out[5] = fBits(v->p[1]);
    out[6] = (uint32_t)v->gz;
    out[7] = v->rgba[0] | (v->rgba[1] << 8) | (v->rgba[2] << 16) | (v->rgba[3] << 24);
    out[8] = fBits(v->stq[0]);
    out[9] = fBits(v->stq[1]);
    out[10] = fBits(v->stq[2]);
    out[11] = v->inside | (v->gsOk << 1) | (v->clipf << 2);
}

void rd_plain_prelit_records(const IcoVuCB *cb, const uint32_t (*stream)[4], uint32_t streamQw,
                             uint32_t count, uint32_t (*out)[RD_PLAIN_REC_WORDS])
{
    const int mode = fegetround();
    if (mode != FE_TONEAREST) {
        fesetround(FE_TONEAREST);
    }
    const uint32_t clip = cb->draw[2] & ICO_VU_CLIP_MASK;
    for (uint32_t id = 0; id < count; id++) {
        RdPlainVtx v;
        rd_plain_prelit_vertex(cb, stream, streamQw, cb->rec[2] + id, clip, &v);
        rd_plain_record_words(&v, out[id]);
    }
    if (mode != FE_TONEAREST) {
        fesetround(mode);
    }
}

/* ------------------------------------------------------------ the compare */

int rd_plain_word_field(uint32_t w)
{
    if (w < 4u) {
        return RD_PLAIN_F_H;
    }
    if (w < 6u) {
        return RD_PLAIN_F_P;
    }
    if (w == 6u) {
        return RD_PLAIN_F_Z;
    }
    if (w == 7u) {
        return RD_PLAIN_F_RGBA;
    }
    if (w < 11u) {
        return RD_PLAIN_F_STQ;
    }
    return RD_PLAIN_F_FLAGS;
}

const char *rd_plain_field_name(int field)
{
    static const char *const n[RD_PLAIN_FIELDS] = {"h", "p", "Z", "RGBA", "STQ", "flags"};
    return field >= 0 && field < RD_PLAIN_FIELDS ? n[field] : "?";
}

/* two floats within the bound: the same bits, both NaN, both zero or
   denormal (a GPU may flush), or finite and at most 2^-20 of the larger
   apart */
static bool floatNear(uint32_t a, uint32_t b)
{
    if (a == b) {
        return true;
    }
    const float x = bitsF(a), y = bitsF(b);
    if (x != x && y != y) {
        return true;
    }
    const float tiny = 1.17549435e-38f; /* 2^-126 */
    if (fabsf(x) < tiny && fabsf(y) < tiny) {
        return true;
    }
    if (!isfinite(x) || !isfinite(y)) {
        return false;
    }
    const double dx = x, dy = y;
    const double big = fabs(dx) > fabs(dy) ? fabs(dx) : fabs(dy);
    return fabs(dx - dy) <= big * (1.0 / 1048576.0);
}

static uint32_t absDiff(int64_t a, int64_t b)
{
    const int64_t d = a > b ? a - b : b - a;
    return d > (int64_t)UINT32_MAX ? UINT32_MAX : (uint32_t)d;
}

int rd_plain_compare(const uint32_t cpu[RD_PLAIN_REC_WORDS], const uint32_t gpu[RD_PLAIN_REC_WORDS],
                     const char *what, RdPlainDiff *d)
{
    uint32_t nDiff = 0, firstWord = 0;
    bool past = false;
    uint32_t xy = 0, ch = 0;
    for (uint32_t i = 0; i < RD_PLAIN_REC_WORDS; i++) {
        if (cpu[i] == gpu[i]) {
            continue;
        }
        if (nDiff++ == 0u) {
            firstWord = i;
        }
        const int f = rd_plain_word_field(i);
        if (d != NULL) {
            d->field[f]++;
        }
        switch (f) {
        case RD_PLAIN_F_H:
        case RD_PLAIN_F_STQ:
            past = past || !floatNear(cpu[i], gpu[i]);
            break;
        case RD_PLAIN_F_P: {
            /* the 1/16 px edge rule: GS X or Y (vu_ftoi4 of p) at most one
               apart, and p within the float bound */
            const uint32_t g =
                absDiff(rd_plain_ftoi4(bitsF(cpu[i])), rd_plain_ftoi4(bitsF(gpu[i])));
            xy = g > xy ? g : xy;
            past = past || g > 1u || !floatNear(cpu[i], gpu[i]);
            break;
        }
        case RD_PLAIN_F_Z: {
            const int32_t a = (int32_t)cpu[i], b = (int32_t)gpu[i];
            const int64_t m = (int64_t)(a < 0 ? -(int64_t)a : a) >> 20;
            past = past || absDiff(a, b) > (m > 1 ? (uint32_t)m : 1u);
            break;
        }
        case RD_PLAIN_F_RGBA:
            for (int k = 0; k < 4; k++) {
                const uint32_t g = absDiff((cpu[i] >> (8 * k)) & 255u, (gpu[i] >> (8 * k)) & 255u);
                ch = g > ch ? g : ch;
                past = past || g > 1u;
            }
            break;
        default:
            past = true; /* the flags change what is drawn */
            break;
        }
    }
    const int verdict = nDiff == 0u ? RD_PLAIN_SAME : past ? RD_PLAIN_PAST : RD_PLAIN_WITHIN;
    if (d == NULL) {
        return verdict;
    }
    d->vertices++;
    d->words += RD_PLAIN_REC_WORDS;
    d->differ += nDiff;
    d->within += verdict == RD_PLAIN_WITHIN;
    d->past += verdict == RD_PLAIN_PAST;
    d->xyMax = xy > d->xyMax ? xy : d->xyMax;
    d->rgbaMax = ch > d->rgbaMax ? ch : d->rgbaMax;
    if (nDiff != 0u && d->first[0] == '\0') {
        snprintf(d->first, sizeof(d->first),
                 "%s: %u words differ, the first word %u (%s): CPU "
                 "0x%08X, GPU 0x%08X",
                 what != NULL ? what : "a vertex", nDiff, firstWord,
                 rd_plain_field_name(rd_plain_word_field(firstWord)), cpu[firstWord],
                 gpu[firstWord]);
    }
    return verdict;
}

bool rd_plain_gate_pass(const RdPlainDiff *d)
{
#if RD_PLAIN_EXACT
    return d->differ == 0u;
#else
    return d->past == 0u;
#endif
}

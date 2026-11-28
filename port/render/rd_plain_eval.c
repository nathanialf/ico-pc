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
#include "rd_plain_lane.h"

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

/* ---------------------------------------------- the structure of arrays
 * rd_plain_prelit_vertex over four vertices a step, lane l vertex v + i + l
 * (rd_plain_lane.h): each vertex's three qwords loaded as rows and turned
 * to columns (x, y, z, w; S, T, Q; R, G, B, A), every lane's operations the
 * scalar code's in its order (each product and sum rounded on its own under
 * -ffp-contract=off, IEEE division), the conversions and tests as lane
 * masks, each field stored to its own array: the same words bit for bit
 * (rd_plain_eval t13) */

const char *rd_plain_lane_name(void)
{
    return RD_PLAIN_LANE_NAME;
}

/* VU_MEM(at .. at + 3) a lane each: m[4 i + r] = mem[at + r][i] */
static void matCols(const IcoVuCB *cb, uint32_t at, RdLf m[16])
{
    for (uint32_t i = 0; i < 4u; i++) {
        for (uint32_t r = 0; r < 4u; r++) {
            m[4u * i + r] = rdl_dup(cb->mem[at + r][i]);
        }
    }
}

/* vu_mat's lane i: c0 * x, + c1 * y, + c2 * z, + c3 * w */
static RdLf matRow(const RdLf *m, RdLf x, RdLf y, RdLf z, RdLf w)
{
    RdLf a = rdl_mul(m[0], x);
    const RdLf b = rdl_mul(m[1], y);
    a = rdl_add(a, b);
    const RdLf c = rdl_mul(m[2], z);
    a = rdl_add(a, c);
    const RdLf d = rdl_mul(m[3], w);
    return rdl_add(a, d);
}

/* the three qwords of the vertices at at[0 .. 3] where one of them does not
   lie wholly in the stream: rd_plain_stream_f's zeros past it */
__attribute__((noinline, cold)) static void rowsPast(const uint32_t (*stream)[4], uint32_t streamQw,
                                                     const uint32_t at[4], float buf[4][12])
{
    for (uint32_t l = 0; l < 4u; l++) {
        rd_plain_stream_f(stream, streamQw, at[l], buf[l]);
        rd_plain_stream_f(stream, streamQw, at[l] + 1u, buf[l] + 4);
        rd_plain_stream_f(stream, streamQw, at[l] + 2u, buf[l] + 8);
    }
}

void rd_plain_prelit_soa(const IcoVuCB *cb, const uint32_t (*stream)[4], uint32_t streamQw,
                         uint32_t v, uint32_t count, uint32_t mode, const RdPlainSoa *o)
{
    const bool scissor = mode == ICO_VU_CLIP_SCISSOR, region = mode == ICO_VU_CLIP_REGION;
    RdLf m16[16], m20[16];
    matCols(cb, 16u, m16);
    if (scissor) {
        matCols(cb, 20u, m20);
    }
    const RdLf one = rdl_dup(1.0f), zf = rdl_dup(0.0f), s16 = rdl_dup(16.0f);
    const RdLf uv0 = rdl_dup(cb->mem[2][0]), uv1 = rdl_dup(cb->mem[2][1]);
    const RdLi ones = rdl_dupi(-1), zi = rdl_dupi(0), b255 = rdl_dupi(255);
    const RdLi imax = rdl_dupi(INT32_MAX), imin = rdl_dupi(INT32_MIN);
    /* vu_plane_distance: the axis (x, y, else z), its sign, the offset */
    const uint32_t axis = (cb->batch[2] & 3u) - 1u;
    const RdLi negD = rdl_dupi((cb->batch[2] & 4u) != 0u ? INT32_MIN : 0);
    const RdLf offD = rdl_dup(bitsF(cb->batch[3]));
    /* vu_vertex_qw carried from vertex to vertex: the batch's first qword
       and the vertex in it (one division for the range) */
    const uint32_t vpb = cb->draw[3];
    const uint32_t bstride = cb->batch[0] + vpb * cb->draw[1] + cb->batch[1];
    uint32_t k = vpb != 0u ? v % vpb : v;
    uint32_t base = cb->draw[0] + (vpb != 0u ? v / vpb : 0u) * bstride;
    const uint32_t step = cb->draw[1], head = cb->batch[0];
    for (uint32_t i = 0; i < count; i += 4u) {
        /* the four vertices' first qwords: a step apart within a batch */
        uint32_t at[4];
        if (vpb == 0u || k + 4u < vpb) {
            const uint32_t a0 = base + head + k * step;
            at[0] = a0;
            at[1] = a0 + step;
            at[2] = a0 + 2u * step;
            at[3] = a0 + 3u * step;
            k += 4u;
        } else {
            for (uint32_t l = 0; l < 4u; l++) {
                at[l] = base + head + k * step;
                if (++k == vpb) {
                    k = 0;
                    base += bstride;
                }
            }
        }
        /* their qwords as rows, in place when every one lies in the stream */
        float buf[4][12];
        const float *v0 = (const float *)(const void *)stream, *v1 = v0, *v2 = v0, *v3 = v0;
        if (stream != NULL && at[0] < streamQw && streamQw - at[0] >= 3u && at[1] < streamQw &&
            streamQw - at[1] >= 3u && at[2] < streamQw && streamQw - at[2] >= 3u &&
            at[3] < streamQw && streamQw - at[3] >= 3u) {
            v0 += (size_t)at[0] * 4u;
            v1 += (size_t)at[1] * 4u;
            v2 += (size_t)at[2] * 4u;
            v3 += (size_t)at[3] * 4u;
        } else {
            rowsPast(stream, streamQw, at, buf);
            v0 = buf[0];
            v1 = buf[1];
            v2 = buf[2];
            v3 = buf[3];
        }
        RdLf r[12] = {rdl_ld(v0),     rdl_ld(v1),     rdl_ld(v2),     rdl_ld(v3),
                      rdl_ld(v0 + 4), rdl_ld(v1 + 4), rdl_ld(v2 + 4), rdl_ld(v3 + 4),
                      rdl_ld(v0 + 8), rdl_ld(v1 + 8), rdl_ld(v2 + 8), rdl_ld(v3 + 8)};
        rdl_transpose(&r[0], &r[1], &r[2], &r[3]);   /* x, y, z, w */
        rdl_transpose(&r[4], &r[5], &r[6], &r[7]);   /* S, T, Q */
        rdl_transpose(&r[8], &r[9], &r[10], &r[11]); /* R, G, B, A */
        const RdLf x = r[0], y = r[1], z = r[2], pw = r[3];
        /* :152-155 M * pos with vf00.w; the scissor loop uses pos.w */
        const RdLf w = scissor ? pw : one;
        const RdLf hx = matRow(m16, x, y, z, w), hy = matRow(m16 + 4, x, y, z, w);
        const RdLf hz = matRow(m16 + 8, x, y, z, w), hw = matRow(m16 + 12, x, y, z, w);
        /* vu_rcp: 1 / w, a zero or denormal w to Fmax with its sign */
        const RdLf qd = rdl_div(one, hw);
        const RdLi wb = rdl_asi(hw);
        const RdLi zeroExp = rdl_eqi(rdl_and(wb, rdl_dupi(0x7F800000)), zi);
        const RdLi fmax = rdl_or(rdl_and(wb, imin), rdl_dupi(0x7F7FFFFF));
        const RdLf q = rdl_asf(rdl_sel(zeroExp, fmax, rdl_asi(qd)));
        const RdLf px = rdl_mul(hx, q), py = rdl_mul(hy, q), pz = rdl_mul(hz, q);
        const RdLi gx = rdl_ftoi(rdl_mul(px, s16)), gy = rdl_ftoi(rdl_mul(py, s16));
        const RdLi gz = rdl_ftoi(rdl_mul(pz, s16));
        /* vu_gs_ok */
        const RdLi bad = rdl_or(rdl_or(rdl_eqi(gx, imax), rdl_eqi(gx, imin)),
                                rdl_or(rdl_eqi(gy, imax), rdl_eqi(gy, imin)));
        const RdLi wpos = rdl_gt(hw, zf);
        const RdLi zsat = rdl_eqi(gz, imax);
        const RdLi gok = rdl_andn(rdl_andn(rdl_and(wpos, rdl_gti(gz, ones)), zsat), bad);
        /* vu_inside with VU_LO0 and VU_HI4094 (region mode; 1 otherwise) */
        RdLi ins = ones;
        if (region) {
            ins = rdl_and(rdl_and(rdl_lt(zf, px), rdl_lt(zf, py)), rdl_lt(zf, hw));
            ins = rdl_and(ins, rdl_and(rdl_lt(px, rdl_dup(4094.0f)), rdl_lt(py, rdl_dup(4094.0f))));
            ins = rdl_and(ins, rdl_lt(hw, rdl_dup(16777214.0f)));
        }
        /* vu_clipw of mem[20..23] times pos (code 36) */
        RdLi clip = zi;
        if (scissor) {
            const RdLf c0 = matRow(m20, x, y, z, pw), c1 = matRow(m20 + 4, x, y, z, pw);
            const RdLf c2 = matRow(m20 + 8, x, y, z, pw), c3 = matRow(m20 + 12, x, y, z, pw);
            const RdLf aw = rdl_asf(rdl_and(rdl_asi(c3), imax));
            const RdLf naw = rdl_asf(rdl_xor(rdl_asi(aw), imin));
            clip = rdl_or(rdl_bits(rdl_gt(c0, aw), 1), rdl_bits(rdl_lt(c0, naw), 2));
            clip = rdl_or(clip, rdl_or(rdl_bits(rdl_gt(c1, aw), 4), rdl_bits(rdl_lt(c1, naw), 8)));
            clip =
                rdl_or(clip, rdl_or(rdl_bits(rdl_gt(c2, aw), 16), rdl_bits(rdl_lt(c2, naw), 32)));
        }
        /* :157 ST + (UV offset xy, 0), then :172 mulq.xyz */
        const RdLf s0 = rdl_add(r[4], uv0), s1 = rdl_add(r[5], uv1), s2 = rdl_add(r[6], zf);
        /* :173 ftoi0 of the colour as sent, a byte a channel */
        RdLi rgba = rdl_and(rdl_ftoi(r[8]), b255);
        rgba = rdl_or(rgba, RDL_SLL(rdl_and(rdl_ftoi(r[9]), b255), 8));
        rgba = rdl_or(rgba, RDL_SLL(rdl_and(rdl_ftoi(r[10]), b255), 16));
        rgba = rdl_or(rgba, RDL_SLL(rdl_ftoi(r[11]), 24));
        /* the bits: inside, gsOk, clipf, the wrap, the snap */
        const RdLi wrap = rdl_or(rdl_nz(RDL_SRL(gx, 16)), rdl_nz(RDL_SRL(gy, 16)));
        const RdLi snap = rdl_andn(rdl_and(rdl_and(wpos, zsat), rdl_eqi(clip, zi)), bad);
        RdLi vf = rdl_or(rdl_bits(ins, (int32_t)RD_PLAIN_VF_INSIDE),
                         rdl_bits(gok, (int32_t)RD_PLAIN_VF_GSOK));
        vf = rdl_or(vf, RDL_SLL(clip, RD_PLAIN_VF_CLIP_SHIFT));
        vf = rdl_or(vf, rdl_or(rdl_bits(wrap, (int32_t)RD_PLAIN_VF_WRAP),
                               rdl_bits(snap, (int32_t)RD_PLAIN_VF_SNAP)));
        rdl_st(o->hx + i, hx);
        rdl_st(o->hy + i, hy);
        rdl_st(o->hz + i, hz);
        rdl_st(o->hw + i, hw);
        rdl_st(o->px + i, px);
        rdl_st(o->py + i, py);
        rdl_sti(o->gx + i, gx);
        rdl_sti(o->gy + i, gy);
        rdl_sti(o->gz + i, gz);
        rdl_st(o->s + i, rdl_mul(s0, q));
        rdl_st(o->t + i, rdl_mul(s1, q));
        rdl_st(o->q + i, rdl_mul(s2, q));
        rdl_sti(o->rgba + i, rgba);
        rdl_sti(o->vf + i, vf);
        if (o->dist != NULL) {
            /* vu_plane_distance: (axis value, negated) + offset */
            const RdLf d = axis == 0u ? x : (axis == 1u ? y : z);
            rdl_st(o->dist + i, rdl_add(rdl_asf(rdl_xor(rdl_asi(d), negD)), offD));
        }
    }
}

void rd_plain_soa_get(const RdPlainSoa *s, uint32_t i, RdPlainVtx *o)
{
    o->h[0] = s->hx[i];
    o->h[1] = s->hy[i];
    o->h[2] = s->hz[i];
    o->h[3] = s->hw[i];
    o->p[0] = s->px[i];
    o->p[1] = s->py[i];
    o->gx = s->gx[i];
    o->gy = s->gy[i];
    o->gz = s->gz[i];
    for (int c = 0; c < 4; c++) {
        o->rgba[c] = (s->rgba[i] >> (8 * c)) & 255u;
    }
    o->stq[0] = s->s[i];
    o->stq[1] = s->t[i];
    o->stq[2] = s->q[i];
    const uint32_t vf = s->vf[i];
    o->inside = vf & RD_PLAIN_VF_INSIDE;
    o->gsOk = (vf & RD_PLAIN_VF_GSOK) != 0u ? 1u : 0u;
    o->clipf = (vf >> RD_PLAIN_VF_CLIP_SHIFT) & 63u;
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

/* rd_plain_rule.c: the plain path's CPU mirror of the region rule's cut
 * path, the tick cameras and the triangle's verdict (rd_plain_rule.h says
 * what is mirrored).  Each function cites the shader function it follows;
 * built with -ffp-contract=off as rd_plain_eval.c. */
#include <math.h>
#include <string.h>

#include "rd_plain_rule.h"
#include "rd_plain_tri.h" /* RD_PLAIN_TF_* */

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

float rd_plain_gs_depth(uint32_t z, float scale)
{
    if (scale < 1.5e-10f) {
        if (z >= 0xFFFF0000u) {
            const float d = (float)(z - 0xFFFF0000u) * (1.0f / 16777216.0f);
            return (1.0f - 1.0f / 256.0f) + d;
        }
        return (float)z * scale;
    }
    uint32_t zmax = 0xFFFFFFFFu;
    if (!(scale < 1.0e-9f)) {
        const float r = 1.0f / scale;
        zmax = (r >= 0.0f && r < 4294967296.0f ? (uint32_t)r : 0xFFFFFFFFu) - 1u;
    }
    return (float)(z < zmax ? z : zmax) * scale;
}

void rd_plain_ndc(const IcoFrameCB *fr, const float px[2], float out[2])
{
    if (fr->vp[0] != 0.0f) {
        float q[2];
        for (int i = 0; i < 2; i++) {
            const float half = fr->target[i] * 0.5f;
            const float c = fr->origin[i] + half;
            const float d = px[i] - c;
            const float s = d * fr->vp[2 + i];
            const float t = s + fr->frame[3];
            q[i] = t + fr->vpo[i];
        }
        out[0] = q[0] * fr->vp[0];
        out[1] = -(q[1] * fr->vp[1]);
        return;
    }
    const float p0 = px[0] - fr->origin[0], p1 = px[1] - fr->origin[1];
    const float x = p0 + fr->origin[2], y = p1 + fr->origin[3];
    const float sx = x * fr->target[2], sy = y * fr->target[3];
    out[0] = sx * 2.0f - 1.0f;
    out[1] = 1.0f - sy * 2.0f;
}

void rd_plain_vtx_position(const IcoFrameCB *fr, const RdPlainVtx *v, float out[4])
{
    float px[2];
    px[0] = fr->z[3] != 0.0f ? v->p[0] : (float)v->gx * (1.0f / 16.0f);
    px[1] = fr->z[3] != 0.0f ? v->p[1] : (float)v->gy * (1.0f / 16.0f);
    rd_plain_ndc(fr, px, out);
    out[2] = rd_plain_gs_depth((uint32_t)v->gz, fr->z[0]);
    out[3] = 1.0f;
}

void rd_plain_homogeneous_position(const IcoFrameCB *fr, const float h[4], float out[4])
{
    const float z16 = 16.0f * h[2];
    out[2] = z16 * fr->z[0];
    out[3] = h[3];
    if (fr->vp[0] != 0.0f) {
        float r[2];
        for (int i = 0; i < 2; i++) {
            const float half = fr->target[i] * 0.5f;
            const float c = fr->origin[i] + half;
            const float cw = c * h[3];
            const float d = h[i] - cw;
            const float s = d * fr->vp[2 + i];
            const float o = fr->frame[3] + fr->vpo[i];
            const float ow = o * h[3];
            const float t = s + ow;
            r[i] = t * fr->vp[i];
        }
        out[0] = r[0];
        out[1] = -r[1];
        return;
    }
    const float ox = fr->origin[0] - fr->origin[2], oy = fr->origin[1] - fr->origin[3];
    const float owx = ox * h[3], owy = oy * h[3];
    const float dx = h[0] - owx, dy = h[1] - owy;
    const float sx = dx * fr->target[2], sy = dy * fr->target[3];
    const float tx = sx * 2.0f, ty = sy * 2.0f;
    out[0] = tx - h[3];
    out[1] = h[3] - ty;
}

void rd_plain_cut_position(const IcoFrameCB *fr, const RdPlainVtx *v, float out[4])
{
    if (v->gsOk != 0u) {
        rd_plain_vtx_position(fr, v, out);
        return;
    }
    rd_plain_homogeneous_position(fr, v->h, out);
}

/* vu_picture_half */
static void pictureHalf(const IcoFrameCB *fr, float h[2])
{
    h[0] = fr->frame[1] > 0.0f ? fr->frame[1] : 256.0f;
    h[1] = fr->frame[2] > 0.0f ? fr->frame[2] : 1e6f;
}

void rd_plain_picture_ndc(const IcoFrameCB *fr, float out[4])
{
    float h[2], lo[2], hi[2], a[2], b[2];
    pictureHalf(fr, h);
    lo[0] = 2048.0f - h[0];
    lo[1] = 2048.0f - h[1];
    hi[0] = 2048.0f + h[0];
    hi[1] = 2048.0f + h[1];
    rd_plain_ndc(fr, lo, a);
    rd_plain_ndc(fr, hi, b);
    out[0] = a[0];
    out[1] = b[0];
    out[2] = a[1];
    out[3] = b[1];
}

void rd_plain_frame_ndc(const IcoFrameCB *fr, float out[4])
{
    float c[2], h[2];
    for (int i = 0; i < 2; i++) {
        const float half = fr->target[i] * 0.5f;
        c[i] = fr->origin[i] + half;
        h[i] = fr->target[i] * 0.5f;
    }
    if (fr->vp[0] != 0.0f && fr->vp[2] > 0.0f) {
        const float q = fr->vpo[2] / fr->vp[2];
        h[0] = h[0] - q;
    }
    float lo[2], hi[2], a[2], b[2];
    lo[0] = c[0] - h[0];
    lo[1] = c[1] - h[1];
    hi[0] = c[0] + h[0];
    hi[1] = c[1] + h[1];
    rd_plain_ndc(fr, lo, a);
    rd_plain_ndc(fr, hi, b);
    out[0] = a[0];
    out[1] = b[0];
    out[2] = a[1];
    out[3] = b[1];
}

uint32_t rd_plain_frame_wider(const IcoFrameCB *fr)
{
    const float half = fr->target[0] * 0.5f;
    const float c = fr->origin[0] + half;
    float hf = fr->target[0] * 0.5f;
    if (fr->vp[0] != 0.0f && fr->vp[2] > 0.0f) {
        const float q = fr->vpo[2] / fr->vp[2];
        hf = hf - q;
    }
    float h[2];
    pictureHalf(fr, h);
    const float fl = c - hf, frr = c + hf;
    return fl < 2048.0f - h[0] || frr > 2048.0f + h[0] ? 1u : 0u;
}

/* ------------------------------------------------------------ the cut */

/* a corner of the cut's polygons: x, y, z, w (z unused after the z
   planes) */
typedef struct Corner {
    float v[4];
} Corner;

/* lerp(a, b, t) per lane as a + t (b - a) */
static Corner lerpC(const Corner *a, const Corner *b, float t)
{
    Corner r;
    for (int i = 0; i < 4; i++) {
        const float d = b->v[i] - a->v[i];
        const float s = t * d;
        r.v[i] = a->v[i] + s;
    }
    return r;
}

/* One plane of the cut (VU_CUT_STEP over the polygon in[0 .. n), each
   corner's successor the next, the last's the first): a corner kept when
   its distance >= 0, the crossing point lerp(a, b, da / (da - db)) when the
   signs differ, each only while fewer than cap corners are out.  d: the
   distances; out: at most cap corners; returns how many */
static uint32_t cutPlane(const Corner *in, const float *d, uint32_t n, uint32_t cap, Corner *out)
{
    uint32_t m = 0;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t j = i + 1u < n ? i + 1u : 0u;
        const float da = d[i], db = d[j];
        const uint32_t ia = da >= 0.0f ? 1u : 0u, ib = db >= 0.0f ? 1u : 0u;
        if (ia != 0u && m < cap) {
            out[m++] = in[i];
        }
        if (ia != ib && m < cap) {
            const float den = da - db;
            const float t = da / den;
            out[m++] = lerpC(&in[i], &in[j], t);
        }
    }
    return m;
}

void rd_plain_cut_z(const float a[4], const float b[4], const float c[4], RdPlainCutZ *z)
{
    Corner t[3], p[4], q[5];
    memcpy(t[0].v, a, 16);
    memcpy(t[1].v, b, 16);
    memcpy(t[2].v, c, 16);
    /* z >= 0: the triangle, at most 4 out */
    const float d0[3] = {a[2], b[2], c[2]};
    const uint32_t n = cutPlane(t, d0, 3u, 4u, p);
    /* z <= w: at most 5 out */
    float d1[4];
    for (uint32_t i = 0; i < n; i++) {
        d1[i] = p[i].v[3] - p[i].v[2];
    }
    const uint32_t m = cutPlane(p, d1, n, 5u, q);
    memset(z, 0, sizeof(*z));
    for (uint32_t i = 0; i < m; i++) {
        z->x[i] = q[i].v[0];
        z->y[i] = q[i].v[1];
        z->w[i] = q[i].v[3];
    }
    z->n = m;
}

bool rd_plain_cut_rows(const RdPlainCutZ *z, const float e[4])
{
    const float top = e[2], bottom = e[3];
    Corner p[5], q[6], r[7];
    for (uint32_t i = 0; i < z->n && i < 5u; i++) {
        p[i].v[0] = z->x[i];
        p[i].v[1] = z->y[i];
        p[i].v[2] = 0.0f;
        p[i].v[3] = z->w[i];
    }
    const uint32_t n0 = z->n < 5u ? z->n : 5u;
    /* y <= top w: at most 6 out */
    float d[6];
    for (uint32_t i = 0; i < n0; i++) {
        const float t = top * p[i].v[3];
        d[i] = t - p[i].v[1];
    }
    const uint32_t n1 = cutPlane(p, d, n0, 6u, q);
    /* y >= bottom w: at most VU_CUT_CORNERS (7) out, into the extent */
    for (uint32_t i = 0; i < n1; i++) {
        const float t = bottom * q[i].v[3];
        d[i] = q[i].v[1] - t;
    }
    const uint32_t m = cutPlane(q, d, n1, 7u, r);
    float lo = 1e30f, hi = -1e30f;
    for (uint32_t i = 0; i < m; i++) {
        const float xd = r[i].v[0] / r[i].v[3];
        const float xs = r[i].v[0] >= 0.0f ? 1e30f : -1e30f;
        const float xe = r[i].v[3] > 0.0f ? xd : xs;
        lo = fminf(lo, xe);
        hi = fmaxf(hi, xe);
    }
    return m >= 3u && lo < e[1] && hi > e[0];
}

/* ------------------------------------------------------------ the rule */

uint32_t rd_plain_region_rule_cut(const IcoVuCB *cb, const RdPlainVtx *a, const RdPlainVtx *b,
                                  const RdPlainVtx *c, const RdPlainCutZ *z, const float pic[4])
{
    if (!rd_plain_cut_rows(z, pic)) {
        return RD_PLAIN_RULE_IS_CLIP;
    }
    /* the card test (the extended modules: the record stages) */
    if ((cb->draw[2] & (ICO_VU_EXTENDED | ICO_VU_CAMERA)) == ICO_VU_EXTENDED &&
        cb->strip[1] != 0u && fminf(a->h[3], fminf(b->h[3], c->h[3])) > 0.0f) {
        return RD_PLAIN_RULE_IS_STRIP;
    }
    return RD_PLAIN_RULE_IS_DROP;
}

uint32_t rd_plain_front_facing(const IcoVuCB *cb, const RdPlainVtx *a, const RdPlainVtx *b,
                               const RdPlainVtx *c, uint32_t marks)
{
    const float aw = a->h[3], bw = b->h[3], cw = c->h[3];
    const float aw2 = 2048.0f * aw, bw2 = 2048.0f * bw, cw2 = 2048.0f * cw;
    const float ax = a->h[0] - aw2, ay = a->h[1] - aw2;
    const float bx = b->h[0] - bw2, by = b->h[1] - bw2;
    const float cx = c->h[0] - cw2, cy = c->h[1] - cw2;
    const float m0a = by * cw, m0b = bw * cy;
    const float m0 = m0a - m0b;
    const float m1a = bx * cw, m1b = bw * cx;
    const float m1 = m1a - m1b;
    const float m2a = bx * cy, m2b = by * cx;
    const float m2 = m2a - m2b;
    const float ta = ax * m0, tb = ay * m1, tc = aw * m2;
    const float s = ta - tb;
    const float det = s + tc;
    const uint32_t neg = det < 0.0f ? 1u : 0u;
    const uint32_t nz = det < 0.0f || det > 0.0f ? 1u : 0u;
    const uint32_t mirror = (cb->draw[2] & ICO_VU_MIRROR) != 0u ? 1u : 0u;
    const uint32_t flip = (marks & ICO_VU_MARK_FLIP) != 0u ? 1u : 0u;
    return (neg + mirror + flip) & nz;
}

uint32_t rd_plain_drop_fate(const IcoVuCB *cb, const IcoFrameCB *fr, uint32_t front)
{
    const uint32_t z = cb->draw[2];
    if ((z & ICO_VU_CAMERA) != 0u) {
        const uint32_t two = (z & ICO_VU_TWO_SIDED) != 0u ? 1u : 0u;
        return (front | two) != 0u ? 2u : 0u;
    }
    if ((z & ICO_VU_NO_BESIDE) != 0u) {
        return 0u;
    }
    return rd_plain_frame_wider(fr) & front;
}

/* ------------------------------------------------------- the tick cameras */

void rd_plain_tick_vertex(const IcoVuCB *cb, const RdPlainVtx *v, uint32_t k, RdPlainVtx *o)
{
    memset(o, 0, sizeof(*o));
    o->inside = 1u;
    o->gsOk = 1u;
    const uint32_t b = 4u * k;
    for (int i = 0; i < 4; i++) {
        const float p0 = cb->ticks[b][i] * v->h[0];
        const float p1 = cb->ticks[b + 1u][i] * v->h[1];
        const float p2 = cb->ticks[b + 2u][i] * v->h[2];
        const float p3 = cb->ticks[b + 3u][i] * v->h[3];
        const float s01 = p0 + p1;
        const float s012 = s01 + p2;
        o->h[i] = s012 + p3;
    }
    (void)rd_plain_divide(o);
    o->inside = rd_plain_inside(o->p, o->h[3], cb->lo, cb->hi);
}

uint32_t rd_plain_tick_shown(const IcoVuCB *cb, const IcoFrameCB *fr, const RdPlainVtx *a,
                             const RdPlainVtx *b, const RdPlainVtx *c, uint32_t k,
                             const float pic[4], const float frame[4])
{
    RdPlainVtx ak, bk, ck;
    rd_plain_tick_vertex(cb, a, k, &ak);
    rd_plain_tick_vertex(cb, b, k, &bk);
    rd_plain_tick_vertex(cb, c, k, &ck);
    float pa[4], pb[4], pc[4];
    rd_plain_cut_position(fr, &ak, pa);
    rd_plain_cut_position(fr, &bk, pb);
    rd_plain_cut_position(fr, &ck, pc);
    RdPlainCutZ z;
    rd_plain_cut_z(pa, pb, pc, &z);
    uint32_t rk = RD_PLAIN_RULE_IS_EXACT;
    if ((ak.inside & bk.inside & ck.inside) == 0u) {
        rk = rd_plain_region_rule_cut(cb, &ak, &bk, &ck, &z, pic);
    }
    if (rk == RD_PLAIN_RULE_IS_DROP || !rd_plain_cut_rows(&z, frame)) {
        return 0u;
    }
    return rk == RD_PLAIN_RULE_IS_STRIP ? 1u : 2u;
}

uint32_t rd_plain_tick_lane(const IcoVuCB *cb, const IcoFrameCB *fr, const RdPlainVtx *a,
                            const RdPlainVtx *b, const RdPlainVtx *c, uint32_t k)
{
    const uint32_t z = cb->draw[2];
    const bool strip = (z & (ICO_VU_EXTENDED | ICO_VU_CAMERA)) == ICO_VU_EXTENDED &&
                       cb->strip[1] != 0u && a->h[3] > 0.0f && b->h[3] > 0.0f && c->h[3] > 0.0f;
    if ((cb->rec[3] & ICO_VU_CLIP_MASK) == ICO_VU_CLIP_REGION &&
        (a->inside & b->inside & c->inside) == 0u && (z & ICO_VU_BEHIND_EYE) == 0u &&
        (z & ICO_VU_TICKS) != 0u && !strip) {
        float pic[4], frame[4];
        rd_plain_picture_ndc(fr, pic);
        rd_plain_frame_ndc(fr, frame);
        return rd_plain_tick_shown(cb, fr, a, b, c, k, pic, frame);
    }
    return 0u;
}

/* ------------------------------------------------------------ the verdict */

uint32_t rd_plain_verdict(const IcoVuCB *cb, uint32_t f, const uint32_t s[2], uint32_t drawZ,
                          uint32_t *exact, uint32_t *beside, uint32_t *culled)
{
    const uint32_t rule = cb->rec[3];
    const uint32_t mode = rule & ICO_VU_CLIP_MASK;
    uint32_t at = 0u;
    *exact = 0u;
    *beside = 0u;
    *culled = 1u;
    if ((f & RD_PLAIN_TF_HIDDEN) != 0u) {
        return at;
    }
    if (mode == ICO_VU_CLIP_NONE) {
        at = 1u;
        *exact = (f & RD_PLAIN_TF_EXACT) != 0u ? 1u : 0u;
    } else if (mode == ICO_VU_CLIP_REGION) {
        uint32_t r = f & RD_PLAIN_TF_RULE_MASK;
        if (r == RD_PLAIN_RULE_IS_DROP && (drawZ & ICO_VU_TICKS) != 0u) {
            r = s[0] == 2u || s[1] == 2u ? RD_PLAIN_RULE_IS_CLIP
                : (s[0] | s[1]) != 0u    ? RD_PLAIN_RULE_IS_STRIP
                                         : RD_PLAIN_RULE_IS_DROP;
        }
        if (r == RD_PLAIN_RULE_IS_STRIP) {
            r = (f & RD_PLAIN_TF_CARD) != 0u ? RD_PLAIN_RULE_IS_DROP : RD_PLAIN_RULE_IS_CLIP;
        }
        if (r == RD_PLAIN_RULE_IS_DROP && (f & RD_PLAIN_TF_CAMERA) != 0u) {
            r = RD_PLAIN_RULE_IS_CLIP;
        }
        if (r == RD_PLAIN_RULE_IS_DROP && (f & RD_PLAIN_TF_BESIDE) != 0u &&
            (drawZ & ICO_VU_NO_BESIDE) == 0u) {
            r = RD_PLAIN_RULE_IS_BESIDE;
            *beside = 1u;
        }
        if (r == RD_PLAIN_RULE_IS_EXACT) {
            at = 1u;
            *exact = 1u;
        } else if (r == RD_PLAIN_RULE_IS_CLIP || r == RD_PLAIN_RULE_IS_BESIDE) {
            at = 2u;
            *exact = (f & RD_PLAIN_TF_GSPOS) != 0u ? 1u : 0u;
        }
    } else {
        const uint32_t cut = (f & RD_PLAIN_TF_CUT) != 0u ? 1u : 0u;
        if ((cut != 0u && (drawZ & ICO_VU_KICK_ONLY) != 0u) ||
            (cut == 0u && (drawZ & ICO_VU_CUT_ONLY) != 0u)) {
            /* drawn by the other pass */
        } else {
            at = (f >> RD_PLAIN_TF_AT_SHIFT) & 3u;
            *exact = (f & RD_PLAIN_TF_EXACT) != 0u ? 1u : 0u;
        }
    }
    *culled = at == 0u ? 1u : 0u;
    if ((rule & ICO_VU_TRI_CHAIN) != 0u && cb->batch[2] != 0u && (f & RD_PLAIN_TF_PAST) != 0u) {
        *culled = 1u;
    }
    return at;
}

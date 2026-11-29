/* rd_plain_corner.c: the plain path's CPU mirror of the main vertex
 * shader's corner (rd_plain_corner.h says what is mirrored).  Each function
 * cites the shader function it follows; built with -ffp-contract=off as
 * rd_plain_eval.c. */
#include <math.h>
#include <string.h>

#include "rd_plain_corner.h"
#include "rd_plain_rule.h"
#include "rd_plain_tri.h"

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

static float bitsF(uint32_t u)
{
    float f;
    memcpy(&f, &u, sizeof(f));
    return f;
}

/* VU_CULLED */
static const float kCulled[4] = {2.0f, 2.0f, 2.0f, 1.0f};

void rd_plain_out_init(RdPlainOut *o)
{
    memset(o, 0, sizeof(*o));
    memcpy(o->pos, kCulled, sizeof(o->pos));
    o->stq[2] = 1.0f;
    o->plane[0] = 1.0f;
}

void rd_plain_gs_position(const IcoFrameCB *fr, int32_t gx, int32_t gy, int32_t gz, bool wrap,
                          float out[4])
{
    int32_t x = gx, y = gy;
    if (wrap) {
        x = gx & 65535;
        y = gy & 65535;
    }
    float px[2];
    px[0] = (float)x * (1.0f / 16.0f);
    px[1] = (float)y * (1.0f / 16.0f);
    rd_plain_ndc(fr, px, out);
    out[2] = rd_plain_gs_depth((uint32_t)gz, fr->z[0]);
    out[3] = 1.0f;
}

void rd_plain_corner_cut_position(const IcoFrameCB *fr, const RdPlainVtx *v, const float vtx[4],
                                  uint32_t drawZ, float out[4])
{
    const uint32_t xyOk =
        v->gx != INT32_MAX && v->gx != INT32_MIN && v->gy != INT32_MAX && v->gy != INT32_MIN ? 1u
                                                                                             : 0u;
    const uint32_t snap =
        (drawZ & ICO_VU_EXTENDED) != 0u && v->h[3] > 0.0f && v->gz == INT32_MAX && v->clipf == 0u
            ? xyOk
            : 0u;
    if ((v->gsOk | snap) != 0u) {
        memcpy(out, vtx, 16);
        return;
    }
    rd_plain_homogeneous_position(fr, v->h, out);
}

void rd_plain_corner_position(const IcoFrameCB *fr, const RdPlainVtx *me, uint32_t mode,
                              uint32_t at, uint32_t drawZ, float out[4])
{
    float pme[4], cme[4], wme[4];
    rd_plain_vtx_position(fr, me, pme);
    rd_plain_corner_cut_position(fr, me, pme, drawZ, cme);
    memcpy(wme, pme, sizeof(wme));
    if (mode == ICO_VU_CLIP_NONE) {
        rd_plain_gs_position(fr, me->gx, me->gy, me->gz, true, wme);
    }
    for (int i = 0; i < 4; i++) {
        out[i] = at == 1u ? pme[i] : at == 2u ? cme[i] : at == 3u ? wme[i] : kCulled[i];
    }
}

float rd_plain_later_bias(const RdPlainVtx *a, const RdPlainVtx *b, const RdPlainVtx *c)
{
    const float pa[3] = {(float)a->gx * (1.0f / 16.0f), (float)a->gy * (1.0f / 16.0f),
                         (float)(uint32_t)a->gz};
    const float pb[3] = {(float)b->gx * (1.0f / 16.0f), (float)b->gy * (1.0f / 16.0f),
                         (float)(uint32_t)b->gz};
    const float pc[3] = {(float)c->gx * (1.0f / 16.0f), (float)c->gy * (1.0f / 16.0f),
                         (float)(uint32_t)c->gz};
    float e1[3], e2[3];
    for (int i = 0; i < 3; i++) {
        e1[i] = pb[i] - pa[i];
        e2[i] = pc[i] - pa[i];
    }
    const float nx1 = e1[1] * e2[2], nx2 = e1[2] * e2[1];
    const float nx = nx1 - nx2;
    const float ny1 = e1[2] * e2[0], ny2 = e1[0] * e2[2];
    const float ny = ny1 - ny2;
    const float nz1 = e1[0] * e2[1], nz2 = e1[1] * e2[0];
    const float nz = fabsf(nz1 - nz2);
    const float zmax = fmaxf(pa[2], fmaxf(pb[2], pc[2]));
    const float cap = fmaxf(zmax * (1.0f / 256.0f), 1024.0f);
    const float sum = fabsf(nx) + fabsf(ny);
    const float slope = sum * 0.25f;
    const float capNz = cap * nz;
    const float bias = slope < capNz ? slope / nz : cap;
    const float b512 = bias + 512.0f;
    const float zs = zmax * (1.0f / 1048576.0f);
    return fminf(b512 + zs, cap);
}

void rd_plain_corner(const RdPlainTriIn *in, uint32_t kick, uint32_t corner, const RdPlainVtx v[3],
                     const RdPlainTri *t, uint32_t drawZ, bool merge, RdPlainOut *o)
{
    const IcoVuCB *cb = in->cb;
    const IcoFrameCB *fr = in->fr;
    const uint32_t rule = cb->rec[3];
    const uint32_t mode = rule & ICO_VU_CLIP_MASK;
    const uint32_t f = t->a[0];
    uint32_t exact = 0u, beside = 0u, culled = 0u;
    uint32_t at = rd_plain_verdict(cb, f, t->c, drawZ, &exact, &beside, &culled);
    rd_plain_out_init(o);
    if (culled != 0u) {
        return;
    }
    const RdPlainVtx *me = &v[corner];
    for (int i = 0; i < 4; i++) {
        o->col[i] = (float)me->rgba[i];
    }
    memcpy(o->stq, me->stq, sizeof(o->stq));
    if (mode == ICO_VU_CLIP_NONE) {
        at = ((uint32_t)me->gx & 65535u) != (uint32_t)me->gx ||
                     ((uint32_t)me->gy & 65535u) != (uint32_t)me->gy
                 ? 3u
                 : 1u;
    }
    rd_plain_corner_position(fr, me, mode, at, drawZ, o->pos);
    o->plane[1] = beside != 0u ? 1.0f : 0.0f;
    if ((rule & ICO_VU_TRI_CHAIN) != 0u) {
        if (cb->batch[2] != 0u) {
            o->plane[0] = rd_plain_plane_distance(in, kick - 2u + corner);
        }
        if ((f & RD_PLAIN_TF_LATER) != 0u) {
            const float lb = rd_plain_later_bias(&v[0], &v[1], &v[2]);
            const float s = lb * fr->z[0];
            const float sw = s * o->pos[3];
            o->pos[2] = o->pos[2] + sw;
        }
    }
    uint32_t planes = exact & (fr->vp[0] != 0.0f ? 1u : 0u);
    planes &= corner == 0u ? 1u : 0u;
    if (planes != 0u) {
        /* vu_rec_planes */
        const uint32_t c = t->a[1];
        o->a0[0] = (float)(c & 255u);
        o->a0[1] = (float)((c >> 8) & 255u);
        o->a0[2] = (float)((c >> 16) & 255u);
        o->a0[3] = (float)(c >> 24);
        o->r[0] = bitsF(t->a[2]);
        o->r[1] = bitsF(t->a[3]);
        o->r[2] = 1.0f;
        o->r[3] = 0.0f;
        for (int i = 0; i < 4; i++) {
            o->x1[i] = bitsF(t->a[4 + i]);
            o->y1[i] = bitsF(t->a[8 + i]);
            o->a1[i] = bitsF(t->b[i]);
            o->x0[i] = bitsF(t->b[4 + i]);
            o->y0[i] = bitsF(t->b[8 + i]);
        }
    }
    if (merge && mode == ICO_VU_CLIP_SCISSOR) {
        /* vu_fused_out */
        const uint32_t fused = (drawZ & ICO_VU_FUSED) != 0u ? 1u : 0u;
        o->r[3] = fused != 0u ? 1.0f : 0.0f;
        const uint32_t mark = fused & (cb->batch[2] == 0u ? 1u : 0u);
        o->plane[0] = mark != 0u ? -1.0f : o->plane[0];
    }
}

/* ------------------------------------------------------------ the records
 * (the plain draw's ring forms, rd_plain_corner.h) */

static uint32_t fBits(float f)
{
    uint32_t u;
    memcpy(&u, &f, sizeof(u));
    return u;
}

static uint32_t rgbaWord(const RdPlainVtx *v)
{
    return (v->rgba[0] & 255u) | ((v->rgba[1] & 255u) << 8) | ((v->rgba[2] & 255u) << 16) |
           ((v->rgba[3] & 255u) << 24);
}

uint32_t rd_plain_dense_record(const RdPlainTriIn *in, const RdPlainVtx *v, uint32_t vertex,
                               bool chainPlane, uint32_t w[12])
{
    memset(w, 0, 12u * sizeof(uint32_t));
    w[0] = (uint32_t)v->gx;
    w[1] = (uint32_t)v->gy;
    w[2] = (uint32_t)v->gz;
    w[3] = chainPlane ? 4u : 0u;
    memcpy(&w[4], v->stq, 12);
    w[7] = rgbaWord(v);
    if (chainPlane) {
        w[8] = fBits(rd_plain_plane_distance(in, vertex));
        return 3u;
    }
    return 2u;
}

/* a code 36 corner's snap (rd_plain_corner.c rd_plain_corner_cut_position):
   its GS position although it has none */
static bool snaps(const RdPlainVtx *v, uint32_t drawZ)
{
    const bool xyOk =
        v->gx != INT32_MAX && v->gx != INT32_MIN && v->gy != INT32_MAX && v->gy != INT32_MIN;
    return (drawZ & ICO_VU_EXTENDED) != 0u && v->h[3] > 0.0f && v->gz == INT32_MAX &&
           v->clipf == 0u && xyOk;
}

static bool wraps(const RdPlainVtx *v)
{
    return ((uint32_t)v->gx & 65535u) != (uint32_t)v->gx ||
           ((uint32_t)v->gy & 65535u) != (uint32_t)v->gy;
}

int rd_plain_corner_record(const RdPlainTriIn *in, uint32_t kick, uint32_t corner,
                           const RdPlainVtx v[3], const RdPlainTri *t, uint32_t ver, uint32_t drawZ,
                           bool merge, uint32_t w[12], uint32_t *qw)
{
    const IcoVuCB *cb = in->cb;
    const uint32_t rule = cb->rec[3];
    const uint32_t mode = rule & ICO_VU_CLIP_MASK;
    const uint32_t culled = (ver >> 4) & 1u, beside = (ver >> 3) & 1u;
    uint32_t at = ver & 3u;
    const RdPlainVtx *me = &v[corner];
    memset(w, 0, 12u * sizeof(uint32_t));
    if (merge && mode == ICO_VU_CLIP_SCISSOR && (drawZ & ICO_VU_FUSED) != 0u) {
        return RD_PLAIN_REC_NONE; /* the fused pair's r.w: not in these forms */
    }
    const bool chainPlane = (rule & ICO_VU_TRI_CHAIN) != 0u && cb->batch[2] != 0u;
    const bool later =
        culled == 0u && (rule & ICO_VU_TRI_CHAIN) != 0u && (t->a[0] & RD_PLAIN_TF_LATER) != 0u;
    if (culled != 0u) {
        /* vu_out_init's lanes as a raw record (rd_plain_corner's for a
           culled triangle) */
        RdPlainOut o;
        rd_plain_out_init(&o);
        memcpy(&w[0], o.pos, 16);
        memcpy(&w[4], o.stq, 12);
        memcpy(&w[8], o.plane, 8);
        *qw = 3u;
        return RD_PLAIN_REC_CULLED;
    }
    if (later) {
        /* rd_plain_corner's lanes for a corner of a kept triangle under the
           later bias, without its flat planes (not in the record) and in
           its order: the colour, STQ, the position by the code, plane.y the
           side band, plane.x the chain plane's distance, then pos.z plus
           the bias times FrameCB z.x times pos.w (vu_fused_out leaves a
           pass that is not a fused pair as it is) */
        const RdPlainVtx *lm = &v[corner];
        uint32_t lat = at;
        if (mode == ICO_VU_CLIP_NONE) {
            lat = wraps(lm) ? 3u : 1u;
        }
        float pos[4];
        rd_plain_corner_position(in->fr, lm, mode, lat, drawZ, pos);
        float plane[2] = {1.0f, beside != 0u ? 1.0f : 0.0f};
        if (chainPlane) {
            plane[0] = rd_plain_plane_distance(in, kick - 2u + corner);
        }
        const float lb = rd_plain_later_bias(&v[0], &v[1], &v[2]);
        const float s = lb * in->fr->z[0];
        const float sw = s * pos[3];
        pos[2] = pos[2] + sw;
        memcpy(&w[0], pos, 16);
        memcpy(&w[4], lm->stq, 12);
        w[7] = rgbaWord(lm);
        memcpy(&w[8], plane, 8);
        *qw = 3u;
        return RD_PLAIN_REC_LATER;
    }
    if (mode == ICO_VU_CLIP_NONE) {
        at = wraps(me) ? 3u : 1u;
    }
    const float dist = chainPlane ? rd_plain_plane_distance(in, kick - 2u + corner) : 1.0f;
    const bool gs = at == 1u || at == 3u || (at == 2u && (me->gsOk != 0u || snaps(me, drawZ)));
    if (gs) {
        if (at != 3u && beside == 0u) {
            *qw = rd_plain_dense_record(in, me, kick - 2u + corner, chainPlane, w);
            return RD_PLAIN_REC_DENSE;
        }
        w[0] = (uint32_t)me->gx;
        w[1] = (uint32_t)me->gy;
        w[2] = (uint32_t)me->gz;
        const bool px = fBits(dist) != fBits(1.0f);
        w[3] = (at == 3u ? 1u : 0u) | (beside != 0u ? 2u : 0u) | (px ? 4u : 0u);
        memcpy(&w[4], me->stq, 12);
        w[7] = rgbaWord(me);
        w[8] = fBits(dist);
        *qw = px ? 3u : 2u;
        return RD_PLAIN_REC_GS;
    }
    /* the GPU clips it: the homogeneous form */
    float pos[4];
    rd_plain_homogeneous_position(in->fr, me->h, pos);
    memcpy(&w[0], pos, 16);
    memcpy(&w[4], me->stq, 12);
    w[7] = rgbaWord(me);
    w[8] = fBits(dist);
    w[9] = fBits(beside != 0u ? 1.0f : 0.0f);
    *qw = 3u;
    return RD_PLAIN_REC_CLIP;
}

void rd_plain_record_decode(const IcoFrameCB *fr, const uint32_t w[12], uint32_t form,
                            RdPlainOut *o)
{
    rd_plain_out_init(o);
    memcpy(o->stq, &w[4], 12);
    for (int i = 0; i < 4; i++) {
        o->col[i] = (float)((w[7] >> (8 * i)) & 255u);
    }
    if (form == 0u) {
        rd_plain_gs_position(fr, (int32_t)w[0], (int32_t)w[1], (int32_t)w[2], (w[3] & 1u) != 0u,
                             o->pos);
        o->plane[0] = (w[3] & 4u) != 0u ? bitsF(w[8]) : 1.0f;
        o->plane[1] = (w[3] & 2u) != 0u ? 1.0f : 0.0f;
        return;
    }
    memcpy(o->pos, &w[0], 16);
    memcpy(o->plane, &w[8], 8);
}

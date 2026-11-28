/* rd_plain_tri.c: the plain path's CPU mirror of the pre-pass's rule and
 * planes stages for a triangle (rd_plain_tri.h says what is mirrored and
 * what is not).  Each function cites the shader function it follows; built
 * with -ffp-contract=off as rd_plain_eval.c. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "rd_plain_rule.h" /* the region rule's cut path, slot C */
#include "rd_plain_tri.h"
#include "rd_vu_zero.h" /* rd_vu_zero_test: vu_tri_zero, statement for statement */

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

uint32_t rd_plain_kick_marks(const RdPlainTriIn *in, uint32_t kick)
{
    const IcoVuCB *cb = in->cb;
    uint32_t m = cb->mark[1];
    if (cb->mark[2] != 0u) {
        const uint32_t k16 = kick >> 4, last = cb->mark[2] - 1u;
        const uint32_t qi = cb->draw[0] + cb->mark[0] + (k16 < last ? k16 : last);
        if (in->marks == NULL || qi < in->streamQw) {
            uint32_t q[4];
            rd_plain_stream_u(in->stream, in->streamQw, qi, q);
            const uint32_t word = q[(kick >> 2) & 3u];
            m |= (word >> ((kick & 3u) * 8u)) & 0xFFu;
        } else if (qi - in->streamQw < in->markQw) {
            /* the mark bytes apart: the kick's byte of qword qi - streamQw
               (lane (kick >> 2) & 3, byte kick & 3, little-endian) */
            const uint64_t at =
                (uint64_t)(qi - in->streamQw) * 16u + ((kick >> 2) & 3u) * 4u + (kick & 3u);
            m |= at < in->markBytes ? in->marks[at] : 0u;
        }
    }
    return m;
}

bool rd_plain_strip_card(const RdPlainTriIn *in, uint32_t kick)
{
    const IcoVuCB *cb = in->cb;
    const uint32_t i = kick - cb->strip[0];
    if (i >= cb->strip[2]) {
        return false;
    }
    const uint32_t at = cb->strip[3] + (i >> 6);
    const uint32_t qw = at < 239u ? at : 239u;
    const uint32_t word = in->bones != NULL ? in->bones[qw][(i >> 4) & 3u] : 0u;
    return ((word >> ((i & 15u) * 2u)) & 3u) != 0u;
}

/* gs_texel_offset: (px - c) * vp.zw + frame.w, c the target's centre */
static void texelOffsetPx(const IcoFrameCB *fr, const float px[2], float out[2])
{
    for (int i = 0; i < 2; i++) {
        const float half = fr->target[i] * 0.5f;
        const float c = fr->origin[i] + half;
        const float d = px[i] - c;
        const float s = d * fr->vp[2 + i];
        out[i] = s + fr->frame[3];
    }
}

/* vu_texel_offset */
static void texelOffset(const IcoFrameCB *fr, const RdPlainVtx *v, float out[2])
{
    float px[2];
    if (fr->z[3] != 0.0f) {
        px[0] = v->p[0];
        px[1] = v->p[1];
    } else {
        px[0] = (float)v->gx * (1.0f / 16.0f);
        px[1] = (float)v->gy * (1.0f / 16.0f);
    }
    texelOffsetPx(fr, px, out);
}

/* vu_plane_anchor (length() as sqrtf: the shader's is the driver's) */
static uint32_t planeAnchor(const IcoFrameCB *fr, const RdPlainVtx *a, const RdPlainVtx *b,
                            const RdPlainVtx *c)
{
    if (a->gsOk != 0u) {
        return 0u;
    }
    float cc[2];
    for (int i = 0; i < 2; i++) {
        const float half = fr->target[i] * 0.5f;
        cc[i] = fr->origin[i] + half;
    }
    float db = 1e30f, dc = 1e30f;
    if (b->gsOk != 0u) {
        const float x = (float)b->gx * (1.0f / 16.0f) - cc[0],
                    y = (float)b->gy * (1.0f / 16.0f) - cc[1];
        db = sqrtf(x * x + y * y);
    }
    if (c->gsOk != 0u) {
        const float x = (float)c->gx * (1.0f / 16.0f) - cc[0],
                    y = (float)c->gy * (1.0f / 16.0f) - cc[1];
        dc = sqrtf(x * x + y * y);
    }
    if (db >= 1e30f && dc >= 1e30f) {
        return 0u;
    }
    return db <= dc ? 1u : 2u;
}

/* vu_turn: value i of a, b, c turned to the anchor k */
static float turn(uint32_t k, uint32_t i, float a, float b, float c)
{
    const uint32_t j = (k + i) % 3u;
    return j == 1u ? b : (j == 2u ? c : a);
}

/* vu_grad_basis */
static void gradBasis(const float pa[2], const float pb[2], const float pc[2], float g[4])
{
    const float d1x = pb[0] - pa[0], d1y = pb[1] - pa[1];
    const float d2x = pc[0] - pa[0], d2y = pc[1] - pa[1];
    const float p1 = d1x * d2y, p2 = d1y * d2x;
    const float det = p1 - p2;
    if (det == 0.0f) {
        g[0] = g[1] = g[2] = g[3] = 0.0f;
        return;
    }
    g[0] = d2y / det;
    g[1] = -d1y / det;
    g[2] = -d2x / det;
    g[3] = d1x / det;
}

/* VuPlaneTri */
typedef struct PlaneTri {
    uint32_t k;
    float pa[2], pb[2], pc[2];
    float g[4];
} PlaneTri;

/* vu_plane_tri */
static void planeTri(const IcoFrameCB *fr, const RdPlainVtx *a, const RdPlainVtx *b,
                     const RdPlainVtx *c, PlaneTri *t)
{
    t->k = planeAnchor(fr, a, b, c);
    float ta[2], tb[2], tc[2];
    texelOffset(fr, a, ta);
    texelOffset(fr, b, tb);
    texelOffset(fr, c, tc);
    for (int i = 0; i < 2; i++) {
        t->pa[i] = turn(t->k, 0u, ta[i], tb[i], tc[i]);
        t->pb[i] = turn(t->k, 1u, ta[i], tb[i], tc[i]);
        t->pc[i] = turn(t->k, 2u, ta[i], tb[i], tc[i]);
    }
    gradBasis(t->pa, t->pb, t->pc, t->g);
}

/* the VuVSOut lanes the record stages keep (vu_out_init: all 0) */
typedef struct Planes {
    float a0[4], a1[4], x0[4], x1[4], y0[4], y1[4], r[4];
} Planes;

/* (vb - va) * g0 + (vc - va) * g1, each product and sum on its own */
static float across(float va, float vb, float vc, float g0, float g1)
{
    const float db = vb - va, dc = vc - va;
    const float p = db * g0, q = dc * g1;
    return p + q;
}

/* vu_attr_planes with exact 1 */
static void attrPlanes(const IcoFrameCB *fr, const PlaneTri *t, const RdPlainVtx *a,
                       const RdPlainVtx *b, const RdPlainVtx *c, Planes *o)
{
    if (fr->vp[0] == 0.0f) {
        return;
    }
    for (int i = 0; i < 4; i++) {
        const float ca = (float)a->rgba[i], cb = (float)b->rgba[i], cc = (float)c->rgba[i];
        const float va = turn(t->k, 0u, ca, cb, cc), vb = turn(t->k, 1u, ca, cb, cc);
        const float vc = turn(t->k, 2u, ca, cb, cc);
        o->a0[i] = va;
        o->x0[i] = across(va, vb, vc, t->g[0], t->g[1]);
        o->y0[i] = across(va, vb, vc, t->g[2], t->g[3]);
    }
    for (int i = 0; i < 3; i++) {
        const float sa = turn(t->k, 0u, a->stq[i], b->stq[i], c->stq[i]);
        const float sb = turn(t->k, 1u, a->stq[i], b->stq[i], c->stq[i]);
        const float sc = turn(t->k, 2u, a->stq[i], b->stq[i], c->stq[i]);
        o->a1[i] = sa;
        o->x1[i] = across(sa, sb, sc, t->g[0], t->g[1]);
        o->y1[i] = across(sa, sb, sc, t->g[2], t->g[3]);
    }
    o->a1[3] = o->x1[3] = o->y1[3] = 0.0f;
    o->r[0] = t->pa[0];
    o->r[1] = t->pa[1];
    o->r[2] = 1.0f;
    o->r[3] = 0.0f;
}

/* vu_plane_distance */
float rd_plain_plane_distance(const RdPlainTriIn *in, uint32_t v)
{
    const IcoVuCB *cb = in->cb;
    float p[4];
    rd_plain_stream_f(in->stream, in->streamQw, rd_plain_vertex_qw(cb, v), p);
    const uint32_t axis = (cb->batch[2] & 3u) - 1u;
    const float c = axis == 0u ? p[0] : (axis == 1u ? p[1] : p[2]);
    const float s = (cb->batch[2] & 4u) != 0u ? -c : c;
    return s + bitsF(cb->batch[3]);
}

/* vu_plane_out's planes (the position and the corner's plane.x are not
   recorded) */
static void planeOut(const RdPlainTriIn *in, const PlaneTri *t, uint32_t kick, Planes *o)
{
    if (in->cb->batch[2] == 0u || o->r[2] == 0.0f) {
        return;
    }
    const float da = rd_plain_plane_distance(in, kick - 2u),
                db = rd_plain_plane_distance(in, kick - 1u);
    const float dc = rd_plain_plane_distance(in, kick);
    const float ra = turn(t->k, 0u, da, db, dc), rb = turn(t->k, 1u, da, db, dc);
    const float rc = turn(t->k, 2u, da, db, dc);
    o->a1[3] = ra;
    o->x1[3] = across(ra, rb, rc, t->g[0], t->g[1]);
    o->y1[3] = across(ra, rb, rc, t->g[2], t->g[3]);
}

/* vu_rec_pack_rgba: uint4(c), a byte a channel */
static uint32_t packRgba(const float c[4])
{
    uint32_t r = 0;
    for (int i = 0; i < 4; i++) {
        const float v = c[i];
        const uint32_t u = v >= 0.0f && v < 4294967296.0f ? (uint32_t)v : 0u;
        r |= u << (8 * i);
    }
    return r;
}

static uint32_t range16(const RdPlainVtx *v)
{
    return ((uint32_t)v->gx & 65535u) == (uint32_t)v->gx &&
                   ((uint32_t)v->gy & 65535u) == (uint32_t)v->gy
               ? 1u
               : 0u;
}

static void triCore(const RdPlainTriIn *in, uint32_t kick, const RdPlainVtx *a, const RdPlainVtx *b,
                    const RdPlainVtx *c, RdPlainTri *out, bool planes);

void rd_plain_tri(const RdPlainTriIn *in, uint32_t kick, const RdPlainVtx *a, const RdPlainVtx *b,
                  const RdPlainVtx *c, RdPlainTri *out)
{
    triCore(in, kick, a, b, c, out, true);
}

void rd_plain_tri_flags(const RdPlainTriIn *in, uint32_t kick, const RdPlainVtx *a,
                        const RdPlainVtx *b, const RdPlainVtx *c, RdPlainTri *out)
{
    triCore(in, kick, a, b, c, out, false);
}

uint32_t rd_plain_tri_word(const RdPlainTriIn *in, uint32_t kick, const RdPlainVtx *a,
                           const RdPlainVtx *b, const RdPlainVtx *c, uint32_t *lanes, bool *cut)
{
    const IcoVuCB *cb = in->cb;
    const IcoFrameCB *fr = in->fr;
    const uint32_t rule = cb->rec[3];
    const uint32_t mode = rule & ICO_VU_CLIP_MASK;
    const uint32_t marks = rd_plain_kick_marks(in, kick);
    const uint32_t gsPos = a->gsOk & b->gsOk & c->gsOk;
    uint32_t f = gsPos != 0u ? RD_PLAIN_TF_GSPOS : 0u;
    bool isCut = false;
    if ((rule & ICO_VU_TRI_HIDE) != 0u && (marks & ICO_VU_MARK_HIDE) != 0u) {
        f |= RD_PLAIN_TF_HIDDEN;
    }
    uint32_t r = RD_PLAIN_RULE_EXACT;
    if (mode == ICO_VU_CLIP_REGION) {
        /* vu_region_rule up to its tick tail, and vu_rule_card's condition */
        if ((a->inside & b->inside & c->inside) == 0u) {
            if ((cb->draw[2] & ICO_VU_BEHIND_EYE) != 0u) {
                r = RD_PLAIN_RULE_CLIP;
            } else {
                float pic[4], pa[4], pb[4], pc[4];
                rd_plain_picture_ndc(fr, pic);
                rd_plain_cut_position(fr, a, pa);
                rd_plain_cut_position(fr, b, pb);
                rd_plain_cut_position(fr, c, pc);
                RdPlainCutZ z;
                rd_plain_cut_z(pa, pb, pc, &z);
                r = rd_plain_region_rule_cut(cb, a, b, c, &z, pic);
                isCut = true;
            }
        }
        f |= r;
        if ((marks & ICO_VU_MARK_JOINED) == 0u && rd_plain_strip_card(in, kick)) {
            f |= RD_PLAIN_TF_CARD;
        }
        /* vu_rule_beside's conditions where the camera's own verdict is a
           drop: vu_drop_fate */
        if (r == RD_PLAIN_RULE_IS_DROP) {
            const uint32_t fate =
                rd_plain_drop_fate(cb, fr, rd_plain_front_facing(cb, a, b, c, marks));
            f |= fate == 2u ? RD_PLAIN_TF_CAMERA : (fate == 1u ? RD_PLAIN_TF_BESIDE : 0u);
        }
    } else if (mode == ICO_VU_CLIP_NONE) {
        const uint32_t wrap = range16(a) & range16(b) & range16(c);
        f |= wrap != 0u ? RD_PLAIN_TF_WRAP | RD_PLAIN_TF_EXACT : 0u;
    } else {
        const uint32_t fa = a->clipf, fb = b->clipf, fc = c->clipf;
        uint32_t at = 0u, exact = 0u;
        const float wmin = fminf(a->h[3], fminf(b->h[3], c->h[3]));
        if ((fa | fb | fc) == 0u) {
            at = 1u;
            exact = 1u;
        } else if ((fa & fb & fc) != 0u) {
            /* trivially rejected */
        } else if (((fa | fb | fc) & 0x30u) != 0u || wmin <= 0.0f) {
            at = 2u;
            exact = gsPos;
        } else if (gsPos == 0u) {
            at = 2u;
        } else {
            at = 1u;
            exact = 1u;
        }
        f |= (at << RD_PLAIN_TF_AT_SHIFT) | (exact != 0u ? RD_PLAIN_TF_EXACT : 0u);
        f |= (fa | fb | fc) != 0u ? RD_PLAIN_TF_CUT : 0u;
    }
    if (in->zeroWord != 0u) {
        /* the zero-area builds (vu_tri.hlsl ICO_VU_ZERO) */
        const uint32_t at1 = mode == ICO_VU_CLIP_NONE ? ((f & RD_PLAIN_TF_WRAP) != 0u ? 1u : 0u)
                             : mode == ICO_VU_CLIP_REGION
                                 ? ((f & RD_PLAIN_TF_RULE_MASK) == RD_PLAIN_RULE_EXACT ? 1u : 0u)
                                 : (((f >> RD_PLAIN_TF_AT_SHIFT) & 3u) == 1u ? 1u : 0u);
        const uint32_t zw = gsPos & at1 & (fr->vp[0] != 0.0f ? 1u : 0u) &
                            (fr->z[3] == 0.0f ? 1u : 0u) & (fr->jitter[0] == 0.0f ? 1u : 0u) &
                            (fr->jitter[1] == 0.0f ? 1u : 0u) & range16(a) & range16(b) &
                            range16(c);
        if (zw != 0u && rd_vu_zero_test(a->gx, a->gy, b->gx, b->gy, c->gx, c->gy, in->zeroWord)) {
            f |= RD_PLAIN_TF_ZERO | RD_PLAIN_TF_HIDDEN;
        }
    }
    f |= planeAnchor(fr, a, b, c) << RD_PLAIN_TF_ANCHOR_SHIFT;
    if ((rule & ICO_VU_TRI_CHAIN) != 0u) {
        if (cb->batch[2] != 0u) {
            const float da = rd_plain_plane_distance(in, kick - 2u),
                        db = rd_plain_plane_distance(in, kick - 1u);
            const float dc = rd_plain_plane_distance(in, kick);
            if (da < 0.0f && db < 0.0f && dc < 0.0f) {
                f |= RD_PLAIN_TF_PAST;
            }
        }
        const uint32_t za = (uint32_t)a->gz, zb = (uint32_t)b->gz, zc = (uint32_t)c->gz;
        const uint32_t zmax = za > zb ? (za > zc ? za : zc) : (zb > zc ? zb : zc);
        const uint32_t later =
            ((marks & ICO_VU_MARK_LATER) != 0u ? 1u : 0u) & gsPos & (zmax < 0xF0000000u ? 1u : 0u);
        f |= later != 0u ? RD_PLAIN_TF_LATER : 0u;
    }
    /* slot C (vu_tri_tick_pre_vs, ticks 0 and 1) */
    uint32_t l = 0;
    if (cb->tri[2] != 0xFFFFFFFFu) {
        l = rd_plain_tick_lane(cb, fr, a, b, c, 0u) |
            (rd_plain_tick_lane(cb, fr, a, b, c, 1u) << 8);
    }
    if (lanes != NULL) {
        *lanes = l;
    }
    if (cut != NULL) {
        *cut = isCut;
    }
    return f;
}

static void triCore(const RdPlainTriIn *in, uint32_t kick, const RdPlainVtx *a, const RdPlainVtx *b,
                    const RdPlainVtx *c, RdPlainTri *out, bool planes)
{
    const IcoVuCB *cb = in->cb;
    const IcoFrameCB *fr = in->fr;
    memset(out, 0, sizeof(*out));
    uint32_t lanes = 0;
    bool cut = false;
    const uint32_t f = rd_plain_tri_word(in, kick, a, b, c, &lanes, &cut);
    out->cut = cut;
    out->a[0] = f;
    out->ticks = cb->tri[2] != 0xFFFFFFFFu;
    out->c[0] = lanes & 255u;
    out->c[1] = lanes >> 8;
    if (!planes) {
        return;
    }
    PlaneTri t;
    planeTri(fr, a, b, c, &t);
    Planes p;
    memset(&p, 0, sizeof(p));
    attrPlanes(fr, &t, a, b, c, &p);
    if ((cb->rec[3] & ICO_VU_TRI_CHAIN) != 0u && cb->batch[2] != 0u) {
        planeOut(in, &t, kick, &p);
    }
    out->a[1] = packRgba(p.a0);
    out->a[2] = fBits(p.r[0]);
    out->a[3] = fBits(p.r[1]);
    for (int i = 0; i < 4; i++) {
        out->a[4 + i] = fBits(p.x1[i]);
        out->a[8 + i] = fBits(p.y1[i]);
        out->b[i] = fBits(p.a1[i]);
        out->b[4 + i] = fBits(p.x0[i]);
        out->b[8 + i] = fBits(p.y0[i]);
    }
}

/* ------------------------------------------------------------ the compare */

const char *rd_plain_tri_field_name(int field)
{
    static const char *const n[RD_PLAIN_T_FIELDS] = {"flags", "anchor RGBA", "r",  "x1",    "y1",
                                                     "a1",    "x0",          "y0", "slot C"};
    return field >= 0 && field < RD_PLAIN_T_FIELDS ? n[field] : "?";
}

static int fieldOf(int slot, uint32_t w)
{
    if (slot == 2) {
        return RD_PLAIN_T_C;
    }
    if (slot == 0) {
        return w == 0u   ? RD_PLAIN_T_FLAGS
               : w == 1u ? RD_PLAIN_T_RGBA
               : w < 4u  ? RD_PLAIN_T_R
               : w < 8u  ? RD_PLAIN_T_X1
                         : RD_PLAIN_T_Y1;
    }
    return w < 4u ? RD_PLAIN_T_A1 : w < 8u ? RD_PLAIN_T_X0 : RD_PLAIN_T_Y0;
}

/* the tri bound: the same bits, both NaN, both under 2^-20, or within 2^-16
   of the larger */
static bool nearTri(uint32_t a, uint32_t b)
{
    if (a == b) {
        return true;
    }
    const float x = bitsF(a), y = bitsF(b);
    if (x != x && y != y) {
        return true;
    }
    if (fabsf(x) < 9.5367431640625e-07f && fabsf(y) < 9.5367431640625e-07f) {
        return true;
    }
    if (!isfinite(x) || !isfinite(y)) {
        return false;
    }
    const double big = fabs((double)x) > fabs((double)y) ? fabs((double)x) : fabs((double)y);
    return fabs((double)x - (double)y) <= big * (1.0 / 65536.0);
}

int rd_plain_tri_compare(const RdPlainTri *cpu, const uint32_t gpuA[RD_PLAIN_REC_WORDS],
                         const uint32_t gpuB[RD_PLAIN_REC_WORDS], const uint32_t gpuC[2],
                         const char *what, RdPlainTriDiff *d)
{
    uint32_t nDiff = 0, firstSlot = 0, firstWord = 0, firstCpu = 0, firstGpu = 0;
    bool past = false;
    const bool withC = cpu->ticks && gpuC != NULL;
    for (int slot = 0; slot < (withC ? 3 : 2); slot++) {
        const uint32_t *c = slot == 0 ? cpu->a : slot == 1 ? cpu->b : cpu->c;
        const uint32_t *g = slot == 0 ? gpuA : slot == 1 ? gpuB : gpuC;
        const uint32_t words = slot == 2 ? 2u : RD_PLAIN_REC_WORDS;
        for (uint32_t i = 0; i < words; i++) {
            const uint32_t cw = c[i], gw = g[i];
            if (cw == gw) {
                continue;
            }
            if (nDiff++ == 0u) {
                firstSlot = (uint32_t)slot;
                firstWord = i;
                firstCpu = cw;
                firstGpu = gw;
            }
            const int f = fieldOf(slot, i);
            if (d != NULL) {
                d->field[f]++;
            }
            if (f == RD_PLAIN_T_FLAGS || f == RD_PLAIN_T_C) {
                past = true;
            } else if (f == RD_PLAIN_T_RGBA) {
                for (int k = 0; k < 4; k++) {
                    const int x = (int)((cw >> (8 * k)) & 255u), y = (int)((gw >> (8 * k)) & 255u);
                    past = past || x - y > 1 || y - x > 1;
                }
            } else {
                past = past || !nearTri(cw, gw);
            }
        }
    }
    const int verdict = nDiff == 0u ? RD_PLAIN_SAME : past ? RD_PLAIN_PAST : RD_PLAIN_WITHIN;
    if (d == NULL) {
        return verdict;
    }
    d->triangles++;
    d->words += 2u * RD_PLAIN_REC_WORDS + (withC ? 2u : 0u);
    d->differ += nDiff;
    d->ticked += withC;
    d->cut += cpu->cut;
    d->within += verdict == RD_PLAIN_WITHIN;
    d->past += verdict == RD_PLAIN_PAST;
    if (nDiff != 0u && d->first[0] == '\0') {
        snprintf(d->first, sizeof(d->first),
                 "%s: %u words differ, the first slot %c word %u (%s): CPU 0x%08X, GPU 0x%08X",
                 what != NULL ? what : "a triangle", nDiff, "ABC"[firstSlot], firstWord,
                 rd_plain_tri_field_name(fieldOf((int)firstSlot, firstWord)), firstCpu, firstGpu);
    }
    return verdict;
}

bool rd_plain_tri_gate_pass(const RdPlainTriDiff *d)
{
#if RD_PLAIN_EXACT
    return d->differ == 0u;
#else
    return d->past == 0u;
#endif
}

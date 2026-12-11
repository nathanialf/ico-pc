/* rd_shadow_box.c: the shadow count and composites drawn only over the
 * shadow volumes' box (rd_shadow_box.h; docs/port/WORK_BUFFERS.md "The
 * shadows over the volumes' box").
 *
 * Shadow.c counts the volumes into the stencil of SCENE's depth, resolves
 * the count into a count target at the GS size, blurs it through SHADOW0, 1
 * and 2 (2:1 sprites, each over its whole level) and composites the three
 * levels into SCENE with three full-frame sprites under ATST GREATER 0,
 * AFAIL KEEP, Z write off.  Outside the volumes' box every one of those
 * reads zero:
 *   - the stencil's bits 0-5 are cleared at the reset (its own pass's
 *     clear, a pass's clear load over the whole depth, or the merged pass's
 *     clear: rd_pass_area.c never gives an area to a pass that clears the
 *     stencil) and written only by the volumes' INCR/DECR pipelines, inside
 *     their triangles; DATE's bit 6 is masked off by the count
 *     (shadow_count_ps's & 0x3F), so outside the triangles m is 0 and the
 *     one draw's average is +0.0: the count's texel (0, 0, 0, 0);
 *   - a level texel whose bilinear taps are all (0, 0, 0, 0) is (0, 0, 0, 0)
 *     under MODULATE or DECAL with TCC 1, no blend, FBA 0, every channel
 *     written (the sprite covers its whole level, so nothing older stays);
 *   - a composite fragment whose taps all hold alpha 0 has As 0 and fails
 *     its alpha test, which keeps the destination (AFAIL KEEP).
 * So the one draw is drawn over the count's box with its colour cleared to
 * 0 at the pass's load (the same bytes outside), the levels are drawn whole
 * (their texels outside their box are 0 either way), and each composite is
 * scissored to the box where its taps may reach a level texel that is not
 * 0, and its DATE setup (the stencil bit or the R8 snapshot) to that area.
 * No new kind of GPU work: a clear load op and narrower scissors.
 *
 * The boxes.  The count's: the strips' own 12.4 vertices (the payload the
 * replay converts; RD_SHADOW_TRIS or the float strip), clamped as convVtx
 * clamps them, relative to XYOFFSET, RD_SB_COUNT_MARGIN GS pixels wider each
 * side (the half-line offset, the texel centres' half texel, the temporal
 * jitter and the reduction's straddling texels add up to under 3.5 GS
 * pixels at a scale of 1 or more; a scale under 1 is refused).  Then through
 * each sprite (rd_sb_map_sprite): the destination pixels whose UV comes
 * within RD_SB_TEX_MARGIN texels of the source's box (bilinear taps reach
 * one texel, the B-spline two, the above-1x snap a GS pixel), with the
 * sprite's actual vertices at replay (after rd_layer and the Full pixel
 * extension).  A clamped axis whose box reaches an edge takes every UV past
 * that edge; a repeated one that reaches an edge or whose UVs leave the
 * texture is taken whole.
 *
 * Which commands are what (the scan, rd__shadow_box_scan_cmd, from the store
 * plan's walk, by the walk's ordinals): a resolve makes its colour target a
 * source; a screen sprite textured from a source (its RGBA view, an RGBA32
 * texel source) that covers its whole level at scale 1 in the level's form
 * makes that level a source; one in the composite's form is a composite;
 * any other draw on a source's target, a clear of it, a reset or strip on
 * it, and any command the scan does not know (a copy, a post sprite, an
 * exact blend) end it.  At replay a source holds its box only where its
 * producer drew this replay at the ordinal the scan named; otherwise the
 * consumer is drawn whole and counted with why: the seven draws (the box is
 * the one draw's), the MSAA epoch, no reset this replay (a keep frame's
 * later lists), the chain broken, the draw's form.  ICO_RD_SHADOW_BOX=0
 * (tests): everything whole.
 *
 * The DATE cut (rd_date_cut.c) predicts its runs from the composites in the
 * scan, not from their areas; a composite whose scissor alone leaves nothing
 * to draw still takes its DATE snapshot (bindDrawEx) and moves the write
 * serial, as the whole draw did, so its pass ends where the cut predicted.
 *
 * The empty composites (v0.11.6, rd__shadow_box_empty_skip, from
 * rd_no_volume.c rd__no_volume_skip at the top of doScreen): a composite
 * whose level's box this replay is empty draws nothing whatever its scissor
 * (every sprite's box is empty), so it is skipped whole, its DATE snapshot or
 * stencil set-up with it, the write serial moved (the next DATE draw takes
 * its own set-up from the alpha as it is: the R8 snapshot is read only at a
 * DATE draw's own texels inside the area its retake copies, the stencil's
 * bit 6 only inside its own set-up's area; a cut run then ends at the next
 * composite's retake instead, never a byte).  ICO_RD_EMPTY_SKIP=0|1 (tests).
 *
 * The scan also hands one DATE set-up for the composites (rd_date_one.c)
 * every command, the composites with their level's largest alpha (the
 * count's 0x80 through the levels' vertex alphas, cand.lmax) and their own
 * vertices' largest; the replay checks the vertices it draws are no brighter
 * (rd__shadow_box_screen). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "attempt_ledger.h"
#include "rd_clause.h" /* the 10 s clause whole or "; ..." */
#include "rd_date_one.h"
#include "rd_bench.h" /* the bench's switch (rd__shadow_box_bench_force) */
#include "rd_internal.h"
#include "rd_shadow_box.h"
#include "rd_comp_box.h"     /* the composites over the last measured box (rc pricing) */
#include "rd_shadow_rects.h" /* the boxes kept per caster and per copy (rd_shadow_rects.c) */
#include "rd_shadowres.h"    /* the shadow's levels at the scene's scale */
#include "rd_tween.h"        /* the levels held between ticks (rd_tween_hold.c) */

static int32_t floorDiv16(int32_t a)
{
    return a >= 0 ? a / 16 : -((-a + 15) / 16);
}

static int32_t ceilDiv16(int32_t a)
{
    return -floorDiv16(-a);
}

static int32_t clamp16(int32_t v)
{
    return v < 0 ? 0 : (v > 0xFFFF ? 0xFFFF : v);
}

/* ------------------------------------------------------------ geometry */

void rd_sb_extent_add(RdSbExtent *e, int32_t x16, int32_t y16, int32_t ox16, int32_t oy16)
{
    const int32_t x = clamp16(x16) - ox16, y = clamp16(y16) - oy16;
    if (!e->any) {
        e->minX = e->maxX = x;
        e->minY = e->maxY = y;
        e->any = 1;
        return;
    }
    e->minX = x < e->minX ? x : e->minX;
    e->maxX = x > e->maxX ? x : e->maxX;
    e->minY = y < e->minY ? y : e->minY;
    e->maxY = y > e->maxY ? y : e->maxY;
}

/* one edge of the clip: the polygon in[0..n) kept on the side where
 * s * (p[axis] - at) >= 0, into out (at most n + 1 points) */
static int clipEdge(const double (*in)[2], int n, double (*out)[2], int axis, double at, double s)
{
    int m = 0;
    for (int i = 0; i < n; i++) {
        const double *a = in[(i + n - 1) % n], *b = in[i];
        const double da = s * (a[axis] - at), db = s * (b[axis] - at);
        if (db >= 0.0) {
            if (da < 0.0) {
                const double t = da / (da - db);
                out[m][axis] = at;
                out[m][1 - axis] = a[1 - axis] + (b[1 - axis] - a[1 - axis]) * t;
                m++;
            }
            out[m][0] = b[0];
            out[m][1] = b[1];
            m++;
        } else if (da >= 0.0) {
            const double t = da / (da - db);
            out[m][axis] = at;
            out[m][1 - axis] = a[1 - axis] + (b[1 - axis] - a[1 - axis]) * t;
            m++;
        }
    }
    return m;
}

bool rd_sb_extent_add_tri(RdSbExtent *e, const int32_t x16[3], const int32_t y16[3], int32_t ox16,
                          int32_t oy16, uint32_t w, uint32_t h)
{
    /* the rect, 1/16 GS pixels: the target RD_SB_COUNT_MARGIN pixels wider
     * each side (a part of the triangle outside it is outside the target
     * by more than the margin's moves) */
    const double lo = -16.0 * RD_SB_COUNT_MARGIN;
    const double hx = 16.0 * ((double)w + RD_SB_COUNT_MARGIN);
    const double hy = 16.0 * ((double)h + RD_SB_COUNT_MARGIN);
    double p[7][2], q[7][2];
    for (int i = 0; i < 3; i++) {
        p[i][0] = (double)(clamp16(x16[i]) - ox16);
        p[i][1] = (double)(clamp16(y16[i]) - oy16);
    }
    int n = clipEdge((const double (*)[2])p, 3, q, 0, lo, 1.0);
    n = clipEdge((const double (*)[2])q, n, p, 0, hx, -1.0);
    n = clipEdge((const double (*)[2])p, n, q, 1, lo, 1.0);
    n = clipEdge((const double (*)[2])q, n, p, 1, hy, -1.0);
    if (n == 0) {
        return false;
    }
    for (int i = 0; i < n; i++) {
        /* outward to whole 1/16 pixels: the box only grows */
        const int32_t x0 = (int32_t)floor(p[i][0]), y0 = (int32_t)floor(p[i][1]);
        const int32_t x1 = (int32_t)ceil(p[i][0]), y1 = (int32_t)ceil(p[i][1]);
        if (!e->any) {
            e->minX = x0;
            e->maxX = x1;
            e->minY = y0;
            e->maxY = y1;
            e->any = 1;
            continue;
        }
        e->minX = x0 < e->minX ? x0 : e->minX;
        e->maxX = x1 > e->maxX ? x1 : e->maxX;
        e->minY = y0 < e->minY ? y0 : e->minY;
        e->maxY = y1 > e->maxY ? y1 : e->maxY;
    }
    return true;
}

RdSbBox rd_sb_clip(RdSbBox a, uint32_t w, uint32_t h)
{
    if (a.empty || w == 0 || h == 0) {
        return (RdSbBox){0, 0, 0, 0, 1};
    }
    a.x0 = a.x0 < 0 ? 0 : a.x0;
    a.y0 = a.y0 < 0 ? 0 : a.y0;
    a.x1 = a.x1 > (int32_t)w - 1 ? (int32_t)w - 1 : a.x1;
    a.y1 = a.y1 > (int32_t)h - 1 ? (int32_t)h - 1 : a.y1;
    if (a.x1 < a.x0 || a.y1 < a.y0) {
        return (RdSbBox){0, 0, 0, 0, 1};
    }
    return a;
}

RdSbBox rd_sb_count_box(const RdSbExtent *e, uint32_t w, uint32_t h)
{
    if (!e->any) {
        return (RdSbBox){0, 0, 0, 0, 1};
    }
    const RdSbBox b = {
        floorDiv16(e->minX) - RD_SB_COUNT_MARGIN, floorDiv16(e->minY) - RD_SB_COUNT_MARGIN,
        ceilDiv16(e->maxX) + RD_SB_COUNT_MARGIN, ceilDiv16(e->maxY) + RD_SB_COUNT_MARGIN, 0};
    return rd_sb_clip(b, w, h);
}

RdSbBox rd_sb_union(RdSbBox a, RdSbBox b)
{
    if (a.empty) {
        return b;
    }
    if (b.empty) {
        return a;
    }
    a.x0 = b.x0 < a.x0 ? b.x0 : a.x0;
    a.y0 = b.y0 < a.y0 ? b.y0 : a.y0;
    a.x1 = b.x1 > a.x1 ? b.x1 : a.x1;
    a.y1 = b.y1 > a.y1 ? b.y1 : a.y1;
    return a;
}

/* the destination pixels whose UV lies in [lo, hi] (source texels, the
 * margins included) of the sprite's UVs ua..ub over xa..xb, within s0..s1;
 * false: none */
static bool mapRange(float xa, float xb, float ua, float ub, double lo, double hi, int32_t s0,
                     int32_t s1, int32_t *d0, int32_t *d1)
{
    const double umin = ua < ub ? ua : ub, umax = ua < ub ? ub : ua;
    const double a = lo > umin ? lo : umin, b = hi < umax ? hi : umax;
    if (a > b) {
        return false;
    }
    if (ua == ub) {
        *d0 = s0;
        *d1 = s1;
        return true;
    }
    const double k = ((double)xb - (double)xa) / ((double)ub - (double)ua);
    double p = (double)xa + (a - (double)ua) * k, q = (double)xa + (b - (double)ua) * k;
    if (p > q) {
        const double t = p;
        p = q;
        q = t;
    }
    int32_t e0 = (int32_t)floor(p) - RD_SB_PIX_MARGIN, e1 = (int32_t)ceil(q) + RD_SB_PIX_MARGIN;
    e0 = e0 < s0 ? s0 : e0;
    e1 = e1 > s1 ? s1 : e1;
    if (e1 < e0) {
        return false;
    }
    *d0 = e0;
    *d1 = e1;
    return true;
}

bool rd_sb_map_axis(float xa, float xb, float ua, float ub, int32_t b0, int32_t b1, uint32_t size,
                    bool repeat, int32_t *d0, int32_t *d1)
{
    const double lo0 = (double)b0 - RD_SB_TEX_MARGIN, hi0 = (double)b1 + 1.0 + RD_SB_TEX_MARGIN;
    const double umin = ua < ub ? ua : ub, umax = ua < ub ? ub : ua;
    const double xmin = xa < xb ? xa : xb, xmax = xa < xb ? xb : xa;
    /* every pixel the sprite can cover */
    const int32_t s0 = (int32_t)floor(xmin) - 1, s1 = (int32_t)ceil(xmax) + 1;
    if (repeat && (lo0 <= 0.0 || hi0 >= (double)size || umin < 0.0 || umax > (double)size)) {
        /* a tap may wrap onto the box: under REPEAT the texel at u is the
         * one at u - n size for every whole n, so the UVs that read the box
         * are its copies [lo0 + n size, hi0 + n size] (the margins cover the
         * filter's reach as on an unwrapped axis, a tap at the edge reading
         * the far side through the copy beside it); each copy the sprite's
         * UVs reach maps to its pixels, and the axis takes their hull
         * (the wrapped box).  More copies than
         * RD_SB_WRAP_COPIES, or no size: the whole axis */
        const double sz = (double)size;
        const double n0 = sz > 0.0 ? floor((umin - hi0) / sz) : 0.0,
                     n1 = sz > 0.0 ? ceil((umax - lo0) / sz) : 0.0;
        if (sz <= 0.0 || n1 - n0 > (double)RD_SB_WRAP_COPIES) {
            *d0 = s0;
            *d1 = s1;
            return true;
        }
        bool any = false;
        int32_t e0 = 0, e1 = 0;
        for (double n = n0; n <= n1; n += 1.0) {
            int32_t c0, c1;
            if (!mapRange(xa, xb, ua, ub, lo0 + n * sz, hi0 + n * sz, s0, s1, &c0, &c1)) {
                continue;
            }
            e0 = !any || c0 < e0 ? c0 : e0;
            e1 = !any || c1 > e1 ? c1 : e1;
            any = true;
        }
        if (any) {
            *d0 = e0;
            *d1 = e1;
        }
        return any;
    }
    double lo = lo0, hi = hi0;
    if (!repeat) {
        lo = lo0 <= 0.0 ? umin : lo; /* clamped: every UV before the edge reads it */
        hi = hi0 >= (double)size ? umax : hi;
    }
    return mapRange(xa, xb, ua, ub, lo, hi, s0, s1, d0, d1);
}

unsigned rd_sb_map_axis_n(float xa, float xb, float ua, float ub, int32_t b0, int32_t b1,
                          uint32_t size, bool repeat, int32_t (*iv)[2], unsigned max)
{
    if (max == 0) {
        return 0;
    }
    const double lo0 = (double)b0 - RD_SB_TEX_MARGIN, hi0 = (double)b1 + 1.0 + RD_SB_TEX_MARGIN;
    const double umin = ua < ub ? ua : ub, umax = ua < ub ? ub : ua;
    const double xmin = xa < xb ? xa : xb, xmax = xa < xb ? xb : xa;
    const int32_t s0 = (int32_t)floor(xmin) - 1, s1 = (int32_t)ceil(xmax) + 1;
    if (repeat && (lo0 <= 0.0 || hi0 >= (double)size || umin < 0.0 || umax > (double)size)) {
        /* rd_sb_map_axis's copies, each its own interval (not their hull);
         * more than max of them: their hull, as rd_sb_map_axis */
        const double sz = (double)size;
        const double n0 = sz > 0.0 ? floor((umin - hi0) / sz) : 0.0,
                     n1 = sz > 0.0 ? ceil((umax - lo0) / sz) : 0.0;
        if (sz <= 0.0 || n1 - n0 > (double)RD_SB_WRAP_COPIES) {
            iv[0][0] = s0;
            iv[0][1] = s1;
            return 1;
        }
        unsigned k = 0;
        bool over = false;
        int32_t e0 = 0, e1 = 0;
        for (double n = n0; n <= n1; n += 1.0) {
            int32_t c0, c1;
            if (!mapRange(xa, xb, ua, ub, lo0 + n * sz, hi0 + n * sz, s0, s1, &c0, &c1)) {
                continue;
            }
            e0 = k == 0 && !over ? c0 : (c0 < e0 ? c0 : e0);
            e1 = k == 0 && !over ? c1 : (c1 > e1 ? c1 : e1);
            if (k < max) {
                iv[k][0] = c0;
                iv[k][1] = c1;
                k++;
            } else {
                over = true;
            }
        }
        if (over) {
            iv[0][0] = e0;
            iv[0][1] = e1;
            return 1;
        }
        return k;
    }
    int32_t d0, d1;
    if (!rd_sb_map_axis(xa, xb, ua, ub, b0, b1, size, repeat, &d0, &d1)) {
        return 0;
    }
    iv[0][0] = d0;
    iv[0][1] = d1;
    return 1;
}

unsigned rd_sb_map_sprite_n(const RdScreenVtx *a, const RdScreenVtx *b, float uOff, float vOff,
                            int32_t ox16, int32_t oy16, const RdSbBox *src, uint32_t sw,
                            uint32_t sh, bool repS, bool repT, RdSbBox *out, unsigned max)
{
    if (src->empty || max == 0) {
        return 0;
    }
    const float xa = (float)(clamp16(a->x) - ox16) / 16.0f,
                xb = (float)(clamp16(b->x) - ox16) / 16.0f;
    const float ya = (float)(clamp16(a->y) - oy16) / 16.0f,
                yb = (float)(clamp16(b->y) - oy16) / 16.0f;
    const float ua = a->s / 16.0f + uOff, ub = b->s / 16.0f + uOff;
    const float va = a->t / 16.0f + vOff, vb = b->t / 16.0f + vOff;
    int32_t ix[RD_SB_WRAP_COPIES + 2][2], iy[RD_SB_WRAP_COPIES + 2][2];
    const unsigned nx =
        rd_sb_map_axis_n(xa, xb, ua, ub, src->x0, src->x1, sw, repS, ix, RD_SB_WRAP_COPIES + 2);
    const unsigned ny =
        rd_sb_map_axis_n(ya, yb, va, vb, src->y0, src->y1, sh, repT, iy, RD_SB_WRAP_COPIES + 2);
    if (nx * ny > max) {
        /* their hull, one box (rd_sb_map_sprite's) */
        out[0] = rd_sb_map_sprite(a, b, uOff, vOff, ox16, oy16, src, sw, sh, repS, repT);
        return out[0].empty ? 0u : 1u;
    }
    unsigned k = 0;
    for (unsigned j = 0; j < ny; j++) {
        for (unsigned i = 0; i < nx; i++) {
            out[k++] = (RdSbBox){ix[i][0], iy[j][0], ix[i][1], iy[j][1], 0};
        }
    }
    return k;
}

RdSbBox rd_sb_map_sprite(const RdScreenVtx *a, const RdScreenVtx *b, float uOff, float vOff,
                         int32_t ox16, int32_t oy16, const RdSbBox *src, uint32_t sw, uint32_t sh,
                         bool repS, bool repT)
{
    RdSbBox out = {0, 0, 0, 0, 1};
    if (src->empty) {
        return out;
    }
    const float xa = (float)(clamp16(a->x) - ox16) / 16.0f,
                xb = (float)(clamp16(b->x) - ox16) / 16.0f;
    const float ya = (float)(clamp16(a->y) - oy16) / 16.0f,
                yb = (float)(clamp16(b->y) - oy16) / 16.0f;
    const float ua = a->s / 16.0f + uOff, ub = b->s / 16.0f + uOff;
    const float va = a->t / 16.0f + vOff, vb = b->t / 16.0f + vOff;
    if (!rd_sb_map_axis(xa, xb, ua, ub, src->x0, src->x1, sw, repS, &out.x0, &out.x1) ||
        !rd_sb_map_axis(ya, yb, va, vb, src->y0, src->y1, sh, repT, &out.y0, &out.y1)) {
        return out;
    }
    out.empty = 0;
    return out;
}

bool rd_sb_covers(const RdScreenVtx *a, const RdScreenVtx *b, int32_t ox16, int32_t oy16,
                  uint32_t w, uint32_t h)
{
    const int32_t x0 = (a->x < b->x ? a->x : b->x) - ox16, x1 = (a->x < b->x ? b->x : a->x) - ox16;
    const int32_t y0 = (a->y < b->y ? a->y : b->y) - oy16, y1 = (a->y < b->y ? b->y : a->y) - oy16;
    return ceilDiv16(x0) <= 0 && ceilDiv16(x1) - 1 >= (int32_t)w - 1 && ceilDiv16(y0) <= 0 &&
           ceilDiv16(y1) - 1 >= (int32_t)h - 1;
}

/* ------------------------------------------------------------ the scan */

enum { ROLE_NONE, ROLE_RESOLVE, ROLE_LEVEL, ROLE_COMPOSITE, ROLE_WHOLE };

#define SB_ROLES 48
#define SB_CANDS 8
#define SB_CHAIN 16
#define SB_MADE 16

static struct {
    int env; /* ICO_RD_SHADOW_BOX: 0 off, else on */

    struct {
        uint32_t ord, src, prod;
        uint8_t role, why;
        /* a level or composite: its source's largest alpha (rd_date_one.h:
         * the count's 0x80, a level's by its own vertices) and its own
         * vertices' largest alpha */
        uint16_t level, vertex;
    } role[SB_ROLES];

    unsigned nRole;
    bool roleFull;

    struct {
        uint32_t target, ord;
        uint16_t lmax; /* the largest alpha it holds (rd_date_one.h) */
    } cand[SB_CANDS];

    unsigned nCand;
    uint32_t chain[SB_CHAIN];
    unsigned nChain;
} s_scan = {.env = 1};

/* the replay's state: the count's window, the sources' boxes, the screen
 * draw between its two hooks */
static struct {
    uint32_t winReplay, winColor, gsW, gsH;
    bool winBad;
    RdSbExtent ext;
    /* the vertices' extent alongside, and whether ext is the clipped
     * triangles' (rd__shadow_box_clip_mode at the reset) */
    RdSbExtent extVtx;
    uint8_t clip; /* 0 off, 1 on, 2 the sabotage (rd__shadow_box_clip_env) */
    bool stashBoxed;
    RdSbBox stashBox;
    uint8_t stashWhy;
    uint32_t madeReplay;

    struct {
        uint32_t target, ord;
        RdSbBox box;
        uint8_t why; /* RD_SB_WHY_COUNT: the box holds */
    } made[SB_MADE];

    unsigned nMade;
    /* doScreen between rd__shadow_box_screen and rd__shadow_box_drawn */
    uint32_t qOrd;
    uint8_t qRole, qWhy;
    uint32_t qDst;
    RdSbBox qBox;
    bool said, saidEmpty;
    uint32_t refusals;
    /* the composite at compOrd - 1 of replay compReplay: its largest As
     * (rd__shadow_box_comp_alpha); brightReplay - 1: a replay in which a
     * level or composite was replayed brighter than the scan read */
    uint32_t compReplay, compOrd, compHi, brightReplay;
} s_rep;

static void candDrop(uint32_t target)
{
    for (unsigned i = 0; i < s_scan.nCand; i++) {
        if (s_scan.cand[i].target == target) {
            s_scan.cand[i] = s_scan.cand[--s_scan.nCand];
            return;
        }
    }
}

static bool candFind(uint32_t target, uint32_t *ord, uint16_t *lmax)
{
    for (unsigned i = 0; i < s_scan.nCand; i++) {
        if (s_scan.cand[i].target == target) {
            *ord = s_scan.cand[i].ord;
            *lmax = s_scan.cand[i].lmax;
            return true;
        }
    }
    return false;
}

static void candAdd(uint32_t target, uint32_t ord, uint16_t lmax)
{
    candDrop(target);
    if (s_scan.nCand < SB_CANDS) {
        s_scan.cand[s_scan.nCand].target = target;
        s_scan.cand[s_scan.nCand].ord = ord;
        s_scan.cand[s_scan.nCand].lmax = lmax;
        s_scan.nCand++;
    }
    for (unsigned i = 0; i < s_scan.nChain; i++) {
        if (s_scan.chain[i] == target) {
            return;
        }
    }
    if (s_scan.nChain < SB_CHAIN) {
        s_scan.chain[s_scan.nChain++] = target;
    }
}

static bool inChain(uint32_t target)
{
    for (unsigned i = 0; i < s_scan.nChain; i++) {
        if (s_scan.chain[i] == target) {
            return true;
        }
    }
    return false;
}

static void roleAdd(uint32_t ord, uint8_t role, uint32_t src, uint32_t prod, uint8_t why,
                    uint16_t level, uint16_t vertex)
{
    if (s_scan.nRole >= SB_ROLES) {
        s_scan.roleFull = true; /* the rest: no role, drawn as they are */
        return;
    }
    s_scan.role[s_scan.nRole].ord = ord;
    s_scan.role[s_scan.nRole].role = role;
    s_scan.role[s_scan.nRole].src = src;
    s_scan.role[s_scan.nRole].prod = prod;
    s_scan.role[s_scan.nRole].why = why;
    s_scan.role[s_scan.nRole].level = level;
    s_scan.role[s_scan.nRole].vertex = vertex;
    s_scan.nRole++;
}

int rd__shadow_box_role(uint32_t ord, uint32_t *src)
{
    for (unsigned i = 0; i < s_scan.nRole; i++) {
        if (s_scan.role[i].ord == ord) {
            if (src) {
                *src = s_scan.role[i].src;
            }
            return s_scan.role[i].role;
        }
    }
    return ROLE_NONE;
}

/* the empty composites' switch (ICO_RD_EMPTY_SKIP=0|1, the tests only):
 * on on every device (fewer passes and draws of the kinds drawn today) */
#define RD_EMPTY_SKIP_DEFAULT 1

static int s_emptyForce = -1; /* rd__shadow_box_empty_force: -1 the switch's own */

void rd__shadow_box_empty_force(int mode)
{
    s_emptyForce = mode < 0 ? -1 : mode != 0;
}

int rd__shadow_box_empty_mode(void)
{
    static int s_env = -1;
    if (s_emptyForce >= 0) {
        return s_emptyForce;
    }
    if (s_env < 0) {
        const char *e = getenv("ICO_RD_EMPTY_SKIP");
        s_env = e && strcmp(e, "0") == 0 ? 0 : e && strcmp(e, "1") == 0 ? 1 : RD_EMPTY_SKIP_DEFAULT;
    }
    return s_env;
}

/* the bench's variant (rd__shadow_box_bench_force): 1 the box off, -1 the
 * environment's */
static int s_boxBench = -1;

void rd__shadow_box_bench_force(int off)
{
    s_boxBench = off < 0 ? -1 : (off ? 1 : 0);
}

bool rd__shadow_box_scan_begin(const RdFrame *f)
{
    const char *e = getenv("ICO_RD_SHADOW_BOX");
    s_scan.env = (e && strcmp(e, "0") == 0) || s_boxBench == 1 ? 0 : 1;
    s_scan.nRole = s_scan.nCand = s_scan.nChain = 0;
    s_scan.roleFull = false;
    rd__date_one_scan_begin(f); /* rd_date_one.c reads the composites found here */
    static int s_said = -1;
    const int skip = s_scan.env ? rd__shadow_box_empty_mode() : 0;
    ico_attempt_decide_empty_skip(s_scan.env, skip); /* the attempt ledger's row */
    if (s_said != skip) {
        s_said = skip;
        rd__log("shadows: empty composites: %s",
                skip ? "on: a composite whose level the volumes' box leaves empty draws nothing "
                       "and is skipped with its DATE snapshot or stencil set-up (the same picture)"
                : s_scan.env ? "off (ICO_RD_EMPTY_SKIP=0)"
                             : "off (ICO_RD_SHADOW_BOX=0: no box)");
    }
    return true;
}

void rd__shadow_box_scan_end(void)
{
    s_scan.nCand = 0;
}

/* the largest vertex alpha of a screen command's payload (255 when its
 * vertices are not all in the payload) */
static uint16_t payloadAlpha(const RdFrame *f, const RdCmd *c)
{
    const uint32_t n = c->u[1];
    if (n == 0 || (uint64_t)c->u[0] + (uint64_t)n * sizeof(RdScreenVtx) > f->payloadSize) {
        return 255;
    }
    const RdScreenVtx *v = (const RdScreenVtx *)(f->payload + c->u[0]);
    uint16_t m = 0;
    for (uint32_t i = 0; i < n; i++) {
        m = v[i].rgba[3] > m ? v[i].rgba[3] : m;
    }
    return m;
}

/* the target a draw samples through its RGBA view, RGBA32 texels; else 0 */
static uint32_t rgbaSource(const RdStateBlock *st)
{
    if (!st->ds.texEnabled) {
        return 0;
    }
    const RdTexRec *t = rd__tex_rec(st->tex);
    if (!t || t->kind != RD_TEXKIND_TARGET || t->view != RD_VIEW_RGBA ||
        t->src != RD_TEXSRC_RGBA32) {
        return 0;
    }
    return t->target;
}

/* the sampled texel's alpha 0 is the sampled colour's alpha 0: TCC 1,
 * MODULATE ((At Av) >> 7) or DECAL (At); a sprite of uvFixed UVs, not the
 * mirrored UI, not AA1, not drawn through the frame camera or its ST shift
 * (rd_interp.c moves those on the CPU too, but the rule stays narrow) */
static bool spriteFormOk(const RdStateBlock *st, const RdCmd *c)
{
    return c->b[0] == RD_PRIM_SPRITES && c->b[2] != 0 && c->b[1] != RD_SPACE_UI && c->u[1] >= 2 &&
           c->b[4] == 0 && c->b[5] == 0 && (c->u[1] & 1u) == 0 && !st->aa1 &&
           st->ds.tcc == RD_TCC_RGBA && st->ds.texFn <= RD_TEXFN_DECAL;
}

/* a level: every channel of every pixel of its target written from the
 * source alone (no blend, FBA 0, all four channels, no alpha test, no DATE,
 * no Z test), one sprite over the whole of a target at scale 1 */
static bool levelForm(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, uint32_t src)
{
    const RdDrawState *d = &st->ds;
    const RdTargetRec *t = rd__target_rec(st->color);
    if (!spriteFormOk(st, c) || c->u[1] != 2 || d->abe || d->fba || d->colorMask != 0xF ||
        (d->test.ate && d->test.atst != RD_ATST_ALWAYS) || d->test.date != RD_DATE_OFF ||
        (d->test.zte && d->test.ztst != RD_ZTST_ALWAYS) || !t || st->color == src ||
        t->tw != t->w || t->th != t->h) {
        return false;
    }
    if ((uint64_t)c->u[0] + 2u * sizeof(RdScreenVtx) > f->payloadSize) {
        return false;
    }
    const RdScreenVtx *v = (const RdScreenVtx *)(f->payload + c->u[0]);
    const int32_t ox16 = 16 * (2048 - (int32_t)(st->gsW >> 1));
    const int32_t oy16 = 16 * (2048 - (int32_t)(st->gsH >> 1));
    return rd_sb_covers(&v[0], &v[1], ox16, oy16, t->w, t->h);
}

/* a composite: a fragment whose As is 0 fails the alpha test and keeps
 * the destination (AFAIL KEEP), with no Z write */
static bool compositeForm(const RdCmd *c, const RdStateBlock *st)
{
    const RdTestState *t = &st->ds.test;
    const bool killsZero =
        t->atst == RD_ATST_GREATER ||
        ((t->atst == RD_ATST_GEQUAL || t->atst == RD_ATST_EQUAL) && t->aref > 0) ||
        (t->atst == RD_ATST_NOTEQUAL && t->aref == 0);
    return spriteFormOk(st, c) && t->ate && killsZero && t->afail == RD_AFAIL_KEEP &&
           st->ds.zwrite == RD_ZWRITE_OFF;
}

static void boxScanCmd(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, bool state,
                       uint32_t ord)
{
    if (state) {
        return;
    }
    switch (c->type) {
    case RDC_NOP:
        return;
    case RDC_SHADOW_RESOLVE:
        /* the count: 0x80 or 0 a texel on every path (rd_shadow_one.c's
         * table, the seven draws' A pass; the box reduce averages them) */
        candAdd(st->color, ord, 0x80);
        roleAdd(ord, ROLE_RESOLVE, st->color, ord, RD_SB_WHY_COUNT, 0x80, 0);
        return;
    case RDC_SHADOW_RESET:
    case RDC_SHADOW_STRIP:
        candDrop(st->color);
        return;
    case RDC_CLEAR:
        candDrop(c->u[0]);
        return;
    case RDC_MESH:
    case RDC_SKINNED:
    case RDC_GRID:
    case RDC_PARTICLES:
        candDrop(st->color);
        return;
    case RDC_SCREEN:
        break;
    default:
        s_scan.nCand = 0; /* a copy, a post sprite, an exact blend, the unknown */
        return;
    }
    const uint32_t src = rgbaSource(st);
    uint32_t prod = 0;
    uint16_t lmax = 255;
    if (src && candFind(src, &prod, &lmax)) {
        const uint16_t va = payloadAlpha(f, c);
        if (levelForm(f, c, st, src)) {
            roleAdd(ord, ROLE_LEVEL, src, prod, RD_SB_WHY_COUNT, lmax, va);
            /* the level: a source from here, its alpha at most its source's
             * through its own vertex alpha (the filters are convex) */
            candAdd(st->color, ord,
                    (uint16_t)rd_date_one_alpha(lmax, va, st->ds.texFn == RD_TEXFN_DECAL));
            return;
        }
        roleAdd(ord, compositeForm(c, st) ? ROLE_COMPOSITE : ROLE_WHOLE, src, prod, RD_SB_WHY_FORM,
                lmax, va);
    } else if (src && inChain(src)) {
        roleAdd(ord, ROLE_WHOLE, src, 0, RD_SB_WHY_CHAIN, 255, 255);
    }
    candDrop(st->color); /* another write to a source's target */
}

void rd__shadow_box_scan_cmd(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, bool state,
                             uint32_t ord)
{
    const unsigned before = s_scan.nRole;
    boxScanCmd(f, c, st, state, ord);
    /* one DATE set-up for the composites (rd_date_one.c): every command, the
     * composites with their level's and their own vertices' largest alpha */
    const bool composite =
        s_scan.nRole > before && s_scan.role[s_scan.nRole - 1].role == ROLE_COMPOSITE;
    rd__date_one_scan_cmd(c, st, state, ord, composite,
                          composite ? s_scan.role[s_scan.nRole - 1].level : 255u,
                          composite ? s_scan.role[s_scan.nRole - 1].vertex : 255u);
}

/* ----------------------------------------------------------- the replay */

static void madeReset(void)
{
    if (s_rep.madeReplay != g_rd.replayCounter) {
        s_rep.madeReplay = g_rd.replayCounter;
        s_rep.nMade = 0;
    }
}

static void madeAdd(uint32_t target, RdSbBox box, uint8_t why)
{
    madeReset();
    for (unsigned i = 0; i < s_rep.nMade; i++) {
        if (s_rep.made[i].target == target) {
            s_rep.made[i] = s_rep.made[--s_rep.nMade];
            break;
        }
    }
    if (s_rep.nMade < SB_MADE) {
        s_rep.made[s_rep.nMade].target = target;
        s_rep.made[s_rep.nMade].ord = g_rdStoreOrd;
        s_rep.made[s_rep.nMade].box = box;
        s_rep.made[s_rep.nMade].why = why;
        s_rep.nMade++;
    }
}

/* the source's box as its producer at ordinal prod drew it this replay:
 * RD_SB_WHY_COUNT with *box, else why it holds none */
static uint8_t madeFind(uint32_t target, uint32_t prod, RdSbBox *box)
{
    madeReset();
    for (unsigned i = 0; i < s_rep.nMade; i++) {
        if (s_rep.made[i].target == target && s_rep.made[i].ord == prod) {
            *box = s_rep.made[i].box;
            return s_rep.made[i].why;
        }
    }
    return RD_SB_WHY_CHAIN;
}

static const char *whyWords(int why)
{
    switch (why) {
    case RD_SB_WHY_OFF:
        return "ICO_RD_SHADOW_BOX=0";
    case RD_SB_WHY_SEVEN:
        return "the count by the seven draws";
    case RD_SB_WHY_MSAA:
        return "the count in the MSAA epoch";
    case RD_SB_WHY_WINDOW:
        return "no reset this replay, strips of another size or a scale under 1";
    case RD_SB_WHY_CHAIN:
        return "the source holds no box (written since, or not drawn)";
    case RD_SB_WHY_FORM:
        return "the draw's form (alpha test, TCC, TFX, Z write, STQ, prim)";
    default:
        return "?";
    }
}

static void whole(uint8_t why)
{
    if (why >= RD_SB_WHY_COUNT) {
        return;
    }
    g_rdPerf.shadowBoxWhy[why]++;
    if (why == RD_SB_WHY_OFF) {
        return;
    }
    s_rep.refusals++;
    if (s_rep.refusals <= 8u || s_rep.refusals % 100u == 0u) {
        rd__log("shadow box: drawn whole: %s (command %u; %u so far, the first 8 then every 100th)",
                whyWords(why), g_rdStoreOrd, s_rep.refusals);
    }
}

void rd__shadow_box_reset(uint32_t color)
{
    rd__shadow_fine_reset(color); /* the fine levels' chain (rd_shadowres.c) */
    s_rep.winReplay = g_rd.replayCounter;
    s_rep.winColor = color;
    s_rep.winBad = false;
    s_rep.gsW = s_rep.gsH = 0;
    memset(&s_rep.ext, 0, sizeof(s_rep.ext));
    memset(&s_rep.extVtx, 0, sizeof(s_rep.extVtx));
    s_rep.clip = (uint8_t)rd__shadow_box_clip_mode();
    rd__shadow_rects_reset(); /* the triangles' own boxes (rd_shadow_rects.c) */
}

static bool stripWindow(const RdStateBlock *st, int32_t *ox16, int32_t *oy16)
{
    if (s_rep.winReplay != g_rd.replayCounter) {
        return false;
    }
    if (s_rep.gsW == 0) {
        s_rep.gsW = st->gsW;
        s_rep.gsH = st->gsH;
    } else if (s_rep.gsW != st->gsW || s_rep.gsH != st->gsH) {
        s_rep.winBad = true;
    }
    *ox16 = 16 * (2048 - (int32_t)(st->gsW >> 1));
    *oy16 = 16 * (2048 - (int32_t)(st->gsH >> 1));
    return true;
}

/* the triangles clipped to the picture (rd__shadow_box_clip_mode): the
 * bench's variant (-1 the switch's own) and the switch */
static int s_clipForce = -1;

void rd__shadow_box_clip_force(int on)
{
    s_clipForce = on < 0 ? -1 : on != 0;
}

int rd__shadow_box_clip_env(void)
{
    static int s_env = -2;
    if (s_env == -2) {
        const char *e = getenv("ICO_RD_SHADOW_CLIP");
        s_env = e && strcmp(e, "0") == 0          ? 0
                : e && strcmp(e, "1") == 0        ? 1
                : e && strcmp(e, "sabotage") == 0 ? 2
                                                  : -1;
    }
    return s_env;
}

int rd__shadow_box_clip_mode(void)
{
    if (s_clipForce >= 0) {
        return s_clipForce;
    }
    const int e = rd__shadow_box_clip_env();
    return e >= 0 ? e : RD_SB_CLIP_DEFAULT;
}

/* the vertex extent alongside (what the box is without the clip: the 10 s
 * line's and --stats' comparison) and a triangle's clipped corners */
static void extentJoin(RdSbExtent *e, const RdSbExtent *t)
{
    if (!t->any) {
        return;
    }
    if (!e->any) {
        *e = *t;
        return;
    }
    e->minX = t->minX < e->minX ? t->minX : e->minX;
    e->minY = t->minY < e->minY ? t->minY : e->minY;
    e->maxX = t->maxX > e->maxX ? t->maxX : e->maxX;
    e->maxY = t->maxY > e->maxY ? t->maxY : e->maxY;
}

static void stripTri(const int32_t x[3], const int32_t y[3], int32_t ox16, int32_t oy16)
{
    for (int k = 0; k < 3; k++) {
        rd_sb_extent_add(&s_rep.extVtx, x[k], y[k], ox16, oy16);
    }
    /* the triangle's own extent, joined into the count's (the same extent
     * as adding its corners there) and, as its own count box, the shadow
     * rectangles' (rd_shadow_rects.c) */
    RdSbExtent t = {0, 0, 0, 0, 0};
    if (s_rep.clip) {
        (void)rd_sb_extent_add_tri(&t, x, y, ox16, oy16, s_rep.gsW, s_rep.gsH);
    } else {
        for (int k = 0; k < 3; k++) {
            rd_sb_extent_add(&t, x[k], y[k], ox16, oy16);
        }
    }
    extentJoin(&s_rep.ext, &t);
    if (t.any) {
        rd__shadow_rects_tri(rd_sb_count_box(&t, s_rep.gsW, s_rep.gsH), s_rep.gsW, s_rep.gsH);
    }
}

void rd__shadow_box_strip_v(const RdScreenVtx *v, uint32_t n, const RdStateBlock *st)
{
    int32_t ox16, oy16;
    if (!stripWindow(st, &ox16, &oy16)) {
        return;
    }
    /* rd_shadow_tris's lists: the increments' triangles then the
     * decrements', each three vertices a triangle (doShadowStripIn draws
     * them as one list) */
    uint32_t i = 0;
    for (; i + 3u <= n; i += 3u) {
        const int32_t x[3] = {v[i].x, v[i + 1].x, v[i + 2].x};
        const int32_t y[3] = {v[i].y, v[i + 1].y, v[i + 2].y};
        stripTri(x, y, ox16, oy16);
    }
    for (; i < n; i++) {
        rd_sb_extent_add(&s_rep.ext, v[i].x, v[i].y, ox16, oy16);
        rd_sb_extent_add(&s_rep.extVtx, v[i].x, v[i].y, ox16, oy16);
        RdSbExtent t = {0, 0, 0, 0, 0};
        rd_sb_extent_add(&t, v[i].x, v[i].y, ox16, oy16);
        rd__shadow_rects_tri(rd_sb_count_box(&t, s_rep.gsW, s_rep.gsH), s_rep.gsW, s_rep.gsH);
    }
}

void rd__shadow_box_strip_f(const float (*fv)[4], uint32_t n, const RdStateBlock *st)
{
    int32_t ox16, oy16;
    if (n < 3 || !stripWindow(st, &ox16, &oy16)) {
        return;
    }
    for (uint32_t i = 0; i < n; i++) {
        /* (int32_t) as doShadowStripIn converts them */
        const float x = fv[i][0], y = fv[i][1];
        if (!(x > -2.0e9f && x < 2.0e9f && y > -2.0e9f && y < 2.0e9f)) {
            s_rep.winBad = true; /* the conversion's int is not known: the count whole */
            return;
        }
    }
    /* the strip's triangles t, t + 1, t + 2 (doShadowStripIn's) */
    for (uint32_t t = 0; t + 2u < n; t++) {
        const int32_t x[3] = {(int32_t)fv[t][0], (int32_t)fv[t + 1][0], (int32_t)fv[t + 2][0]};
        const int32_t y[3] = {(int32_t)fv[t][1], (int32_t)fv[t + 1][1], (int32_t)fv[t + 2][1]};
        stripTri(x, y, ox16, oy16);
    }
}

static uint64_t boxTexels(RdSbBox b)
{
    return b.empty ? 0u : (uint64_t)(b.x1 - b.x0 + 1) * (uint64_t)(b.y1 - b.y0 + 1);
}

/* the triangles clipped to the picture: this count's box against the
 * vertices' (the 10 s line, --stats) */
static struct {
    uint64_t counts, smaller, texels, vtxTexels; /* since the last line */
    uint32_t lastTexels, lastVtxTexels, lastOn;  /* the last count (--stats) */
} s_clip;

static void clipCount(const RdTargetRec *tc)
{
    const uint64_t a = boxTexels(s_rep.stashBox);
    const uint64_t b = boxTexels(rd_sb_count_box(&s_rep.extVtx, tc->w, tc->h));
    s_clip.lastTexels = (uint32_t)a;
    s_clip.lastVtxTexels = (uint32_t)b;
    s_clip.lastOn = s_rep.clip;
    if (s_rep.stashBox.empty) {
        s_clip.lastTexels = 0;
    }
    if (!s_rep.clip) {
        return;
    }
    __atomic_add_fetch(&s_clip.counts, 1u, __ATOMIC_RELAXED);
    __atomic_add_fetch(&s_clip.smaller, a < b ? 1u : 0u, __ATOMIC_RELAXED);
    __atomic_add_fetch(&s_clip.texels, a, __ATOMIC_RELAXED);
    __atomic_add_fetch(&s_clip.vtxTexels, b, __ATOMIC_RELAXED);
    static bool s_said;
    if (a < b && !s_said) {
        s_said = true;
        rd__log("shadow box: the count's box from the volumes' triangles clipped to the picture, "
                "%u of the vertices' %u GS pixels (%d..%d x %d..%d), frame %u (the same bytes; "
                "reported once)",
                (unsigned)a, (unsigned)b, s_rep.stashBox.x0, s_rep.stashBox.x1, s_rep.stashBox.y0,
                s_rep.stashBox.y1, g_rd.replayCounter);
    }
}

bool rd__shadow_box_count_area(const RdTargetRec *tc, RhiRect *sc)
{
    s_rep.stashBoxed = false;
    s_rep.stashWhy = RD_SB_WHY_WINDOW;
    if (!s_scan.env) {
        s_rep.stashWhy = RD_SB_WHY_OFF;
        return false;
    }
    const RdTargetRec *w = rd__target_rec(s_rep.winColor);
    if (s_rep.winReplay != g_rd.replayCounter || w != tc || s_rep.winBad ||
        (s_rep.ext.any && (s_rep.gsW != tc->w || s_rep.gsH != tc->h)) || tc->sx < 1.0f ||
        tc->sy < 1.0f) {
        return false;
    }
    s_rep.stashBox = rd_sb_count_box(&s_rep.ext, tc->w, tc->h);
    if (s_rep.clip == 2 && !s_rep.stashBox.empty) {
        /* the sabotage (rd_shadow_clip_sabotage): the box cut at the
         * target's middle column, so a count across it loses its left */
        const int32_t mid = (int32_t)(tc->w / 2u);
        s_rep.stashBox.x0 = s_rep.stashBox.x0 < mid ? mid : s_rep.stashBox.x0;
        s_rep.stashBox.empty = s_rep.stashBox.x0 > s_rep.stashBox.x1;
    }
    s_rep.stashBoxed = true;
    clipCount(tc);
    /* the volumes' rectangles inside the box (rd_shadow_rects.c) */
    (void)rd__shadow_rects_count_set(s_rep.stashBox, tc->w, tc->h);
    *sc = s_rep.stashBox.empty ? (RhiRect){0, 0, 0, 0}
                               : (RhiRect){s_rep.stashBox.x0, s_rep.stashBox.y0,
                                           (uint32_t)(s_rep.stashBox.x1 - s_rep.stashBox.x0 + 1),
                                           (uint32_t)(s_rep.stashBox.y1 - s_rep.stashBox.y0 + 1)};
    return true;
}

void rd__shadow_box_count_done(uint32_t color)
{
    if (s_rep.stashBoxed) {
        /* the levels' and composites' box cut to the last measured box
         * where that pricing unit is on (rd_comp_box.c; not exact) */
        RdSbBox made = s_rep.stashBox;
        const RdTargetRec *ct = rd__target_rec(color);
        if (ct) {
            (void)rd__comp_box_cut(&made, ct->w, ct->h);
        }
        madeAdd(color, made, RD_SB_WHY_COUNT);
        g_rdPerf.shadowBoxCounts++;
        RdSbBox r[RD_SRECT_MAX];
        RhiRect sc[RD_SRECT_MAX];
        const unsigned n = rd__shadow_rects_count_scissors(sc);
        for (unsigned i = 0; i < n; i++) {
            r[i] = (RdSbBox){sc[i].x, sc[i].y, sc[i].x + (int32_t)sc[i].w - 1,
                             sc[i].y + (int32_t)sc[i].h - 1, 0};
        }
        rd__shadow_rects_made(color, g_rdStoreOrd, r, n);
    } else {
        madeAdd(color, (RdSbBox){0, 0, 0, 0, 1}, s_rep.stashWhy);
        rd__shadow_rects_made(color, g_rdStoreOrd, NULL, 0);
        whole(s_rep.stashWhy);
    }
    s_rep.stashBoxed = false;
}

void rd__shadow_box_count_whole(uint32_t color, bool msaa)
{
    const uint8_t why = !s_scan.env ? RD_SB_WHY_OFF : msaa ? RD_SB_WHY_MSAA : RD_SB_WHY_SEVEN;
    rd__shadow_fine_count_full(color); /* the seven draws' count is at its full size */
    madeAdd(color, (RdSbBox){0, 0, 0, 0, 1}, why);
    rd__shadow_rects_made(color, g_rdStoreOrd, NULL, 0);
    whole(why);
}

/* the box a sprite command's actual vertices take from the source */
static RdSbBox sprites(const RdStateBlock *st, const RdScreenVtx *v, uint32_t n, uint32_t src,
                       const RdSbBox *sb)
{
    const RdTargetRec *ts = rd__target_rec(src);
    RdSbBox out = {0, 0, 0, 0, 1};
    if (!ts || ts->w == 0 || ts->h == 0) {
        return (RdSbBox){-100000, -100000, 100000, 100000, 0}; /* unknown: everything */
    }
    const int32_t ox16 = 16 * (2048 - (int32_t)(st->gsW >> 1));
    const int32_t oy16 = 16 * (2048 - (int32_t)(st->gsH >> 1));
    const float uOff = st->uvOffset[0] * (float)ts->w, vOff = st->uvOffset[1] * (float)ts->h;
    for (uint32_t i = 0; i + 1 < n; i += 2) {
        out = rd_sb_union(out, rd_sb_map_sprite(&v[i], &v[i + 1], uOff, vOff, ox16, oy16, sb, ts->w,
                                                ts->h, st->ds.wrap.s == RD_WRAP_REPEAT,
                                                st->ds.wrap.t == RD_WRAP_REPEAT));
    }
    return out;
}

/* sprites() over the source's rectangles in[0..nin), each copy of a
 * repeated axis its own box (rd_sb_map_sprite_n), clipped to the dw x dh
 * destination, at most max into out; false when they do not fit or the
 * source's size is not known (the caller keeps the box alone) */
static bool spritesN(const RdStateBlock *st, const RdScreenVtx *v, uint32_t n, uint32_t src,
                     const RdSbBox *in, unsigned nin, uint32_t dw, uint32_t dh, RdSbBox *out,
                     unsigned max, unsigned *nout)
{
    const RdTargetRec *ts = rd__target_rec(src);
    *nout = 0;
    if (!ts || ts->w == 0 || ts->h == 0) {
        return false;
    }
    const int32_t ox16 = 16 * (2048 - (int32_t)(st->gsW >> 1));
    const int32_t oy16 = 16 * (2048 - (int32_t)(st->gsH >> 1));
    const float uOff = st->uvOffset[0] * (float)ts->w, vOff = st->uvOffset[1] * (float)ts->h;
    RdSbBox m[(RD_SB_WRAP_COPIES + 2) * (RD_SB_WRAP_COPIES + 2)];
    unsigned k = 0;
    for (uint32_t i = 0; i + 1 < n; i += 2) {
        for (unsigned j = 0; j < nin; j++) {
            const unsigned nm =
                rd_sb_map_sprite_n(&v[i], &v[i + 1], uOff, vOff, ox16, oy16, &in[j], ts->w, ts->h,
                                   st->ds.wrap.s == RD_WRAP_REPEAT, st->ds.wrap.t == RD_WRAP_REPEAT,
                                   m, (unsigned)(sizeof(m) / sizeof(m[0])));
            for (unsigned q = 0; q < nm; q++) {
                const RdSbBox b = rd_sb_clip(m[q], dw, dh);
                if (b.empty) {
                    continue;
                }
                if (k >= max) {
                    return false;
                }
                out[k++] = b;
            }
        }
    }
    *nout = k;
    return true;
}

/* a level's or composite's rectangles from its source's (rd_shadow_rects.c),
 * where the rectangles are on and the source holds some this replay: a
 * level's kept until it is drawn, a composite's bands for doScreen */
static void rectsOf(const RdStateBlock *st, const RdScreenVtx *v, uint32_t n, uint32_t src,
                    uint32_t prod, int role, const RdTargetRec *tc)
{
    static RdSbBox in[RD_SRECT_SET], out[4 * RD_SRECT_SET];
    unsigned nin = rd__shadow_rects_on() ? rd__shadow_rects_find(src, prod, in) : 0u, nout = 0;
    const bool ok = nin && spritesN(st, v, n, src, in, nin, tc->w, tc->h, out,
                                    role == ROLE_LEVEL ? RD_SRECT_SET : 4 * RD_SRECT_SET, &nout);
    if (role == ROLE_LEVEL) {
        if (ok && nout == 0) {
            /* every rectangle maps outside the level: nothing in it */
            rd__shadow_rects_level_set(NULL, 0);
            return;
        }
        if (!ok && nin) {
            /* more than a level keeps: their hull (the level's box) */
            rd__shadow_rects_level_set(&s_rep.qBox, s_rep.qBox.empty ? 0u : 1u);
            return;
        }
        rd__shadow_rects_level_set(ok ? out : NULL, ok ? nout : 0u);
        return;
    }
    if (!ok) {
        rd__shadow_rects_comp_set(NULL, 0, s_rep.qBox, tc->w, tc->h);
        return;
    }
    rd__shadow_rects_comp_set(out, nout, s_rep.qBox, tc->w, tc->h);
}

bool rd__shadow_box_screen(const RdStateBlock *st, const RdCmd *c, const RdScreenVtx *v, uint32_t n,
                           RhiRect *rect)
{
    /* above 1x a level sprite is drawn at the scene's scale too,
     * before this draw's pass (rd_shadowres.c) */
    rd__shadow_fine_screen(st, c, v, n);
    s_rep.qRole = ROLE_NONE;
    s_rep.qOrd = g_rdStoreOrd;
    uint32_t src = 0;
    const int role = rd__shadow_box_role(g_rdStoreOrd, &src);
    if (role != ROLE_LEVEL && role != ROLE_COMPOSITE) {
        if (role == ROLE_WHOLE) {
            for (unsigned i = 0; i < s_scan.nRole; i++) {
                if (s_scan.role[i].ord == g_rdStoreOrd) {
                    whole(s_scan.env ? s_scan.role[i].why : RD_SB_WHY_OFF);
                }
            }
        }
        return false;
    }
    uint32_t prod = 0;
    uint16_t scanned = 255, level = 255;
    for (unsigned i = 0; i < s_scan.nRole; i++) {
        if (s_scan.role[i].ord == g_rdStoreOrd) {
            prod = s_scan.role[i].prod;
            scanned = s_scan.role[i].vertex;
            level = s_scan.role[i].level;
        }
    }
    /* the vertices replayed (a keep frame's held ones, rd_layer.c) brighter
     * than the payload the scan read: the DATE set-ups stay their own */
    for (uint32_t i = 0; i < n; i++) {
        if (v[i].rgba[3] > scanned) {
            rd__date_one_replay_bad();
            s_rep.brightReplay = g_rd.replayCounter + 1u;
            break;
        }
    }
    /* a composite's largest As, the bound rd_date_one.h states (its level's
     * largest alpha times its vertices' largest, >> 7 rounded up, or the
     * level's under DECAL), for the one-pass blend (rd_onepass_comp.c); 255
     * once a level or composite of this replay came brighter than the scan
     * read (the level's bound no longer holds) */
    if (role == ROLE_COMPOSITE) {
        s_rep.compReplay = g_rd.replayCounter;
        s_rep.compOrd = g_rdStoreOrd + 1u;
        s_rep.compHi = s_rep.brightReplay == g_rd.replayCounter + 1u
                           ? 255u
                           : rd_date_one_alpha(level, scanned, st->ds.texFn == RD_TEXFN_DECAL);
    }
    RdSbBox sb = {0, 0, 0, 0, 1};
    uint8_t why = !s_scan.env ? RD_SB_WHY_OFF : madeFind(src, prod, &sb);
    const RdTargetRec *tc = rd__target_rec(st->color);
    if (why == RD_SB_WHY_COUNT && (!tc || tc->sx < 1.0f || tc->sy < 1.0f)) {
        why = RD_SB_WHY_FORM;
    }
    s_rep.qRole = (uint8_t)role;
    s_rep.qDst = st->color;
    s_rep.qWhy = why;
    if (role == ROLE_LEVEL) {
        /* drawn whole; its box is kept once it is drawn (rd__shadow_box_drawn) */
        if (why == RD_SB_WHY_COUNT) {
            const int32_t ox16 = 16 * (2048 - (int32_t)(st->gsW >> 1));
            const int32_t oy16 = 16 * (2048 - (int32_t)(st->gsH >> 1));
            if (n != 2 || !rd_sb_covers(&v[0], &v[1], ox16, oy16, tc->w, tc->h)) {
                s_rep.qWhy = RD_SB_WHY_FORM; /* the replayed vertices no longer cover it */
            } else {
                s_rep.qBox = rd_sb_clip(sprites(st, v, n, src, &sb), tc->w, tc->h);
                rectsOf(st, v, n, src, prod, ROLE_LEVEL, tc);
            }
        }
        return false;
    }
    if (why != RD_SB_WHY_COUNT) {
        whole(why);
        s_rep.qRole = ROLE_NONE;
        return false;
    }
    (void)c;
    s_rep.qBox = rd_sb_clip(sprites(st, v, n, src, &sb), tc->w, tc->h);
    rectsOf(st, v, n, src, prod, ROLE_COMPOSITE, tc);
    if (s_rep.qBox.empty || !rd__gs_rect_texels(tc, s_rep.qBox.x0, s_rep.qBox.y0, s_rep.qBox.x1,
                                                s_rep.qBox.y1, 0, rect)) {
        *rect = (RhiRect){0, 0, 0, 0};
    }
    if (!s_rep.said) {
        s_rep.said = true;
        rd__log("shadow box: on: the shadow count and its composites drawn over the volumes' box "
                "(the first: command %u, GS pixels %d..%d x %d..%d of %ux%u); the same bytes "
                "(reported once)",
                g_rdStoreOrd, s_rep.qBox.x0, s_rep.qBox.x1, s_rep.qBox.y0, s_rep.qBox.y1, tc->w,
                tc->h);
    }
    return true;
}

bool rd__shadow_box_comp_alpha(uint32_t *hi)
{
    if (s_rep.compReplay != g_rd.replayCounter || s_rep.compOrd != g_rdStoreOrd + 1u) {
        return false;
    }
    *hi = s_rep.compHi;
    return true;
}

bool rd__shadow_box_composite(uint32_t *src)
{
    if (s_rep.qOrd != g_rdStoreOrd || s_rep.qRole != ROLE_COMPOSITE || s_rep.qBox.empty) {
        return false;
    }
    return rd__shadow_box_role(g_rdStoreOrd, src) == ROLE_COMPOSITE;
}

unsigned rd__shadow_box_composite_sources(uint32_t fromOrd, uint32_t *out, unsigned max)
{
    unsigned n = 0;
    for (unsigned i = 0; i < s_scan.nRole && n < max; i++) {
        if (s_scan.role[i].role != ROLE_COMPOSITE || s_scan.role[i].ord < fromOrd) {
            continue;
        }
        RdSbBox b;
        if (madeFind(s_scan.role[i].src, s_scan.role[i].prod, &b) != RD_SB_WHY_COUNT) {
            continue;
        }
        bool seen = false;
        for (unsigned k = 0; k < n; k++) {
            seen = seen || out[k] == s_scan.role[i].src;
        }
        if (!seen) {
            out[n++] = s_scan.role[i].src;
        }
    }
    return n;
}

bool rd__shadow_box_empty_skip(const RdStateBlock *st)
{
    if (!s_scan.env || rd__shadow_box_empty_mode() == 0) {
        return false;
    }
    uint32_t src = 0, prod = 0;
    bool found = false;
    for (unsigned i = 0; i < s_scan.nRole; i++) {
        if (s_scan.role[i].ord == g_rdStoreOrd && s_scan.role[i].role == ROLE_COMPOSITE) {
            src = s_scan.role[i].src;
            prod = s_scan.role[i].prod;
            found = true;
        }
    }
    if (!found) {
        return false;
    }
    /* what rd__shadow_box_screen would find: the level's box held this
     * replay (its producer drawn at the ordinal the scan named, nothing
     * written since: madeFind) and empty, the destination at a scale of 1 or
     * more, a source of a known size (sprites: an unknown one is
     * "everything"); then every sprite's box is empty and doScreen's scissor
     * empty, so the composite draws nothing */
    RdSbBox b;
    if (madeFind(src, prod, &b) != RD_SB_WHY_COUNT || !b.empty) {
        return false;
    }
    const RdTargetRec *tc = rd__target_rec(st->color), *ts = rd__target_rec(src);
    if (!tc || tc->sx < 1.0f || tc->sy < 1.0f || !ts || ts->w == 0 || ts->h == 0 ||
        rd__wrap_applies(st)) {
        return false; /* (COLCLAMP 0's wrap draw takes no box: drawn as today) */
    }
    g_rdPerf.emptySkipped++;
    g_rdPerf.emptySkippedDate += st->ds.test.date != RD_DATE_OFF;
    if (!s_rep.saidEmpty) {
        s_rep.saidEmpty = true;
        rd__log("shadows: empty composites: the first skipped (command %u, its level's box "
                "empty): no draw, %s; the same picture (reported once)",
                g_rdStoreOrd,
                st->ds.test.date != RD_DATE_OFF ? "no DATE snapshot or set-up" : "no DATE in it");
    }
    return true;
}

/* a level drawn by the tween hold's recording replay (at the file's end) */
static void holdNote(uint32_t target, RdSbBox box, uint8_t why, const RdSbBox *r, unsigned nr);

void rd__shadow_box_drawn(const RhiRect *all, const RhiRect *boxed)
{
    if (s_rep.qOrd != g_rdStoreOrd || s_rep.qRole == ROLE_NONE) {
        return;
    }
    if (s_rep.qRole == ROLE_LEVEL) {
        madeAdd(s_rep.qDst, s_rep.qWhy == RD_SB_WHY_COUNT ? s_rep.qBox : (RdSbBox){0, 0, 0, 0, 1},
                s_rep.qWhy);
        /* its rectangles (rd_shadow_rects.c), where its box holds */
        RdSbBox r[RD_SRECT_SET];
        const unsigned nr = s_rep.qWhy == RD_SB_WHY_COUNT ? rd__shadow_rects_level_get(r) : 0u;
        rd__shadow_rects_made(s_rep.qDst, g_rdStoreOrd, r, nr);
        if (rd__tween_hold_recording()) {
            holdNote(s_rep.qDst,
                     s_rep.qWhy == RD_SB_WHY_COUNT ? s_rep.qBox : (RdSbBox){0, 0, 0, 0, 1},
                     s_rep.qWhy, r, nr);
        }
    } else if (boxed) {
        g_rdPerf.shadowBoxComposites++;
        g_rdPerf.shadowBoxEmpty += boxed->w == 0 || boxed->h == 0;
        g_rdPerf.shadowBoxTexels += (uint64_t)boxed->w * boxed->h;
        g_rdPerf.shadowBoxAllTexels += (uint64_t)all->w * all->h;
    }
    s_rep.qRole = ROLE_NONE;
}

/* ------------------------------------------------------------ the lines */

static struct {
    uint64_t counts, composites, empty, texels, all, why[RD_SHADOW_BOX_WHYS];
    uint64_t skipped, skippedDate;
    uint32_t replays;
} s_sum;

void rd__shadow_box_pop(const RdPerfRecord *rec)
{
    s_sum.counts += rec->shadowBoxCounts;
    s_sum.composites += rec->shadowBoxComposites;
    s_sum.empty += rec->shadowBoxEmpty;
    s_sum.texels += rec->shadowBoxTexels;
    s_sum.all += rec->shadowBoxAllTexels;
    for (int k = 0; k < RD_SHADOW_BOX_WHYS; k++) {
        s_sum.why[k] += rec->shadowBoxWhy[k];
    }
    s_sum.skipped += rec->emptySkipped;
    s_sum.skippedDate += rec->emptySkippedDate;
    s_sum.replays++;
    rd__shadow_fine_pop(rec); /* the fine levels' clause (rd_shadowres.c) */
}

/* "off 1.0, seven draws 0.5" (the reasons above 0), n the replays */
static void whyText(char *out, size_t size, const uint64_t *why, double n, bool perReplay)
{
    static const char *const kShort[RD_SB_WHY_COUNT] = {"off",       "seven draws", "MSAA",
                                                        "no window", "chain",       "form"};
    size_t at = 0;
    out[0] = '\0';
    for (int k = 0; k < RD_SB_WHY_COUNT && at < size; k++) {
        if (!why[k]) {
            continue;
        }
        const int w = perReplay ? snprintf(out + at, size - at, "%s%s %.1f", at ? ", " : "",
                                           kShort[k], (double)why[k] / n)
                                : snprintf(out + at, size - at, "%s%s %llu", at ? ", " : "",
                                           kShort[k], (unsigned long long)why[k]);
        at += w > 0 && (size_t)w < size - at ? (size_t)w : 0;
    }
}

void rd__shadow_box_text(char *out, size_t size, size_t *at)
{
    rd__shadow_fine_text(out, size, at);      /* "; shadow levels: ..." (rd_shadowres.c) */
    rd__shadow_fine_step_text(out, size, at); /* "; shadow step: ..." where it ran (first) */
    rd__shadow_fine_tent_text(out, size, at); /* "; shadow tent: ..." where a form ran */
    uint64_t k = 0;
    for (int i = 0; i < RD_SHADOW_BOX_WHYS; i++) {
        k += s_sum.why[i];
    }
    if (s_sum.replays == 0 ||
        (s_sum.counts == 0 && s_sum.composites == 0 && k == 0 && s_sum.skipped == 0) ||
        *at >= size) {
        memset(&s_sum, 0, sizeof(s_sum));
        return;
    }
    const double n = (double)s_sum.replays;
    char why[160];
    whyText(why, sizeof why, s_sum.why, n, true);
    const int w = snprintf(out + *at, size - *at,
                           "; shadow box: %.1f counts and %.1f composites a replay over the "
                           "volumes' box (%.0f %% of their picture), %.1f whole%s%s%s",
                           (double)s_sum.counts / n, (double)s_sum.composites / n,
                           s_sum.all ? 100.0 * (double)s_sum.texels / (double)s_sum.all : 0.0,
                           (double)k / n, why[0] ? " (" : "", why, why[0] ? ")" : "");
    rd_clause_done(out, size, at, w); /* whole, or "; ..." */
    if (s_clip.counts && *at < size) {
        /* the triangles clipped to the picture (rd__shadow_box_clip_mode) */
        const uint64_t c = __atomic_exchange_n(&s_clip.counts, 0u, __ATOMIC_RELAXED);
        const uint64_t sm = __atomic_exchange_n(&s_clip.smaller, 0u, __ATOMIC_RELAXED);
        const uint64_t t = __atomic_exchange_n(&s_clip.texels, 0u, __ATOMIC_RELAXED);
        const uint64_t v = __atomic_exchange_n(&s_clip.vtxTexels, 0u, __ATOMIC_RELAXED);
        const int e = snprintf(out + *at, size - *at,
                               "; triangles clipped: %llu of %llu counts' boxes smaller than the "
                               "vertices' (%.0f %% of their GS pixels)",
                               (unsigned long long)sm, (unsigned long long)c,
                               v ? 100.0 * (double)t / (double)v : 100.0);
        rd_clause_done(out, size, at, e);
    }
    if (s_sum.skipped && *at < size) {
        /* the empty composites (rd__shadow_box_empty_skip) */
        const int e = snprintf(out + *at, size - *at,
                               "; empty composites: %.1f a replay skipped (%.1f with their DATE "
                               "set-up)",
                               (double)s_sum.skipped / n, (double)s_sum.skippedDate / n);
        rd_clause_done(out, size, at, e);
    }
    memset(&s_sum, 0, sizeof(s_sum));
}

void rd__shadow_box_stats(const RdPerfRecord *rec, char *out, size_t size)
{
    uint64_t why[RD_SHADOW_BOX_WHYS], k = 0;
    for (int i = 0; i < RD_SHADOW_BOX_WHYS; i++) {
        why[i] = rec->shadowBoxWhy[i];
        k += why[i];
    }
    char words[160];
    whyText(words, sizeof words, why, 1.0, false);
    snprintf(out, size,
             "shadow box %s: %u counts and %u composites over the volumes' box (%u with nothing "
             "to draw; %llu of %llu texels), %llu whole%s%s%s",
             s_scan.env ? "on" : "off", rec->shadowBoxCounts, rec->shadowBoxComposites,
             rec->shadowBoxEmpty, (unsigned long long)rec->shadowBoxTexels,
             (unsigned long long)rec->shadowBoxAllTexels, (unsigned long long)k,
             words[0] ? " (" : "", words, words[0] ? ")" : "");
}

void rd__shadow_box_clip_stats(char *out, size_t size)
{
    snprintf(out, size,
             "shadow clip %s: the last count's box %u GS pixels, the volumes' vertices' %u",
             s_clip.lastOn == 2 ? "sabotage"
             : s_clip.lastOn    ? "on"
                                : "off",
             s_clip.lastTexels, s_clip.lastVtxTexels);
}

/* ------------------------------------------------- the levels held between ticks
 * (rd_tween.h, rd_tween_hold.c): each level's box, its reason and its
 * rectangles as the recording replay (a tick's first picture) drew them,
 * given again to a held replay's level sprite, which draws nothing, at its
 * own ordinal: its composites find the box their level's producer left
 * (madeFind) and its rectangles (rd__shadow_rects_find), as if it were
 * drawn there */
#define SB_HOLD 8

static struct {
    unsigned n;

    struct {
        uint32_t target;
        RdSbBox box;
        uint8_t why;
        unsigned nr;
        RdSbBox r[RD_SRECT_SET];
    } lv[SB_HOLD];
} s_hold;

static void holdNote(uint32_t target, RdSbBox box, uint8_t why, const RdSbBox *r, unsigned nr)
{
    unsigned i = 0;
    while (i < s_hold.n && s_hold.lv[i].target != target) {
        i++;
    }
    if (i == SB_HOLD) {
        return; /* never: a window draws three levels */
    }
    s_hold.n += i == s_hold.n;
    s_hold.lv[i].target = target;
    s_hold.lv[i].box = box;
    s_hold.lv[i].why = why;
    s_hold.lv[i].nr = nr < RD_SRECT_SET ? nr : RD_SRECT_SET;
    if (s_hold.lv[i].nr) {
        memcpy(s_hold.lv[i].r, r, s_hold.lv[i].nr * sizeof(RdSbBox));
    }
}

void rd__shadow_box_hold_forget(void)
{
    s_hold.n = 0;
}

unsigned rd__shadow_box_hold_count(void)
{
    return s_hold.n;
}

bool rd__shadow_box_hold_level(uint32_t target, bool empty)
{
    for (unsigned i = 0; i < s_hold.n; i++) {
        if (s_hold.lv[i].target != target) {
            continue;
        }
        if (empty) {
            madeAdd(target, (RdSbBox){0, 0, 0, 0, 1}, RD_SB_WHY_COUNT);
            rd__shadow_rects_made(target, g_rdStoreOrd, NULL, 0);
            return true;
        }
        madeAdd(target, s_hold.lv[i].box, s_hold.lv[i].why);
        rd__shadow_rects_made(target, g_rdStoreOrd, s_hold.lv[i].r, s_hold.lv[i].nr);
        return true;
    }
    return false;
}

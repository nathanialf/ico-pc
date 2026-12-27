/*
 * port/platform/view_block.c
 *
 * What was in view in a slow block of play: the sums and the line
 * (view_block.h).
 */
#include "view_block.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "rd_perf_rank.h" /* rd_perf_rank_fit_spread */

void view_cam_add(ViewCam *c, const float eye[3], const float dir[3])
{
    if (c->n == 0) {
        memcpy(c->eye0, eye, sizeof c->eye0);
        memcpy(c->dir0, dir, sizeof c->dir0);
    } else {
        double d2 = 0.0, dot = 0.0;

        for (int i = 0; i < 3; i++) {
            const double d = (double)eye[i] - (double)c->eye[i];

            d2 += d * d;
            dot += (double)dir[i] * (double)c->dir[i];
        }
        c->moved += sqrt(d2);
        c->turned += acos(dot > 1.0 ? 1.0 : dot < -1.0 ? -1.0 : dot) * 57.29577951308232;
    }
    memcpy(c->eye, eye, sizeof c->eye);
    memcpy(c->dir, dir, sizeof c->dir);
    c->n++;
}

static void view_fit_add(ViewFit *f, double x, double y)
{
    f->xMin = f->n == 0 || x < f->xMin ? x : f->xMin;
    f->xMax = f->n == 0 || x > f->xMax ? x : f->xMax;
    f->n++;
    f->x += x;
    f->y += y;
    f->xx += x * x;
    f->xy += x * y;
    f->yy += y * y;
}

/* the R^2 that n unrelated points pass in one run of twenty: from Student's
   t at 97.5 % with n - 2 degrees of freedom, its expansion about the normal
   (within 0.3 % from 4 degrees on) */
static double view_fit_chance(uint32_t n)
{
    const double v = (double)n - 2.0;
    const double t = 1.959964 + 2.372270 / v + 2.822500 / (v * v) + 2.555850 / (v * v * v);

    return t * t / (t * t + v);
}

int view_fit_of(const ViewFit *f, double *base, double *slope, double *r2, double *chance)
{
    const double n = (double)f->n;
    double se;

    *base = *slope = *r2 = *chance = 0.0;
    if (f->n < VIEW_BLOCK_FIT_MIN) {
        return VIEW_FIT_FEW;
    }
    const double sxx = f->xx - f->x * f->x / n, syy = f->yy - f->y * f->y / n,
                 sxy = f->xy - f->x * f->y / n;

    if (!(f->x > 0.0) || !(sxx > 0.0) || sqrt(sxx / n) < VIEW_FIT_MIN_SPREAD * (f->x / n)) {
        return VIEW_FIT_SPREAD;
    }
    *slope = sxy / sxx;
    *base = (f->y - *slope * f->x) / n;
    if (!rd_perf_rank_fit_spread(f->n, f->x, f->y, f->xx, f->xy, f->yy, *slope, *base, &se)) {
        return VIEW_FIT_SPREAD;
    }
    *r2 = syy > 0.0 ? sxy * sxy / (sxx * syy) : 0.0;
    *chance = view_fit_chance(f->n);
    return *r2 > *chance && *slope > 0.0 ? VIEW_FIT_GOOD : VIEW_FIT_CHANCE;
}

void view_stage_add(ViewStage *s, int stage, uint64_t settings, const ViewList0 *l)
{
    if (!s->open || s->stage != stage || s->settings != settings) {
        memset(s, 0, sizeof *s);
        s->open = true;
        s->stage = stage;
        s->settings = settings;
        return;
    }
    if (l->timed) {
        view_fit_add(&s->tris, l->tris / 1000.0, l->ms);
        view_fit_add(&s->boxes, l->boxMpx, l->ms);
    }
}

typedef struct Out {
    char *buf;
    size_t cap, at;
} Out;

#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
static void view_put(Out *o, const char *fmt, ...)
{
    va_list ap;
    int w;

    if (o->at + 1 >= o->cap) {
        return;
    }
    va_start(ap, fmt);
    w = vsnprintf(o->buf + o->at, o->cap - o->at, fmt, ap);
    va_end(ap);
    if (w > 0) {
        o->at = o->at + (size_t)w < o->cap ? o->at + (size_t)w : o->cap - 1;
    }
}

static void view_camera(Out *o, const ViewCam *c, int zoom)
{
    if (c == NULL || c->n == 0) {
        view_put(o, "the camera not known");
        return;
    }
    view_put(o, "camera at (%.0f, %.0f, %.0f) looking along (%.2f, %.2f, %.2f), zoom %d %%",
             (double)c->eye[0], (double)c->eye[1], (double)c->eye[2], (double)c->dir[0],
             (double)c->dir[1], (double)c->dir[2], zoom);
    if (c->moved >= 1.0 || c->turned >= 1.0) {
        view_put(
            o,
            " at the block's end, from (%.0f, %.0f, %.0f) along (%.2f, %.2f, %.2f), %.0f units "
            "and %.0f degrees on the way",
            (double)c->eye0[0], (double)c->eye0[1], (double)c->eye0[2], (double)c->dir0[0],
            (double)c->dir0[1], (double)c->dir0[2], c->moved, c->turned);
    }
}

static void view_models(Out *o, const RdLedgerBlock *m)
{
    if (m == NULL || !m->valid || m->n == 0) {
        view_put(o, "; models: none counted (the stage's first block)");
        return;
    }
    view_put(o, "; counted: %u models drew %.1fk triangles a picture, the most", m->models,
             m->tris / 1000.0);
    for (uint32_t i = 0; i < m->n; i++) {
        const RdLedgerBlockRow *r = &m->top[i];

        view_put(o, "%s %s %.1fk (%.0f %%) in %.1f draws", i == 0 ? "" : ",", r->name,
                 r->tris / 1000.0, m->tris > 0.0 ? 100.0 * r->tris / m->tris : 0.0, r->draws);
        if (r->outDraws >= 0.05) {
            view_put(o, " and %.1f left out unseen", r->outDraws);
        }
    }
    view_put(o, " (no GPU time is measured a model)");
}

static void view_follows(Out *o, const char *what, const char *in, const char *unit,
                         const ViewFit *f)
{
    double base, slope, r2, chance;

    switch (view_fit_of(f, &base, &slope, &r2, &chance)) {
    case VIEW_FIT_GOOD:
        view_put(o, " %s R^2 %.2f (%.2f ms + %.3f ms %s)", what, r2, base, slope, unit);
        break;
    case VIEW_FIT_CHANCE:
        view_put(o, " %s no relation shown (R^2 %.2f%s; chance alone reaches %.2f)", what, r2,
                 slope > 0.0 ? "" : ", falling", chance);
        break;
    default:
        view_put(o, " %s varied too little to tell (%.2f to %.2f%s)", what, f->xMin, f->xMax, in);
        break;
    }
}

static void view_list0(Out *o, const ViewList0 *l, const ViewStage *s)
{
    if (l == NULL) {
        return;
    }
    view_put(o, "; list 0 (the main scene): ");
    if (l->timed) {
        view_put(o, "measured %.1f of the picture's %.1f ms GPU%s", l->ms, l->pictureMs,
                 l->spanWaits ? " (spans, the GPU's waits for commands inside)" : "");
    } else {
        view_put(o, "no GPU time on this device");
    }
    view_put(o, ", counted %.0f draws, %.1fk triangles, %.2f Mpx of draws' boxes", l->draws,
             l->tris / 1000.0, l->boxMpx);
    if (l->noBox >= 0.5) {
        view_put(o, " (%.0f draws without one)", l->noBox);
    }
    if (l->targetMpx > 0.0) {
        view_put(o, " on a target of %.2f Mpx (the game's own 1x pixels, whatever the resolution)",
                 l->targetMpx);
    }
    if (!l->timed) {
        return;
    }
    view_put(o, "; vertices against pixels: not measured");
    if (s != NULL && s->tris.n >= VIEW_BLOCK_FIT_MIN) {
        view_put(o, ", a fit over %u blocks of this stage and these settings:", s->tris.n);
        view_follows(o, "triangles", "k", "a thousand", &s->tris);
        view_put(o, ",");
        view_follows(o, "boxes", " Mpx", "a Mpx", &s->boxes);
    } else {
        view_put(o, ", no fit under %u blocks of this stage and these settings",
                 VIEW_BLOCK_FIT_MIN);
    }
}

size_t view_block_text(const ViewBlock *v, uint32_t lines, char *out, size_t cap)
{
    Out o = {out, cap, 0};

    if (cap == 0) {
        return 0;
    }
    out[0] = '\0';
    if (lines >= VIEW_BLOCK_LINES) {
        return 0;
    }
    view_put(&o, "perf view: %s, ", v->scene);
    view_camera(&o, v->cam, v->zoomPercent);
    view_models(&o, v->models);
    view_list0(&o, v->list0, v->stage);
    if (lines + 1 == VIEW_BLOCK_LINES) {
        view_put(&o, "; the last of this run's %u view lines", VIEW_BLOCK_LINES);
    }
    return o.at;
}

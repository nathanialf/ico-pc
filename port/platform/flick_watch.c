/*
 * port/platform/flick_watch.c
 *
 * The flicker watch's rule (flick_watch.h).
 */
#include "flick_watch.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

void ico_flick_grid(uint32_t w, uint32_t h, int *gx, int *gy)
{
    int x = ICO_FLICK_GX_MIN;
    if (h > 0) {
        x = (int)((double)ICO_FLICK_GY * (double)w / (double)h + 0.5);
    }
    if (x < ICO_FLICK_GX_MIN) {
        x = ICO_FLICK_GX_MIN;
    }
    if (x > ICO_FLICK_GX_MAX) {
        x = ICO_FLICK_GX_MAX;
    }
    *gx = x;
    *gy = ICO_FLICK_GY;
}

size_t ico_flick_bytes(int gx, int gy)
{
    return (size_t)gx * (size_t)gy * 4u;
}

size_t ico_flick_texels(int gx, int gy)
{
    return (size_t)gx * (size_t)gy * ICO_FLICK_TAPS * ICO_FLICK_TAPS * 4u;
}

void ico_flick_spacing(uint32_t w, uint32_t h, int gx, int gy, float *sx, float *sy)
{
    *sx = (float)w / (float)(gx > 0 ? gx * ICO_FLICK_TAPS : 1);
    *sy = (float)h / (float)(gy > 0 ? gy * ICO_FLICK_TAPS : 1);
}

/* one axis of a tap (flick_tiles_ps: 2 floor(p / 2) clamped to the
   picture's last pair, p = lo + (t n + i + 0.5) s in floats) */
static uint32_t tapAxis(float lo, float s, int t, int i, uint32_t len)
{
    const float p = lo + ((float)(t * ICO_FLICK_TAPS) + (float)i + 0.5f) * s;
    float x = floorf(p * 0.5f) * 2.0f;
    const float hi = lo + (float)len - 2.0f;
    x = x < lo ? lo : x > hi ? hi : x;
    return x > 0.0f ? (uint32_t)x : 0u;
}

void ico_flick_tap(uint32_t w, uint32_t h, uint32_t crop, int gx, int gy, int tx, int ty, int i,
                   int j, uint32_t *x, uint32_t *y)
{
    float sx = 0.0f, sy = 0.0f;
    ico_flick_spacing(w, h, gx, gy, &sx, &sy);
    *x = tapAxis((float)crop, sx, tx, i, w);
    *y = tapAxis(0.0f, sy, ty, j, h);
}

void ico_flick_reset(IcoFlick *f, uint32_t w, uint32_t h)
{
    memset(f, 0, sizeof(*f));
    ico_flick_grid(w, h, &f->gx, &f->gy);
    f->n = f->gx * f->gy;
    f->w = w;
    f->h = h;
}

void ico_flick_break(IcoFlick *f)
{
    f->count = 0;
}

static int slotOf(uint64_t s)
{
    return (int)(s % ICO_FLICK_RING);
}

static int absi(int x)
{
    return x < 0 ? -x : x;
}

/* the step into picture s (from s - 1) of tile j, channel c */
static int stepAt(const IcoFlick *f, uint64_t s, int j, int c)
{
    return (int)f->v[slotOf(s)][j][c] - (int)f->v[slotOf(s - 1u)][j][c];
}

/* the same beside the picture's own: less the median tile's step in that
   channel (flick_watch.h) */
static int relAt(const IcoFlick *f, uint64_t s, int j, int c)
{
    return stepAt(f, s, j, c) - f->meta[slotOf(s)].gstep[c];
}

/* the median tile's signed step into picture s in channel c */
static int signedMedian(const IcoFlick *f, uint64_t s, int c)
{
    uint16_t hist[511];
    memset(hist, 0, sizeof(hist));
    for (int j = 0; j < f->n; j++) {
        hist[stepAt(f, s, j, c) + 255]++;
    }
    const uint32_t half = (uint32_t)f->n / 2u;
    uint32_t sum = 0;
    for (int v = 0; v < 511; v++) {
        sum += hist[v];
        if (sum > half) {
            return v - 255;
        }
    }
    return 0;
}

/* the upper median of n small values (sorted in place) */
static int medianOf(uint8_t *x, int n)
{
    for (int i = 1; i < n; i++) {
        const uint8_t v = x[i];
        int k = i - 1;
        while (k >= 0 && x[k] > v) {
            x[k + 1] = x[k];
            k--;
        }
        x[k + 1] = v;
    }
    return n > 0 ? x[n / 2] : 0;
}

/* where the step into picture s falls against the ticks */
static int atOf(const IcoFlick *f, uint64_t s)
{
    const IcoFlickMeta *m0 = &f->meta[slotOf(s - 1u)], *m1 = &f->meta[slotOf(s)];
    if (!m0->between || !m1->between || m0->frame != m1->frame) {
        return ICO_FLICK_AT_TICK;
    }
    return m0->alpha < 0.5f && m1->alpha >= 0.5f ? ICO_FLICK_AT_HALF : ICO_FLICK_AT_PAIR;
}

/* the median tile's step into picture s (each tile's largest channel) */
static int globalMedian(const IcoFlick *f, uint64_t s)
{
    uint32_t hist[256];
    memset(hist, 0, sizeof(hist));
    for (int j = 0; j < f->n; j++) {
        int m = 0;
        for (int c = 0; c < 3; c++) {
            const int d = absi(stepAt(f, s, j, c));
            m = d > m ? d : m;
        }
        hist[m]++;
    }
    const uint32_t half = (uint32_t)f->n / 2u;
    uint32_t sum = 0;
    for (int v = 0; v < 256; v++) {
        sum += hist[v];
        if (sum > half) {
            return v;
        }
    }
    return 255;
}

/* the median tile's distance between pictures b and a (each tile's largest
   channel) */
static int backMedian(const IcoFlick *f, uint64_t b, uint64_t a)
{
    uint32_t hist[256];
    memset(hist, 0, sizeof(hist));
    for (int j = 0; j < f->n; j++) {
        int m = 0;
        for (int c = 0; c < 3; c++) {
            const int d = absi((int)f->v[slotOf(a)][j][c] - (int)f->v[slotOf(b)][j][c]);
            m = d > m ? d : m;
        }
        hist[m]++;
    }
    const uint32_t half = (uint32_t)f->n / 2u;
    uint32_t sum = 0;
    for (int v = 0; v < 256; v++) {
        sum += hist[v];
        if (sum > half) {
            return v;
        }
    }
    return 255;
}

/* the tile's own motion before picture hi + 1: the median size of its
   steps (beside the picture's) into the pictures from hi down (at most
   ICO_FLICK_MOTION, none before first + 1) */
static int motionOf(const IcoFlick *f, uint64_t first, uint64_t hi, int j, int c)
{
    uint8_t x[ICO_FLICK_MOTION];
    int n = 0;
    for (uint64_t q = hi; q >= first + 1u && n < ICO_FLICK_MOTION; q--) {
        const int d = absi(relAt(f, q, j, c));
        x[n++] = (uint8_t)(d > 255 ? 255 : d);
        if (q == 0) {
            break;
        }
    }
    return medianOf(x, n);
}

/* the largest motion before picture a of tile j and its eight neighbours
   in channel c (the newest push's kept: its neighbours ask it again) */
static int motionAround(IcoFlick *f, uint64_t first, uint64_t a, int j, int c)
{
    const int x = j % f->gx, y = j / f->gx;
    int mo = 0;
    for (int yy = y - 1; yy <= y + 1; yy++) {
        for (int xx = x - 1; xx <= x + 1; xx++) {
            if (xx < 0 || yy < 0 || xx >= f->gx || yy >= f->gy) {
                continue;
            }
            const int k = yy * f->gx + xx;
            int m;
            if (a != f->seq) {
                m = motionOf(f, first, a - 1u, k, c);
            } else {
                int16_t *slot = &f->mot[k][c];
                if (*slot < 0) {
                    *slot = (int16_t)motionOf(f, first, a - 1u, k, c);
                }
                m = *slot;
            }
            mo = m > mo ? m : mo;
        }
    }
    return mo;
}

/* tile j jumps at s and is back at a (the rule in flick_watch.h): its
   largest passing jump, -1 none, -2 none where a channel jumped both ways
   but did not come back to where it was or moved in between (counted:
   ICO_FLICK_OUT_INEXACT); *m its motion */
static int tileEvent(IcoFlick *f, uint64_t first, uint64_t s, uint64_t a, int j, int *m)
{
    int best = -1;
    for (int c = 0; c < 3; c++) {
        const int da = relAt(f, a, j, c);
        if (absi(da) < ICO_FLICK_T) {
            continue;
        }
        const int ds = relAt(f, s, j, c);
        const int jump = absi(ds) < absi(da) ? absi(ds) : absi(da);
        if (jump < ICO_FLICK_T) {
            continue;
        }
        int flat = 1, back = 0;
        for (uint64_t q = s + 1u; q < a && flat; q++) {
            flat = absi(relAt(f, q, j, c)) <= ICO_FLICK_EXACT;
        }
        for (uint64_t q = s; q <= a; q++) {
            back += relAt(f, q, j, c);
        }
#ifndef ICO_FLICK_MUTANT_NO_RETURN
        /* the return: back the other way, to within ICO_FLICK_EXACT of
           where it was (the tests' mutant, flick_watch_mutant, leaves this
           out and must fail them) */
        if ((ds > 0) == (da > 0)) {
            continue;
        }
        if (absi(back) > ICO_FLICK_EXACT || !flat) {
            best = best == -1 ? -2 : best;
            continue;
        }
#else
        (void)back;
        if (!flat) {
            continue;
        }
#endif
        const int mo = motionAround(f, first, s, j, c);
        if (mo > ICO_FLICK_STILL || jump < ICO_FLICK_T + 2 * mo) {
            continue;
        }
        if (jump > best) {
            best = jump;
            *m = mo;
        }
    }
    return best;
}

/* tile j's step into a is a jump: its size, -1 none, -2 a step as large
   where the tile or a neighbour was moving (the stillness: counted,
   ICO_FLICK_OUT_MOVING).  The motion is the largest of its own and its
   eight neighbours' (each the median of its steps before a): an edge of a
   moving thing entering a still tile has a moving neighbour behind it */
static int tileJump(IcoFlick *f, uint64_t first, uint64_t a, int j)
{
    int best = -1;
    for (int c = 0; c < 3; c++) {
        const int da = absi(relAt(f, a, j, c));
        if (da < ICO_FLICK_T) {
            continue;
        }
        const int mo = motionAround(f, first, a, j, c);
        if (mo > ICO_FLICK_STILL) {
            best = best == -1 ? -2 : best;
            continue;
        }
        if (da >= ICO_FLICK_T + 2 * mo && da > best) {
            best = da;
        }
    }
    return best;
}

/* a tile beside the jump's (within one tile of its box, not one of its
   tiles) steps by ICO_FLICK_T or more (beside the picture's) at s or at a,
   not at both: the thing moved (a spark crossing the tiles leaves one as it
   enters the next), it did not vanish and come back in place (a tile at
   the jump's edge that steps at both is the jump's own fringe) */
static int movedBeside(const IcoFlick *f, uint64_t s, uint64_t a, const uint8_t *hit, int x0,
                       int y0, int x1, int y1)
{
    for (int y = y0 - 1; y <= y1; y++) {
        for (int x = x0 - 1; x <= x1; x++) {
            if (x < 0 || y < 0 || x >= f->gx || y >= f->gy || hit[y * f->gx + x]) {
                continue;
            }
            const int j = y * f->gx + x;
            for (int c = 0; c < 3; c++) {
                if ((absi(relAt(f, s, j, c)) >= ICO_FLICK_T) !=
                    (absi(relAt(f, a, j, c)) >= ICO_FLICK_T)) {
                    return 1;
                }
            }
        }
    }
    return 0;
}

static void boxAdd(int j, int gx, int *x0, int *y0, int *x1, int *y1)
{
    const int x = j % gx, y = j / gx;
    *x0 = x < *x0 ? x : *x0;
    *y0 = y < *y0 ? y : *y0;
    *x1 = x + 1 > *x1 ? x + 1 : *x1;
    *y1 = y + 1 > *y1 ? y + 1 : *y1;
}

int ico_flick_push(IcoFlick *f, const IcoFlickPic *p, IcoFlickOut *out)
{
    memset(out, 0, sizeof(*out));
    const uint64_t a = ++f->seq;
    const int sa = slotOf(a);
    memset(f->mot, 0xff, sizeof(f->mot)); /* the motions before a: none worked out yet */
    for (int j = 0; j < f->n; j++) {
        f->v[sa][j][0] = p->rgba[(size_t)j * 4u];
        f->v[sa][j][1] = p->rgba[(size_t)j * 4u + 1u];
        f->v[sa][j][2] = p->rgba[(size_t)j * 4u + 2u];
    }
    IcoFlickMeta *ma = &f->meta[sa];
    ma->replay = p->replay;
    ma->frame = p->frame;
    ma->alpha = p->alpha;
    ma->between = p->between;
    ma->stage = p->stage;
    ma->scene = p->scene;
    ma->gmed = 255;
    if (f->count < ICO_FLICK_RING) {
        f->count++;
    }
    const uint64_t first = a - (uint64_t)f->count + 1u;
    int bits = 0;
    const int limit = f->n / ICO_FLICK_LOCAL > 0 ? f->n / ICO_FLICK_LOCAL : 1;
    int eventAtA = 0;
    for (int c = 0; c < 3; c++) {
        ma->gstep[c] = a > first ? signedMedian(f, a, c) : 0;
    }
    if (a > first && (ma->gmed = globalMedian(f, a)) > ICO_FLICK_Q) {
        /* most of the picture moved at a: no event or jump can end or begin
           here; a whole-picture change that came back (a lightning flash, a
           flash cut) is counted: the median tile moved at s too and is back
           within ICO_FLICK_Q of where it was before s */
        for (int k = 1; k <= ICO_FLICK_K; k++) {
            const uint64_t s = a - (uint64_t)k;
            if (s < first + 1u) {
                break;
            }
            if (f->meta[slotOf(s)].gmed > ICO_FLICK_Q && backMedian(f, s - 1u, a) <= ICO_FLICK_Q) {
                bits |= ICO_FLICK_OUT_WHOLE;
                break;
            }
        }
    } else if (a > first) {
        /* the events: the shortest pending jump that came back at a */
        for (int k = 1; k <= ICO_FLICK_K; k++) {
            const uint64_t s = a - (uint64_t)k;
            if (s < first + 1u || (f->lastBack != 0 && s < f->lastBack)) {
                break;
            }
            int pend = -1;
            for (int i = 0; i < f->npending; i++) {
                pend = f->pending[i].seq == s ? i : pend;
            }
            int hits = 0, x0 = f->gx, y0 = f->gy, x1 = 0, y1 = 0, maxJ = 0, maxM = 0, near = 0;
            uint8_t hit[ICO_FLICK_TILES_MAX];
            memset(hit, 0, sizeof(hit));
            for (int j = 0; j < f->n && hits <= limit; j++) {
                int m = 0;
                const int jump = tileEvent(f, first, s, a, j, &m);
                if (jump < 0) {
                    near |= jump == -2;
                    continue;
                }
                hit[j] = 1;
                hits++;
                boxAdd(j, f->gx, &x0, &y0, &x1, &y1);
                maxJ = jump > maxJ ? jump : maxJ;
                maxM = m > maxM ? m : maxM;
            }
            if (hits == 0) {
                if (near && pend >= 0) {
                    bits |= ICO_FLICK_OUT_INEXACT; /* back the other way, not to where it was */
                }
                continue;
            }
            if (hits > limit) {
                bits |= ICO_FLICK_OUT_WHOLE; /* over the whole picture: not local */
                break;
            }
            if (f->meta[slotOf(s)].gmed > ICO_FLICK_Q || ma->gmed > ICO_FLICK_Q) {
                continue; /* the rest of the picture moved too */
            }
            if (movedBeside(f, s, a, hit, x0, y0, x1, y1)) {
                bits |= ICO_FLICK_OUT_MOVED; /* a small thing crossing the tiles */
                eventAtA = 1;                /* its step at a is no jump of its own */
                break;
            }
            if (pend < 0) {
                continue; /* its first picture was no jump (an event's return): none */
            }
            IcoFlickEvent *e = &out->event;
            const IcoFlickMeta *ms = &f->meta[slotOf(s)];
            e->replay = ms->replay;
            e->frame = ms->frame;
            e->backReplay = ma->replay;
            e->lastReplay = f->meta[slotOf(a - 1u)].replay;
            e->pictures = k;
            e->stage = ms->stage;
            e->scene = ms->scene;
            e->tx0 = x0;
            e->ty0 = y0;
            e->tx1 = x1;
            e->ty1 = y1;
            e->tiles = hits;
            e->jump = maxJ;
            e->motion = maxM;
            e->at = atOf(f, s);
            e->backAt = atOf(f, a);
            e->jumpId = f->pending[pend].id;
            f->pending[pend] = f->pending[--f->npending];
            f->lastBack = a;
            bits |= ICO_FLICK_OUT_EVENT;
            eventAtA = 1;
            break;
        }
        /* the jump alone, at its first picture (not an event's return) */
        if (!eventAtA && ma->gmed <= ICO_FLICK_Q) {
            int hits = 0, x0 = f->gx, y0 = f->gy, x1 = 0, y1 = 0, maxJ = 0, moving = 0;
            for (int j = 0; j < f->n && hits <= limit; j++) {
                const int jump = tileJump(f, first, a, j);
                if (jump < 0) {
                    moving |= jump == -2;
                    continue;
                }
                hits++;
                boxAdd(j, f->gx, &x0, &y0, &x1, &y1);
                maxJ = jump > maxJ ? jump : maxJ;
            }
            if (moving) {
                bits |= ICO_FLICK_OUT_MOVING; /* a step as large on a moving tile */
            }
            if (hits > 0 && hits <= limit) {
                IcoFlickJump *jp = &out->jump;
                jp->id = ++f->nextId;
                jp->replay = ma->replay;
                jp->frame = ma->frame;
                jp->tiles = hits;
                jp->jump = maxJ;
                jp->tx0 = x0;
                jp->ty0 = y0;
                jp->tx1 = x1;
                jp->ty1 = y1;
                jp->at = atOf(f, a);
                jp->seq = a;
                if (f->npending == ICO_FLICK_PENDING) {
                    /* the oldest gives way: it expired */
                    out->expired[out->nexpired++] = f->pending[0].id;
                    memmove(&f->pending[0], &f->pending[1],
                            (size_t)(ICO_FLICK_PENDING - 1) * sizeof(f->pending[0]));
                    f->npending--;
                }
                f->pending[f->npending++] = *jp;
                bits |= ICO_FLICK_OUT_JUMP;
            }
        }
    }
    /* the jumps whose return can no longer come */
    for (int i = 0; i < f->npending;) {
        if (a >= f->pending[i].seq + (uint64_t)ICO_FLICK_K + 1u) {
            if (out->nexpired < ICO_FLICK_PENDING) {
                out->expired[out->nexpired++] = f->pending[i].id;
            }
            f->pending[i] = f->pending[--f->npending];
        } else {
            i++;
        }
    }
    return bits;
}

const char *ico_flick_at_words(int at)
{
    switch (at) {
    case ICO_FLICK_AT_PAIR:
        return "inside one tick pair (no change of the game's begins there)";
    case ICO_FLICK_AT_HALF:
        return "half way between two ticks (where a 2D draw of one tick switches)";
    default:
        return "at a tick's first picture";
    }
}

int ico_flick_event_text(char *out, size_t size, uint32_t id, const IcoFlickEvent *e, int gx,
                         int gy, uint32_t w, uint32_t h)
{
    const uint32_t ux = gx > 0 ? (uint32_t)gx : 1u, uy = gy > 0 ? (uint32_t)gy : 1u;
    char stage[48];
    if (e->stage >= 0) {
        snprintf(stage, sizeof(stage), ", stage %d%s", e->stage, e->scene ? ", a cutscene" : "");
    } else {
        stage[0] = '\0';
    }
    return snprintf(out, size,
                    "event %u: frame %u (replay %u%s), tiles %d,%d-%d,%d of %dx%d (pixels "
                    "%u,%u-%u,%u of %ux%u), %d tile%s, a jump of %d levels (their own motion at "
                    "most %d levels a picture), back after %d picture%s (replay %u); its jump %s, "
                    "its return %s",
                    id, e->frame, e->replay, stage, e->tx0, e->ty0, e->tx1, e->ty1, gx, gy,
                    (uint32_t)e->tx0 * w / ux, (uint32_t)e->ty0 * h / uy, (uint32_t)e->tx1 * w / ux,
                    (uint32_t)e->ty1 * h / uy, w, h, e->tiles, e->tiles == 1 ? "" : "s", e->jump,
                    e->motion, e->pictures, e->pictures == 1 ? "" : "s", e->backReplay,
                    ico_flick_at_words(e->at), ico_flick_at_words(e->backAt));
}

int ico_flick_ten_text(char *out, size_t size, const IcoFlickCounts *d, double seconds)
{
    const double per = d->pictures > 0 ? d->cpuMs / (double)d->pictures : 0.0;
    const double np = d->pictures > 0 ? (double)d->pictures : 1.0;
    int n = snprintf(
        out, size,
        "flicker watch in %.1f s: %llu pictures watched (%dx%d tiles, %zu bytes read "
        "back a picture, %.3f ms of the render thread a picture), %llu not watched; "
        "%llu jumps (%llu armed, %llu past the bounds), %llu events, %llu pictures "
        "kept in the jump, %llu let go, %llu jumps that did not return, %llu "
        "whole-picture changes, %llu things that moved across the tiles; left out: %llu "
        "pictures with a jump on a moving tile, %llu returns not exact; %llu events shorter "
        "than %d pictures; its pass a picture: %.1f render passes, %.1f draws, %.0f bytes "
        "stored, %.0f loaded, %.0f texels read (of DISPLAY %llu pictures, of SCENE through "
        "the reduction's steps %llu); on the GPU ",
        seconds, (unsigned long long)d->pictures, d->gx, d->gy, ico_flick_bytes(d->gx, d->gy), per,
        (unsigned long long)d->gaps, (unsigned long long)d->jumps, (unsigned long long)d->armed,
        (unsigned long long)d->overBound, (unsigned long long)d->events,
        (unsigned long long)d->kept, (unsigned long long)d->letGo, (unsigned long long)d->expired,
        (unsigned long long)d->whole, (unsigned long long)d->moved, (unsigned long long)d->moving,
        (unsigned long long)d->inexact, (unsigned long long)d->shortEv, ICO_FLICK_REACH,
        (double)d->passes / np, (double)d->draws / np, (double)d->passStore / np,
        (double)d->passLoad / np, (double)d->texels / np, (unsigned long long)d->fromDisplay,
        (unsigned long long)d->fromScene);
    if (n < 0 || (size_t)n >= size) {
        return n;
    }
    if (d->gpuN == 0) {
        return n + snprintf(out + n, size - (size_t)n,
                            "not measured (no timed picture: the device's per-pass timing off "
                            "or none in this block)");
    }
    return n + snprintf(out + n, size - (size_t)n,
                        "%.3f ms measured (the device's per-pass timing over %llu timed "
                        "pictures; the piece before it, %s, %.3f ms)",
                        d->gpuMs / (double)d->gpuN, (unsigned long long)d->gpuN,
                        d->before[0] ? d->before : "none", d->beforeMs / (double)d->gpuN);
}

/* ------------------------------------------------- the lone picture's rule */

int ico_flick_lone(const IcoFlick *f, IcoFlickLone *out)
{
    memset(out, 0, sizeof(*out));
    if (f->count < 5 || f->n <= 0) {
        return 0;
    }
    out->judged = 1;
    const uint64_t s = f->seq - 2u; /* the judged picture: two after it pushed */
    const int s0 = slotOf(s - 2u), sb = slotOf(s - 1u), ss = slotOf(s), sa = slotOf(s + 1u),
              s4 = slotOf(s + 2u);
    static uint8_t once[ICO_FLICK_TILES_MAX], turn[ICO_FLICK_TILES_MAX];
    int nOnce = 0, nTurn = 0, quiet = 0, jOnce = 0, jTurn = 0;
    for (int j = 0; j < f->n; j++) {
        once[j] = turn[j] = 0;
        /* the steps as colours: each the sum of its three channels' sizes */
        int a = 0, b = 0, d = 0, before = 0, after = 0, again = 0, move = 0;
        for (int c = 0; c < 3; c++) {
            const int p0 = f->v[s0][j][c], p1 = f->v[sb][j][c], p2 = f->v[ss][j][c],
                      p3 = f->v[sa][j][c], p4 = f->v[s4][j][c];
            a += absi(p2 - p1);
            b += absi(p3 - p2);
            d += absi(p3 - p1);
            before += absi(p1 - p0);
            after += absi(p4 - p3);
            again += absi(p4 - p2);
            const int m = absi(p1 - p0) > absi(p3 - p1) ? absi(p1 - p0) : absi(p3 - p1);
            move = m > move ? m : move;
            move = absi(p4 - p3) > move ? absi(p4 - p3) : move;
        }
        quiet += move <= ICO_FLICK_LONE_T / 2;
        const int lo = a < b ? a : b;
        if (lo < ICO_FLICK_LONE_T || 4 * d > lo) {
            continue; /* not apart from both neighbours, or they disagree */
        }
        if (4 * before <= lo && 4 * after <= lo) {
            once[j] = 1;
            nOnce++;
            jOnce = lo > jOnce ? lo : jOnce;
        }
        if (4 * again <= lo) {
            turn[j] = 1;
            nTurn++;
            jTurn = lo > jTurn ? lo : jTurn;
        }
    }
    out->moving = 100 * quiet < ICO_FLICK_LONE_QUIET_PCT * f->n;
    if (out->moving) {
        nOnce = 0; /* a picture in motion: no single picture judged */
    }
    const int isTurn = nTurn >= ICO_FLICK_LONE_TILES && nTurn >= nOnce;
    if (!isTurn && nOnce < ICO_FLICK_LONE_TILES) {
        return 0;
    }
    const uint8_t *hit = isTurn ? turn : once;
    int x0 = f->gx, y0 = f->gy, x1 = 0, y1 = 0;
    for (int j = 0; j < f->n; j++) {
        if (hit[j]) {
            boxAdd(j, f->gx, &x0, &y0, &x1, &y1);
        }
    }
    const IcoFlickMeta *m = &f->meta[ss];
    out->replay = m->replay;
    out->frame = m->frame;
    out->stage = m->stage;
    out->scene = m->scene;
    out->tiles = isTurn ? nTurn : nOnce;
    out->jump = isTurn ? jTurn : jOnce;
    out->tx0 = x0;
    out->ty0 = y0;
    out->tx1 = x1;
    out->ty1 = y1;
    out->kind = isTurn ? ICO_FLICK_LONE_TURN : ICO_FLICK_LONE_ONCE;
    out->shape = ico_flick_shape(hit, f->gx, f->gy, &out->side);
    return 1;
}

int ico_flick_shape(const uint8_t *hit, int gx, int gy, int *side)
{
    /* per diagonal: the tiles on each side more than a tile from it, those
       hit, and the hits within one and a half tiles of it with their span */
    int total[2][2] = {{0, 0}, {0, 0}}, hits[2][2] = {{0, 0}, {0, 0}};
    int near[2] = {0, 0}, all = 0;
    double umin[2] = {2.0, 2.0}, umax[2] = {-1.0, -1.0};
    const double tile = 1.0 / (double)gy, nearBand = 1.5 / (double)gy;
    *side = 0;
    for (int y = 0; y < gy; y++) {
        for (int x = 0; x < gx; x++) {
            const double u = ((double)x + 0.5) / (double)gx, v = ((double)y + 0.5) / (double)gy;
            const int h = hit[y * gx + x] != 0;
            all += h;
            for (int g = 0; g < 2; g++) {
                const double d = g == 0 ? v - u : v - (1.0 - u);
                if (d < -tile || d > tile) {
                    const int below = d > 0.0;
                    total[g][below]++;
                    hits[g][below] += h;
                }
                if (h && fabs(d) <= nearBand) {
                    near[g]++;
                    umin[g] = u < umin[g] ? u : umin[g];
                    umax[g] = u > umax[g] ? u : umax[g];
                }
            }
        }
    }
    if (all == 0) {
        return ICO_FLICK_SHAPE_OTHER;
    }
    for (int g = 0; g < 2; g++) {
        for (int below = 0; below < 2; below++) {
            const int t = total[g][below], o = total[g][1 - below];
            if (t > 0 && o > 0 && 100 * hits[g][below] >= ICO_FLICK_LONE_FILL_PCT * t &&
                100 * hits[g][1 - below] <= ICO_FLICK_LONE_EMPTY_PCT * o) {
                *side = below;
                return g == 0 ? ICO_FLICK_SHAPE_TRI_TLBR : ICO_FLICK_SHAPE_TRI_TRBL;
            }
        }
    }
    for (int g = 0; g < 2; g++) {
        if (100 * near[g] >= ICO_FLICK_LONE_ALONG_PCT * all && umax[g] - umin[g] >= 0.5) {
            return g == 0 ? ICO_FLICK_SHAPE_DIAG_TLBR : ICO_FLICK_SHAPE_DIAG_TRBL;
        }
    }
    return ICO_FLICK_SHAPE_OTHER;
}

const char *ico_flick_shape_words(int shape, int side)
{
    switch (shape) {
    case ICO_FLICK_SHAPE_DIAG_TLBR:
        return "along the top-left to bottom-right diagonal";
    case ICO_FLICK_SHAPE_DIAG_TRBL:
        return "along the top-right to bottom-left diagonal";
    case ICO_FLICK_SHAPE_TRI_TLBR:
        return side ? "filling the triangle below the top-left to bottom-right diagonal"
                    : "filling the triangle above the top-left to bottom-right diagonal";
    case ICO_FLICK_SHAPE_TRI_TRBL:
        return side ? "filling the triangle below the top-right to bottom-left diagonal"
                    : "filling the triangle above the top-right to bottom-left diagonal";
    default:
        return "elsewhere";
    }
}

int ico_flick_lone_text(char *out, size_t size, uint32_t no, const IcoFlickLone *l, int gx, int gy)
{
    return snprintf(out, size,
                    "lone picture %u: frame %u (replay %u, stage %d), %d tiles %d,%d-%d,%d of "
                    "%dx%d, steps of %d levels each way (the channels summed), %s, %s",
                    no, l->frame, l->replay, l->stage, l->tiles, l->tx0, l->ty0, l->tx1, l->ty1, gx,
                    gy, l->jump, ico_flick_shape_words(l->shape, l->side),
                    l->kind == ICO_FLICK_LONE_TURN ? "two pictures shown in turn" : "shown once");
}

int ico_flick_lone_ten_text(char *out, size_t size, const IcoFlickLoneCounts *d, double seconds)
{
    return snprintf(out, size,
                    "flicker watch: lone pictures in %.1f s: %llu of %llu pictures looked at (%llu "
                    "along the top-left to bottom-right diagonal, %llu along the top-right to "
                    "bottom-left diagonal, %llu filling one triangle of the top-left to "
                    "bottom-right diagonal, %llu filling one triangle of the top-right to "
                    "bottom-left diagonal, %llu elsewhere; the largest %d tiles); %llu of them two "
                    "pictures shown in turn, %llu shown once; %llu of the pictures looked at in "
                    "motion (a picture shown once not judged there)",
                    seconds, (unsigned long long)d->lone, (unsigned long long)d->looked,
                    (unsigned long long)d->shape[ICO_FLICK_SHAPE_DIAG_TLBR],
                    (unsigned long long)d->shape[ICO_FLICK_SHAPE_DIAG_TRBL],
                    (unsigned long long)d->shape[ICO_FLICK_SHAPE_TRI_TLBR],
                    (unsigned long long)d->shape[ICO_FLICK_SHAPE_TRI_TRBL],
                    (unsigned long long)d->shape[ICO_FLICK_SHAPE_OTHER], d->largest,
                    (unsigned long long)d->turns, (unsigned long long)(d->lone - d->turns),
                    (unsigned long long)d->moving);
}

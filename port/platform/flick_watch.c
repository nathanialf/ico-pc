/*
 * port/platform/flick_watch.c
 *
 * The flicker watch's rule (flick_watch.h).
 */
#include "flick_watch.h"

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

/* the tile's own motion: the median size of its steps into the pictures
   from hi down (at most ICO_FLICK_MOTION, none before first + 1), with the
   steps into s0 .. s1 added (the jump's inner steps; s0 > s1 none) */
static int motionOf(const IcoFlick *f, uint64_t first, uint64_t hi, uint64_t s0, uint64_t s1, int j,
                    int c)
{
    uint8_t x[ICO_FLICK_MOTION + ICO_FLICK_K];
    int n = 0;
    for (uint64_t q = hi; q >= first + 1u && n < ICO_FLICK_MOTION; q--) {
        x[n++] = (uint8_t)absi(stepAt(f, q, j, c));
        if (q == 0) {
            break;
        }
    }
    for (uint64_t q = s0; q <= s1 && n < (int)sizeof(x); q++) {
        x[n++] = (uint8_t)absi(stepAt(f, q, j, c));
    }
    return medianOf(x, n);
}

/* tile j jumps at s and is back at a (the rule in flick_watch.h): its
   largest passing jump, -1 none; *m its motion */
static int tileEvent(const IcoFlick *f, uint64_t first, uint64_t s, uint64_t a, int j, int *m)
{
    int best = -1;
    for (int c = 0; c < 3; c++) {
        const int da = stepAt(f, a, j, c);
        if (absi(da) < ICO_FLICK_T) {
            continue;
        }
        const int ds = stepAt(f, s, j, c);
        const int jump = absi(ds) < absi(da) ? absi(ds) : absi(da);
        if (jump < ICO_FLICK_T) {
            continue;
        }
#ifndef ICO_FLICK_MUTANT_NO_RETURN
        /* the return: back the other way, to within half the jump (the
           tests' mutant, flick_watch_mutant, leaves this out and must fail
           them) */
        if ((ds > 0) == (da > 0) || 2 * absi(ds + da) > jump) {
            continue;
        }
#endif
        int flat = 1;
        for (uint64_t q = s + 1u; q < a && flat; q++) {
            flat = 2 * absi(stepAt(f, q, j, c)) <= jump;
        }
        if (!flat) {
            continue;
        }
        const int mo = motionOf(f, first, s - 1u, s + 1u, a - 1u, j, c);
        if (jump < ICO_FLICK_T + 2 * mo) {
            continue;
        }
        if (jump > best) {
            best = jump;
            *m = mo;
        }
    }
    return best;
}

/* tile j's step into a is a jump: its size, -1 none.  The motion is the
   largest of its own and its eight neighbours' (each the median of its
   steps before a): an edge of a moving thing entering a still tile has a
   moving neighbour behind it */
/* tile j's motion before picture a in channel c (motionOf from a - 1),
   kept for the newest picture's push (its neighbours ask it again) */
static int motionBefore(IcoFlick *f, uint64_t first, uint64_t a, int j, int c)
{
    if (a != f->seq) {
        return motionOf(f, first, a - 1u, 1u, 0u, j, c);
    }
    int16_t *m = &f->mot[j][c];
    if (*m < 0) {
        *m = (int16_t)motionOf(f, first, a - 1u, 1u, 0u, j, c);
    }
    return *m;
}

static int tileJump(IcoFlick *f, uint64_t first, uint64_t a, int j)
{
    int best = -1;
    const int x = j % f->gx, y = j / f->gx;
    for (int c = 0; c < 3; c++) {
        const int da = absi(stepAt(f, a, j, c));
        if (da < ICO_FLICK_T) {
            continue;
        }
        int mo = 0;
        for (int yy = y - 1; yy <= y + 1; yy++) {
            for (int xx = x - 1; xx <= x + 1; xx++) {
                if (xx < 0 || yy < 0 || xx >= f->gx || yy >= f->gy) {
                    continue;
                }
                const int m = motionBefore(f, first, a, yy * f->gx + xx, c);
                mo = m > mo ? m : mo;
            }
        }
        if (da >= ICO_FLICK_T + 2 * mo && da > best) {
            best = da;
        }
    }
    return best;
}

/* a tile beside the jump's (within one tile of its box, not one of its
   tiles) jumps sharply at s or at a, not at both: the thing moved (a spark
   crossing the tiles leaves one as it enters the next), it did not vanish
   and come back in place (a tile at the jump's edge that steps at both,
   the two steps unlike, is the jump's own fringe) */
static int movedBeside(IcoFlick *f, uint64_t first, uint64_t s, uint64_t a, const uint8_t *hit,
                       int x0, int y0, int x1, int y1)
{
    for (int y = y0 - 1; y <= y1; y++) {
        for (int x = x0 - 1; x <= x1; x++) {
            if (x < 0 || y < 0 || x >= f->gx || y >= f->gy || hit[y * f->gx + x]) {
                continue;
            }
            const int j = y * f->gx + x;
            if ((tileJump(f, first, s, j) >= 0) != (tileJump(f, first, a, j) >= 0)) {
                return 1;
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
        /* the events: the shortest jump that came back at a */
        for (int k = 1; k <= ICO_FLICK_K; k++) {
            const uint64_t s = a - (uint64_t)k;
            if (s < first + 1u || (f->lastBack != 0 && s < f->lastBack)) {
                break;
            }
            int hits = 0, x0 = f->gx, y0 = f->gy, x1 = 0, y1 = 0, maxJ = 0, maxM = 0;
            uint8_t hit[ICO_FLICK_TILES_MAX];
            memset(hit, 0, sizeof(hit));
            for (int j = 0; j < f->n && hits <= limit; j++) {
                int m = 0;
                const int jump = tileEvent(f, first, s, a, j, &m);
                if (jump < 0) {
                    continue;
                }
                hit[j] = 1;
                hits++;
                boxAdd(j, f->gx, &x0, &y0, &x1, &y1);
                maxJ = jump > maxJ ? jump : maxJ;
                maxM = m > maxM ? m : maxM;
            }
            if (hits == 0) {
                continue;
            }
            if (hits > limit) {
                bits |= ICO_FLICK_OUT_WHOLE; /* over the whole picture: not local */
                break;
            }
            if (f->meta[slotOf(s)].gmed > ICO_FLICK_Q || ma->gmed > ICO_FLICK_Q) {
                continue; /* the rest of the picture moved too */
            }
            if (movedBeside(f, first, s, a, hit, x0, y0, x1, y1)) {
                bits |= ICO_FLICK_OUT_MOVED; /* a small thing crossing the tiles */
                eventAtA = 1;                /* its step at a is no jump of its own */
                break;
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
            for (int i = 0; i < f->npending; i++) {
                if (f->pending[i].seq == s) {
                    e->jumpId = f->pending[i].id;
                    f->pending[i] = f->pending[--f->npending];
                    break;
                }
            }
            f->lastBack = a;
            bits |= ICO_FLICK_OUT_EVENT;
            eventAtA = 1;
            break;
        }
        /* the jump alone, at its first picture (not an event's return) */
        if (!eventAtA && ma->gmed <= ICO_FLICK_Q) {
            int hits = 0, x0 = f->gx, y0 = f->gy, x1 = 0, y1 = 0, maxJ = 0;
            for (int j = 0; j < f->n && hits <= limit; j++) {
                const int jump = tileJump(f, first, a, j);
                if (jump < 0) {
                    continue;
                }
                hits++;
                boxAdd(j, f->gx, &x0, &y0, &x1, &y1);
                maxJ = jump > maxJ ? jump : maxJ;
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
    return snprintf(
        out, size,
        "flicker watch in %.1f s: %llu pictures watched (%dx%d tiles, %zu bytes read "
        "back a picture, %.3f ms of the render thread a picture), %llu not watched; "
        "%llu jumps (%llu armed, %llu past the bounds), %llu events, %llu pictures "
        "kept in the jump, %llu let go, %llu jumps that did not return, %llu "
        "whole-picture changes, %llu things that moved across the tiles",
        seconds, (unsigned long long)d->pictures, d->gx, d->gy, ico_flick_bytes(d->gx, d->gy), per,
        (unsigned long long)d->gaps, (unsigned long long)d->jumps, (unsigned long long)d->armed,
        (unsigned long long)d->overBound, (unsigned long long)d->events,
        (unsigned long long)d->kept, (unsigned long long)d->letGo, (unsigned long long)d->expired,
        (unsigned long long)d->whole, (unsigned long long)d->moved);
}

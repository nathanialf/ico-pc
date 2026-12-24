/*
 * port/platform/cut_watch.c
 *
 * The cut watch's rule (cut_watch.h).
 */
#include "cut_watch.h"

#include <stdio.h>
#include <string.h>

void ico_cutw_reset(IcoCutWatch *c, int gx, int gy, uint32_t w, uint32_t h)
{
    memset(c, 0, sizeof(*c));
    c->gx = gx > ICO_FLICK_GX_MAX ? ICO_FLICK_GX_MAX : gx;
    c->gy = gy > ICO_FLICK_GY ? ICO_FLICK_GY : gy;
    c->n = c->gx * c->gy;
    c->w = w;
    c->h = h;
}

/* a tile's largest channel difference */
static int diff3(const uint8_t a[3], const uint8_t b[3])
{
    int d = 0;
    for (int k = 0; k < 3; k++) {
        const int e = (int)a[k] > (int)b[k] ? (int)a[k] - (int)b[k] : (int)b[k] - (int)a[k];
        d = e > d ? e : d;
    }
    return d;
}

/* the k-th largest of n values (k from 1), n at most ICO_FLICK_GY */
static int kthLargest(const int *v, int n, int k)
{
    int s[ICO_FLICK_GY];
    for (int i = 0; i < n; i++) {
        int j = i;
        while (j > 0 && s[j - 1] < v[i]) {
            s[j] = s[j - 1];
            j--;
        }
        s[j] = v[i];
    }
    return k >= 1 && k <= n ? s[k - 1] : 0;
}

/* the median of the tiles' differences between pictures i and j */
static int medianStep(const IcoCutWatch *c, int i, int j)
{
    int hist[256];
    memset(hist, 0, sizeof(hist));
    for (int t = 0; t < c->n; t++) {
        hist[diff3(c->v[i][t], c->v[j][t])]++;
    }
    int at = 0;
    for (int d = 0; d < 256; d++) {
        at += hist[d];
        if (2 * at >= c->n) {
            return d;
        }
    }
    return 255;
}

/* picture i's difference from picture r in tile t beyond what the motion
   of |i - r| pictures at m a picture and the roundings give */
static int excess(const IcoCutWatch *c, int i, int r, int t, int m)
{
    const int d = diff3(c->v[i][t], c->v[r][t]);
    const int gap = i > r ? i - r : r - i;
    return d - gap * m - ICO_CUTW_NOISE;
}

/* the run [a, a + L) of the window's pictures, per tile: the side's score
   (eSide: the smallest excess of the run's pictures over the picture
   before the run, the settled picture after it and the window's last
   picture; the last, because a run that holds the cut's own picture has
   the shot before the cut as its picture before, which differs anyway:
   the side must differ from the shot as it goes on too), the held one's
   (eStale, only where stale: the run's pictures within ICO_CUTW_NEAR of
   the picture before, the smallest excess over the settled and the last
   picture), and the settled step (mot) */
static void runScores(const IcoCutWatch *c, int a, int L, bool stale, int *eSide, int *eStale,
                      int *mot)
{
    const int after = a + L, last = c->count - 1;
    for (int t = 0; t < c->n; t++) {
        const int m = diff3(c->v[after][t], c->v[after + 1][t]);
        int side = 255, held = 255, bMax = 0;
        for (int i = a; i < after; i++) {
            const int eB = excess(c, i, a - 1, t, m);
            const int eA = excess(c, i, after, t, m);
            const int eL = excess(c, i, last, t, m);
            const int eAL = eA < eL ? eA : eL;
#if defined(ICO_CUTW_MUTANT_NO_AFTER)
            /* the tests' mutant: the side's difference from before alone */
            const int all = eB;
#else
            const int all = eB < eAL ? eB : eAL;
#endif
            side = all < side ? all : side;
            held = eAL < held ? eAL : held;
            const int dB = diff3(c->v[i][t], c->v[a - 1][t]);
            bMax = dB > bMax ? dB : bMax;
        }
        mot[t] = m;
        eSide[t] = side > 0 ? side : 0;
        eStale[t] = stale && bMax <= ICO_CUTW_NEAR && held > 0 ? held : 0;
    }
}

/* the widest run of neighbouring columns scoring ICO_CUTW_T or more: its
   [x0, x1) and the columns' scores; false none of ICO_CUTW_COLS */
static bool widest(const IcoCutWatch *c, const int *e, int *x0, int *x1, int *score)
{
    int col[ICO_FLICK_GY];
    const int k = c->gy / ICO_CUTW_ROWS > 0 ? c->gy / ICO_CUTW_ROWS : 1;
    int bestW = 0, run = 0;
    for (int x = 0; x <= c->gx; x++) {
        int s = 0;
        if (x < c->gx) {
            for (int y = 0; y < c->gy; y++) {
                col[y] = e[y * c->gx + x];
            }
            s = kthLargest(col, c->gy, k);
            score[x] = s;
        }
        if (x < c->gx && s >= ICO_CUTW_T) {
            run++;
            continue;
        }
        if (run > bestW) {
            bestW = run;
            *x0 = x - run;
            *x1 = x;
        }
        run = 0;
    }
    return bestW >= ICO_CUTW_COLS;
}

/* the event of kind at run [a, a + L) over the columns [x0, x1) */
static void fill(const IcoCutWatch *c, const IcoCutWindow *w, int kind, int a, int L, int x0,
                 int x1, const int *e, const int *score, const int *mot, IcoCutEvent *ev)
{
    memset(ev, 0, sizeof(*ev));
    ev->kind = kind;
    ev->tx0 = x0;
    ev->tx1 = x1;
    ev->ty0 = c->gy;
    ev->ty1 = 0;
    ev->level = 255;
    for (int x = x0; x < x1; x++) {
        ev->level = score[x] < ev->level ? score[x] : ev->level;
        ev->top = score[x] > ev->top ? score[x] : ev->top;
        for (int y = 0; y < c->gy; y++) {
            const int t = y * c->gx + x;
            if (e[t] >= ICO_CUTW_T) {
                ev->ty0 = y < ev->ty0 ? y : ev->ty0;
                ev->ty1 = y + 1 > ev->ty1 ? y + 1 : ev->ty1;
                ev->motion = mot[t] > ev->motion ? mot[t] : ev->motion;
            }
        }
    }
    if (ev->ty1 <= ev->ty0) {
        ev->ty0 = 0;
        ev->ty1 = c->gy;
    }
    const int base = w->before ? 1 : 0;
    ev->first = a - base;
    ev->pictures = L;
    ev->replay = c->replay[a];
    ev->frame = c->frame[a];
    ev->lastReplay = c->replay[a + L - 1];
    ev->lastFrame = c->frame[a + L - 1];
    for (int i = a; i < a + L; i++) {
        ev->keep += c->keep[i] != 0;
    }
}

void ico_cutw_judge(const IcoCutWatch *c, IcoCutWindow *w)
{
    int eSide[ICO_FLICK_TILES_MAX], eStale[ICO_FLICK_TILES_MAX], mot[ICO_FLICK_TILES_MAX];
    int score[ICO_FLICK_GX_MAX];
    w->events = 0;
    w->whole = 0;
    w->pictures = c->count;
    const int base = w->before ? 1 : 0;
    /* the cut is real for the held side: P0's median tile moved from P-1 */
    const bool real = base == 1 && c->count > 1 && medianStep(c, 1, 0) >= ICO_CUTW_T;
    const int start = base > 1 ? base : 1;
    for (int a = start; a <= base + ICO_CUTW_AFTER && w->events < ICO_CUTW_EVENTS; a++) {
        for (int L = 1; L <= ICO_CUTW_RUN; L++) {
            if (a + L + 1 >= c->count) {
                break; /* no settled picture and its step yet */
            }
            const bool stale = real && a == base;
            runScores(c, a, L, stale, eSide, eStale, mot);
            int x0 = 0, x1 = 0, kind = -1;
            if (widest(c, eSide, &x0, &x1, score)) {
                kind = ICO_CUTW_SIDE;
            } else if (stale && widest(c, eStale, &x0, &x1, score)) {
                kind = ICO_CUTW_STALE;
            }
            if (kind < 0) {
                continue;
            }
            if ((x1 - x0) * ICO_CUTW_WHOLE_DEN >= c->gx * ICO_CUTW_WHOLE_NUM) {
                w->whole++; /* the whole picture: not a side */
            } else {
                fill(c, w, kind, a, L, x0, x1, kind == ICO_CUTW_SIDE ? eSide : eStale, score, mot,
                     &w->ev[w->events++]);
            }
            a += L - 1; /* on from the run's settled picture */
            break;
        }
    }
}

void ico_cutw_count(IcoCutCounts *k, const IcoCutWindow *w)
{
    k->windows++;
    k->cuts[w->why >= 0 && w->why < ICO_CUTW_WHY_COUNT ? w->why : 0]++;
    k->closed[w->closed >= 0 && w->closed < 3 ? w->closed : 0]++;
    k->events += (uint64_t)w->events;
    for (int i = 0; i < w->events; i++) {
        k->side += w->ev[i].kind == ICO_CUTW_SIDE;
        k->stale += w->ev[i].kind == ICO_CUTW_STALE;
        k->keepEvents += ico_cutw_event_on_keep(&w->ev[i]) != 0;
    }
    k->whole += (uint64_t)w->whole;
    if (w->mixed) {
        k->mixed++;
    } else if (w->sw >= 0 && w->sw < ICO_CUTW_SWITCHES) {
        k->swWindows[w->sw]++;
        k->swEvents[w->sw] += (uint64_t)w->events;
    }
}

/* the open window closed: judged, handed out */
static void cut_watch_finish(IcoCutWatch *c, int why, IcoCutWindow *closed)
{
    c->cur.closed = why;
    ico_cutw_judge(c, &c->cur);
    *closed = c->cur;
    if (c->tilesOut != NULL && c->cur.events > 0) {
        /* its pictures for the report's file, before the next window takes
           the places */
        IcoCutTiles *o = c->tilesOut;
        o->gx = c->gx;
        o->gy = c->gy;
        o->pictures = c->count;
        o->before = c->cur.before;
        for (int i = 0; i < c->count; i++) {
            memcpy(o->v[i], c->v[i], (size_t)c->n * 3u);
            o->replay[i] = c->replay[i];
            o->frame[i] = c->frame[i];
            o->sw[i] = c->sw[i];
            o->keep[i] = c->keep[i];
        }
        o->valid = 1;
    }
    c->open = 0;
    c->count = 0;
}

int ico_cutw_push(IcoCutWatch *c, const IcoCutPic *p, int why, IcoCutWindow *closed)
{
    int out = 0;
    if (c->n <= 0 || p->rgba == NULL) {
        return 0;
    }
    if (why != ICO_CUTW_WHY_NONE) {
        if (c->open) {
            cut_watch_finish(c, ICO_CUTW_NEXT, closed);
            out = 1;
        }
        memset(&c->cur, 0, sizeof(c->cur));
        c->cur.why = why;
        c->cur.replay = p->replay;
        c->cur.frame = p->frame;
        c->cur.stage = p->stage;
        c->cur.scene = p->scene;
        c->cur.sw = p->sw;
        c->count = 0;
        if (c->havePrev) {
            memcpy(c->v[0], c->prev, sizeof(c->prev));
            c->replay[0] = c->prevReplay;
            c->frame[0] = c->prevFrame;
            c->sw[0] = c->prevSw;
            c->keep[0] = c->prevKeep;
            c->count = 1;
            c->cur.before = 1;
        }
        c->open = 1;
    }
    for (int t = 0; t < c->n; t++) {
        memcpy(c->prev[t], p->rgba + (size_t)t * 4u, 3);
    }
    c->prevReplay = p->replay;
    c->prevFrame = p->frame;
    c->prevSw = p->sw;
    c->prevKeep = p->keep;
    c->havePrev = 1;
    if (!c->open) {
        return out;
    }
    memcpy(c->v[c->count], c->prev, sizeof(c->prev));
    c->replay[c->count] = p->replay;
    c->frame[c->count] = p->frame;
    c->sw[c->count] = p->sw;
    c->keep[c->count] = p->keep;
    c->cur.mixed |= p->sw != c->cur.sw;
    c->count++;
    if (c->count >= ICO_CUTW_PICS) {
        cut_watch_finish(c, ICO_CUTW_FULL, closed);
        out = 1;
    }
    return out;
}

int ico_cutw_break(IcoCutWatch *c, IcoCutWindow *closed)
{
    c->havePrev = 0;
    if (!c->open) {
        return 0;
    }
    cut_watch_finish(c, ICO_CUTW_GAP, closed);
    return 1;
}

int ico_cutw_event_on_keep(const IcoCutEvent *e)
{
    return e->pictures > 0 && e->keep >= e->pictures;
}

int ico_cutw_tiles_write(FILE *fp, uint32_t no, const IcoCutWindow *w, const IcoCutTiles *t)
{
    static const char hex[] = "0123456789abcdef";
    if (fp == NULL || w == NULL || t == NULL || !t->valid) {
        return -1;
    }
    int bad = fprintf(fp, "ico cut watch tiles 1\n") < 0;
    bad |= fprintf(fp,
                   "cut %u frame %u replay %u stage %d scene %d why %d sw %d mixed %d closed %d "
                   "gx %d gy %d pictures %d before %d events %d whole %d\n",
                   no, w->frame, w->replay, w->stage, w->scene, w->why, w->sw, w->mixed, w->closed,
                   t->gx, t->gy, t->pictures, t->before, w->events, w->whole) < 0;
    for (int i = 0; i < w->events && i < ICO_CUTW_EVENTS; i++) {
        const IcoCutEvent *e = &w->ev[i];
        bad |= fprintf(fp,
                       "event %d kind %d columns %d %d rows %d %d first %d pictures %d replays %u "
                       "%u frames %u %u level %d %d motion %d keep %d\n",
                       i, e->kind, e->tx0, e->tx1, e->ty0, e->ty1, e->first, e->pictures, e->replay,
                       e->lastReplay, e->frame, e->lastFrame, e->level, e->top, e->motion,
                       e->keep) < 0;
    }
    const int n = t->gx * t->gy;
    char line[ICO_FLICK_TILES_MAX * 6 + 1];
    for (int i = 0; i < t->pictures && i < ICO_CUTW_PICS; i++) {
        int at = 0;
        for (int k = 0; k < n; k++) {
            for (int ch = 0; ch < 3; ch++) {
                line[at++] = hex[t->v[i][k][ch] >> 4];
                line[at++] = hex[t->v[i][k][ch] & 15u];
            }
        }
        line[at] = '\0';
        bad |= fprintf(fp, "pic %d replay %u frame %u sw %d keep %d %s\n", i - t->before,
                       t->replay[i], t->frame[i], t->sw[i], t->keep[i], line) < 0;
    }
    return bad ? -1 : 0;
}

const char *ico_cutw_why_words(int why)
{
    switch (why) {
    case ICO_CUTW_WHY_CUT:
        return "the frame's cut snap";
    case ICO_CUTW_WHY_FADE:
        return "the frame's fade snap";
    case ICO_CUTW_WHY_STAGE:
        return "a stage change";
    case ICO_CUTW_WHY_TEST:
        return "the tests' cut";
    default:
        return "none";
    }
}

static const char *closedWords(int closed)
{
    return closed == ICO_CUTW_NEXT  ? "to the next cut"
           : closed == ICO_CUTW_GAP ? "to a picture not watched"
                                    : "to the window's end";
}

int ico_cutw_window_text(char *out, size_t size, uint32_t no, const IcoCutWindow *w,
                         const char *swName, int gx, int gy, uint32_t pw, uint32_t ph)
{
    int n = snprintf(out, size,
                     "cut %u: frame %u (replay %u, stage %d%s; %s), %d pictures watched from %s "
                     "(%s), under %s%s:",
                     no, w->frame, w->replay, w->stage, w->scene ? ", a cutscene" : "",
                     ico_cutw_why_words(w->why), w->pictures,
                     w->before ? "the picture before it" : "its own picture",
                     closedWords(w->closed), swName ? swName : "?",
                     w->mixed ? " (another switch inside the window: counted apart)" : "");
    for (int i = 0; i < w->events && n >= 0 && (size_t)n < size; i++) {
        const IcoCutEvent *e = &w->ev[i];
        const uint32_t px0 =
            gx > 0 ? (uint32_t)((uint64_t)pw * (uint32_t)e->tx0 / (uint32_t)gx) : 0;
        const uint32_t px1 =
            gx > 0 ? (uint32_t)((uint64_t)pw * (uint32_t)e->tx1 / (uint32_t)gx) : 0;
        n += snprintf(out + n, size - (size_t)n,
                      "%s %s: tile columns %d-%d of %d (pixels %u-%u of %u), rows %d-%d of %d, %d "
                      "picture%s from %s (frames %u to %u, replays %u to %u), by %d to %d levels "
                      "at the columns' median tile (the settled pictures' own step at most %d "
                      "level%s a picture)",
                      i ? ";" : "",
                      e->kind == ICO_CUTW_STALE
                          ? "a side held from the picture before the cut"
                          : "a side differing from the pictures before and after it",
                      e->tx0, e->tx1 - 1, gx, px0, px1, pw, e->ty0, e->ty1 - 1, gy, e->pictures,
                      e->pictures == 1 ? "" : "s", e->first == 0 ? "the cut's own" : "after it",
                      e->frame, e->lastFrame, e->replay, e->lastReplay, e->level, e->top, e->motion,
                      e->motion == 1 ? "" : "s");
        if (e->first > 0 && n >= 0 && (size_t)n < size) {
            n += snprintf(out + n, size - (size_t)n, " (from the cut's picture %d)", e->first);
        }
        if (ico_cutw_event_on_keep(e) && n >= 0 && (size_t)n < size) {
            n += snprintf(out + n, size - (size_t)n,
                          ", on keep frames alone (lists 11 and 12 drawn over the held "
                          "picture: the game's 2D at a fade or load, counted apart)");
        }
    }
    if (w->events == 0 && n >= 0 && (size_t)n < size) {
        n += snprintf(out + n, size - (size_t)n, " no side of the picture wrong");
    }
    if (w->whole > 0 && n >= 0 && (size_t)n < size) {
        n += snprintf(out + n, size - (size_t)n,
                      "; %d run%s over the whole picture (a fade, a flash or the whole picture "
                      "drawn wrong: not a side)",
                      w->whole, w->whole == 1 ? "" : "s");
    }
    (void)ph;
    return n;
}

void ico_cutw_counts_diff(const IcoCutCounts *now, const IcoCutCounts *then, IcoCutCounts *d)
{
    /* every field a uint64_t: the struct as an array of them */
    const uint64_t *a = (const uint64_t *)(const void *)now;
    const uint64_t *b = (const uint64_t *)(const void *)then;
    uint64_t *o = (uint64_t *)(void *)d;
    for (size_t i = 0; i < sizeof(IcoCutCounts) / sizeof(uint64_t); i++) {
        o[i] = a[i] - b[i];
    }
}

static const char *plural(uint64_t n)
{
    return n == 1 ? "" : "s";
}

int ico_cutw_counts_text(char *out, size_t size, const IcoCutCounts *d,
                         const char *const names[ICO_CUTW_SWITCHES])
{
    typedef unsigned long long ull;
    int n = snprintf(
        out, size,
        "%llu cut%s (%llu by the frame's cut snap, %llu by its fade snap, %llu by a stage "
        "change, %llu by the tests' cut; %llu watched to the window's end, %llu to the next cut, "
        "%llu to a picture not watched), %llu event%s (%llu side%s differing from the pictures "
        "before and after it, %llu held from the picture before the cut), %llu whole-picture "
        "run%s; pictures: %llu armed, %llu kept, %llu let go, %llu not armed; %llu KB of tile "
        "means kept; %llu of the events on keep frames alone; ",
        (ull)d->windows, plural(d->windows), (ull)d->cuts[ICO_CUTW_WHY_CUT],
        (ull)d->cuts[ICO_CUTW_WHY_FADE], (ull)d->cuts[ICO_CUTW_WHY_STAGE],
        (ull)d->cuts[ICO_CUTW_WHY_TEST], (ull)d->closed[ICO_CUTW_FULL],
        (ull)d->closed[ICO_CUTW_NEXT], (ull)d->closed[ICO_CUTW_GAP], (ull)d->events,
        plural(d->events), (ull)d->side, plural(d->side), (ull)d->stale, (ull)d->whole,
        plural(d->whole), (ull)d->armed, (ull)d->kept, (ull)d->letGo, (ull)d->overBound,
        (ull)(d->bytes / 1024u), (ull)d->keepEvents);
    if (n >= 0 && (size_t)n < size) {
        n += ico_cutw_tally_text(out + n, size - (size_t)n, d, names);
    }
    return n;
}

int ico_cutw_tally_text(char *out, size_t size, const IcoCutCounts *d,
                        const char *const names[ICO_CUTW_SWITCHES])
{
    int n = snprintf(out, size, "by the switch in force:");
    for (int s = 0; s < ICO_CUTW_SWITCHES && n >= 0 && (size_t)n < size; s++) {
        n += snprintf(out + n, size - (size_t)n, "%s %s %llu cut%s %llu event%s", s ? "," : "",
                      names && names[s] ? names[s] : "?", (unsigned long long)d->swWindows[s],
                      d->swWindows[s] == 1 ? "" : "s", (unsigned long long)d->swEvents[s],
                      d->swEvents[s] == 1 ? "" : "s");
    }
    if (n >= 0 && (size_t)n < size) {
        n += snprintf(out + n, size - (size_t)n, "; %llu cut%s with another switch inside",
                      (unsigned long long)d->mixed, d->mixed == 1 ? "" : "s");
    }
    return n;
}

/*
 * port/fmv/movie_pace.c
 *
 * movie_pace.h.  The comments name the ito/mpeg code each step follows.
 */
#include "movie_pace.h"
#include <stdio.h>
#include <string.h>

void ico_movie_pace_init(IcoMoviePace *p)
{
    memset(p, 0, sizeof(*p));
}

void ico_movie_pace_start(IcoMoviePace *p)
{
    p->running = 1; /* startDisplay: dispRunning = 1 */
}

int ico_movie_pace_vblank(IcoMoviePace *p, int field)
{
    /* vblankHandler: the oldest tag (voBufGetTag), status 2 -> 1 on an even
       field, 1 -> 0 on an odd one; handler_endimage then voBufDecCount */
    if (!p->running || p->count == 0) {
        return ICO_PACE_NONE;
    }
    if (field == 0 && !p->head_shown) {
        p->head_shown = 1;
        p->shown++;
        if (p->on_show != NULL) {
            p->on_show();
        }
        return ICO_PACE_SHOW;
    }
    if (field != 0 && p->head_shown) {
        p->head_shown = 0;
        p->count--;
        p->freed++;
        return ICO_PACE_FREE;
    }
    return ICO_PACE_NONE;
}

int ico_movie_pace_room(const IcoMoviePace *p)
{
    return p->count < ICO_MOVIE_SLOTS; /* voBufGetData: !isFull */
}

void ico_movie_pace_put(IcoMoviePace *p)
{
    p->count++; /* voBufIncCount */
    p->decoded++;
}

int ico_movie_pace_poll_due(const IcoMoviePace *p)
{
    return p->decoded >= ICO_MOVIE_POLL_AFTER;
}

int ico_movie_pace_check_end(IcoMoviePace *p, int64_t total, int freed_now)
{
    if (p->ended) {
        return p->ended;
    }
    if (p->abort_pending && (freed_now || ico_movie_pace_room(p))) {
        /* decBitStrm0 leaves its loop at the abort once a slot is free;
           readMpeg sees state 3 and ends */
        p->ended = 2;
    } else if (total >= 0 && p->decoded >= (uint64_t)total) {
        /* the last picture is in the ring: videoDecIsFlushed */
        p->ended = 1;
    }
    if (p->ended) {
        p->running = 0; /* endDisplay */
    }
    return p->ended;
}

/* --- late fields (movie_pace.h) ------------------------------------------- */

int ico_movie_late_note(IcoMovieLate *l, uint64_t show_ns, uint64_t period_ns)
{
    if (l->on || period_ns == 0) {
        return 0;
    }
    if (show_ns < ICO_MOVIE_LATE_PERIODS * period_ns) {
        l->run = 0;
        return 0;
    }
    if (++l->run < ICO_MOVIE_LATE_RUN) {
        return 0;
    }
    l->on = 1;
    l->quick = 0;
    return 1;
}

int ico_movie_late_done(IcoMovieLate *l, uint64_t job_ns, uint64_t period_ns)
{
    if (!l->on || period_ns == 0) {
        return 0;
    }
    /* under one and a half vsyncs */
    if (2 * job_ns >= 3 * period_ns) {
        l->quick = 0;
        return 0;
    }
    if (++l->quick < ICO_MOVIE_LATE_BACK_RUN) {
        return 0;
    }
    l->on = 0;
    l->run = 0;
    l->quick = 0;
    return 1;
}

void ico_movie_times_add(uint64_t *sum, uint64_t *max, uint32_t *n, uint64_t ns)
{
    *sum += ns;
    if (max != NULL && ns > *max) {
        *max = ns;
    }
    if (n != NULL) {
        (*n)++;
    }
}

static double ms_of(uint64_t ns)
{
    return (double)ns / 1e6;
}

static double mean_ms(uint64_t ns, uint32_t n)
{
    return n != 0 ? (double)ns / 1e6 / (double)n : 0.0;
}

const char *ico_movie_times_line(const IcoMovieTimes *t, uint32_t vsyncs, uint64_t period_ns,
                                 char *buf, size_t size)
{
    /* the movie's own length (its vsyncs) against the time they took */
    const double filmS = (double)vsyncs * (double)period_ns / 1e9;
    const double playS = (double)t->playNs / 1e9;

    snprintf(buf, size,
             "preroll %.0f ms; %u pictures decoded in %.1f ms each (longest %.1f ms); %u "
             "fields drawn and presented with the movie waiting, %.1f ms each (longest %.1f ms, "
             "the first %.1f ms); %u fields handed to the render thread and not waited for (%u "
             "timed, %.1f ms each there, longest %.1f ms), %u left out (the one before still "
             "being drawn); %.1f s of movie played in %.1f s (%.0f %% of its speed)",
             ms_of(t->prerollNs), (unsigned)t->decodes, mean_ms(t->decodeNs, t->decodes),
             ms_of(t->decodeMaxNs), (unsigned)t->shows, mean_ms(t->showNs, t->shows),
             ms_of(t->showMaxNs), ms_of(t->firstShowNs), (unsigned)t->handed, (unsigned)t->jobs,
             mean_ms(t->jobNs, t->jobs), ms_of(t->jobMaxNs), (unsigned)t->left, filmS, playS,
             playS > 0.0 ? 100.0 * filmS / playS : 0.0);
    return buf;
}

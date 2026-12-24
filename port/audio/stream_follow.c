/*
 * port/audio/stream_follow.c
 *
 * How far each ADPCM stream is behind the game, and how it is due to make
 * that up (stream_follow.h).
 */
#include "stream_follow.h"

#include <string.h>

#define SLOTS 48
#define MEAN 16 /* callbacks: 160 ms at 10 ms, two pictures of a slow game */

static struct {
    uint64_t game, time; /* at the key-on */
    uint64_t seen;       /* the SPU2's time at the last callback */
    int64_t lost, last;  /* the device's, at the key-on and at the last callback */
    int64_t moved;       /* frames, since then: cut */
    double made;         /* and by playing faster */
    double rate;         /* frames made up a frame, now; 0: not faster */
    int64_t behind;      /* at the last callback */
    int64_t sum;         /* of hist */
    int32_t hist[MEAN];
    int n, at;
} A[SLOTS];

static int64_t worst; /* this callback's, of the streams seen so far */
static int seen;
static int64_t faster_for; /* the longest a stream played faster in the frames before it */
static double made_all;
static uint64_t faster_all;

/* the 10 s line's, through __atomic */
static struct {
    uint64_t moved, moves, made_ms, faster_ms;
    int behind_ms, playing;
} N;

void ico_follow_start(int slot, const IcoAudioClock *c, uint64_t time)
{
    memset(&A[slot], 0, sizeof A[slot]);
    A[slot].game = c->game;
    A[slot].lost = A[slot].last = c->lost;
    A[slot].time = A[slot].seen = time;
}

int ico_follow_due(int slot, const IcoAudioClock *c, uint64_t time, unsigned pitch, unsigned *add)
{
    const int64_t hole = c->lost - A[slot].last;
    const int64_t since = (int64_t)(time - A[slot].seen);
    const unsigned more = pitch / ICO_FOLLOW_FASTER;
    int64_t played, due, owed;

    if (A[slot].rate > 0.0 && since > 0) {
        A[slot].made += (double)since * A[slot].rate;
        made_all += (double)since * A[slot].rate;
        faster_for = since > faster_for ? since : faster_for;
    }
    played = (int64_t)(time - A[slot].time) + A[slot].moved + (int64_t)A[slot].made;
    A[slot].last = c->lost;
    A[slot].seen = time;
    *add = 0;

    if (pitch == 0) {
        /* as far behind as before the pause */
        A[slot].game = (uint64_t)((int64_t)c->game - played - A[slot].behind);
        A[slot].rate = 0.0;
        return 0;
    }
    A[slot].behind = (int64_t)(c->game - A[slot].game) - played;
    if (A[slot].n == MEAN) {
        A[slot].sum -= A[slot].hist[A[slot].at];
    } else {
        A[slot].n++;
    }
    A[slot].hist[A[slot].at] = (int32_t)A[slot].behind;
    A[slot].sum += A[slot].behind;
    A[slot].at = (A[slot].at + 1) % MEAN;
    due = A[slot].sum / A[slot].n;
    if (!seen || (due < 0 ? -due : due) > (worst < 0 ? -worst : worst)) {
        worst = due;
    }
    seen = 1;
    if (A[slot].n < MEAN) {
        return 0;
    }
    owed = c->lost - A[slot].lost - A[slot].moved - (int64_t)A[slot].made;
    if ((due < owed ? due : owed) >=
        (A[slot].rate > 0.0 ? ICO_FOLLOW_OFF_FRAMES : ICO_FOLLOW_ON_FRAMES)) {
        *add = more;
    }
    A[slot].rate = (double)*add / pitch;
    if (c->gap) {
        /* the hole just played, at once, as far as the game went on in it */
        due += hole > 0 ? hole : 0;
        due = due < A[slot].behind ? due : A[slot].behind;
    }
    due = due < owed ? due : owed;
    if (due < ICO_FOLLOW_CUT_FRAMES) {
        return 0;
    }
    return due < 48000 ? (int)due : 48000;
}

int ico_follow_acts(int slot)
{
    return A[slot].moved > 0 || A[slot].made > 0.0;
}

void ico_follow_moved(int slot, int frames)
{
    int i;

    A[slot].moved += frames;
    A[slot].behind -= frames;
    for (i = 0; i < A[slot].n; i++) {
        A[slot].hist[i] -= frames;
    }
    A[slot].sum -= (int64_t)frames * A[slot].n;
    __atomic_fetch_add(&N.moved, (uint64_t)frames, __ATOMIC_RELAXED);
    __atomic_fetch_add(&N.moves, 1u, __ATOMIC_RELAXED);
}

void ico_follow_publish(void)
{
    faster_all += (uint64_t)faster_for;
    __atomic_store_n(&N.behind_ms, (int)(worst / 48), __ATOMIC_RELAXED);
    __atomic_store_n(&N.playing, seen, __ATOMIC_RELAXED);
    __atomic_store_n(&N.made_ms, (uint64_t)(made_all / 48.0), __ATOMIC_RELAXED);
    __atomic_store_n(&N.faster_ms, faster_all / 48u, __ATOMIC_RELAXED);
    worst = 0;
    seen = 0;
    faster_for = 0;
}

void ico_follow_reset(void)
{
    memset(A, 0, sizeof A);
    worst = 0;
    seen = 0;
    faster_for = 0;
}

void ico_follow_note(IcoFollowNote *out)
{
    out->playing = __atomic_load_n(&N.playing, __ATOMIC_RELAXED);
    out->behind_ms = __atomic_load_n(&N.behind_ms, __ATOMIC_RELAXED);
    out->cut_ms = __atomic_load_n(&N.moved, __ATOMIC_RELAXED) / 48u;
    out->cuts = __atomic_load_n(&N.moves, __ATOMIC_RELAXED);
    out->made_ms = __atomic_load_n(&N.made_ms, __ATOMIC_RELAXED);
    out->faster_ms = __atomic_load_n(&N.faster_ms, __ATOMIC_RELAXED);
}

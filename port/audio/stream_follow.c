/*
 * port/audio/stream_follow.c
 *
 * How far each ADPCM stream is behind the game, and what it is due to be
 * moved on by (stream_follow.h).
 */
#include "stream_follow.h"

#include <string.h>

#define SLOTS 48
#define MEAN 16 /* callbacks: 160 ms at 10 ms, two pictures of a slow game */

static struct {
    uint64_t game, time; /* at the key-on */
    int64_t lost, last;  /* the device's, then and at the last callback */
    int64_t moved;       /* frames, since then */
    int64_t behind;      /* at the last callback */
    int64_t sum;         /* of hist */
    int32_t hist[MEAN];
    int n, at;
} A[SLOTS];

static int64_t worst; /* this callback's, of the streams seen so far */
static int seen;

/* the 10 s line's, through __atomic */
static struct {
    uint64_t moved, moves;
    int behind_ms, playing;
} N;

void ico_follow_start(int slot, const IcoAudioClock *c, uint64_t time)
{
    memset(&A[slot], 0, sizeof A[slot]);
    A[slot].game = c->game;
    A[slot].lost = A[slot].last = c->lost;
    A[slot].time = time;
}

int ico_follow_due(int slot, const IcoAudioClock *c, uint64_t time, int paused)
{
    int64_t played = (int64_t)(time - A[slot].time) + A[slot].moved;
    const int64_t hole = c->lost - A[slot].last;
    int64_t due, owed;

    A[slot].last = c->lost;

    if (paused) {
        /* as far behind as before the pause */
        A[slot].game = (uint64_t)((int64_t)c->game - played - A[slot].behind);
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
    if (c->gap) {
        /* the hole just played, at once, as far as the game went on in it */
        due += hole > 0 ? hole : 0;
        due = due < A[slot].behind ? due : A[slot].behind;
    }
    owed = c->lost - A[slot].lost - A[slot].moved;
    due = due < owed ? due : owed;
    if (due < (c->gap ? ICO_FOLLOW_GAP_FRAMES : ICO_FOLLOW_ANY_FRAMES)) {
        return 0;
    }
    return due < 48000 ? (int)due : 48000;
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
    __atomic_store_n(&N.behind_ms, (int)(worst / 48), __ATOMIC_RELAXED);
    __atomic_store_n(&N.playing, seen, __ATOMIC_RELAXED);
    worst = 0;
    seen = 0;
}

void ico_follow_reset(void)
{
    memset(A, 0, sizeof A);
    worst = 0;
    seen = 0;
}

int ico_follow_note(int *playing, unsigned long long *moved_ms, unsigned long long *moves)
{
    *playing = __atomic_load_n(&N.playing, __ATOMIC_RELAXED);
    *moved_ms = __atomic_load_n(&N.moved, __ATOMIC_RELAXED) / 48u;
    *moves = __atomic_load_n(&N.moves, __ATOMIC_RELAXED);
    return __atomic_load_n(&N.behind_ms, __ATOMIC_RELAXED);
}

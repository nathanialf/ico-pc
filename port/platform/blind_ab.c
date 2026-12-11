/*
 * port/platform/blind_ab.c
 *
 * The blind test's decisions (blind_ab.h).  Pure C.
 */
#include "blind_ab.h"

#include <stdio.h>
#include <string.h>

#include "blind_rows.h"

#define ROW_NAME(name, a, b, fn) name,
#define ROW_A(name, a, b, fn) a,
#define ROW_B(name, a, b, fn) b,

static const char *const k_names[] = {ICO_BLIND_ROWS(ROW_NAME)};
static const char *const k_armA[] = {ICO_BLIND_ROWS(ROW_A)};
static const char *const k_armB[] = {ICO_BLIND_ROWS(ROW_B)};

int ico_blind_rows(void)
{
    return (int)(sizeof(k_names) / sizeof(k_names[0]));
}

int ico_blind_row_find(const char *name)
{
    for (int i = 0; name != NULL && i < ico_blind_rows(); i++) {
        if (strcmp(name, k_names[i]) == 0) {
            return i;
        }
    }
    return -1;
}

const char *ico_blind_row_name(int row)
{
    return row >= 0 && row < ico_blind_rows() ? k_names[row] : "?";
}

const char *ico_blind_arm_words(int row, int arm)
{
    if (row < 0 || row >= ico_blind_rows() || (arm != 0 && arm != 1)) {
        return "?";
    }
    return arm ? k_armB[row] : k_armA[row];
}

uint64_t ico_blind_next(uint64_t *state)
{
    uint64_t z = (*state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

double ico_blind_gap_ms(uint64_t *state)
{
    const uint64_t span = (uint64_t)(ICO_BLIND_GAP_MAX_MS - ICO_BLIND_GAP_MIN_MS) + 1u;
    return ICO_BLIND_GAP_MIN_MS + (double)(ico_blind_next(state) % span);
}

void ico_blind_begin(IcoBlind *b, int row, uint64_t seed, double nowMs, unsigned seconds)
{
    memset(b, 0, sizeof(*b));
    b->active = 1;
    b->row = row;
    b->seed = b->rng = seed;
    b->arm = (int)(ico_blind_next(&b->rng) & 1u);
    b->startMs = nowMs;
    b->endMs = nowMs + 1000.0 * (double)seconds;
    b->nextMs = nowMs + ico_blind_gap_ms(&b->rng);
    b->lastFlipMs = -1.0;
}

int ico_blind_flip_due(const IcoBlind *b, double nowMs)
{
    return b->active && nowMs >= b->nextMs;
}

int ico_blind_over(const IcoBlind *b, double nowMs)
{
    return b->active && nowMs >= b->endMs;
}

int ico_blind_flip(IcoBlind *b, double nowMs)
{
    b->arm ^= 1;
    b->flips++;
    b->lastFlipMs = nowMs;
    b->lastFlipHit = 0;
    b->nextMs = nowMs + ico_blind_gap_ms(&b->rng);
    return b->arm;
}

int ico_blind_seen(IcoBlind *b, double nowMs, double *sinceMs)
{
    const double since = b->flips > 0 ? nowMs - b->lastFlipMs : -1.0;

    if (sinceMs != NULL) {
        *sinceMs = since;
    }
    if (since >= 0.0 && since <= ICO_BLIND_HIT_MS) {
        if (b->lastFlipHit) {
            b->repeats++;
            return ICO_BLIND_REPEAT;
        }
        b->lastFlipHit = 1;
        b->taps++;
        b->hits++;
        return ICO_BLIND_HIT;
    }
    b->taps++;
    b->falseAlarms++;
    return ICO_BLIND_FALSE_ALARM;
}

double ico_blind_chance(const IcoBlind *b, double nowMs)
{
    const double t = nowMs - b->startMs;
    double covered;

    if (b->flips == 0 || t <= 0.0) {
        return 0.0;
    }
    covered = (double)(b->flips - 1u) * ICO_BLIND_HIT_MS;
    covered += nowMs - b->lastFlipMs < ICO_BLIND_HIT_MS ? nowMs - b->lastFlipMs : ICO_BLIND_HIT_MS;
    return covered >= t ? 1.0 : covered / t;
}

int ico_blind_summary(const IcoBlind *b, double nowMs, char *buf, size_t n)
{
    const double rate = b->taps > 0 ? (double)b->hits / (double)b->taps : 0.0;

    return snprintf(buf, n,
                    "row %s, %.1f s, %u flips, %u taps, %u hits, %u false alarms, %u repeats; "
                    "hit rate %.3f, chance %.3f; seed %llu",
                    ico_blind_row_name(b->row), (nowMs - b->startMs) / 1000.0, b->flips, b->taps,
                    b->hits, b->falseAlarms, b->repeats, rate, ico_blind_chance(b, nowMs),
                    (unsigned long long)b->seed);
}

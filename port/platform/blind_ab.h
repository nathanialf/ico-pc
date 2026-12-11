/*
 * port/platform/blind_ab.h
 *
 * The blind test's decisions (docs/port/PICTURE_GATE.md, "The blind test"),
 * pure C, tested by blind_ab_test; the window's side is window_blind.c (a
 * release candidate on Android alone).  A run flips one row of
 * blind_rows.h between its arms at random gaps of ICO_BLIND_GAP_MIN_MS to
 * ICO_BLIND_GAP_MAX_MS (a seeded generator, splitmix64, the seed logged so a
 * run can be followed again) and takes the owner's "I saw it change" input:
 *
 *   a hit          the first input within ICO_BLIND_HIT_MS after a flip
 *   a repeat       another input within that window of a flip already hit
 *                  (not counted as an input)
 *   a false alarm  any other input
 *
 * Chance: inputs made at random moments, whatever the picture does, fall in
 * a flip's window with the probability the windows' share of the run's time
 * (ico_blind_chance): flips x ICO_BLIND_HIT_MS / the run's length (the last
 * window cut at the run's end; the gaps are longer than a window, so the
 * windows never overlap).  The verdict (tools/phone_report.py blind) tests
 * the hits against that probability.
 */
#ifndef ICO_PLATFORM_BLIND_AB_H
#define ICO_PLATFORM_BLIND_AB_H

#include <stddef.h>
#include <stdint.h>

#define ICO_BLIND_GAP_MIN_MS 4000.0
#define ICO_BLIND_GAP_MAX_MS 8000.0
#define ICO_BLIND_HIT_MS 1500.0
/* the run's own end (blind-ab's SECONDS): its default and range */
#define ICO_BLIND_SECONDS_DEFAULT 600u
#define ICO_BLIND_SECONDS_MIN 10u
#define ICO_BLIND_SECONDS_MAX 3600u

enum { ICO_BLIND_HIT = 0, ICO_BLIND_FALSE_ALARM, ICO_BLIND_REPEAT };

typedef struct IcoBlind {
    int active;
    int row; /* blind_rows.h, 0 .. ico_blind_rows() - 1 */
    int arm; /* 0 arm A, 1 arm B */
    uint64_t seed, rng;
    double startMs, endMs, nextMs, lastFlipMs;
    unsigned flips;  /* flips made */
    int lastFlipHit; /* the last flip's window had its hit */
    unsigned taps;   /* inputs counted: hits and false alarms */
    unsigned hits, falseAlarms, repeats;
} IcoBlind;

/* the rows of blind_rows.h: their count, the row of a name (-1 none), a
   row's name and its arms' words ("?" out of range) */
int ico_blind_rows(void);
int ico_blind_row_find(const char *name);
const char *ico_blind_row_name(int row);
const char *ico_blind_arm_words(int row, int arm);
/* the generator's next number (splitmix64) */
uint64_t ico_blind_next(uint64_t *state);
/* a gap before the next flip, ICO_BLIND_GAP_MIN_MS .. ICO_BLIND_GAP_MAX_MS
   in whole milliseconds */
double ico_blind_gap_ms(uint64_t *state);

/* a run of row from nowMs for seconds: the first arm and the first flip's
   moment drawn from seed */
void ico_blind_begin(IcoBlind *b, int row, uint64_t seed, double nowMs, unsigned seconds);
/* a flip is due at nowMs / the run's own end is reached */
int ico_blind_flip_due(const IcoBlind *b, double nowMs);
int ico_blind_over(const IcoBlind *b, double nowMs);
/* the flip made at nowMs: the arm now live, the next flip drawn */
int ico_blind_flip(IcoBlind *b, double nowMs);
/* an input at nowMs: ICO_BLIND_HIT, _FALSE_ALARM or _REPEAT; *sinceMs the
   time since the last flip (-1 before the first) */
int ico_blind_seen(IcoBlind *b, double nowMs, double *sinceMs);
/* the share of the run up to nowMs inside a flip's window */
double ico_blind_chance(const IcoBlind *b, double nowMs);
/* the summary's words ("row glowhold, 240.0 s, 40 flips, ...") at nowMs;
   the length as snprintf */
int ico_blind_summary(const IcoBlind *b, double nowMs, char *buf, size_t n);

#endif /* ICO_PLATFORM_BLIND_AB_H */

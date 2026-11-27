/*
 * port/platform/bench_pic.h
 *
 * The rc bench's picture check, its pure parts (docs/port/ANDROID_DIAGNOSTICS.md,
 * "The bench", "The picture check"; port/render/rd_bench_run.c runs it): the
 * hash of a picture read back, the box and count of the pixels two pictures
 * differ in, each variant's tally over its repeats, and the lines.  Pure C,
 * tested by bench_plan_test; compiled into the program only with
 * ICO_RC_TOOLS on Android (the root CMakeLists.txt's rc block) and into
 * rd_replay_tool.
 *
 * The check.  After a frame's timed blocks (so it never touches a timed
 * replay), R rounds; each round draws the baseline, then every exact
 * variant, each as one warm-up replay and one replay posted right behind it
 * (submitted while the warm-up may still be on the GPU, as play submits),
 * whose picture (the DISPLAY target, the picture the present scales: its
 * overlay and its scaling are left out) is read back with the threads idle
 * and hashed.  The baseline's first picture is the reference; every other
 * picture (the baseline's own later ones included) is compared with it.
 * A picture whose hash differs is compared pixel by pixel: the box the
 * differing pixels lie in and their count.
 */
#ifndef ICO_PLATFORM_BENCH_PIC_H
#define ICO_PLATFORM_BENCH_PIC_H

#include <stddef.h>
#include <stdint.h>

#include "bench_plan.h"

/* the rounds: at most, at least, and the time a frame's check may take,
   from which R is cut on a slow device (measured on the first round) */
#define ICO_BENCH_PIC_ROUNDS_MAX 24
#define ICO_BENCH_PIC_ROUNDS_LEAST 4
#define ICO_BENCH_PIC_BUDGET_MS 9000.0
/* the differences saved a run at most (window_bench.c: the first of each
   variant, its two pictures and the frame) */
#define ICO_BENCH_PIC_SAVES 4

/* 64-bit FNV-1a over n bytes */
uint64_t ico_bench_pic_hash(const uint8_t *px, size_t n);

typedef struct IcoBenchPicDiff {
    uint32_t x0, y0, x1, y1; /* the box, x1 and y1 past its last pixel */
    uint64_t pixels;         /* pixels with any byte different */
} IcoBenchPicDiff;

/* a and b, w x h RGBA8 tightly packed: the differing pixels' box and count
   (0 pixels: an empty box) */
void ico_bench_pic_diff(const uint8_t *a, const uint8_t *b, uint32_t w, uint32_t h,
                        IcoBenchPicDiff *out);

/* one variant's tally */
typedef struct IcoBenchPicTally {
    int exact;       /* checked (the baseline and the exact candidates) */
    int compared;    /* pictures compared with the reference */
    int differing;   /* of them, differing */
    int firstRepeat; /* the first differing one's repeat, 1-based (0: none) */
    IcoBenchPicDiff first;
    uint64_t mostPixels; /* the largest differing count */
    int unread;          /* pictures that could not be read back */
} IcoBenchPicTally;

/* R for a frame: budgetMs over one round's roundMs, kept to [least, most];
   most when roundMs is not above 0 */
int ico_bench_pic_rounds(double roundMs, double budgetMs, int least, int most);

/* a picture's outcome into t: repeat its 1-based place, same 1 the
   reference's bytes, d its box and count when it differs */
void ico_bench_pic_note(IcoBenchPicTally *t, int repeat, int same, const IcoBenchPicDiff *d);

/* The lines, each without an end of line, into out (size); the length
   written, as snprintf (cut to size).
   check     "bench: frame F: the picture check: R rounds of the baseline and
             E exact variants, each picture the DISPLAY target WxH read back
             after a warm-up replay; the reference hash H"
             (or, when nothing could be read: "bench: frame F: the picture
             check not run: <why>")
   verdict   "bench: frame F | <name> | candidate: picture M ms against the
             baseline's B ms (its quartiles Q1-Q3; D ms: outside them, every
             round the same sign | inside them), GPU G ms against B ms (Q1-Q3;
             outside | inside) | pictures compared N, differing K"
             and, when K > 0, " (first at repeat i, box x0,y0-x1,y1, P pixels;
             most P pixels)"; the baseline's own: "| the baseline against
             itself: compared N, differing K ..."; a priced candidate: "|
             pictures not compared (it changes the picture by design)" */
int ico_bench_pic_check_line(char *out, size_t size, int frame, int rounds, int exact, uint32_t w,
                             uint32_t h, uint64_t refHash, const char *notRun);
int ico_bench_pic_verdict_line(char *out, size_t size, const IcoBenchRun *run, int v,
                               const IcoBenchResult *res, const IcoBenchPicTally *t);
/* the words a timing claim gets: 1 when the variant's median lies outside
   the baseline's quartiles and every round's delta has one sign */
int ico_bench_pic_outside(const IcoBenchResult *base, const IcoBenchResult *r);

#endif /* ICO_PLATFORM_BENCH_PIC_H */

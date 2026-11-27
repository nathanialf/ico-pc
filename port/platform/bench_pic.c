/*
 * port/platform/bench_pic.c
 *
 * The rc bench's picture check, its pure parts (bench_pic.h).
 */
#include "bench_pic.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

uint64_t ico_bench_pic_hash(const uint8_t *px, size_t n)
{
    uint64_t h = 14695981039346656037ull;
    for (size_t i = 0; px && i < n; i++) {
        h ^= px[i];
        h *= 1099511628211ull;
    }
    return h;
}

void ico_bench_pic_diff(const uint8_t *a, const uint8_t *b, uint32_t w, uint32_t h,
                        IcoBenchPicDiff *out)
{
    memset(out, 0, sizeof(*out));
    if (!a || !b) {
        return;
    }
    uint32_t x0 = w, y0 = h, x1 = 0, y1 = 0;
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *pa = a + (size_t)y * w * 4u, *pb = b + (size_t)y * w * 4u;
        if (memcmp(pa, pb, (size_t)w * 4u) == 0) {
            continue;
        }
        for (uint32_t x = 0; x < w; x++) {
            if (memcmp(pa + (size_t)x * 4u, pb + (size_t)x * 4u, 4) != 0) {
                out->pixels++;
                x0 = x < x0 ? x : x0;
                x1 = x + 1 > x1 ? x + 1 : x1;
                y0 = y < y0 ? y : y0;
                y1 = y + 1;
            }
        }
    }
    if (out->pixels) {
        out->x0 = x0;
        out->y0 = y0;
        out->x1 = x1;
        out->y1 = y1;
    }
}

int ico_bench_pic_rounds(double roundMs, double budgetMs, int least, int most)
{
    if (!(roundMs > 0.0)) {
        return most;
    }
    const double r = floor(budgetMs / roundMs);
    if (r < (double)least) {
        return least;
    }
    return r > (double)most ? most : (int)r;
}

void ico_bench_pic_note(IcoBenchPicTally *t, int repeat, int same, const IcoBenchPicDiff *d)
{
    t->compared++;
    if (same) {
        return;
    }
    t->differing++;
    if (t->firstRepeat == 0) {
        t->firstRepeat = repeat;
        if (d) {
            t->first = *d;
        }
    }
    if (d && d->pixels > t->mostPixels) {
        t->mostPixels = d->pixels;
    }
}

#define PUTS(...)                                                                                  \
    do {                                                                                           \
        const int k_ = at < size ? snprintf(out + at, size - at, __VA_ARGS__) : 0;                 \
        if (k_ > 0) {                                                                              \
            at = at + (size_t)k_ < size ? at + (size_t)k_ : (size > 0 ? size - 1 : 0);             \
        }                                                                                          \
    } while (0)

int ico_bench_pic_check_line(char *out, size_t size, int frame, int rounds, int exact, uint32_t w,
                             uint32_t h, uint64_t refHash, const char *notRun)
{
    size_t at = 0;
    if (size) {
        out[0] = '\0';
    }
    if (notRun) {
        PUTS("bench: frame %d: the picture check not run: %s", frame, notRun);
        return (int)at;
    }
    PUTS("bench: frame %d: the picture check: %d rounds of the baseline and %d exact variant%s, "
         "each picture the DISPLAY target %ux%u read back after a warm-up replay; the reference "
         "hash %016llx",
         frame, rounds, exact, exact == 1 ? "" : "s", w, h, (unsigned long long)refHash);
    return (int)at;
}

int ico_bench_pic_outside(const IcoBenchResult *base, const IcoBenchResult *r)
{
    if (base->pic.n == 0 || r->pic.n == 0 || r->deltaRounds == 0) {
        return 0;
    }
    const int outside = r->pic.median < base->pic.q1 || r->pic.median > base->pic.q3;
    const int oneSign =
        (r->deltaLo > 0.0 && r->deltaHi > 0.0) || (r->deltaLo < 0.0 && r->deltaHi < 0.0);
    return outside && oneSign;
}

static void tallyText(char *out, size_t size, const IcoBenchPicTally *t)
{
    size_t at = 0;
    if (size) {
        out[0] = '\0';
    }
    PUTS("compared %d, differing %d", t->compared, t->differing);
    if (t->differing > 0) {
        PUTS(" (first at repeat %d, box %u,%u-%u,%u, %llu pixels; most %llu pixels)",
             t->firstRepeat, t->first.x0, t->first.y0, t->first.x1, t->first.y1,
             (unsigned long long)t->first.pixels, (unsigned long long)t->mostPixels);
    }
    if (t->unread > 0) {
        PUTS("; %d not read back", t->unread);
    }
}

int ico_bench_pic_verdict_line(char *out, size_t size, const IcoBenchRun *run, int v,
                               const IcoBenchResult *res, const IcoBenchPicTally *t)
{
    size_t at = 0;
    char tally[192];
    const IcoBenchResult *b = &res[0], *r = &res[v];
    if (size) {
        out[0] = '\0';
    }
    tallyText(tally, sizeof(tally), t);
    PUTS("bench: frame %d | %s | ", run->frame, run->info[v].name);
    if (v == 0) {
        PUTS("the baseline against itself: %s", t->exact ? tally : "not compared");
        return (int)at;
    }
    if (r->ran == 0 || b->ran == 0) {
        PUTS("candidate: no timed replay kept");
    } else {
        const int outside = ico_bench_pic_outside(b, r);
        PUTS("candidate: picture %.2f ms against the baseline's %.2f ms (its quartiles "
             "%.2f-%.2f; %+.2f ms: %s)",
             r->pic.median, b->pic.median, b->pic.q1, b->pic.q3, r->delta,
             outside ? "outside them, every round the same sign" : "inside them");
        if (r->gpu.n > 0 && b->gpu.n > 0) {
            const int gOut = r->gpu.median < b->gpu.q1 || r->gpu.median > b->gpu.q3;
            PUTS(", GPU %.2f ms against %.2f ms (%.2f-%.2f; %s)", r->gpu.median, b->gpu.median,
                 b->gpu.q1, b->gpu.q3, gOut ? "outside" : "inside");
        } else {
            PUTS(", GPU no stamps");
        }
    }
    if (run->info[v].priced) {
        PUTS(" | pictures not compared (it changes the picture by design)");
    } else if (t->exact) {
        PUTS(" | pictures %s", tally);
    } else {
        PUTS(" | pictures not compared (the check did not run)");
    }
    return (int)at;
}

/* rd_compile_sum.c: the compile time by shader (rd_compile_sum.h). */
#include "rd_compile_sum.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define DRAWN_WORDS 256u /* cache entries followed: 32 a word */

/* added to by the thread that made the batch, one at a time (createKeys);
   the drawn bits by any */
static struct {
    char name[RD_CSUM_NAMES][48];
    double ms[RD_CSUM_NAMES], otherMs, allMs;
    uint32_t n[RD_CSUM_NAMES], names, otherN, all;
} s_cs;

static uint32_t s_drawn[DRAWN_WORDS];

void rd__csum_reset(void)
{
    memset(&s_cs, 0, sizeof(s_cs));
    for (uint32_t i = 0; i < DRAWN_WORDS; i++) {
        __atomic_store_n(&s_drawn[i], 0u, __ATOMIC_RELAXED);
    }
}

void rd__csum_add(const char *name, double ms)
{
    s_cs.all++;
    s_cs.allMs += ms;
    uint32_t i = 0;
    while (i < s_cs.names && strncmp(s_cs.name[i], name, sizeof(s_cs.name[i]) - 1u) != 0) {
        i++;
    }
    if (i == s_cs.names) {
        if (i == RD_CSUM_NAMES) {
            s_cs.otherN++;
            s_cs.otherMs += ms;
            return;
        }
        snprintf(s_cs.name[i], sizeof(s_cs.name[i]), "%s", name);
        s_cs.names++;
    }
    s_cs.n[i]++;
    s_cs.ms[i] += ms;
}

void rd__csum_drawn(uint32_t entry)
{
    const uint32_t bit = 1u << (entry & 31u), w = entry >> 5;
    if (w < DRAWN_WORDS && !(__atomic_load_n(&s_drawn[w], __ATOMIC_RELAXED) & bit)) {
        __atomic_fetch_or(&s_drawn[w], bit, __ATOMIC_RELAXED);
    }
}

size_t rd__csum_text(uint32_t made, char *out, size_t cap)
{
    if (cap == 0u) {
        return 0;
    }
    out[0] = '\0';
    if (s_cs.allMs < RD_CSUM_MIN_MS) {
        return 0;
    }
    uint32_t drawn = 0;
    for (uint32_t i = 0; i < DRAWN_WORDS; i++) {
        drawn += (uint32_t)__builtin_popcount(__atomic_load_n(&s_drawn[i], __ATOMIC_RELAXED));
    }
    size_t at = 0;
#define PUT(...)                                                                                   \
    do {                                                                                           \
        const int k_ = snprintf(out + at, cap - at, __VA_ARGS__);                                  \
        at = k_ < 0 ? at : at + (size_t)k_ < cap ? at + (size_t)k_ : cap - 1u;                     \
    } while (0)
    PUT("pipelines compiled in this run: %u in %.1f s of compile time over the threads; of %u "
        "there now %u were ever drawn with; the most by shader:",
        s_cs.all, s_cs.allMs / 1000.0, made, drawn);
    bool taken[RD_CSUM_NAMES] = {false};
    double shownMs = 0.0;
    for (int k = 0; k < RD_CSUM_SHOWN; k++) {
        int best = -1;
        for (uint32_t i = 0; i < s_cs.names; i++) {
            if (!taken[i] && (best < 0 || s_cs.ms[i] > s_cs.ms[best])) {
                best = (int)i;
            }
        }
        if (best < 0) {
            break;
        }
        taken[best] = true;
        shownMs += s_cs.ms[best];
        PUT("%s %s %u in %.1f s", k ? "," : "", s_cs.name[best], s_cs.n[best],
            s_cs.ms[best] / 1000.0);
    }
    PUT("; the rest %.1f s", (s_cs.allMs - shownMs) / 1000.0);
#undef PUT
    return at;
}

void rd__csum_line(uint32_t made)
{
    static uint32_t s_block;
    s_block++;
    if (s_block != 1u && s_block != 6u && s_block != 60u && s_block != 360u) {
        return;
    }
    char t[1200];
    if (rd__csum_text(made, t, sizeof(t)) > 0u) {
        fprintf(stderr, "window: %s\n", t);
    }
}

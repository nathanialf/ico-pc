/* rd_log_repeat.c: a renderer line the bench's variants repeat, written once
 * (rd_log_repeat.h). */
#include "rd_log_repeat.h"

#include <stdint.h>
#include <stdio.h>

#define SEEN_MAX 512

static struct {
    int on;    /* an atomic word */
    char lock; /* the set's (an atomic flag) */
    bool said; /* the first dropped line's note */
    uint32_t n;
    uint64_t seen[SEEN_MAX];
    uint64_t dropped;
} s_q;

void rd__log_repeat_quiet(bool on)
{
    __atomic_store_n(&s_q.on, on ? 1 : 0, __ATOMIC_RELEASE);
}

bool rd__log_repeat_drop(const char *fmt, va_list ap)
{
    if (!__atomic_load_n(&s_q.on, __ATOMIC_ACQUIRE) || fmt == NULL) {
        return false;
    }
    char text[1024];
    (void)vsnprintf(text, sizeof(text), fmt, ap);
    uint64_t h = 1469598103934665603ull; /* FNV-1a */
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        h = (h ^ *p) * 1099511628211ull;
    }
    bool drop = false, note = false;
    while (__atomic_test_and_set(&s_q.lock, __ATOMIC_ACQUIRE)) {}
    for (uint32_t i = 0; i < s_q.n && !drop; i++) {
        drop = s_q.seen[i] == h;
    }
    if (!drop && s_q.n < SEEN_MAX) {
        s_q.seen[s_q.n++] = h;
    }
    if (drop) {
        s_q.dropped++;
        note = !s_q.said;
        s_q.said = true;
    }
    __atomic_clear(&s_q.lock, __ATOMIC_RELEASE);
    if (note) {
        fprintf(stderr, "rd: bench: a line its variants' switches repeat (a unit's state, "
                        "\"off (the bench's variant: off)\" and back) is written the first time "
                        "alone from here\n");
    }
    return drop;
}

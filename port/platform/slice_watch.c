/*
 * port/platform/slice_watch.c
 *
 * A game thread's long slice (slice_watch.h): when to sample it, the
 * kernel's system-call text read, the line.
 */
#include "slice_watch.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int slice_watch_due(unsigned long long t0Ns, unsigned long long nowNs, unsigned long long *seenNs)
{
    if (t0Ns == 0 || nowNs <= t0Ns || t0Ns == *seenNs) {
        return 0;
    }
    if (nowNs - t0Ns < (unsigned long long)SLICE_WATCH_MS * 1000000ull) {
        return 0;
    }
    *seenNs = t0Ns;
    return 1;
}

int slice_watch_parse_syscall(const char *text, long *nr, unsigned long long *sp,
                              unsigned long long *pc)
{
    const char *p = text;
    char *end;
    long n;
    int i;
    if (text == NULL) {
        return -1;
    }
    if (strncmp(text, "running", 7) == 0) {
        return 0;
    }
    n = strtol(p, &end, 10);
    if (end == p || n < 0) {
        return -1; /* "-1 sp pc": blocked, not inside a system call's entry */
    }
    p = end;
    /* the six arguments, then the stack pointer and the address (hex) */
    for (i = 0; i < 6; i++) {
        (void)strtoull(p, &end, 16);
        if (end == p) {
            return -1;
        }
        p = end;
    }
    *sp = strtoull(p, &end, 16);
    if (end == p) {
        return -1;
    }
    p = end;
    *pc = strtoull(p, &end, 16);
    if (end == p) {
        return -1;
    }
    *nr = n;
    return 1;
}

size_t slice_watch_text(char *out, size_t cap, double ms, int id, const char *thread, unsigned tick,
                        unsigned vsync, const char *where)
{
    int n;
    if (cap == 0) {
        return 0;
    }
    n = snprintf(out, cap,
                 "a game thread's slice has run %.0f ms (#%d %s, at Main tick %u, vsync %u; the "
                 "game waits for it): %s",
                 ms, id, thread != NULL && thread[0] != '\0' ? thread : "(unnamed)", tick, vsync,
                 where != NULL && where[0] != '\0' ? where : "not sampled on this system");
    if (n < 0) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)n < cap ? (size_t)n : cap - 1;
}

/*
 * port/platform/state_proc.c
 *
 * The saving process's thread pointer and stack guard at a load
 * (state_proc.h).
 */
#include <stdio.h>
#include <string.h>

#include "state_proc.h"

#if defined(__linux__) && !defined(__ANDROID__)

#if defined(__SANITIZE_ADDRESS__)
#define PROC_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define PROC_ASAN 1
#endif
#endif

#define MAX_WORDS 64

typedef struct Found {
    uint64_t w;
    int threads, last;
} Found;

/* the word can be a guard of glibc's (state_proc.h) */
static int guard_like(uint64_t w)
{
    int i, j, distinct = 0;

    if ((w & 0xffu) != 0 || (w >> 48) == 0) {
        return 0;
    }
    for (i = 1; i < 8; i++) {
        for (j = 1; j < i && ((w >> (8 * i)) & 0xffu) != ((w >> (8 * j)) & 0xffu); j++) {}
        distinct += j == i;
    }
    return distinct >= 5;
}

/* a stack word, past the sanitizer's checks: a paused thread's frames keep
   their redzones */
#ifdef PROC_ASAN
__attribute__((no_sanitize_address))
#endif
static uint64_t stack_word(const IcoFiberImage *f, uint64_t off)
{
    const char *p = (const char *)f->stack + (off - f->stack_off);

    return *(const volatile uint64_t *)(const void *)p;
}

/* The guard-like words the saved thread `in` holds where the live one of its
   slot holds guard_now, each once into found.  1 when the two are paused at
   one depth and the live one has its guard there, else 0 (not compared);
   -1 when found is full. */
static int compare(const IcoFiberImage *in, int index, uint64_t guard_now, Found *found, int *n)
{
    const uint64_t saved_sp = ico_fiber_image_sp(in);
    IcoFiberImage live;
    uint64_t off, end;
    int j, held = 0;

    if (saved_sp < in->slot_base || ico_fiber_slot_save((int)in->slot, &live) != 0) {
        return 0;
    }
    off = saved_sp - in->slot_base;
    end = (uint64_t)in->stack_off + in->stack_bytes;
    if (off != ico_fiber_image_sp(&live) - live.slot_base || (off & 7u) != 0 ||
        off < in->stack_off || off < live.stack_off ||
        end != (uint64_t)live.stack_off + live.stack_bytes) {
        return 0;
    }
    for (; off + 8 <= end; off += 8) {
        uint64_t w;

        if (stack_word(&live, off) != guard_now) {
            continue;
        }
        held = 1;
        w = stack_word(in, off);
        if (!guard_like(w)) {
            continue;
        }
        for (j = 0; j < *n && found[j].w != w; j++) {}
        if (j == *n) {
            if (*n == MAX_WORDS) {
                return -1;
            }
            found[j].w = w;
            found[j].threads = 0;
            found[j].last = -1;
            (*n)++;
        }
        if (found[j].last != index) {
            found[j].last = index;
            found[j].threads++;
        }
    }
    return held;
}

int ico_state_guard_find(const IcoStateProcIn *in, uint64_t *old, char *why, size_t n)
{
    Found found[MAX_WORDS];
    int n_found = 0, compared = 0, best = -1, second = 0, i;

    *old = 0;
    if (in->guard_now == 0) {
        snprintf(why, n, "this process has none to compare with");
        return 0;
    }
    for (i = 0; i < in->n_fiber; i++) {
        const int r = compare(&in->fiber[i], i, in->guard_now, found, &n_found);

        if (r < 0) {
            snprintf(why, n, "more than %d words could be it", MAX_WORDS);
            return 0;
        }
        compared += r;
    }
    for (i = 0; i < n_found; i++) {
        if (best < 0 || found[i].threads > found[best].threads) {
            second = best < 0 ? 0 : found[best].threads;
            best = i;
        } else if (found[i].threads > second) {
            second = found[i].threads;
        }
    }
    if (best < 0 || found[best].threads < ICO_STATE_GUARD_THREADS ||
        found[best].threads < compared) {
        snprintf(why, n, "%d of %d threads paused as here agree on one",
                 best < 0 ? 0 : found[best].threads, compared);
        return 0;
    }
    if (2 * second >= found[best].threads) {
        snprintf(why, n, "two words could be it, in %d and %d of %d threads", found[best].threads,
                 second, compared);
        return 0;
    }
    *old = found[best].w;
    return found[best].threads;
}

#else

int ico_state_guard_find(const IcoStateProcIn *in, uint64_t *old, char *why, size_t n)
{
    (void)in;
    *old = 0;
    snprintf(why, n, "not looked for on this system");
    return 0;
}

#endif

void ico_state_proc_threads_only(IcoStateReloc *r)
{
    r->value[ICO_RELOC_GUARD].old = 0;
}

int ico_state_proc_settle(const IcoStateProcIn *in, IcoStateProc *saved, int slot, int *found,
                          char *detail, size_t n)
{
    const int no_tls = ico_state_proc_check(in->need & ICO_STATE_PROC_TLS, saved->tls_base, 0) != 0;
    char why[128] = "";

    *found = 0;
    if (ico_state_proc_check(in->need & ICO_STATE_PROC_GUARD, 0, saved->stack_guard) != 0 &&
        !no_tls) {
        const int k = ico_state_guard_find(in, &saved->stack_guard, why, sizeof why);

        if (k > 0) {
            *found = 1;
            fprintf(stderr,
                    "state: slot %d has no stack guard record: its own guard found in %d of its "
                    "threads\n",
                    slot, k);
        }
    }
    if (ico_state_proc_check(in->need, saved->tls_base, saved->stack_guard) == 0) {
        return 0;
    }
    if (no_tls) {
        snprintf(detail, n, "%s",
                 saved->stack_guard == 0 && (in->need & ICO_STATE_PROC_GUARD) != 0
                     ? "no thread-pointer record and no stack guard record"
                     : "no thread-pointer record");
    } else {
        snprintf(detail, n, "no stack guard record, and none found in its threads (%s)", why);
    }
    return -1;
}

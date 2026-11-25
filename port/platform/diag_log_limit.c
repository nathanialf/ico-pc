/*
 * port/platform/diag_log_limit.c
 *
 * The rate-limited lines (diag_host.h ico_log_limited, ico_log_limit_*).
 * Moved out of diag_host.c as they were (diag_host.c is at its file size
 * gate).
 */
#include "diag_host.h"
#include <stdarg.h>
#include <stdio.h>
#include "diag_internal.h"

/* --- Rate-limited lines (ico_log_limited) ----------------------------------------- */

static IcoLogLimit *limit_list;

void ico_log_limit_write(IcoLogLimit *l, const char *fmt, ...)
{
    char buf[LINE_MAX_BYTES - 96];
    const unsigned int c = __atomic_load_n(&l->count, __ATOMIC_RELAXED);
    va_list ap;

    if (__atomic_add_fetch(&l->written, 1, __ATOMIC_RELAXED) == 1) {
        /* the first line of this key: onto the end summary's list */
        IcoLogLimit *head = __atomic_load_n(&limit_list, __ATOMIC_ACQUIRE);

        do {
            l->next = head;
        } while (!__atomic_compare_exchange_n(&limit_list, &head, l, 1, __ATOMIC_RELEASE,
                                              __ATOMIC_ACQUIRE));
    }
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (c == ico_log_limit_first(l)) {
        ico_diag_log("%s (%u of these so far; from here every %uth is written)", buf, c,
                     ico_log_limit_every(l));
    } else if (c > ico_log_limit_first(l)) {
        ico_diag_log("%s (number %u of these)", buf, c);
    } else {
        ico_diag_log("%s", buf);
    }
}

int ico_log_limit_summary(char *out, size_t size)
{
    const IcoLogLimit *l;
    size_t n = 0;
    int keys = 0;

    if (size > 0) {
        out[0] = '\0';
    }
    for (l = __atomic_load_n(&limit_list, __ATOMIC_ACQUIRE); l != NULL; l = l->next) {
        const unsigned int c = __atomic_load_n(&l->count, __ATOMIC_RELAXED);
        const unsigned int w = __atomic_load_n(&l->written, __ATOMIC_RELAXED);
        int k;

        if (n >= size) {
            break;
        }
        k = snprintf(out + n, size - n, "%s%s %u (%u written)", keys ? "; " : "", l->key, c, w);
        if (k < 0) {
            break;
        }
        n += (size_t)k;
        keys++;
    }
    return keys;
}

void ico_log_limit_log_summary(void)
{
    static char buf[LINE_MAX_BYTES - 64];

    if (ico_log_limit_summary(buf, sizeof buf) > 0) {
        ico_diag_log("ico_pc: limited lines (key, count, written): %s", buf);
    }
}

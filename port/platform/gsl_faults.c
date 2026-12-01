/*
 * port/platform/gsl_faults.c: the GPU driver's fault lines in the app's own
 * system log lines, and the previous process's end (gsl_faults.h).
 */
#include "gsl_faults.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* "MM-DD HH:MM:SS.mmm" at the line's start: ms into the year's day count
   (month and day folded in as a day number good enough for a difference
   inside one run); -1 when the line has no stamp */
static long long stamp_ms(const char *s, size_t n)
{
    int mo, d, h, mi, se, ms;
    char buf[24];
    if (n < 18) {
        return -1;
    }
    memcpy(buf, s, 18);
    buf[18] = '\0';
    if (sscanf(buf, "%2d-%2d %2d:%2d:%2d.%3d", &mo, &d, &h, &mi, &se, &ms) != 6 || mo < 1 ||
        mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || se > 60 || ms > 999 || buf[2] != '-' ||
        buf[5] != ' ' || buf[14] != '.') {
        return -1;
    }
    const long long day = (long long)(mo - 1) * 31 + (d - 1);
    return ((day * 24 + h) * 60 + mi) * 60000LL + se * 1000LL + ms;
}

/* the line's text holds needle (within n bytes) */
static const char *find_in(const char *s, size_t n, const char *needle)
{
    const size_t k = strlen(needle);
    for (size_t i = 0; i + k <= n; i++) {
        if (s[i] == needle[0] && memcmp(s + i, needle, k) == 0) {
            return s + i;
        }
    }
    return NULL;
}

static void keep(long *times, unsigned count, long ms)
{
    if (count < ICO_GSL_TIMES) {
        times[count] = ms;
    }
}

void ico_gsl_faults_scan(const char *text, size_t n, IcoGslFaults *out)
{
    memset(out, 0, sizeof *out);
    for (int i = 0; i < ICO_GSL_TIMES; i++) {
        out->recoveredMs[i] = out->refusedMs[i] = out->otherMs[i] = -1;
    }
    long long base = -1;
    size_t at = 0;
    while (text != NULL && at < n) {
        const char *line = text + at;
        const char *nl = memchr(line, '\n', n - at);
        const size_t len = nl ? (size_t)(nl - line) : n - at;
        at += len + (nl ? 1u : 0u);
        out->lines++;
        const long long t = stamp_ms(line, len);
        if (t >= 0 && base < 0) {
            base = t;
        }
        if (!find_in(line, len, "Adreno-GSL") || !find_in(line, len, "IOCTL_KGSL_GPU_COMMAND")) {
            continue;
        }
        const char *e = find_in(line, len, "failed: errno ");
        if (e == NULL) {
            continue;
        }
        const int err = atoi(e + 14);
        long ms = -1;
        if (t >= 0 && base >= 0) {
            long long d = t - base;
            if (d < 0) {
                d += 24LL * 3600000LL; /* past midnight inside the run */
            }
            ms = (long)d;
        }
        if (err == 71) {
            keep(out->recoveredMs, out->recovered++, ms);
        } else if (err == 35) {
            keep(out->refusedMs, out->refused++, ms);
        } else {
            if (out->other == 0) {
                out->otherErrno = err;
            }
            keep(out->otherMs, out->other++, ms);
        }
    }
}

int ico_gsl_faults_scan_file(const char *path, IcoGslFaults *out)
{
    ico_gsl_faults_scan(NULL, 0, out);
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (f == NULL) {
        return -1;
    }
    const size_t cap = (size_t)1 << 20;
    char *buf = malloc(cap);
    if (buf == NULL) {
        fclose(f);
        return -1;
    }
    const size_t n = fread(buf, 1, cap, f);
    fclose(f);
    ico_gsl_faults_scan(buf, n, out);
    free(buf);
    return 0;
}

/* " at 1.34, 1.76 s" (the kept times; "and N more") into out */
static void times_text(const long *t, unsigned count, char *out, size_t size)
{
    size_t at = 0;
    out[0] = '\0';
    for (unsigned i = 0; i < count && i < ICO_GSL_TIMES && at + 16 < size; i++) {
        if (t[i] < 0) {
            at += (size_t)snprintf(out + at, size - at, "%s?", i ? ", " : " at ");
        } else {
            at += (size_t)snprintf(out + at, size - at, "%s%.2f", i ? ", " : " at ",
                                   (double)t[i] / 1000.0);
        }
    }
    if (count > 0 && at + 24 < size) {
        at += (size_t)snprintf(out + at, size - at, " s");
        if (count > ICO_GSL_TIMES) {
            (void)snprintf(out + at, size - at, " and %u more", count - ICO_GSL_TIMES);
        }
    }
}

void ico_gsl_faults_line(const IcoGslFaults *f, char *out, size_t size)
{
    char a[96], b[96], c[96];
    times_text(f->recoveredMs, f->recovered, a, sizeof a);
    times_text(f->refusedMs, f->refused, b, sizeof b);
    times_text(f->otherMs, f->other, c, sizeof c);
    if (f->recovered == 0 && f->refused == 0 && f->other == 0) {
        snprintf(out, size,
                 "no GPU fault the kernel driver recovered and no submission it refused in %u "
                 "lines (no Adreno-GSL submission error: none on this driver, or not Qualcomm's)",
                 f->lines);
        return;
    }
    snprintf(out, size,
             "%u GPU fault%s the kernel driver recovered (a submission answered EPROTO, errno "
             "71)%s; %u submission%s refused after it gave the context up (EDEADLK, errno 35: the "
             "device lost)%s; %u other failed submission%s (errno %d)%s; times from the run's "
             "first system log line, in %u lines",
             f->recovered, f->recovered == 1 ? "" : "s", a, f->refused, f->refused == 1 ? "" : "s",
             b, f->other, f->other == 1 ? "" : "s", f->otherErrno, c, f->lines);
}

void ico_prev_end_line(long pid, long long endMs, long long nowMs, int procState, char *out,
                       size_t size)
{
    const char *proc = procState == 1 ? "still there" : procState == 0 ? "gone" : "not looked at";
    if (endMs <= 0 || nowMs <= 0) {
        snprintf(out, size,
                 "the previous process (pid %ld): its end's time not known; its /proc "
                 "entry %s",
                 pid, proc);
        return;
    }
    const long long d = nowMs - endMs;
    snprintf(out, size,
             "the previous process (pid %ld) ended %.1f s before this start (Android's exit "
             "record against this start's clock%s); its /proc entry %s (the kernel driver frees "
             "its GPU work and memory after that, not measured here)",
             pid, (double)d / 1000.0, d < 0 ? ": a clock that moved back" : "", proc);
}

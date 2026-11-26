/*
 * port/platform/system_log.c
 *
 * The app's own system log lines (system_log.h).
 */
#include "system_log.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef __ANDROID__
#include <errno.h>
#include "host_fs.h"
#endif

int ico_system_log_command(char *out, size_t size, long pid, unsigned lines)
{
    const int n = snprintf(out, size,
                           "logcat -d -b main,system,crash -v threadtime --pid=%ld -t %u "
                           "ico-pc:S '*:V'",
                           pid, lines);
    return n < 0 || (size_t)n >= size ? -1 : 0;
}

int ico_system_log_tail(FILE *in, FILE *out, size_t maxBytes, IcoSyslogCopy *st)
{
    IcoSyslogCopy c;
    memset(&c, 0, sizeof(c));
    if (maxBytes == 0u) {
        maxBytes = 1u;
    }
    /* the last maxBytes bytes and the one before them (whether the window
       begins at a line's start) */
    const size_t cap = maxBytes + 1u;
    char *ring = malloc(cap);
    if (ring == NULL) {
        return -1;
    }
    size_t total = 0, n;
    char chunk[4096];
    while ((n = fread(chunk, 1, sizeof chunk, in)) > 0) {
        for (size_t i = 0; i < n; i++) {
            ring[(total + i) % cap] = chunk[i];
        }
        total += n;
    }
    const size_t held = total < maxBytes ? total : maxBytes;
    const size_t start = total - held; /* the stream offset of the window's first byte */
    size_t skip = 0;
    if (start > 0 && ring[(start - 1u) % cap] != '\n') {
        /* the line the bound cut is left out whole, its newline too */
        while (skip < held && ring[(start + skip) % cap] != '\n') {
            skip++;
        }
        skip += skip < held;
    }
    c.cut = start + skip;
    int ok = 1;
    for (size_t i = skip; i < held && ok; i++) {
        const char ch = ring[(start + i) % cap];
        ok = fputc(ch, out) != EOF;
        c.lines += ch == '\n';
        c.bytes++;
    }
    free(ring);
    if (st) {
        *st = c;
    }
    return ok ? 0 : -1;
}

#ifdef __ANDROID__
static double now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1000.0 + (double)t.tv_nsec / 1e6;
}
#endif

int ico_system_log_save(const char *path, long pid, IcoSyslogCopy *st, char *why, size_t whySize)
{
    if (st) {
        memset(st, 0, sizeof(*st));
    }
#ifdef __ANDROID__
    char cmd[200];
    if (path == NULL || pid <= 0 ||
        ico_system_log_command(cmd, sizeof cmd, pid, ICO_SYSLOG_LINES)) {
        snprintf(why, whySize, "no process to read");
        return -1;
    }
    const double t0 = now_ms();
    FILE *out = ico_fopen(path, "wb");
    if (out == NULL) {
        snprintf(why, whySize, "cannot write %s: %s", path, strerror(errno));
        return -1;
    }
    fprintf(out,
            "# the app's own system log lines (Android's logcat) of pid %ld, its own tag "
            "ico-pc left out: %s\n",
            pid, cmd);
    errno = 0;
    FILE *in = popen(cmd, "r");
    if (in == NULL) {
        snprintf(why, whySize, "logcat did not start: %s", strerror(errno));
        fclose(out);
        return -1;
    }
    IcoSyslogCopy c;
    const int r = ico_system_log_tail(in, out, ICO_SYSLOG_MAX_BYTES, &c);
    const int status = pclose(in);
    const int closed = fclose(out);
    c.ms = now_ms() - t0;
    if (st) {
        *st = c;
    }
    if (r != 0 || closed != 0) {
        snprintf(why, whySize, "the copy to %s failed", path);
        return -1;
    }
    if (c.bytes == 0u) {
        snprintf(why, whySize, "logcat gave no line (exit status %d)", status);
        return -1;
    }
    return 0;
#else
    (void)path;
    (void)pid;
    snprintf(why, whySize, "not read on this system");
    return -1;
#endif
}

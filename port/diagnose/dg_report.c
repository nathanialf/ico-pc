/*
 * port/diagnose/dg_report.c
 *
 * The report file, written as the checks go (dg_report.h).
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* pipe2, CPU_COUNT, dladdr, nftw's FTW_DEPTH, setenv */
#endif
#include "dg_report.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

size_t dg_report_name(const struct tm *t, char *out, size_t size)
{
    const int n =
        snprintf(out, size, "ico-pc-diagnose-report-%04d%02d%02d-%02d%02d%02d.txt",
                 t->tm_year + 1900, t->tm_mon + 1, t->tm_mday, t->tm_hour, t->tm_min, t->tm_sec);
    if (n < 0 || size == 0) {
        return 0;
    }
    return (size_t)n < size ? (size_t)n : size - 1;
}

static void write_all(DgReport *r, const char *p, size_t n)
{
    while (n > 0 && r->fd >= 0) {
        const ssize_t w = write(r->fd, p, n);
        if (w < 0) {
            if (errno == EINTR) {
                continue;
            }
            r->failed = 1;
            return;
        }
        p += w;
        n -= (size_t)w;
    }
}

int dg_report_open(DgReport *r, const char *dir, const char *name)
{
    memset(r, 0, sizeof *r);
    r->fd = -1;
    if (snprintf(r->path, sizeof r->path, "%s/%s", dir, name) >= (int)sizeof r->path) {
        errno = ENAMETOOLONG;
        return -1;
    }
    r->fd = open(r->path, O_WRONLY | O_CREAT | O_EXCL | O_APPEND | O_CLOEXEC, 0644);
    if (r->fd < 0) {
        return -1;
    }
    dg_report_put(r, DG_REPORT_UNFINISHED);
    dg_report_sync(r);
    return r->failed ? -1 : 0;
}

void dg_report_put(DgReport *r, const char *text)
{
    const size_t n = strlen(text);
    write_all(r, text, n);
    if (n == 0 || text[n - 1] != '\n') {
        write_all(r, "\n", 1);
    }
}

void dg_report_line(DgReport *r, const char *fmt, ...)
{
    char buf[4096];
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n < 0) {
        return;
    }
    if ((size_t)n >= sizeof buf) {
        /* a long line: printed again into a buffer of its size */
        char *big = malloc((size_t)n + 1);
        if (big != NULL) {
            va_start(ap, fmt);
            (void)vsnprintf(big, (size_t)n + 1, fmt, ap);
            va_end(ap);
            dg_report_put(r, big);
            free(big);
            return;
        }
    }
    dg_report_put(r, buf);
}

void dg_report_section(DgReport *r, const char *title)
{
    write_all(r, "\n", 1);
    dg_report_line(r, "== %s", title);
}

void dg_report_sync(DgReport *r)
{
    if (r->fd >= 0 && fsync(r->fd) != 0 && errno != EINVAL) {
        r->failed = 1;
    }
}

int dg_report_finish(DgReport *r, const char *head)
{
    char tmp[1100];
    struct stat st;
    char *body;
    int in, outFd, ok = 1;
    size_t at = 0;
    if (r->fd < 0) {
        return -1;
    }
    dg_report_sync(r);
    in = open(r->path, O_RDONLY | O_CLOEXEC);
    if (in < 0 || fstat(in, &st) != 0) {
        if (in >= 0) {
            close(in);
        }
        return -1;
    }
    body = malloc((size_t)st.st_size + 1);
    if (body == NULL) {
        close(in);
        return -1;
    }
    while (at < (size_t)st.st_size) {
        const ssize_t got = read(in, body + at, (size_t)st.st_size - at);
        if (got <= 0) {
            if (got < 0 && errno == EINTR) {
                continue;
            }
            break;
        }
        at += (size_t)got;
    }
    close(in);
    body[at] = '\0';
    /* the detail: the file without its first line */
    const char *detail = strchr(body, '\n');
    detail = detail != NULL ? detail + 1 : body + at;
    snprintf(tmp, sizeof tmp, "%s.new", r->path);
    outFd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (outFd < 0) {
        free(body);
        return -1;
    }
    {
        DgReport w = *r;
        w.fd = outFd;
        w.failed = 0;
        dg_report_put(&w, head);
        write_all(&w, detail, strlen(detail));
        if (fsync(outFd) != 0 && errno != EINVAL) {
            w.failed = 1;
        }
        ok = !w.failed;
    }
    close(outFd);
    free(body);
    if (!ok || rename(tmp, r->path) != 0) {
        (void)unlink(tmp);
        return -1;
    }
    close(r->fd);
    r->fd = -1;
    return 0;
}

void dg_report_close(DgReport *r)
{
    if (r->fd >= 0) {
        dg_report_sync(r);
        close(r->fd);
        r->fd = -1;
    }
}

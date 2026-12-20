/*
 * port/diagnose/dg_report.h
 *
 * The diagnostic program's one report file (docs/port/DIAGNOSE.md).
 *
 * The report is written as the checks go: every line is appended to the
 * file at once and the file is flushed to the disk at each section's end, so
 * a check that is killed, or a machine that stops, leaves what was found.
 * Its first line says it is not finished until the end.  At the end the
 * head (the title and the plain-words summary) is put before the detail: a
 * new file is written beside it and renamed over it, so the report is never
 * half one and half the other.
 */
#ifndef ICO_DIAGNOSE_DG_REPORT_H
#define ICO_DIAGNOSE_DG_REPORT_H

#include <stddef.h>
#include <time.h>

/* the first line while the checks run */
#define DG_REPORT_UNFINISHED                                                                       \
    "ICO PC diagnostic report: NOT FINISHED (the check was still running when this was last "      \
    "written; everything below is what it had found by then)"

typedef struct DgReport {
    char path[1024];
    int fd;     /* -1 when not open */
    int failed; /* a write failed (the disk full, the folder gone) */
} DgReport;

/* "ico-pc-diagnose-report-20261220-071502.txt" for t (pure) */
size_t dg_report_name(const struct tm *t, char *out, size_t size);

/* Creates dir/name (refusing to overwrite one there) and writes its first
   line.  0, or -1 with errno. */
int dg_report_open(DgReport *r, const char *dir, const char *name);

/* text as it is, then a newline when it has none */
void dg_report_put(DgReport *r, const char *text);
#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
void dg_report_line(DgReport *r, const char *fmt, ...);
/* a section's heading line, with a blank line before it */
void dg_report_section(DgReport *r, const char *title);
/* to the disk (fsync) */
void dg_report_sync(DgReport *r);

/* The end: head before the detail (the file without its first line), in a
   new file renamed over the report.  0; -1 (the report stays as it was). */
int dg_report_finish(DgReport *r, const char *head);
void dg_report_close(DgReport *r);

#endif /* ICO_DIAGNOSE_DG_REPORT_H */

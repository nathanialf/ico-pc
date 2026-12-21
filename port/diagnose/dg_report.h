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
    int fd;         /* -1 when not open */
    int failed;     /* a write failed (the disk full, the folder gone) */
    char home[512]; /* dg_report_hide_home's folder ("" none) */
} DgReport;

/* "ico-pc-diagnose-report-20261220-071502.txt" for t (pure) */
size_t dg_report_name(const struct tm *t, char *out, size_t size);

/* Creates dir/name (refusing to overwrite one there) and writes its first
   line.  0, or -1 with errno. */
int dg_report_open(DgReport *r, const char *dir, const char *name);

/* What the report must not carry (docs/DIAGNOSE.md: facts about the
   system's graphics and sound, nothing personal).  Both are pure and work
   in place.

   dg_home_cut: every mention of the home folder's path in text, the folder
   itself or a path under it, becomes "~" (a library loaded from it, a
   driver's message naming a cache in it: the path holds the user's name);
   the count.  A home of "/" or "" cuts nothing.

   dg_journal_cut_host: a journal line as "journalctl -o short-iso" prints
   it, "<stamp> <host> <program>[<pid>]: <text>", loses its host field (the
   machine's name is the owner's to choose); 1 when a field was cut.  A line
   that does not begin with such a stamp ("-- No entries --", a message's
   second line) and one whose second field is already the program's (it
   ends with a colon) are left as they are.

   dg_name_shown: a name from the user database that is the user's own. */
size_t dg_home_cut(char *text, const char *home);
int dg_journal_cut_host(char *line);
/* name, or own in its place when it is the user's login name (a device's
   owner, the user's own group): the report says "this user" */
const char *dg_name_shown(const char *name, const char *user, const char *own);

/* From here on every line written loses the home folder's path
   (dg_home_cut); after dg_report_open */
void dg_report_hide_home(DgReport *r, const char *home);

/* text as it is (but for dg_report_hide_home), then a newline when it has
   none */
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

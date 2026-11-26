/*
 * port/platform/report.h
 *
 * One report file per abnormal end: on a crash, a watchdog stop, a lost
 * graphics device or graphics that could not start, the port writes
 * logs/report-<date>-<time>.zip (report-20261016-142301.zip), the one file
 * a player attaches to an issue. It holds
 *
 *   report.txt               what ended the run, the VERSION.txt lines,
 *                            the disc played (diag_host.h
 *                            ico_diag_set_disc), the summary line (diag_host.h
 *                            ico_diag_set_summary), the process's and the
 *                            device's memory (ico_diag_memory_text),
 *                            achievements.toml's
 *                            stages line (not the file), the latest
 *                            device, blend, index, fog and shader lines
 *                            of the log, the last 20 ico_pc:/window:/rd:
 *                            lines before the report and the report block
 *                            itself (the crash or watchdog report with its
 *                            symbolized stack), then the host's own part
 *                            (IcoReportInputs.extra: SDL's own log);
 *   ico-pc.log               the log so far;
 *   ico-pc-previous.log      the run before's;
 *   startup-activity.txt     when there is one (diag_host.h);
 *   last-run.txt,            where this run is and where the run before
 *   last-run-previous.txt    was, when there are (last_run.h);
 *   vu-zero-mark.txt,        issue 179's attempts' marks on the install,
 *   ahead-mark.txt,          each when there is one (vu_zero_mark.h,
 *   nodiscard-mark.txt,      ahead_mark.h, the discard-free twins',
 *   fastps-mark.txt          the fast pixel build's, fastps_mark.h);
 *   exit-info.txt            how the run before ended, Android's exit
 *                            records read at this start (exit_info.h);
 *   exit-trace-<ms>.txt|.pb  the newest trace Android kept with one (an
 *                            ANR's text, a native crash's tombstone);
 *   system-log-previous.txt  the run before's own system log lines, read
 *                            at this start when it did not end cleanly
 *                            (Android; system_log.h);
 *   config.toml, ico-pc.ini  the settings;
 *   loss-<stamp>.zip         the newest loss dump, when there is one
 *                            (deflated: the loss dump writes its zip
 *                            stored; it holds the game's frames, the
 *                            start-up checks' frame copies and, on
 *                            Android, the app's own system log lines);
 *   slow-<stamp>.zip         this run's slow-scene dump, when one was
 *                            written (stored as it is);
 *   game-journal.txt         what happened in the game (captures, fights,
 *                            falls, stages, saves) and the gameplay values
 *                            in effect, when the journal set its text
 *                            (ico_report_set_journal; port/game/
 *                            game_journal.h);
 *   pictures.txt             every picture of the last minutes: its
 *                            hand-over, CPU and GPU times, queued time,
 *                            present interval, and each picture a pacing
 *                            rule held or left out (port/platform/pic_log.h;
 *                            ico_report_set_pictures), when one is set;
 *   scene-ledger.txt         what each of the last stages played contained
 *                            and what was left out of its pictures, and the
 *                            stage in play so far (the window's renderer
 *                            sets it: ico_report_set_ledger; port/render/
 *                            rd_ledger.h), when one is set.
 *
 * Written from a crash handler: no allocation, no stdio, raw file calls
 * through static buffers, the zip's entries deflated by miniz's tdefl into
 * a static compressor (the loss dump's writer, dump_zip.c, takes miniz's
 * allocating zip writer, which a crash inside malloc would deadlock). One
 * report at a time. ico_report_prune (which lists the folder, and so
 * allocates) runs only on the normal paths.
 */
#ifndef ICO_PLATFORM_REPORT_H
#define ICO_PLATFORM_REPORT_H

#include <stddef.h>

/* At most this many report-*.zip files stay in the logs folder. */
#define ICO_REPORT_KEEP 5

/* The files a report takes (each copied; NULL or "" leaves one out):
   logs_dir the logs folder (the zip's folder; ico-pc-previous.log and
   startup-activity.txt are read there), exe_dir the program's folder
   (VERSION.txt is read there or in its parent; on Linux then in
   <the running program's folder>/../share/doc/ico-pc/, where the AppImage
   keeps it inside its mount while exe_dir is the AppImage file's folder),
   pref_dir the user folder
   (config.toml, achievements.toml), ini_path ico-pc.ini. Also notes the
   local time's offset from UTC, for the zip's name. */
void ico_report_set_paths(const char *logs_dir, const char *exe_dir, const char *pref_dir,
                          const char *ini_path);
/* Android: VERSION.txt's lines, read from the app's assets (copied, at
   most 255 bytes); report.txt takes them instead of a file. */
void ico_report_set_version_text(const char *text);
/* The scene ledger's text for scene-ledger.txt (port/render/rd_ledger.h
   rd_ledger_report_text: static data and snprintf only, as the crash path
   needs): fn writes at most cap - 1 bytes into out and returns the length;
   NULL leaves the entry out.  A build without the renderer sets none. */
void ico_report_set_ledger(size_t (*fn)(char *out, size_t cap));
/* The game journal's text for game-journal.txt (port/game/game_journal.h
   ico_journal_report_text: static data and snprintf only); NULL leaves the
   entry out. */
void ico_report_set_journal(size_t (*fn)(char *out, size_t cap));
/* The per-picture table for pictures.txt (port/platform/pic_log_live.h
   pic_log_window_report_read: static data and snprintf only), streamed:
   fn(buf, n, first) writes the table's next whole lines into buf (first:
   from its start) and returns their length, 0 at its end.  NULL leaves
   the entry out. */
void ico_report_set_pictures(size_t (*fn)(char *buf, size_t n, int first));
/* The replay capsule (port/game/capsule.h, docs/port/REPLAY_CAPSULE.md): fn
   fills the newest whole anchor's files and a status line and returns 1
   (0: none this run); static data and snprintf only.  The report adds
   capsule/manifest.txt, capsule/inputs.txt, capsule/status.txt and, while
   the zip stays within ICO_REPORT_CAPSULE_ZIP_MAX bytes with it,
   capsule/anchor.ics (stored: its sections are deflated); otherwise
   status.txt names the state's path and size.  NULL: none. */
#define ICO_REPORT_CAPSULE_ZIP_MAX 24000000u /* under GitHub's 25 MB attachment limit */

typedef struct IcoReportCapsule {
    char state[1024];
    char inputs[1024];
    char manifest[1024];
    unsigned long long state_bytes;
    char status[512];
} IcoReportCapsule;

void ico_report_set_capsule(int (*fn)(IcoReportCapsule *out));
/* How the run before ended (exit_info.h, issue 215): the verdict for
   report.txt's head ("the previous run ended: ..."; copied, cut to 1023
   bytes) and the newest exit trace's file name in the logs folder (copied;
   NULL or "" none). */
void ico_report_set_exit_info(const char *verdict, const char *trace);

typedef struct IcoReportInputs {
    const char *what;     /* "a crash: SIGSEGV ...", "the watchdog", ... */
    const char *log_path; /* the current log (NULL: none) */
    const char *summary;  /* the summary line's text ("" none) */
    const char *disc;     /* the disc played ("SCPS-11003 (the Japanese disc)"; "" none) */
    /* the process's and the device's memory when the report is written
       (diag_host.h ico_diag_memory_text: "memory 191 MB (most 197 MB);
       device 320 MB available of 7632 MB"; NULL or "": unknown) */
    const char *memory;
    const char *loss_zip; /* the newest loss dump's path (NULL: none) */
    const char *slow_zip; /* this run's slow-scene dump's path (NULL: none) */
    double uptime_s;      /* seconds into the run */
    /* text of the host's own for report.txt's end (the window: SDL's log
       ring, diag_host.h ico_diag_set_report_extra; NULL or "": none) */
    const char *extra;
} IcoReportInputs;

/* Writes the report. 0 with the zip's file name (no folder) in name, or -1
   (no logs folder, a write failed) with why in name. Async-signal-safe in
   practice: open/read/write/lseek and static buffers. */
int ico_report_write(const IcoReportInputs *in, char *name, size_t name_size);
/* The size in bytes of the last report ico_report_write wrote (0: none
   yet): the log line names it, so a report over an issue's attachment
   limit (GitHub's 25 MB) shows in the log. */
unsigned long long ico_report_last_bytes(void);
/* Deletes the oldest report-*.zip files beyond keep (normal paths only);
   the number deleted, -1 when the folder cannot be read. */
int ico_report_prune(int keep);

/* The local time as the zip's name has it ("20261016-142301"; a second
   report in the same second is report-<stamp>-2.zip). */
void ico_report_stamp(char *out, size_t size);

#endif /* ICO_PLATFORM_REPORT_H */

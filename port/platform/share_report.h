/*
 * port/platform/share_report.h
 *
 * The files an rc build's Main row "Share a bug report" hands to the
 * phone's share menu (settings.h ui_settings_set_share_report_handler,
 * window_host.c share_report_arm, ICO_RC_TOOLS alone): pure C over
 * host_fs.h, so it is tested on the native builds (share_report_test).  A
 * release does not call it, so the linker leaves it out of the program.
 */
#ifndef ICO_PLATFORM_SHARE_REPORT_H
#define ICO_PLATFORM_SHARE_REPORT_H

#include <stddef.h>

/* this run's dump zips at most (ico_share_report_collect_run) */
#define ICO_SHARE_REPORT_RUN_ZIPS 4
/* the rc bench's picture-check zips at most (bench_pic.h ICO_BENCH_PIC_SAVES) */
#define ICO_SHARE_REPORT_BENCH_PICS 4
#define ICO_SHARE_REPORT_MAX (11 + ICO_SHARE_REPORT_RUN_ZIPS + ICO_SHARE_REPORT_BENCH_PICS)
/* the replay capsule's three files, after those (ico_share_report_add_capsule) */
#define ICO_SHARE_REPORT_CAPSULE 3
/* the cut watch's two files, after those (ico_share_report_add_cut_watch) */
#define ICO_SHARE_REPORT_CUTS 2
#define ICO_SHARE_REPORT_SLOTS                                                                     \
    (ICO_SHARE_REPORT_MAX + ICO_SHARE_REPORT_CAPSULE + ICO_SHARE_REPORT_CUTS)
#define ICO_SHARE_REPORT_PATH 1024

typedef struct IcoShareReport {
    int count;
    char path[ICO_SHARE_REPORT_SLOTS][ICO_SHARE_REPORT_PATH];
} IcoShareReport;

/* The report's files, in this order, each one left out when it is not
   there (or its path does not fit):
     logs_dir/ico-pc.log            the log
     logs_dir/ico-pc-previous.log   the run before's (main_host.c)
     dumps_dir's newest *.zip       F12's or the bug-report picture's zip
                                    (or a loss or sweep zip, if newer)
     dumps_dir's newest *-present.png
                                    the picture as presented, written one
                                    present after its zip was closed
     logs_dir's newest report-*.zip the crash or hang report (report.c)
     logs_dir's newest vu-skin-fail-*.bin
                                    the skin check's capture on failure
                                    (issue 123; rd_vu_skin_check.h)
     logs_dir's newest slow-*.zip   the slow-scene dump (issue 179; a
                                    release writes it too, and attaches it
                                    to a crash report)
     logs_dir's newest bench-*.csv  the rc bench's tables (window_bench.h;
                                    an rc build's alone writes it)
     logs_dir's bench-pictures-*.zip
                                    the rc bench's picture check's first
                                    differences (the frame and both
                                    pictures), the newest
                                    ICO_SHARE_REPORT_BENCH_PICS, oldest first
     logs_dir/vu-zero-mark.txt,     issue 179's attempts' marks on the
     ahead-mark.txt,                install, as the crash report takes them
     nodiscard-mark.txt,            (report.h)
     fastps-mark.txt
   "newest": the latest modification time, then the greatest name.  NULL or
   "" folders are skipped.  The count (out->count). */
int ico_share_report_collect(const char *logs_dir, const char *dumps_dir, IcoShareReport *out);

/* ico_share_report_collect with this run's dump zips in place of the
   newest one: every dumps_dir *.zip modified at run_start (Unix seconds)
   or later, the newest ICO_SHARE_REPORT_RUN_ZIPS of them, listed oldest
   first (the time, then the name), so the frames an rc build saved by
   itself in the opening (window_capture.h) and the player's own pictures
   of the run go together; when the run has none, the newest zip as
   before.  run_start below 0: ico_share_report_collect exactly. */
int ico_share_report_collect_run(const char *logs_dir, const char *dumps_dir, long long run_start,
                                 IcoShareReport *out);

/* The files' names (no folder) joined with ", " into out ("none" for no
   file), cut to size. */
void ico_share_report_names(const IcoShareReport *r, char *out, size_t size);

/* The replay capsule's newest set in states_dir (<pref>/states/<disc>;
   docs/port/REPLAY_CAPSULE.md): the set of the newest capsule-<x>*.txt, its
   capsule-<x>.txt (the manifest), capsule-<x>-inputs.txt and, when it is
   there, capsule-<x>.ics, appended after what is in out.  The count added. */
int ico_share_report_add_capsule(IcoShareReport *out, const char *states_dir);

/* An rc build's cut watch (docs/port/ANDROID_DIAGNOSTICS_CUTS.md):
   logs_dir/cut-watch-tiles.txt (its events' windows' tile means) and the
   newest logs_dir/cut-watch-*.zip (the cuts' kept pictures), appended after
   what is in out, each when it is there.  The count added. */
int ico_share_report_add_cut_watch(IcoShareReport *out, const char *logs_dir);

#endif /* ICO_PLATFORM_SHARE_REPORT_H */

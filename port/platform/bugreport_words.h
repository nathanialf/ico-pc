/*
 * port/platform/bugreport_words.h
 *
 * What Android's end boxes say about the phone's own bug report
 * (bugreport_words.c; docs/TROUBLESHOOTING.md "Adding the phone's own bug
 * report").
 *
 * The game's report (report.h) cannot hold the graphics driver's own record
 * of a fault: the GPU kernel driver writes it to the kernel's log, which no
 * app may read (system_log.h).  Android's "Take bug report" (Developer
 * options) collects it with the system's logs, which a player can add
 * (developer.android.com/studio/debug/bug-report: "device logs, stack
 * traces, and other diagnostic information"; it also holds dumpsys's
 * package section, the apps installed, and Android's own confirmation says
 * "Bug reports contain data from the system's various log files, which may
 * include data you consider sensitive (such as app-usage and location
 * data)", AOSP frameworks/base packages/Shell strings.xml bugreport_confirm).
 * English, as the boxes are.
 */
#ifndef ICO_PLATFORM_BUGREPORT_WORDS_H
#define ICO_PLATFORM_BUGREPORT_WORDS_H

#include <stddef.h>

/* the words (no leading or trailing blank line) */
const char *ico_bugreport_words(void);
/* "\n\n" and the words appended to out (a NUL-terminated string in size
   bytes), cut to fit; byte copies only (a crash's box is made in its
   signal handler) */
void ico_bugreport_words_append(char *out, size_t size);
/* Android's end box (diag_host.c fatal_text): what happened, the saves, the
   report file to send (report: its name, NULL or "" none: the log at
   logPath) and the bug report's words */
void ico_bugreport_fatal_text(char *out, size_t size, const char *what, const char *report,
                              const char *logPath);

#endif /* ICO_PLATFORM_BUGREPORT_WORDS_H */

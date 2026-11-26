/*
 * port/platform/system_log.h
 *
 * The app's own lines of the system log (Android's logcat), saved at a
 * device loss and at the start after a run that did not end cleanly
 * (system_log.c; docs/port/CRASH_LOGS.md).
 *
 * Why.  Libraries inside the game's process write to Android's log, not to
 * the game's log file: the graphics driver's user-space part among them
 * (Qualcomm's writes under the tag Adreno-GSL, as in a published logcat of
 * a Vulkan app on an Adreno: stackoverflow.com/questions/61402160; what
 * Arm's Mali driver writes there is not documented anywhere found), the C
 * library's "Fatal signal" line and the Java runtime's.
 *
 * What the app may read, without any permission: logd hands a reader that
 * has no log credentials only the entries of its own uid (AOSP
 * system/logging/logd/SerializedLogBuffer.cpp FlushTo: "if
 * (!writer->privileged() && entry->uid() != writer->uid()) continue;"), and
 * every app may run logcat and connect to logd's reader socket (AOSP
 * system/sepolicy private/app.te "read_logd(appdomain)", whose macro in
 * public/te_macros allows logcat_exec and the logdr socket).  READ_LOGS,
 * which would give every app's lines, is not granted to an installed app
 * and is never asked for.  So the lines are the app's own processes',
 * the run before's too while the system's log ring still holds them, and
 * this file reads one process's alone (--pid).  The kernel's log, which
 * holds the GPU kernel driver's fault record, is closed to every app
 * (app.te: "neverallow appdomain kernel:system { syslog_read ... }"): only
 * the system's own bug report has it (docs/TROUBLESHOOTING.md says how a
 * player adds one).
 *
 * How: "logcat -d -b main,system,crash -v threadtime --pid=<pid> -t
 * <lines> ico-pc:S *:V" (the game's own lines, under its tag ico-pc, are
 * left out: the log file has them), its output's last ICO_SYSLOG_MAX_BYTES
 * bytes written after a header line.  Off Android: nothing (the game's
 * stderr is its log there; a driver's messages that go to stderr are in
 * it already).
 */
#ifndef ICO_PLATFORM_SYSTEM_LOG_H
#define ICO_PLATFORM_SYSTEM_LOG_H

#include <stddef.h>
#include <stdio.h>

#define ICO_SYSLOG_LINES 2000u
#define ICO_SYSLOG_MAX_BYTES ((size_t)256u * 1024u)

typedef struct IcoSyslogCopy {
    size_t bytes; /* written after the header */
    size_t lines; /* of them */
    size_t cut;   /* bytes of the output's start left out (over the bound) */
    double ms;    /* the read's time (ico_system_log_save) */
} IcoSyslogCopy;

/* the command for pid's last `lines` lines into out; -1 when it does not fit */
int ico_system_log_command(char *out, size_t size, long pid, unsigned lines);
/* in's last maxBytes bytes from a line's start into out (a line cut by the
   bound is left out whole); 0, or -1 when out could not be written or no
   memory; *st (may be NULL) filled */
int ico_system_log_tail(FILE *in, FILE *out, size_t maxBytes, IcoSyslogCopy *st);
/* pid's lines saved to path (header "# ..." first): 0; -1 with why (off
   Android: "not read on this system") */
int ico_system_log_save(const char *path, long pid, IcoSyslogCopy *st, char *why, size_t whySize);

#endif /* ICO_PLATFORM_SYSTEM_LOG_H */

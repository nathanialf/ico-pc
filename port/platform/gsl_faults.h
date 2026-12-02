/*
 * port/platform/gsl_faults.h
 *
 * What the GPU driver's own system log lines say about GPU faults
 * (gsl_faults.c; docs/port/CRASH_LOGS.md, "The GPU driver's fault lines"),
 * and how long before this start the previous process ended.
 *
 * Why.  Qualcomm's user-space driver writes under the tag Adreno-GSL when
 * the kernel driver (KGSL) answers a submission with an error.  KGSL's
 * dispatcher answers EPROTO (errno 71) to the first submission of a context
 * after a fault on it was recovered ("a fault is currently being worked",
 * adreno_dispatch.c: test_and_clear_bit(ADRENO_CONTEXT_FAULT) before
 * "return -EPROTO") and EDEADLK (errno 35) to every submission of a context
 * it gave up on (kgsl_context_invalid: the context invalidated, which the
 * Vulkan driver turns into VK_ERROR_DEVICE_LOST).  The kernel's own fault
 * record (kgsl's dmesg lines) is closed to an app (system_log.h), so these
 * lines are the app's only count of the GPU faults the kernel recovered
 * without a loss, and of when they came.  A start of rc50 on an Adreno 640
 * logged two EPROTO answers 1.3 and 1.8 s into its run and EDEADLK at 2.6 s
 * (the loss); a start of rc47 on the same phone recovered one fault without
 * a loss and nothing in its own log said so beyond a timestamp restart.
 *
 * The previous process's end: both starts began about a second after the
 * previous run was stopped (Android's exit record), as the host tool's
 * fresh starts do; the line gives that gap for every start, so a fault's
 * time can be set against it.
 *
 * Pure apart from ico_gsl_faults_scan_file (a file read): the host test
 * gsl_faults.
 */
#ifndef ICO_PLATFORM_GSL_FAULTS_H
#define ICO_PLATFORM_GSL_FAULTS_H

#include <stddef.h>

#define ICO_GSL_TIMES 4 /* the first few times kept of each kind */

typedef struct IcoGslFaults {
    unsigned lines;     /* lines read */
    unsigned recovered; /* IOCTL_KGSL_GPU_COMMAND failed: errno 71 (EPROTO) */
    unsigned refused;   /* IOCTL_KGSL_GPU_COMMAND failed: errno 35 (EDEADLK) */
    unsigned other;     /* IOCTL_KGSL_GPU_COMMAND failed with another errno */
    int otherErrno;     /* the first other errno, 0 none */
    /* ms from the first stamped line (the run's first system log line); -1
       a line without a readable stamp */
    long recoveredMs[ICO_GSL_TIMES];
    long refusedMs[ICO_GSL_TIMES];
    long otherMs[ICO_GSL_TIMES];
} IcoGslFaults;

/* logcat -v threadtime text (n bytes, a "# ..." header line allowed) */
void ico_gsl_faults_scan(const char *text, size_t n, IcoGslFaults *out);
/* a file's text (at most 1 MB read): 0, -1 when it cannot be read */
int ico_gsl_faults_scan_file(const char *path, IcoGslFaults *out);
/* the counts and times in the log's words */
void ico_gsl_faults_line(const IcoGslFaults *f, char *out, size_t size);
/* the gap between the previous process's end (Android's exit record,
   endMs, the wall clock's ms) and this start (nowMs); procState 1 its
   /proc entry still there, 0 gone, -1 not looked at */
void ico_prev_end_line(long pid, long long endMs, long long nowMs, int procState, char *out,
                       size_t size);

#endif /* ICO_PLATFORM_GSL_FAULTS_H */

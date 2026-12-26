/*
 * port/platform/shot_work.h
 *
 * The worker of the pictures a player asks for (F12, Settings' picture for
 * a bug report): one thread that does what was handed to it in that order,
 * so a zip exists before what is added to it.  Building the zip on the
 * thread that runs the game held the game 2.7 s on a two-core Chromebook
 * (issue 243).
 *
 * Unlike the automatic dumps' worker (dump_auto.h) nothing is dropped: the
 * player asked.  At most SHOT_WORK_JOBS wait, and SHOT_WORK_BYTES with more
 * than one; past either the caller waits for the oldest, which only a key
 * pressed again and again within the first's second reaches.  With no
 * thread to be had the job runs at once in the caller, as before.
 *
 * One caller, the window's thread.
 */
#ifndef ICO_PLATFORM_SHOT_WORK_H
#define ICO_PLATFORM_SHOT_WORK_H

#include <stddef.h>

#define SHOT_WORK_JOBS 8
#define SHOT_WORK_BYTES ((size_t)256u << 20)

/* run(job) on the worker, after every job posted before; bytes the memory
   the job holds.  run frees job */
void shot_work_post(void (*run)(void *job), void *job, size_t bytes);
/* a job waits or runs (0: every job's writes are the caller's to read) */
int shot_work_busy(void);
/* until none does */
void shot_work_wait(void);
/* every job done, the worker joined (the window's close); a later post
   makes a new one */
void shot_work_stop(void);

#endif /* ICO_PLATFORM_SHOT_WORK_H */

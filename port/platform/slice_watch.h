/*
 * port/platform/slice_watch.h
 *
 * A game thread's slice that runs long: where the host loop's thread is
 * while it lasts.  The game's threads are fibers on the host loop's thread
 * (fiber.h, sched.c), so one slice of a game thread (a resume until its
 * next yield, the host calls it asks for included) holds the whole game:
 * no step, no sound, no new picture.  The owner's Windows log had two such
 * slices of Main at stage changes, 1.3 s and 3.7 s, whose slow-step lines
 * could not say where they were.
 *
 * The watchdog's thread (diag_host.c, every 250 ms) reads the slice in
 * progress (sched.h ico_sched_slice_now) and, once one has run
 * SLICE_WATCH_MS, samples the host loop's thread once and logs one line:
 *
 *   ico_pc: watchdog: a game thread's slice has run 512 ms (#12 Main, at
 *   Main tick 2900, vsync 5807; the game waits for it): at
 *   KERNELBASE.dll+0x3a1b2; code on its stack (innermost first):
 *   ntdll.dll+0x9d4e4, ico_pc_x64.exe+0x1a2b3c, ...
 *
 * Windows: SuspendThread and GetThreadContext, the stack words that point
 * into code named module+offset (the shipped link map turns the program's
 * offsets into functions).  Linux and Android: no signal is sent to the
 * thread (it would cut short a wait that is not restarted); the kernel's
 * /proc/self/task/<tid>/syscall says whether the thread is inside a system
 * call, which one, and its user-space address ("in system call 74 at
 * libc.so.6+0x10f2a"), or "running" (computing); where that file is
 * refused (a Pixel 4 XL's rc2 log said only "could not be read"), the
 * reason's errno and the thread's state and wait channel from its stat and
 * wchan files.  Elsewhere the line says
 * it was not sampled.  Once a slice; one sample is a single suspend of
 * well under a millisecond (gentle).
 *
 * Pure (no globals): port/platform/test/slice_watch_test.c.
 */
#ifndef ICO_PLATFORM_SLICE_WATCH_H
#define ICO_PLATFORM_SLICE_WATCH_H

#include <stddef.h>

/* A slice this long is sampled (ms; the watchdog polls every 250 ms, so the
   sample falls between this and this plus a poll) */
#define SLICE_WATCH_MS 500u

/* 1 once for a slice that has run SLICE_WATCH_MS or more: t0Ns its start
   (0: no slice running), nowNs the clock now (the same clock), *seenNs the
   start of the slice last sampled (set when 1 is returned) */
int slice_watch_due(unsigned long long t0Ns, unsigned long long nowNs, unsigned long long *seenNs);

/* The kernel's /proc/self/task/<tid>/syscall text: 1 inside a system call
   (*nr its number, *sp and *pc the user-space stack and address), 0
   running ("running"), -1 not read (blocked without a number, "-1 ...", or
   not that file's form) */
int slice_watch_parse_syscall(const char *text, long *nr, unsigned long long *sp,
                              unsigned long long *pc);

/* /proc/self/task/<tid>/stat's state letter (the field after the command's
   closing parenthesis: 'R', 'S', 'D', ...); 0 when not that form */
char slice_watch_stat_state(const char *text);

/* The sampler's words when the system-call file could not be read
   (syscallErr its errno): the thread's state from its stat line (state 0:
   not read, statErr its errno) and the kernel's wait channel (wchan NULL:
   not read, wchanErr its errno; "" or "0": not given).  "not sampled from
   /proc/self/task/4711/syscall (errno 13); the kernel's state: S, asleep
   in a wait; wait channel: futex_wait_queue_me".  The length written */
size_t slice_watch_fallback_text(char *out, size_t cap, long tid, int syscallErr, char state,
                                 int statErr, const char *wchan, int wchanErr);

/* The line after "ico_pc: watchdog: ": "a game thread's slice has run 512
   ms (#12 Main, at Main tick 2900, vsync 5807; the game waits for it): " +
   where (the sampler's words: "at ...; code on its stack ...", "in system
   call 74 at ...", "running ...", "not sampled on this system"); the
   length written */
size_t slice_watch_text(char *out, size_t cap, double ms, int id, const char *thread, unsigned tick,
                        unsigned vsync, const char *where);

#endif /* ICO_PLATFORM_SLICE_WATCH_H */

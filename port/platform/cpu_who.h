/*
 * port/platform/cpu_who.h
 *
 * Who had the processor in a 10 s block (issue 243: a machine of two cores
 * whose sound thread "stood ready N ms with no processor free", and nothing
 * in the log said who had it): the time each of the game's four threads that
 * matter ran and the time it stood ready without running, the game's whole
 * processor time, and for the whole machine the time of the other programs,
 * the steal time (a virtual machine's: its host ran something else) and the
 * idle time.  One line at the end of a block of play or of a cutscene:
 *   processor in 10.0 s on 2 cores (20.0 s in all): this game 11.4 s, other
 *   programs 5.1 s, steal 2.3 s, idle 1.2 s; ran / stood ready: game 3.7 /
 *   0.3 s, render 6.1 / 0.4 s, sound 0.4 / 1.2 s, shader compile 0.0 / 0.0
 *   s, the game's other threads 1.2 s (read in 0.31 ms)
 *
 * What is read, once a block on the thread that writes the 10 s lines and
 * nowhere else (no read in a picture):
 *   Linux, Android  /proc/self/task/<tid>/schedstat (ran, stood ready) of
 *                   those threads, CLOCK_PROCESS_CPUTIME_ID, /proc/stat's
 *                   first line with its steal column.  Android refuses
 *                   /proc/stat to apps: the line then says so with the
 *                   errno and keeps the threads
 *   Windows         GetThreadTimes, GetProcessTimes, GetSystemTimes; it
 *                   counts neither the time a thread stood ready nor steal
 *   macOS, iOS      thread_info (THREAD_EXTENDED_INFO), the process's clock,
 *                   host_statistics (HOST_CPU_LOAD_INFO); neither of the
 *                   two there either
 * A figure the system does not give is said not to be given, never 0.
 *
 * On Android nothing is read on that thread: the log thread's once-a-second
 * tick (render_thread.c ico_render_thread_tick) reads, takes the names from
 * the thread list it makes anyway, and the block takes its last reading
 * (cpu_who_tick).  /proc/stat is asked for once: refused, it is said once and
 * not opened again.
 *
 * No cap on the lines: one every 10 s of play, some 115 KB an hour, beside
 * the 23 MB an hour the whole log took in a long run of a slow machine; the
 * log is one file a run without a size limit, and the slow minutes it is for
 * can come at any hour.
 *
 * The threads are found by name (cpu_who_role).  The search of the thread
 * list costs a file a thread on Linux, so it is made only while a thread is
 * missing or gone, at the blocks cpu_who_search_due names, and every
 * CPU_WHO_SEARCH_EVERY-th block for threads made since.
 * On Windows the search takes every thread of the machine, so a short thread of
 * its own makes it and the next block takes the result.
 *
 * This file and cpu_who.c are pure (port/platform/test/cpu_who_test.c);
 * cpu_who_host.c reads the system.
 */
#ifndef ICO_PLATFORM_CPU_WHO_H
#define ICO_PLATFORM_CPU_WHO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    CPU_WHO_GAME = 0, /* the thread that runs the game and writes the line */
    CPU_WHO_RENDER,
    CPU_WHO_SOUND,
    CPU_WHO_COMPILE,
    CPU_WHO_ROLES
};

/* the role of a thread by its name, -1 none of them: "ico render"; SDL's
   sound thread ("SDLAudioP2"), the system's own where it calls the game's
   sound code itself (PipeWire's "data-loop", Android's "AudioTrack" and
   "AAudio"); "ico_gl_compile", "ico_gl_later" and the pipeline workers
   ("rhi-pipelines").  The game's own thread is not found by name */
int cpu_who_role(const char *name);

/* the threads followed: the four roles, the last two with several each */
#define CPU_WHO_THREADS 24

typedef struct CpuWhoThread {
    uint64_t id; /* the system's id of the thread */
    int role;
    uint64_t runNs, waitNs;
} CpuWhoThread;

/* the machine's time since its start, summed over the cores */
typedef struct CpuWhoMachine {
    bool have;
    int err; /* !have: the errno (0: this system has none to give) */
    bool haveSteal;
    uint64_t busyNs, idleNs, stealNs; /* busy without steal */
} CpuWhoMachine;

/* one reading */
typedef struct CpuWhoRead {
    double atMs;
    int cores;
    bool haveWait; /* the system counts the time a thread stood ready */
    bool haveProcess;
    uint64_t processNs;
    CpuWhoMachine machine;
    int n;
    CpuWhoThread t[CPU_WHO_THREADS];
    double tookMs; /* what the reading took */
    bool ticked;   /* read by the log thread's tick */
} CpuWhoRead;

/* /proc/stat's text ("cpu  user nice system idle iowait irq softirq steal
   guest guest_nice"), ticks a second hz; guest time is inside user's and
   not added; false when the first line is not that (out->have false) */
bool cpu_who_parse_stat(const char *buf, size_t len, long hz, CpuWhoMachine *out);

/* whether the block-th reading (from 1) searches the thread list: every
   CPU_WHO_SEARCH_EVERY-th block (a compile thread made since), and while the
   render or the sound thread is missing at the blocks 1, 2, 4, 8 ... since
   the last of them went missing (missingFor, 0 none missing) */
#define CPU_WHO_SEARCH_EVERY 30u
bool cpu_who_search_due(unsigned block, unsigned missingFor);

/* the line from the reading before and this one (without "window: "); a
   thread first seen in this reading is left out until the next (its time
   since its start is not the block's); "" with nothing before.  sayRefusal:
   where the machine's time cannot be read, say so (else nothing of it).  The
   length written */
size_t cpu_who_text(const CpuWhoRead *before, const CpuWhoRead *now, bool sayRefusal, char *out,
                    size_t cap);

/* --- cpu_who_host.c -------------------------------------------------------- */
/* The 10 s block's end, on the thread that runs the game: reads, and with
   say the line into out ("" else; the reading is kept either way, so the
   next block's line is that block's) */
size_t cpu_who_block(bool say, char *out, size_t cap);
/* one reading as the block makes it, with the system's files under proc
   ("/proc"; a test's own tree), the thread list searched when search; game
   the game thread's id (0: this thread); prev (NULL none) the reading whose
   threads are followed, and whose refusal of the machine's time stands.
   Linux and Android; elsewhere proc and game are not used */
void cpu_who_read(const char *proc, uint64_t game, const CpuWhoRead *prev, bool search,
                  CpuWhoRead *out);
/* The log thread's tick (Linux and Android): a reading kept for the next
   cpu_who_block, which from then on reads nothing itself.  names(i, &id)
   gives the thread list's i-th name and id, NULL past its end; names NULL: no
   new list this tick */
typedef const char *(*CpuWhoNames)(const void *list, int i, uint64_t *id);
void cpu_who_tick(const char *proc, uint64_t game, CpuWhoNames names, const void *list);

#endif /* ICO_PLATFORM_CPU_WHO_H */

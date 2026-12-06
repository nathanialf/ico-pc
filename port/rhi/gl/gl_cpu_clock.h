/* gl_cpu_clock.h: the CPU clocks the OpenGL backend's compile waits read
 * (gl_compile.c), and the rule that judges a compile alive from them, apart
 * from GL so a unit test drives the rule with made-up clocks and reads the
 * real clocks of a thread it runs (rhi_gl_cpu_clock_test).
 *
 * A wait on a compile used to give up at the GPU hang limit of wall time:
 * issue 233's Intel HD Graphics 2500 under Mesa 25.0.7 took 49 to 54 s on one
 * vertex shader (it returned in the end), so OpenGL never started there.
 * The limit now follows the compile's progress: the waiting thread reads
 * the compile thread's CPU clock at each of its slices, and only time in
 * which that thread did no work counts against the limit:
 *
 *  - the wait is cut into windows of GL_PROGRESS_WINDOW_NS (1 s);
 *  - a window in which the judged compile thread used
 *    GL_PROGRESS_THREAD_PERMILLE (10 %) of it or more is progress; nothing
 *    else is: not the process's other threads, which hold the port's other
 *    compile thread (the start-up one and the after-the-start one compile
 *    at the same time), the render thread, the game's threads and the
 *    sound, and which no portable clock tells apart from a driver's helper
 *    threads.  A start-up compile blocked in the driver while the other
 *    thread compiles, or a module a pipeline waits for while the game
 *    keeps a core busy, is idle;
 *  - the time since the last window with progress is the idle time; the
 *    compile is abandoned when it reaches the limit.  Without the compile
 *    thread's clock (a system that offers none, or the driver's own
 *    parallel compile polled from the calling thread, where the work is on
 *    threads of the driver's that cannot be told from the game's) no
 *    window is progress and the limit is the wall time, the rule before
 *    the clocks.  The process's other threads' CPU time is still read and
 *    logged beside the thread's, for the reader of a log only.
 *
 * The clocks: Linux and Android pthread_getcpuclockid for the compile
 * thread (captured on it), CLOCK_THREAD_CPUTIME_ID and
 * CLOCK_PROCESS_CPUTIME_ID; Windows GetThreadTimes on a handle the thread
 * opens to itself and GetProcessTimes; macOS thread_info on the thread's
 * Mach port and CLOCK_PROCESS_CPUTIME_ID. */
#ifndef PORT_RHI_GL_GL_CPU_CLOCK_H
#define PORT_RHI_GL_GL_CPU_CLOCK_H

#include <stdbool.h>
#include <stdint.h>

#define GL_PROGRESS_WINDOW_NS 1000000000ull
#define GL_PROGRESS_THREAD_PERMILLE 100u

/* a thread's CPU clock, readable from another thread */
typedef struct GlCpuThread {
    bool ok;
    uint64_t id; /* clockid_t, a HANDLE or a Mach port, by system */
} GlCpuThread;

/* On the thread itself: its clock for gl_cpu_thread_ns (false: none). */
bool gl_cpu_thread_capture(GlCpuThread *t);
/* The thread's CPU time in ns (false: no clock). */
bool gl_cpu_thread_ns(const GlCpuThread *t, uint64_t *ns);
/* What gl_cpu_thread_capture opened (a Windows handle), once the thread is
 * known to have ended or the clock is no longer read. */
void gl_cpu_thread_release(GlCpuThread *t);
/* The calling thread's own CPU time, the whole process's (false: none). */
bool gl_cpu_self_ns(uint64_t *ns);
bool gl_cpu_process_ns(uint64_t *ns);

typedef enum GlProgressBy {
    GL_PROGRESS_NONE = 0,
    GL_PROGRESS_THREAD = 1 /* the compile thread used the CPU */
} GlProgressBy;

/* the rule's state over one wait; the clocks are cumulative readings */
typedef struct GlProgress {
    bool haveThr, haveProc;
    uint64_t beginNs;  /* the wait's start (wall) */
    uint64_t windowNs; /* the current window's start (wall) */
    uint64_t lastNs;   /* the end of the last window with progress (wall) */
    uint64_t thr0, proc0, self0;
    uint64_t thrBegin, procBegin, selfBegin;
    uint64_t thrLast, procLast, selfLast;
    GlProgressBy lastBy; /* the last window with progress: by what */
    uint32_t windowsThread, windowsIdle;
} GlProgress;

/* The wait begins at now with these readings (a missing clock: false and
 * its reading ignored). */
void gl_progress_begin(GlProgress *p, uint64_t now, bool haveThr, uint64_t thr, bool haveProc,
                       uint64_t proc, uint64_t self);
/* One slice's readings; returns the idle time (now less the end of the
 * last window with progress, or the wait's start). */
uint64_t gl_progress_step(GlProgress *p, uint64_t now, uint64_t thr, uint64_t proc, uint64_t self);
/* The compile thread's CPU over the wait so far, and the process's other
 * threads' (the log's reading only; 0 without the clock). */
uint64_t gl_progress_thread_used(const GlProgress *p);
uint64_t gl_progress_others_used(const GlProgress *p);
/* The words of a signal for the log lines. */
const char *gl_progress_by_text(GlProgressBy by);

#endif /* PORT_RHI_GL_GL_CPU_CLOCK_H */

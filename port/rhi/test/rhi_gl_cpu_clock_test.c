/* rhi_gl_cpu_clock_test.c: the OpenGL compile wait's CPU clocks and the rule
 * that judges a compile alive from them (gl/gl_cpu_clock.h).
 *
 * The rule on made-up clocks, a 15 s limit and 50 ms slices:
 *  - a compile thread on the CPU the whole time is never idle past one
 *    window, over 60 s (issue 233's 49 s compile is not abandoned);
 *  - a compile thread blocked (no CPU) with the rest of the process idle
 *    reaches the limit at 15 s, as the wall-time rule did;
 *  - the compile thread blocked while the process's other threads use 0.9
 *    of a core (the port's other compile thread compiling, the render
 *    thread, the game's threads) reaches the limit at 15 s: only the
 *    judged thread's own work is progress; so with 0.1 of a core (the
 *    sound) and with the waiting thread itself busy;
 *  - without the compile thread's clock (the driver's parallel compile
 *    polled) the process's other threads at a full core are not progress
 *    either: the wall-time rule;
 *  - 5 s of progress, then nothing: the limit is reached 15 s after the
 *    last window with progress, not 15 s after the start;
 *  - without either clock the idle time is the wall time.
 * Then the real clocks: a thread that spins for 300 ms of CPU time and one that
 * sleeps as long, each read from this thread through the clock it captured
 * on itself: the spinner's at least 150 ms, the sleeper's under 100 ms, the
 * process's clock at least the spinner's.
 *
 * Prints `rhi_gl_cpu_clock_test: ok` and exits 0, or names each failure and
 * exits 1. */
#include "gl/gl_cpu_clock.h"

#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <pthread.h>
#include <time.h>
#endif

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            s_fail++;                                                                              \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
        }                                                                                          \
    } while (0)

#define MS 1000000ull
#define SLICE (50ull * MS)
#define LIMIT (15000ull * MS)

/* rates in permille of a core: the compile thread's, the other threads',
 * the waiting thread's own; the wait runs until secs or the limit */
typedef struct Case {
    const char *name;
    bool haveThr, haveProc;
    uint32_t thrPm, othersPm, selfPm;
    uint32_t busyFirstMs; /* the compile thread busy only this long (0: rates as given) */
    uint32_t secs;
} Case;

/* the wall time at which the idle time reached the limit (0: never), the
 * longest idle time seen and the last window's signal */
static uint64_t runCase(const Case *c, uint64_t *longestIdle, GlProgressBy *by, GlProgress *out)
{
    GlProgress p;
    uint64_t thr = 7 * MS, proc = 100 * MS, self = 3 * MS, now = 1000 * MS;
    const uint64_t t0 = now;
    gl_progress_begin(&p, now, c->haveThr, thr, c->haveProc, proc, self);
    *longestIdle = 0;
    uint64_t abandonAt = 0;
    while (now - t0 < (uint64_t)c->secs * 1000u * MS) {
        now += SLICE;
        uint32_t thrPm = c->thrPm;
        if (c->busyFirstMs) {
            thrPm = now - t0 <= (uint64_t)c->busyFirstMs * MS ? 1000u : 0u;
        }
        const uint64_t dThr = SLICE * thrPm / 1000u;
        const uint64_t dOthers = SLICE * c->othersPm / 1000u;
        const uint64_t dSelf = SLICE * c->selfPm / 1000u;
        thr += dThr;
        self += dSelf;
        proc += dThr + dOthers + dSelf;
        const uint64_t idle = gl_progress_step(&p, now, thr, proc, self);
        if (idle > *longestIdle) {
            *longestIdle = idle;
        }
        if (!abandonAt && idle >= LIMIT) {
            abandonAt = now - t0;
        }
    }
    *by = p.lastBy;
    *out = p;
    return abandonAt;
}

static void testRule(void)
{
    uint64_t longest, at;
    GlProgressBy by;
    GlProgress p;

    const Case busy = {"busy", true, true, 1000u, 0u, 20u, 0u, 60u};
    at = runCase(&busy, &longest, &by, &p);
    CHECK(at == 0, "%s: abandoned at %.2f s", busy.name, (double)at / 1e9);
    CHECK(longest <= 1100ull * MS, "%s: idle %.2f s", busy.name, (double)longest / 1e9);
    CHECK(by == GL_PROGRESS_THREAD, "%s: by %d", busy.name, (int)by);
    CHECK(p.windowsThread >= 55u && p.windowsIdle == 0u, "%s: windows %u thread %u idle", busy.name,
          p.windowsThread, p.windowsIdle);
    CHECK(gl_progress_thread_used(&p) >= 59000ull * MS, "%s: thread used %.2f s", busy.name,
          (double)gl_progress_thread_used(&p) / 1e9);

    const Case blocked = {"blocked", true, true, 0u, 0u, 20u, 0u, 20u};
    at = runCase(&blocked, &longest, &by, &p);
    CHECK(at >= 15000ull * MS && at <= 15100ull * MS, "%s: abandoned at %.2f s", blocked.name,
          (double)at / 1e9);
    CHECK(by == GL_PROGRESS_NONE, "%s: by %d", blocked.name, (int)by);
    CHECK(gl_progress_others_used(&p) == 0u, "%s: others %.3f s (the waiter's own counted)",
          blocked.name, (double)gl_progress_others_used(&p) / 1e9);

    /* issue 233's start: the start-up compile blocked in the driver while
       the after-the-start thread compiles a VU module on a core, or a
       pipeline's wait while the game keeps a core busy */
    const Case others = {"the other threads busy", true, true, 0u, 900u, 20u, 0u, 40u};
    at = runCase(&others, &longest, &by, &p);
    CHECK(at >= 15000ull * MS && at <= 15100ull * MS, "%s: abandoned at %.2f s", others.name,
          (double)at / 1e9);
    CHECK(by == GL_PROGRESS_NONE, "%s: by %d", others.name, (int)by);
    CHECK(p.windowsThread == 0u && p.windowsIdle >= 35u, "%s: windows %u thread %u idle",
          others.name, p.windowsThread, p.windowsIdle);
    CHECK(gl_progress_others_used(&p) >= 35000ull * MS,
          "%s: others %.2f s (still read for the log)", others.name,
          (double)gl_progress_others_used(&p) / 1e9);

    const Case sound = {"the sound alone", true, true, 0u, 100u, 20u, 0u, 20u};
    at = runCase(&sound, &longest, &by, &p);
    CHECK(at >= 15000ull * MS && at <= 15100ull * MS, "%s: abandoned at %.2f s", sound.name,
          (double)at / 1e9);

    const Case waiter = {"the waiter busy", true, true, 0u, 0u, 900u, 0u, 20u};
    at = runCase(&waiter, &longest, &by, &p);
    CHECK(at >= 15000ull * MS && at <= 15100ull * MS, "%s: abandoned at %.2f s", waiter.name,
          (double)at / 1e9);

    const Case then = {"5 s then a stall", true, true, 0u, 0u, 20u, 5000u, 40u};
    at = runCase(&then, &longest, &by, &p);
    CHECK(at >= 20000ull * MS && at <= 21100ull * MS, "%s: abandoned at %.2f s", then.name,
          (double)at / 1e9);
    CHECK(by == GL_PROGRESS_THREAD, "%s: by %d", then.name, (int)by);

    const Case polled = {"no thread clock, the others busy", false, true, 0u, 1000u, 20u, 0u, 20u};
    at = runCase(&polled, &longest, &by, &p);
    CHECK(at >= 15000ull * MS && at <= 15050ull * MS, "%s: abandoned at %.2f s", polled.name,
          (double)at / 1e9);
    CHECK(by == GL_PROGRESS_NONE, "%s: by %d", polled.name, (int)by);

    const Case none = {"no clocks", false, false, 1000u, 1000u, 20u, 0u, 20u};
    at = runCase(&none, &longest, &by, &p);
    CHECK(at >= 15000ull * MS && at <= 15050ull * MS, "%s: abandoned at %.2f s", none.name,
          (double)at / 1e9);
    CHECK(gl_progress_thread_used(&p) == 0u && gl_progress_others_used(&p) == 0u,
          "%s: used without clocks", none.name);
    CHECK(strstr(gl_progress_by_text(GL_PROGRESS_THREAD), "compile thread") != NULL,
          "the thread's words");
}

/* ------------------------------------------------------------ real clocks */

typedef struct Worker {
    bool spin;
    GlCpuThread clock;
    volatile int captured, done, release;
    volatile unsigned sink;
} Worker;

static uint64_t wallNs(void)
{
#if defined(_WIN32)
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (uint64_t)((double)c.QuadPart * 1e9 / (double)f.QuadPart);
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
#endif
}

static void sleepMs(unsigned ms)
{
#if defined(_WIN32)
    Sleep(ms);
#else
    struct timespec ts = {(time_t)(ms / 1000u), (long)(ms % 1000u) * 1000000L};
    nanosleep(&ts, NULL);
#endif
}

/* the calling thread's CPU time from the system's own call, not through
   gl_cpu_clock (the code under test) */
static uint64_t ownCpuNs(void)
{
#if defined(_WIN32)
    FILETIME c, e, k, u;
    if (!GetThreadTimes(GetCurrentThread(), &c, &e, &k, &u)) {
        return 0;
    }
    const uint64_t kn = ((uint64_t)k.dwHighDateTime << 32) | k.dwLowDateTime;
    const uint64_t un = ((uint64_t)u.dwHighDateTime << 32) | u.dwLowDateTime;
    return (kn + un) * 100ull;
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) != 0) {
        return 0;
    }
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
#endif
}

#define SPIN_CPU_MS 300ull        /* the CPU time the spinner uses */
#define SPIN_WALL_CAP_MS 20000ull /* and the longest it may take to get it on a loaded machine */

static void workerBody(Worker *w)
{
    gl_cpu_thread_capture(&w->clock);
    w->captured = 1;
    const uint64_t t0 = wallNs();
    if (w->spin) {
        /* until the thread has had SPIN_CPU_MS of CPU, however long that
           takes: a loaded machine gave the spinner 149 ms of a 300 ms wall
           spin (CI, the sanitizer run's shard 2 of 8) */
        const uint64_t c0 = ownCpuNs();
        unsigned x = 1;
        while (ownCpuNs() - c0 < SPIN_CPU_MS * MS && wallNs() - t0 < SPIN_WALL_CAP_MS * MS) {
            for (int i = 0; i < 4096; i++) {
                x = x * 1664525u + 1013904223u;
            }
        }
        w->sink = x;
    } else {
        sleepMs(300);
    }
    w->done = 1;
    while (!w->release) {
        sleepMs(
            20); /* its clock read while it lives (few wake-ups: the sleeper's clock stays small on a long wait) */
    }
}

#if defined(_WIN32)
static DWORD WINAPI workerMain(LPVOID arg)
{
    workerBody((Worker *)arg);
    return 0;
}
#else
static void *workerMain(void *arg)
{
    workerBody((Worker *)arg);
    return NULL;
}
#endif

static void testClocks(void)
{
    Worker w[2];
    memset(w, 0, sizeof(w));
    w[0].spin = true;
    uint64_t proc0 = 0, proc1 = 0;
    const bool haveProc = gl_cpu_process_ns(&proc0);
#if defined(_WIN32)
    HANDLE th[2];
    for (int i = 0; i < 2; i++) {
        th[i] = CreateThread(NULL, 0, workerMain, &w[i], 0, NULL);
        CHECK(th[i] != NULL, "thread %d not made", i);
    }
#else
    pthread_t th[2];
    for (int i = 0; i < 2; i++) {
        CHECK(pthread_create(&th[i], NULL, workerMain, &w[i]) == 0, "thread %d not made", i);
    }
#endif
    const uint64_t waitT0 = wallNs();
    while (!(w[0].done && w[1].done) && wallNs() - waitT0 < (SPIN_WALL_CAP_MS + 5000ull) * MS) {
        sleepMs(10);
    }
    CHECK(w[0].done && w[1].done, "the workers did not finish (spinner %d, sleeper %d)",
          (int)w[0].done, (int)w[1].done);
    uint64_t spun = 0, slept = 0;
    CHECK(w[0].captured && w[1].captured, "the workers did not capture their clocks");
    const bool a = gl_cpu_thread_ns(&w[0].clock, &spun);
    const bool b = gl_cpu_thread_ns(&w[1].clock, &slept);
    CHECK(a && b, "a thread's clock unreadable (spinner %d, sleeper %d)", (int)a, (int)b);
    CHECK(spun >= 150ull * MS, "the spinner's clock %.3f s", (double)spun / 1e9);
    CHECK(slept < 100ull * MS, "the sleeper's clock %.3f s", (double)slept / 1e9);
    if (haveProc) {
        CHECK(gl_cpu_process_ns(&proc1) && proc1 - proc0 >= spun - 20ull * MS,
              "the process's clock %.3f s behind the spinner's %.3f s",
              (double)(proc1 - proc0) / 1e9, (double)spun / 1e9);
    }
    uint64_t self = 0;
    CHECK(gl_cpu_self_ns(&self), "the calling thread's own clock");
    w[0].release = w[1].release = 1;
#if defined(_WIN32)
    for (int i = 0; i < 2; i++) {
        WaitForSingleObject(th[i], INFINITE);
        CloseHandle(th[i]);
    }
#else
    for (int i = 0; i < 2; i++) {
        pthread_join(th[i], NULL);
    }
#endif
    gl_cpu_thread_release(&w[0].clock);
    gl_cpu_thread_release(&w[1].clock);
    printf("rhi_gl_cpu_clock_test: real clocks: spinner %.3f s, sleeper %.3f s of 0.3 s\n",
           (double)spun / 1e9, (double)slept / 1e9);
}

int main(void)
{
    testRule();
    testClocks();
    if (s_fail) {
        printf("rhi_gl_cpu_clock_test: %d failure(s)\n", s_fail);
        return 1;
    }
    printf("rhi_gl_cpu_clock_test: ok\n");
    return 0;
}

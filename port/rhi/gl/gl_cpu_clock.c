/* gl_cpu_clock.c: the CPU clocks of the OpenGL backend's compile waits and
 * the rule that judges a compile alive from them (gl_cpu_clock.h says
 * both). */
#include "gl_cpu_clock.h"

#include <stddef.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <mach/mach.h>
#include <pthread.h>
#include <time.h>
#else
#include <pthread.h>
#include <time.h>
#endif

#if defined(_WIN32)
static uint64_t ftNs(FILETIME k, FILETIME u)
{
    const uint64_t a = ((uint64_t)k.dwHighDateTime << 32) | k.dwLowDateTime;
    const uint64_t b = ((uint64_t)u.dwHighDateTime << 32) | u.dwLowDateTime;
    return (a + b) * 100ull; /* 100 ns units */
}

static bool threadTimes(HANDLE h, uint64_t *ns)
{
    FILETIME c, e, k, u;
    if (!h || !GetThreadTimes(h, &c, &e, &k, &u)) {
        return false;
    }
    *ns = ftNs(k, u);
    return true;
}
#elif defined(__APPLE__)
static bool machTimes(mach_port_t port, uint64_t *ns)
{
    thread_basic_info_data_t info;
    mach_msg_type_number_t count = THREAD_BASIC_INFO_COUNT;
    if (port == MACH_PORT_NULL ||
        thread_info(port, THREAD_BASIC_INFO, (thread_info_t)&info, &count) != KERN_SUCCESS) {
        return false;
    }
    *ns =
        ((uint64_t)info.user_time.seconds + (uint64_t)info.system_time.seconds) * 1000000000ull +
        ((uint64_t)info.user_time.microseconds + (uint64_t)info.system_time.microseconds) * 1000ull;
    return true;
}
#endif

#if !defined(_WIN32)
static bool clockNs(clockid_t id, uint64_t *ns)
{
    struct timespec ts;
    if (clock_gettime(id, &ts) != 0) {
        return false;
    }
    *ns = (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
    return true;
}
#endif

bool gl_cpu_thread_capture(GlCpuThread *t)
{
    t->ok = false;
    t->id = 0;
#if defined(_WIN32)
    HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, GetCurrentThreadId());
    if (h) {
        t->id = (uint64_t)(uintptr_t)h;
        t->ok = true;
    }
#elif defined(__APPLE__)
    const mach_port_t port = pthread_mach_thread_np(pthread_self());
    if (port != MACH_PORT_NULL) {
        t->id = (uint64_t)port;
        t->ok = true;
    }
#else
    clockid_t cid;
    if (pthread_getcpuclockid(pthread_self(), &cid) == 0) {
        t->id = (uint64_t)(int64_t)cid;
        t->ok = true;
    }
#endif
    return t->ok;
}

bool gl_cpu_thread_ns(const GlCpuThread *t, uint64_t *ns)
{
    if (!t || !t->ok) {
        return false;
    }
#if defined(_WIN32)
    return threadTimes((HANDLE)(uintptr_t)t->id, ns);
#elif defined(__APPLE__)
    return machTimes((mach_port_t)t->id, ns);
#else
    return clockNs((clockid_t)(int64_t)t->id, ns);
#endif
}

void gl_cpu_thread_release(GlCpuThread *t)
{
    if (!t || !t->ok) {
        return;
    }
#if defined(_WIN32)
    CloseHandle((HANDLE)(uintptr_t)t->id);
#endif
    t->ok = false;
    t->id = 0;
}

bool gl_cpu_self_ns(uint64_t *ns)
{
#if defined(_WIN32)
    return threadTimes(GetCurrentThread(), ns);
#elif defined(__APPLE__)
    return machTimes(pthread_mach_thread_np(pthread_self()), ns);
#else
    return clockNs(CLOCK_THREAD_CPUTIME_ID, ns);
#endif
}

bool gl_cpu_process_ns(uint64_t *ns)
{
#if defined(_WIN32)
    FILETIME c, e, k, u;
    if (!GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u)) {
        return false;
    }
    *ns = ftNs(k, u);
    return true;
#else
    return clockNs(CLOCK_PROCESS_CPUTIME_ID, ns);
#endif
}

/* ------------------------------------------------------------- the rule */

void gl_progress_begin(GlProgress *p, uint64_t now, bool haveThr, uint64_t thr, bool haveProc,
                       uint64_t proc, uint64_t self)
{
    p->haveThr = haveThr;
    p->haveProc = haveProc;
    p->beginNs = p->windowNs = p->lastNs = now;
    p->thr0 = p->thrBegin = p->thrLast = haveThr ? thr : 0u;
    p->proc0 = p->procBegin = p->procLast = haveProc ? proc : 0u;
    p->self0 = p->selfBegin = p->selfLast = haveProc ? self : 0u;
    p->lastBy = GL_PROGRESS_NONE;
    p->windowsThread = p->windowsOthers = p->windowsIdle = 0u;
}

/* b - a of a reading that should not go back (0 where it did) */
static uint64_t ahead(uint64_t b, uint64_t a)
{
    return b > a ? b - a : 0u;
}

uint64_t gl_progress_step(GlProgress *p, uint64_t now, uint64_t thr, uint64_t proc, uint64_t self)
{
    if (p->haveThr) {
        p->thrLast = thr;
    }
    if (p->haveProc) {
        p->procLast = proc;
        p->selfLast = self;
    }
    if (now >= p->windowNs + GL_PROGRESS_WINDOW_NS) {
        const uint64_t span = now - p->windowNs;
        const uint64_t dThr = p->haveThr ? ahead(thr, p->thr0) : 0u;
        uint64_t others = 0u;
        if (p->haveProc) {
            const uint64_t dProc = ahead(proc, p->proc0);
            const uint64_t mine = ahead(self, p->self0) + dThr;
            others = dProc > mine ? dProc - mine : 0u;
        }
        GlProgressBy by = GL_PROGRESS_NONE;
        if (p->haveThr && dThr * 1000u >= span * GL_PROGRESS_THREAD_PERMILLE) {
            by = GL_PROGRESS_THREAD;
            p->windowsThread++;
        } else if (p->haveProc && others * 1000u >= span * GL_PROGRESS_OTHERS_PERMILLE) {
            by = GL_PROGRESS_OTHERS;
            p->windowsOthers++;
        } else {
            p->windowsIdle++;
        }
        if (by != GL_PROGRESS_NONE) {
            p->lastNs = now;
            p->lastBy = by;
        }
        p->windowNs = now;
        p->thr0 = p->haveThr ? thr : 0u;
        p->proc0 = p->haveProc ? proc : 0u;
        p->self0 = p->haveProc ? self : 0u;
    }
    return ahead(now, p->lastNs);
}

uint64_t gl_progress_thread_used(const GlProgress *p)
{
    return p->haveThr ? ahead(p->thrLast, p->thrBegin) : 0u;
}

uint64_t gl_progress_others_used(const GlProgress *p)
{
    if (!p->haveProc) {
        return 0u;
    }
    const uint64_t dProc = ahead(p->procLast, p->procBegin);
    const uint64_t mine = ahead(p->selfLast, p->selfBegin) + gl_progress_thread_used(p);
    return dProc > mine ? dProc - mine : 0u;
}

const char *gl_progress_by_text(GlProgressBy by)
{
    switch (by) {
    case GL_PROGRESS_THREAD:
        return "the compile thread used the CPU";
    case GL_PROGRESS_OTHERS:
        return "the process's other threads used half a core or more (a driver that compiles "
               "on threads of its own)";
    default:
        return "no CPU used by the compile thread or the process's other threads";
    }
}

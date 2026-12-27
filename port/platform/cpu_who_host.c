/*
 * port/platform/cpu_who_host.c
 *
 * Who had the processor: the system's counters (cpu_who.h).
 */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE /* clock_gettime, sysconf */
#endif
#include "cpu_who.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ico_thread.h"

static CpuWhoThread *cpu_who_add(CpuWhoRead *r, uint64_t id, int role)
{
    CpuWhoThread *t;

    for (int i = 0; i < r->n; i++) {
        if (r->t[i].id == id) {
            return NULL;
        }
    }
    /* many pipeline workers leave room for the render and sound threads */
    if (r->n >= (role == CPU_WHO_COMPILE ? CPU_WHO_THREADS - 6 : CPU_WHO_THREADS)) {
        return NULL;
    }
    t = &r->t[r->n++];
    t->id = id;
    t->role = role;
    t->runNs = t->waitNs = 0;
    return t;
}

#if defined(__linux__)

#include <dirent.h>
#include <fcntl.h>
#include <time.h>
#include <unistd.h>

#include "thread_stat.h"

/* the file's first bytes; -1 with errno */
static long cpu_who_head(const char *path, char *buf, size_t cap)
{
    const int fd = open(path, O_RDONLY | O_CLOEXEC);
    ssize_t n;
    int e;

    if (fd < 0) {
        return -1;
    }
    n = read(fd, buf, cap - 1);
    e = errno;
    close(fd);
    errno = e;
    if (n >= 0) {
        buf[n] = '\0';
    }
    return (long)n;
}

static void cpu_who_search(const char *task, CpuWhoRead *out)
{
    DIR *d = opendir(task);
    struct dirent *e;

    while (d != NULL && (e = readdir(d)) != NULL) {
        char path[512], name[64];
        const long tid = strtol(e->d_name, NULL, 10);
        int role;

        if (tid <= 0) {
            continue;
        }
        snprintf(path, sizeof(path), "%s/%ld/comm", task, tid);
        if (cpu_who_head(path, name, sizeof(name)) > 0 && (role = cpu_who_role(name)) >= 0) {
            (void)cpu_who_add(out, (uint64_t)tid, role);
        }
    }
    if (d != NULL) {
        closedir(d);
    }
}

void cpu_who_read(const char *proc, uint64_t game, const CpuWhoRead *prev, bool search,
                  CpuWhoRead *out)
{
    char path[400], buf[512];
    struct timespec ts;
    long n;
    int k = 0;

    memset(out, 0, sizeof(*out));
    out->atMs = ico_thread_now_ms();
    out->cores = (int)sysconf(_SC_NPROCESSORS_ONLN);
    snprintf(path, sizeof(path), "%s/self/task", proc);
    (void)cpu_who_add(out, game != 0 ? game : (uint64_t)thread_stat_tid(), CPU_WHO_GAME);
    for (int i = 0; prev != NULL && i < prev->n; i++) {
        (void)cpu_who_add(out, prev->t[i].id, prev->t[i].role);
    }
    if (search) {
        cpu_who_search(path, out);
    }
    for (int i = 0; i < out->n; i++) {
        ThreadStat s;

        if (thread_stat_read(path, (long)out->t[i].id, &s) == 0) {
            out->haveWait = true;
            out->t[k] = out->t[i];
            out->t[k].runNs = s.runNs;
            out->t[k++].waitNs = s.waitNs;
        }
    }
    out->n = k; /* a thread that has ended is no longer followed */
    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts) == 0) {
        out->haveProcess = true;
        out->processNs = (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
    }
    if (prev != NULL && prev->machine.err != 0) {
        out->machine.err = prev->machine.err; /* refused once: not asked again */
    } else {
        snprintf(path, sizeof(path), "%s/stat", proc);
        n = cpu_who_head(path, buf, sizeof(buf));
        if (n < 0) {
            out->machine.err = errno != 0 ? errno : EIO;
        } else {
            (void)cpu_who_parse_stat(buf, (size_t)n, sysconf(_SC_CLK_TCK), &out->machine);
        }
    }
    out->tookMs = ico_thread_now_ms() - out->atMs;
}

#elif defined(_WIN32)

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>

static uint64_t cpu_who_ns(const FILETIME *f)
{
    return (((uint64_t)f->dwHighDateTime << 32) | f->dwLowDateTime) * 100u;
}

/* the names SDL gives its threads (SetThreadDescription, Windows 10 1607 on;
   without it only the game's own thread is followed) */
typedef HRESULT(WINAPI *GetNameFn)(HANDLE, PWSTR *);

static void cpu_who_search(CpuWhoRead *out)
{
    static GetNameFn s_name;
    static bool s_asked;
    THREADENTRY32 te;
    HANDLE snap;

    if (!s_asked) {
        const HMODULE k32 = GetModuleHandleW(L"kernel32.dll");

        s_asked = true;
        s_name = k32 != NULL
                     ? (GetNameFn)(void (*)(void))GetProcAddress(k32, "GetThreadDescription")
                     : NULL;
    }
    if (s_name == NULL) {
        return;
    }
    snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        return;
    }
    te.dwSize = sizeof(te);
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        HANDLE h;
        PWSTR w = NULL;
        char name[64] = "";

        if (te.th32OwnerProcessID != GetCurrentProcessId() ||
            (h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, te.th32ThreadID)) == NULL) {
            continue;
        }
        if (SUCCEEDED(s_name(h, &w)) && w != NULL) {
            for (size_t i = 0; w[i] != 0 && i + 1 < sizeof(name); i++) {
                name[i] = w[i] < 128 ? (char)w[i] : '?';
                name[i + 1] = '\0';
            }
            LocalFree(w);
        }
        CloseHandle(h);
        if (cpu_who_role(name) >= 0) {
            (void)cpu_who_add(out, te.th32ThreadID, cpu_who_role(name));
        }
    }
    CloseHandle(snap);
}

/* The search on a thread of its own: Toolhelp's snapshot takes every
   thread of the machine (68 ms on a busy PC of 20 cores), so the next block
   takes what it found */
static struct {
    IcoThread *thread;
    int done;
    CpuWhoRead found;
} s_search;

static void cpu_who_search_main(void *arg)
{
    (void)arg;
    cpu_who_search(&s_search.found);
    __atomic_store_n(&s_search.done, 1, __ATOMIC_RELEASE);
}

static void cpu_who_search_step(bool search, CpuWhoRead *out)
{
    if (s_search.thread != NULL && __atomic_load_n(&s_search.done, __ATOMIC_ACQUIRE)) {
        ico_thread_join(s_search.thread);
        s_search.thread = NULL;
        for (int i = 0; i < s_search.found.n; i++) {
            (void)cpu_who_add(out, s_search.found.t[i].id, s_search.found.t[i].role);
        }
    }
    if (search && s_search.thread == NULL) {
        s_search.found.n = 0;
        s_search.done = 0;
        s_search.thread = ico_thread_create(cpu_who_search_main, NULL);
    }
}

/* the thread's processor time; false when it has ended (its id may be
   another program's by then: the owner is asked) */
static bool cpu_who_thread_run(uint64_t id, uint64_t *ns)
{
    FILETIME c, e, k, u;
    DWORD code = 0;
    HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)id);
    const bool ok = h != NULL && GetProcessIdOfThread(h) == GetCurrentProcessId() &&
                    GetExitCodeThread(h, &code) && code == STILL_ACTIVE &&
                    GetThreadTimes(h, &c, &e, &k, &u);

    if (ok) {
        *ns = cpu_who_ns(&k) + cpu_who_ns(&u);
    }
    if (h != NULL) {
        CloseHandle(h);
    }
    return ok;
}

void cpu_who_read(const char *proc, uint64_t game, const CpuWhoRead *prev, bool search,
                  CpuWhoRead *out)
{
    FILETIME a, b, k, u;
    int n = 0;

    (void)proc;
    (void)game;
    memset(out, 0, sizeof(*out));
    out->atMs = ico_thread_now_ms();
    out->cores = ico_thread_cpu_count();
    (void)cpu_who_add(out, GetCurrentThreadId(), CPU_WHO_GAME);
    for (int i = 0; prev != NULL && i < prev->n; i++) {
        (void)cpu_who_add(out, prev->t[i].id, prev->t[i].role);
    }
    cpu_who_search_step(search, out);
    for (int i = 0; i < out->n; i++) {
        uint64_t ns;

        if (cpu_who_thread_run(out->t[i].id, &ns)) {
            out->t[n] = out->t[i];
            out->t[n++].runNs = ns;
        }
    }
    out->n = n;
    if (GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u)) {
        out->haveProcess = true;
        out->processNs = cpu_who_ns(&k) + cpu_who_ns(&u);
    }
    if (GetSystemTimes(&a, &k, &u)) { /* idle, kernel (idle inside), user */
        out->machine.have = true;
        out->machine.idleNs = cpu_who_ns(&a);
        out->machine.busyNs = cpu_who_ns(&k) + cpu_who_ns(&u) - cpu_who_ns(&a);
    }
    out->tookMs = ico_thread_now_ms() - out->atMs;
}

#elif defined(__APPLE__)

#include <mach/mach.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>

void cpu_who_read(const char *proc, uint64_t game, const CpuWhoRead *prev, bool search,
                  CpuWhoRead *out)
{
    thread_act_array_t list = NULL;
    mach_msg_type_number_t n = 0;
    uint64_t me = 0;
    struct timespec ts;

    (void)proc;
    (void)game;
    (void)prev;
    (void)search; /* the list is one call and carries the names: always */
    memset(out, 0, sizeof(*out));
    out->atMs = ico_thread_now_ms();
    out->cores = ico_thread_cpu_count();
    (void)pthread_threadid_np(NULL, &me);
    if (task_threads(mach_task_self(), &list, &n) == KERN_SUCCESS) {
        for (mach_msg_type_number_t i = 0; i < n; i++) {
            thread_identifier_info_data_t id;
            thread_extended_info_data_t x;
            mach_msg_type_number_t ci = THREAD_IDENTIFIER_INFO_COUNT,
                                   cx = THREAD_EXTENDED_INFO_COUNT;

            if (thread_info(list[i], THREAD_IDENTIFIER_INFO, (thread_info_t)&id, &ci) ==
                    KERN_SUCCESS &&
                thread_info(list[i], THREAD_EXTENDED_INFO, (thread_info_t)&x, &cx) ==
                    KERN_SUCCESS) {
                const int role = id.thread_id == me ? CPU_WHO_GAME : cpu_who_role(x.pth_name);
                CpuWhoThread *t = role >= 0 ? cpu_who_add(out, id.thread_id, role) : NULL;

                if (t != NULL) {
                    t->runNs = x.pth_user_time + x.pth_system_time; /* ns */
                }
            }
            (void)mach_port_deallocate(mach_task_self(), list[i]);
        }
        (void)vm_deallocate(mach_task_self(), (vm_address_t)list, n * sizeof(list[0]));
    }
    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts) == 0) {
        out->haveProcess = true;
        out->processNs = (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
    }
    {
        host_cpu_load_info_data_t h;
        mach_msg_type_number_t c = HOST_CPU_LOAD_INFO_COUNT;
        const mach_port_t host = mach_host_self();
        const long hz = sysconf(_SC_CLK_TCK);

        if (hz > 0 &&
            host_statistics(host, HOST_CPU_LOAD_INFO, (host_info_t)&h, &c) == KERN_SUCCESS) {
            const uint64_t ns = 1000000000ull / (uint64_t)hz;

            out->machine.have = true;
            out->machine.busyNs = ((uint64_t)h.cpu_ticks[CPU_STATE_USER] +
                                   h.cpu_ticks[CPU_STATE_SYSTEM] + h.cpu_ticks[CPU_STATE_NICE]) *
                                  ns;
            out->machine.idleNs = (uint64_t)h.cpu_ticks[CPU_STATE_IDLE] * ns;
        }
        (void)mach_port_deallocate(mach_task_self(), host);
    }
    out->tookMs = ico_thread_now_ms() - out->atMs;
}

#else

void cpu_who_read(const char *proc, uint64_t game, const CpuWhoRead *prev, bool search,
                  CpuWhoRead *out)
{
    (void)proc;
    (void)game;
    (void)prev;
    (void)search;
    (void)cpu_who_add;
    memset(out, 0, sizeof(*out));
    out->atMs = ico_thread_now_ms();
    out->cores = ico_thread_cpu_count();
}

#endif

/* the log thread's last reading; lock held for a copy alone */
static struct {
    int lock, on; /* __atomic */
    CpuWhoRead read;
} s_whoTick;

static void cpu_who_tick_lock(void)
{
    while (__atomic_exchange_n(&s_whoTick.lock, 1, __ATOMIC_ACQUIRE) != 0) {}
}

static void cpu_who_tick_unlock(void)
{
    __atomic_store_n(&s_whoTick.lock, 0, __ATOMIC_RELEASE);
}

void cpu_who_tick(const char *proc, uint64_t game, CpuWhoNames names, const void *list)
{
    static CpuWhoRead s_prev, s_next; /* the log thread's */
    const char *name;
    uint64_t id = 0;

    for (int i = 0; names != NULL && (name = names(list, i, &id)) != NULL; i++) {
        const int role = cpu_who_role(name);

        if (role >= 0 && id != game) {
            (void)cpu_who_add(&s_prev, id, role);
        }
    }
    cpu_who_read(proc, game, &s_prev, false, &s_next);
    s_next.ticked = true;
    s_prev = s_next;
    cpu_who_tick_lock();
    s_whoTick.read = s_next;
    cpu_who_tick_unlock();
    __atomic_store_n(&s_whoTick.on, 1, __ATOMIC_RELEASE);
}

/* the reading made here, where no tick makes it */
static void cpu_who_read_here(const CpuWhoRead *last, CpuWhoRead *now)
{
    static unsigned s_block, s_missingFor, s_missing;
    unsigned missing = (1u << CPU_WHO_RENDER) | (1u << CPU_WHO_SOUND);

    for (int i = 0; i < last->n; i++) {
        missing &= ~(1u << last->t[i].role);
    }
    if ((missing & ~s_missing) != 0) {
        s_missingFor = 0; /* one more went missing: looked for at once */
    }
    s_missing = missing;
    s_missingFor = missing != 0 ? s_missingFor + 1u : 0u;
    s_block++;
    cpu_who_read("/proc", 0, last, cpu_who_search_due(s_block, s_missingFor), now);
}

size_t cpu_who_block(bool say, char *out, size_t cap)
{
    static CpuWhoRead s_last, s_now;
    static bool s_refusalSaid;
    size_t n = 0;

    if (__atomic_load_n(&s_whoTick.on, __ATOMIC_ACQUIRE)) {
        cpu_who_tick_lock();
        s_now = s_whoTick.read;
        cpu_who_tick_unlock();
    } else {
        cpu_who_read_here(&s_last, &s_now);
    }
    if (cap > 0) {
        out[0] = '\0';
    }
    if (say) {
        n = cpu_who_text(&s_last, &s_now, !s_refusalSaid, out, cap);
        s_refusalSaid = s_refusalSaid || (n > 0 && !s_now.machine.have);
    }
    s_last = s_now;
    return n;
}

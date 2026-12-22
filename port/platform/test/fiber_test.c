/*
 * port/platform/test/fiber_test.c
 *
 * The context-switch layer (fiber.h): many fibers switched round-robin with
 * their stack contents checked across switches, deep stack use, destroying
 * suspended fibers, and the FP control state seen inside a fiber. Run under
 * the asan preset it also checks minicoro's sanitizer fiber annotations.
 *
 * `fiber_test guard` overflows a fiber's stack in a child process and
 * expects the guard page to stop it (exit status 77 where there is no guard
 * page of ours, which ctest reports as skipped).  On Windows (CI's windows
 * job, tools/ci_d3d11_warp.sh) the child runs a vectored handler as the
 * game's crash report does, and the overflow must reach it with room to
 * run (fiber.h ICO_FIBER_GUARD_BAND, issue 247): a child that ends with
 * 0xC0000005 instead ended past every handler, the silent end; and a
 * fiber may use its stack down to the band.  Issue 251: a fiber that reads
 * another (suspended) fiber's guard page is named by the handler's rule and
 * goes on (the bare case, no handler, prints the end code v0.12.6 had), and
 * an exception of a code no handler knows, raised on a fiber with no frame
 * to take it, reaches the last vectored handler's rule.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fiber.h"
#include "fpenv.h"

#if !defined(_WIN32)
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#else
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

static int fails;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

#define N_FIBERS 64
#define ROUNDS 200

static int counters[N_FIBERS];

/* Each fiber fills a local array with its own pattern, yields, and checks
   the pattern survived the other fibers' runs. */
static void worker(void *arg)
{
    int idx = (int)(size_t)arg;
    volatile unsigned char local[1024];
    int r;
    size_t i;
    for (r = 0; r < ROUNDS; r++) {
        for (i = 0; i < sizeof local; i++) {
            local[i] = (unsigned char)(idx * 31 + r + i);
        }
        ico_fiber_yield();
        for (i = 0; i < sizeof local; i++) {
            if (local[i] != (unsigned char)(idx * 31 + r + i)) {
                fails++;
                return;
            }
        }
        counters[idx]++;
    }
}

static void test_round_robin(void)
{
    IcoFiber *f[N_FIBERS];
    int i;
    int r;
    for (i = 0; i < N_FIBERS; i++) {
        f[i] = ico_fiber_create(worker, (void *)(size_t)i, ICO_FIBER_STACK_SIZE);
        CHECK(f[i] != NULL);
    }
    for (r = 0; r <= ROUNDS; r++) {
        for (i = 0; i < N_FIBERS; i++) {
            if (!ico_fiber_finished(f[i])) {
                CHECK(ico_fiber_resume(f[i]) == 0);
            }
        }
    }
    for (i = 0; i < N_FIBERS; i++) {
        CHECK(ico_fiber_finished(f[i]));
        CHECK(counters[i] == ROUNDS);
        ico_fiber_destroy(f[i]);
    }
}

/* About 200 KB of a 256 KB stack, in frames of 4 KB. */
static int recurse(int depth)
{
    volatile char frame[4096];
    frame[0] = (char)depth;
    frame[sizeof frame - 1] = (char)depth;
    if (depth == 0) {
        ico_fiber_yield();
        return frame[0] + frame[sizeof frame - 1];
    }
    return recurse(depth - 1) + (frame[0] == (char)depth) +
           (frame[sizeof frame - 1] == (char)depth);
}

static int deep_result;

static void deep(void *arg)
{
    (void)arg;
    deep_result = recurse(50);
}

static void test_deep_stack(void)
{
    IcoFiber *f = ico_fiber_create(deep, NULL, ICO_FIBER_STACK_SIZE);
    CHECK(f != NULL);
    CHECK(ico_fiber_resume(f) == 0); /* yields at the bottom */
    CHECK(!ico_fiber_finished(f));
    CHECK(ico_fiber_resume(f) == 0);
    CHECK(ico_fiber_finished(f));
    CHECK(deep_result == 100);
    ico_fiber_destroy(f);
}

#define HOST_NESTED_SLOT 11

static IcoFiber *host_test_fiber;
static IcoFiber *host_nested_fiber;
static int host_stack_used;
static int host_nested_runs;

static int host_recurse(int depth)
{
    volatile unsigned char frame[4096];
    int result = 0;
    frame[0] = (unsigned char)depth;
    frame[sizeof frame - 1] = (unsigned char)depth;
    if (depth == 0) {
        void *lo;
        void *hi;
        CHECK(ico_fiber_current_stack(&lo, &hi) == 0);
        host_stack_used = (uintptr_t)&frame[0] >= (uintptr_t)lo &&
                          (uintptr_t)&frame[0] < (uintptr_t)hi &&
                          (uintptr_t)hi - (uintptr_t)&frame[0] > ICO_FIBER_STACK_SIZE;
        ico_fiber_yield();
    } else {
        result = host_recurse(depth - 1) + 1;
    }
    CHECK(frame[0] == (unsigned char)depth && frame[sizeof frame - 1] == (unsigned char)depth);
    return result;
}

static void host_nested(void *arg)
{
    (void)arg;
    host_nested_runs++;
    ico_fiber_yield();
    host_nested_runs++;
}

static void host_large_stack(void *arg)
{
    void *lo;
    void *hi;
    (void)arg;
    CHECK(ico_fiber_current() == host_test_fiber);
    CHECK(ico_fiber_slot(host_test_fiber) == -1);
    CHECK(ico_fiber_current_stack(&lo, &hi) == 0);
    CHECK((uintptr_t)hi - (uintptr_t)lo == ICO_FIBER_HOST_STACK_SIZE);
    CHECK(host_recurse(80) == 80);
    CHECK(ico_fiber_resume(host_nested_fiber) == 0);
    CHECK(ico_fiber_current() == host_test_fiber);
    CHECK(!ico_fiber_finished(host_nested_fiber));
    ico_fiber_yield();
    CHECK(ico_fiber_in_slot(HOST_NESTED_SLOT) == NULL);
}

static void test_host_stack(void)
{
    IcoFiberImage img;
    IcoFiber *host;
    IcoFiber *nested;

    host_nested_runs = 0;
    host_stack_used = 0;
    nested = ico_fiber_create_in_slot(HOST_NESTED_SLOT, host_nested, NULL);
    host = ico_fiber_create_host(host_large_stack, NULL);
    CHECK(nested != NULL && host != NULL);
    if (nested == NULL || host == NULL) {
        if (nested != NULL)
            ico_fiber_destroy(nested);
        if (host != NULL)
            ico_fiber_destroy(host);
        return;
    }
    host_test_fiber = host;
    host_nested_fiber = nested;
    CHECK(ico_fiber_resume(host) == 0);
    CHECK(host_stack_used);
    CHECK(!ico_fiber_finished(host));
    CHECK(ico_fiber_resume(host) == 0);
    CHECK(host_nested_runs == 1);
    CHECK(!ico_fiber_finished(host));
    CHECK(ico_fiber_slot_save(HOST_NESTED_SLOT, &img) == 0);
    CHECK(img.stack_bytes > 0);
    CHECK(ico_fiber_resume(nested) == 0);
    CHECK(host_nested_runs == 2 && ico_fiber_finished(nested));
    ico_fiber_slot_discard(HOST_NESTED_SLOT);
    CHECK(ico_fiber_in_slot(HOST_NESTED_SLOT) == NULL);
    CHECK(ico_fiber_resume(host) == 0);
    CHECK(ico_fiber_finished(host));
    ico_fiber_destroy(host);
}

static void forever(void *arg)
{
    (void)arg;
    for (;;) {
        char buf[256];
        memset(buf, 0x5A, sizeof buf);
        ico_fiber_yield();
        CHECK(buf[0] == 0x5A && buf[255] == 0x5A);
    }
}

/* The scheduler destroys fibers that never finish (TerminateThread). */
static void test_destroy_suspended(void)
{
    int i;
    for (i = 0; i < 200; i++) {
        IcoFiber *f = ico_fiber_create(forever, NULL, ICO_FIBER_STACK_SIZE);
        CHECK(f != NULL);
        CHECK(ico_fiber_resume(f) == 0);
        CHECK(ico_fiber_resume(f) == 0);
        CHECK(ico_fiber_current() == NULL);
        ico_fiber_destroy(f);
    }
}

static unsigned long long fp_inside;
static IcoFiber *self_seen;

static void fp_probe(void *arg)
{
    self_seen = ico_fiber_current();
    (void)arg;
    fp_inside = ico_fpenv_raw();
}

/* The simulation's FP mode set on the host thread reaches a fiber when the
   start hook re-applies it (sched.c does; fiber.h says why). */
static void fp_hooked(void *arg)
{
    ico_fpenv_sim_enter();
    fp_probe(arg);
}

static void test_fp_state(void)
{
    IcoFiber *f;
    unsigned long long host;
    ico_fpenv_sim_enter();
    host = ico_fpenv_raw();
    f = ico_fiber_create(fp_hooked, NULL, ICO_FIBER_STACK_SIZE);
    CHECK(ico_fiber_resume(f) == 0);
    CHECK(self_seen == f);
    CHECK(fp_inside == host);
    CHECK(ico_fpenv_raw() == host);
    ico_fiber_destroy(f);
    ico_fpenv_host_enter();
}

static int overflow(int n)
{
    volatile char frame[1024];
    frame[0] = (char)n;
    if (n == -1) { /* never: keeps the compiler from calling this endless */
        return 0;
    }
    return overflow(n + 1) + frame[0];
}

static void runaway(void *arg)
{
    (void)arg;
    printf("unreachable %d\n", overflow(0));
}

#if !defined(_WIN32)

static int guard_case(int host)
{
    pid_t pid;
    int st;
    fflush(stdout);
    pid = fork();
    if (pid == 0) {
        IcoFiber *f = host ? ico_fiber_create_host(runaway, NULL)
                           : ico_fiber_create(runaway, NULL, ICO_FIBER_STACK_SIZE);
        if (f == NULL) {
            _exit(2); /* a failed allocation is not evidence for a working guard */
        }
        ico_fiber_resume(f);
        _exit(0); /* the overflow went unnoticed */
    }
    if (pid < 0 || waitpid(pid, &st, 0) != pid) {
        printf("FAIL: fork\n");
        return 1;
    }
    /* SIGSEGV, or the sanitizer's report and its exit status */
    if (WIFEXITED(st) && WEXITSTATUS(st) == 0) {
        printf("FAIL: a stack overflow in a %s fiber was not caught\n", host ? "host" : "pool");
        return 1;
    }
    if (WIFEXITED(st) && WEXITSTATUS(st) == 2) {
        printf("FAIL: could not allocate the %s fiber for the guard test\n",
               host ? "host" : "pool");
        return 1;
    }
    printf("%s overflow stopped (%s %d)\n", host ? "host" : "pool",
           WIFSIGNALED(st) ? "signal" : "exit status",
           WIFSIGNALED(st) ? WTERMSIG(st) : WEXITSTATUS(st));
    return 0;
}

static int guard_test(void)
{
    if (!ico_fiber_has_guard_page()) {
        printf("no guard page on this backend (%s)\n", ico_fiber_backend());
        return 77;
    }
    return guard_case(0) != 0 || guard_case(1) != 0;
}
#else

/* the exit codes of a child whose handler saw the overflow */
#define SEEN_OVERFLOW 0x51 /* EXCEPTION_STACK_OVERFLOW */
#define SEEN_GUARD 0x52    /* EXCEPTION_GUARD_PAGE at the fiber's guard page */

/* The child's handler: what diag_host.c's vectored handler does at a
   fiber's overflow (ico_fiber_guard_hit), with some of the crash report's
   first work on the same stack, then the end with a code that says which */
static LONG CALLBACK child_handler(EXCEPTION_POINTERS *ep)
{
    const EXCEPTION_RECORD *r = ep->ExceptionRecord;
    const int overflowed = r->ExceptionCode == EXCEPTION_STACK_OVERFLOW;

    if (overflowed || (r->ExceptionCode == EXCEPTION_GUARD_PAGE && r->NumberParameters >= 2 &&
                       ico_fiber_guard_hit((uintptr_t)r->ExceptionInformation[1]))) {
        volatile char room[2048];
        char line[128];
        DWORD w;
        int n;

        memset((char *)room, 1, sizeof room);
        n = snprintf(line, sizeof line, "child: 0x%08lx at the fiber's stack bottom, handled\n",
                     (unsigned long)r->ExceptionCode);
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), line, (DWORD)n, &w, NULL);
        TerminateProcess(GetCurrentProcess(), overflowed ? SEEN_OVERFLOW : SEEN_GUARD);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static int guard_child(int host)
{
    IcoFiber *f;

    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    AddVectoredExceptionHandler(1, child_handler);
    f = host ? ico_fiber_create_host(runaway, NULL)
             : ico_fiber_create(runaway, NULL, ICO_FIBER_STACK_SIZE);
    if (f == NULL) {
        return 2; /* a failed allocation is not evidence for a working guard */
    }
    ico_fiber_resume(f);
    return 0; /* the overflow went unnoticed */
}

/* runs this program again as `fiber_test guard-child <mode>`; its exit code */
static DWORD run_child(const char *mode)
{
    char self[MAX_PATH];
    char cmd[MAX_PATH + 64];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD code = 0xFFFFFFFFu;

    if (GetModuleFileNameA(NULL, self, sizeof self) == 0) {
        return code;
    }
    snprintf(cmd, sizeof cmd, "\"%s\" guard-child %s", self, mode);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    fflush(stdout);
    if (!CreateProcessA(NULL, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
        printf("FAIL: CreateProcessA (error %lu)\n", (unsigned long)GetLastError());
        return code;
    }
    WaitForSingleObject(pi.hProcess, 120000);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code;
}

static int guard_case(int host)
{
    const char *what = host ? "host" : "pool";
    const DWORD code = run_child(what);

    if (code == SEEN_OVERFLOW || code == SEEN_GUARD) {
        printf("%s overflow reached the handler (%s)\n", what,
               code == SEEN_OVERFLOW ? "EXCEPTION_STACK_OVERFLOW" : "EXCEPTION_GUARD_PAGE");
        return 0;
    }
    if (code == 0) {
        printf("FAIL: a stack overflow in a %s fiber was not caught\n", what);
    } else if (code == 2) {
        printf("FAIL: could not allocate the %s fiber for the guard test\n", what);
    } else if (code == 0xC0000005u) {
        printf("FAIL: a stack overflow in a %s fiber ended the process with 0xC0000005 before "
               "any handler ran (the silent end of issue 247)\n",
               what);
    } else {
        printf("FAIL: the %s fiber's child ended with 0x%08lx\n", what, (unsigned long)code);
    }
    return 1;
}

/* --- a fault in another library on a fiber (fiber.h ico_fiber_fault_unhandled) --- */

#define SEEN_FILTER 0x55    /* the unhandled filter ran */
#define SEEN_UNHANDLED 0x53 /* the vectored handler judged the fault unhandled */
#define HANDLED_RAN_ON 0x54 /* a library's own handler took its fault; the fiber went on */

typedef void(WINAPI *MoveFn)(void *dst, const void *src, SIZE_T n);

/* ntdll's memmove (RtlMoveMemory; no handler of its own) writing to address 16 */
static void foreign_fault(void *arg)
{
    static const char src[16] = {1};
    MoveFn move =
        (MoveFn)(void (*)(void))GetProcAddress(GetModuleHandleA("ntdll.dll"), "RtlMoveMemory");
    (void)arg;
    if (move != NULL) {
        move((void *)(uintptr_t)16, src, sizeof src);
    }
}

/* IsBadReadPtr reads address 16 under a handler of its own */
static int handled_said;

static void handled_fault(void *arg)
{
    (void)arg;
    handled_said = IsBadReadPtr((const void *)(uintptr_t)16, 8) != 0;
}

static LONG WINAPI child_filter(EXCEPTION_POINTERS *ep)
{
    (void)ep;
    TerminateProcess(GetCurrentProcess(), SEEN_FILTER);
    return EXCEPTION_EXECUTE_HANDLER;
}

static LONG CALLBACK unhandled_veh(EXCEPTION_POINTERS *ep)
{
    if (ep->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION &&
        ico_fiber_fault_unhandled(ep->ContextRecord)) {
        TerminateProcess(GetCurrentProcess(), SEEN_UNHANDLED);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

/* foreign-filter: the filter alone (what the game had before: does it run?);
   foreign: the vectored handler's judgement; handled: no false judgement */
static int foreign_child(const char *mode)
{
    IcoFiber *f;
    const int handled = strcmp(mode, "handled") == 0;

    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    SetUnhandledExceptionFilter(child_filter);
    if (strcmp(mode, "foreign-filter") != 0) {
        AddVectoredExceptionHandler(1, unhandled_veh);
    }
    f = ico_fiber_create(handled ? handled_fault : foreign_fault, NULL, ICO_FIBER_STACK_SIZE);
    if (f == NULL) {
        return 2;
    }
    ico_fiber_resume(f);
    return handled && handled_said ? HANDLED_RAN_ON : 0;
}

static int foreign_cases(void)
{
    DWORD code = run_child("foreign-filter");
    int bad = 0;

    /* an observation, not a verdict: what a release before this one did */
    printf("a fault in ntdll on a fiber, the unhandled filter alone: %s (exit 0x%08lx)\n",
           code == SEEN_FILTER ? "the filter ran" : "the filter never ran", (unsigned long)code);
    code = run_child("foreign");
    if (code == SEEN_UNHANDLED) {
        printf("a fault in ntdll on a fiber: judged unhandled by the vectored handler\n");
    } else {
        printf("FAIL: a fault in ntdll on a fiber was not judged unhandled (exit 0x%08lx)\n",
               (unsigned long)code);
        bad = 1;
    }
    code = run_child("handled");
    if (code == HANDLED_RAN_ON) {
        printf("a fault IsBadReadPtr handles on a fiber: left to it, the fiber went on\n");
    } else {
        printf("FAIL: a fault IsBadReadPtr handles on a fiber ended the child (exit 0x%08lx)\n",
               (unsigned long)code);
        bad = 1;
    }
    return bad;
}

/* --- another fiber's guard page, an unhandled code (issue 251) --------------------- */

#define CROSS_RAN_ON 0x56 /* the touch was named and the reading fiber went on */
#define SEEN_LAST 0x57    /* the last vectored handler judged the exception unhandled */

static uintptr_t cross_lo; /* the suspended fiber's stack bottom */
static int cross_slot = -1;
static volatile int cross_named = -2; /* the slot the handler named */
static volatile int cross_read_done;

static void cross_owner(void *arg)
{
    void *lo;
    void *hi;

    (void)arg;
    if (ico_fiber_current_stack(&lo, &hi) == 0) {
        cross_lo = (uintptr_t)lo;
    }
    ico_fiber_yield(); /* suspended, its guard page armed */
}

/* reads the suspended fiber's guard page (the toucher is not its owner) */
static void cross_reader(void *arg)
{
    (void)arg;
    (void)*(volatile const char *)(cross_lo + ICO_FIBER_GUARD_BAND);
    cross_read_done = 1;
}

/* diag_host.c's vectored handler at another fiber's guard page: named,
   then the access goes on */
static LONG CALLBACK cross_veh(EXCEPTION_POINTERS *ep)
{
    const EXCEPTION_RECORD *r = ep->ExceptionRecord;

    if (r->ExceptionCode == EXCEPTION_GUARD_PAGE && r->NumberParameters >= 2 &&
        !ico_fiber_guard_hit((uintptr_t)r->ExceptionInformation[1])) {
        const int slot = ico_fiber_guard_slot((uintptr_t)r->ExceptionInformation[1]);

        if (slot >= 0) {
            cross_named = slot;
            return EXCEPTION_CONTINUE_EXECUTION;
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

/* diag_host.c's last vectored handler: any code no frame on the fiber
   handles */
static LONG CALLBACK last_veh(EXCEPTION_POINTERS *ep)
{
    if (ico_fiber_current() != NULL && ico_fiber_fault_unhandled(ep->ContextRecord)) {
        TerminateProcess(GetCurrentProcess(), SEEN_LAST);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static void raise_unhandled(void *arg)
{
    (void)arg;
    RaiseException(0xE0000251u, 0, 0, NULL);
}

/* --- a fresh fiber's top frame stays in its own slot (issue 251, round 2) --- */

#define TOP_OK 0x59    /* every top-of-stack access done, no guard page touched */
#define TOP_GUARD 0x58 /* a guard page was touched */

static LONG CALLBACK top_veh(EXCEPTION_POINTERS *ep)
{
    if (ep->ExceptionRecord->ExceptionCode == EXCEPTION_GUARD_PAGE) {
        TerminateProcess(GetCurrentProcess(), TOP_GUARD);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

/* a callee of four register arguments, which may spill them into its
   caller's home space */
__attribute__((noinline)) static uintptr_t top_four(uintptr_t a, uintptr_t b, uintptr_t c,
                                                    uintptr_t d)
{
    volatile uintptr_t spill[4] = {a, b, c, d};
    return spill[0] + spill[1] + spill[2] + spill[3];
}

static volatile uintptr_t top_sink;

/* on a fresh fiber, from its first frame: a stack capture (the system's
   own walker, to the TEB's StackBase), a four-argument call, a copy of
   every byte from the stack pointer to the stack's top, and the walk the
   guard-page note makes */
static void top_fiber(void *arg)
{
    void *frames[62];
    unsigned char copy[512];
    void *lo;
    void *hi;
    uintptr_t sp = (uintptr_t)&frames[0];
    uintptr_t p;
    CONTEXT c;
    uintptr_t pcs[16];

    (void)arg;
    top_sink = RtlCaptureStackBackTrace(0, 62, frames, NULL);
    top_sink += top_four(1, 2, 3, 4);
    if (ico_fiber_current_stack(&lo, &hi) == 0) {
        for (p = sp & ~(uintptr_t)15; p < (uintptr_t)hi; p += sizeof copy) {
            const size_t n =
                (uintptr_t)hi - p < sizeof copy ? (size_t)((uintptr_t)hi - p) : sizeof copy;
            memcpy(copy, (const void *)p, n);
            top_sink += copy[0];
        }
    }
    RtlCaptureContext(&c);
    top_sink += (uintptr_t)ico_fiber_walk(&c, pcs, 16);
}

/* the top case: a fiber's top frame next to a live slot above it */
static int top_child(void)
{
    IcoFiber *f;
    IcoFiber *above;

    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    AddVectoredExceptionHandler(1, top_veh);
    f = ico_fiber_create(top_fiber, NULL, ICO_FIBER_STACK_SIZE);
    above = ico_fiber_create(cross_owner, NULL, ICO_FIBER_STACK_SIZE);
    if (f == NULL || above == NULL) {
        return 2;
    }
    if (ico_fiber_resume(f) != 0 || !ico_fiber_finished(f)) {
        return 3;
    }
    return TOP_OK;
}

/* --- a thread that makes another's stack keeps its own stack limit (issue 251) ---
 *
 * v0.12.6 on Windows: setting a new slot's guard page moved the CALLING
 * thread's TEB StackLimit to the page above it, in the other slot.  An
 * MSVC-built function with over a page of locals (msvcrt's, D3D12.dll's)
 * probes from StackLimit down to its frame (__chkstk), so its first touch
 * was the other slot's guard page.  teb_probe makes that probe as
 * __chkstk does, for a 16 KB frame. */

#define TEB_OK 0x5B    /* every limit in its own stack, no guard page touched */
#define TEB_GUARD 0x5A /* the probe touched a guard page */
#define TEB_WRONG 0x5C /* a StackLimit outside its stack, or a word moved */

static volatile uintptr_t *teb_at(size_t off)
{
    unsigned char *teb;

    __asm__ volatile("movq %%gs:0x30, %0" : "=r"(teb));
    return (volatile uintptr_t *)(teb + off);
}

static int teb_bad;

/* StackLimit within [DeallocationStack, StackBase], and (want != 0) the
   value the thread had before */
static void teb_check(const char *where, uintptr_t want)
{
    const uintptr_t base = *teb_at(0x08);
    const uintptr_t limit = *teb_at(0x10);
    const uintptr_t dealloc = *teb_at(0x1478);

    if (limit < dealloc || limit > base || (want != 0 && limit != want)) {
        printf("teb: %s: StackLimit 0x%llx, StackBase 0x%llx, DeallocationStack 0x%llx%s\n", where,
               (unsigned long long)limit, (unsigned long long)base, (unsigned long long)dealloc,
               want != 0 && limit != want ? " (moved)" : "");
        teb_bad = 1;
    }
}

static LONG CALLBACK teb_veh(EXCEPTION_POINTERS *ep)
{
    if (ep->ExceptionRecord->ExceptionCode == EXCEPTION_GUARD_PAGE) {
        TerminateProcess(GetCurrentProcess(), TEB_GUARD);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static volatile uintptr_t teb_sink;

/* __chkstk for a 16 KB frame: every page from StackLimit down to the
   frame's bottom read, when that bottom is under StackLimit */
__attribute__((noinline)) static void teb_probe(void)
{
    volatile char here = 0;
    const uintptr_t bottom = ((uintptr_t)&here - 16 * 1024) & ~(uintptr_t)4095;
    uintptr_t p = *teb_at(0x10);

    while (p > bottom) {
        p -= 4096;
        teb_sink += *(volatile const char *)p;
    }
    teb_sink += here;
}

static void teb_leaf(void *arg)
{
    (void)arg;
    teb_check("a new fiber's first frame", 0);
    teb_probe();
}

/* a game thread that makes a thread in a higher slot (Main making #42),
   twice in the same slot (the second a reused slot), then probes */
static void teb_maker(void *arg)
{
    const uintptr_t mine = *teb_at(0x10);
    int k;

    (void)arg;
    for (k = 0; k < 2; k++) {
        IcoFiber *child = ico_fiber_create_in_slot(40, teb_leaf, NULL);

        if (child == NULL) {
            teb_bad = 1;
            return;
        }
        teb_check(k == 0 ? "the maker after a new slot's guard page"
                         : "the maker after a reused slot's guard page",
                  mine);
        teb_probe();
        ico_fiber_yield(); /* the host runs the child and gives it back */
    }
}

static int teb_child(void)
{
    IcoFiber *maker;
    uintptr_t host_limit;
    int k;

    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    AddVectoredExceptionHandler(1, teb_veh);
    host_limit = *teb_at(0x10);
    maker = ico_fiber_create_in_slot(10, teb_maker, NULL);
    if (maker == NULL) {
        return 2;
    }
    teb_check("the host after a new slot's guard page", host_limit);
    for (k = 0; k < 2; k++) {
        IcoFiber *child;

        if (ico_fiber_resume(maker) != 0) {
            return 3;
        }
        child = ico_fiber_in_slot(40);
        if (child == NULL || ico_fiber_resume(child) != 0 || !ico_fiber_finished(child)) {
            return 4;
        }
        ico_fiber_destroy(child);
    }
    printf("teb: guard pages set %lu time(s) moved the caller's stack words and were put back\n",
           ico_fiber_guard_limit_put_back());
    return teb_bad ? TEB_WRONG : TEB_OK;
}

static int teb_case(void)
{
    DWORD code = run_child("teb");

    if (code == TEB_OK) {
        printf("a fiber that makes another's stack keeps its own stack limit; a 16 KB frame's "
               "probe touches no guard page\n");
        return 0;
    }
    printf("FAIL: a fiber that makes another's stack: %s (exit 0x%08lx)\n",
           code == TEB_GUARD   ? "a 16 KB frame's probe touched a guard page"
           : code == TEB_WRONG ? "a stack limit outside its own stack"
                               : "the case failed",
           (unsigned long)code);
    return 1;
}

/* --- the maker of a thread that has ended (issue 259) ---
 *
 * v0.12.6 on Windows 10: Main's StackLimit, left at thread #43's guard
 * page + 0x1000 since Main made #43, still named that slot after #43 had
 * ended and its slot's pages were given back.  msvcrt's __chkstk then
 * read the page under the limit, which was no memory at all any more: an
 * access violation reading the pool's slot 43 + 0x6000, the address of
 * the ended thread's guard page.  `gone` holds the maker's limit and its
 * probe after the thread it made has ended.  `gone-bare` sets the guard
 * page once more as v0.12.6 did (VirtualProtect with no put-back) and is
 * an observation of what the system then does, not a verdict. */

#define GONE_AV 0x5D      /* the probe read the ended slot's guard page address */
#define GONE_UNMOVED 0x5E /* gone-bare: the system left the limit where it was */

static uintptr_t gone_page; /* the made slot's guard page */
static int gone_bare;

static LONG CALLBACK gone_veh(EXCEPTION_POINTERS *ep)
{
    const EXCEPTION_RECORD *r = ep->ExceptionRecord;

    if (r->ExceptionCode == EXCEPTION_GUARD_PAGE) {
        TerminateProcess(GetCurrentProcess(), TEB_GUARD);
    }
    if (r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2 &&
        r->ExceptionInformation[0] == 0 && r->ExceptionInformation[1] == gone_page) {
        TerminateProcess(GetCurrentProcess(), GONE_AV);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

/* a game thread that makes a thread in a higher slot and probes after
   that thread's end (Main after #43's).  Nothing is printed from here in
   gone-bare: printf's own frame would be probed from the moved limit. */
static void gone_maker(void *arg)
{
    const uintptr_t mine = *teb_at(0x10);
    uintptr_t lo = 0;
    uintptr_t hi = 0;

    (void)arg;
    if (ico_fiber_create_in_slot(40, teb_leaf, NULL) == NULL ||
        ico_fiber_slot_stack(40, &lo, &hi) != 0) {
        teb_bad = 1;
        return;
    }
    gone_page = lo + ICO_FIBER_GUARD_BAND;
    if (gone_bare) {
        DWORD old;

        (void)VirtualProtect((void *)gone_page, 4096, PAGE_READWRITE, &old);
        (void)VirtualProtect((void *)gone_page, 4096, PAGE_READWRITE | PAGE_GUARD, &old);
        if (*teb_at(0x10) != gone_page + 4096) {
            TerminateProcess(GetCurrentProcess(), GONE_UNMOVED);
        }
    }
    ico_fiber_yield(); /* the host runs the made thread to its end and frees its slot */
    if (!gone_bare) {
        teb_check("the maker after the thread it made has ended", mine);
    }
    teb_probe();
}

static int gone_child(int bare)
{
    IcoFiber *maker;
    IcoFiber *child;

    gone_bare = bare;
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    AddVectoredExceptionHandler(1, gone_veh);
    maker = ico_fiber_create_in_slot(10, gone_maker, NULL);
    if (maker == NULL || ico_fiber_resume(maker) != 0) {
        return 2;
    }
    child = ico_fiber_in_slot(40);
    if (child == NULL || ico_fiber_resume(child) != 0 || !ico_fiber_finished(child)) {
        return 4;
    }
    ico_fiber_destroy(child);
    if (ico_fiber_resume(maker) != 0 || !ico_fiber_finished(maker)) {
        return 3;
    }
    ico_fiber_destroy(maker);
    return teb_bad ? TEB_WRONG : TEB_OK;
}

static int gone_case(void)
{
    DWORD code = run_child("gone-bare");

    printf("the maker of an ended thread with its stack limit left moved, as v0.12.6 left it: "
           "its 16 KB frame's probe ended 0x%08lx%s\n",
           (unsigned long)code,
           code == GONE_AV        ? " (issue 259's end: an access violation reading the ended "
                                    "slot's guard page address)"
           : code == TEB_GUARD    ? " (a guard page)"
           : code == GONE_UNMOVED ? " (this system did not move the limit)"
           : code == TEB_OK       ? " (nothing touched)"
                                  : "");
    code = run_child("gone");
    if (code == TEB_OK) {
        printf("the maker of an ended thread keeps its own stack limit; a 16 KB frame's probe "
               "reads nothing of the ended slot\n");
        return 0;
    }
    printf("FAIL: the maker of an ended thread: %s (exit 0x%08lx)\n",
           code == GONE_AV     ? "a 16 KB frame's probe read the ended slot's guard page address"
           : code == TEB_GUARD ? "a 16 KB frame's probe touched a guard page"
           : code == TEB_WRONG ? "a stack limit outside its own stack"
                               : "the case failed",
           (unsigned long)code);
    return 1;
}

/* cross-bare: the touch with no handler of ours (what v0.12.6 did: the
   run's end code); cross: the handler's rule; last: an exception of a code
   no handler knows on a fiber */
static int cross_child(const char *mode)
{
    IcoFiber *owner;
    IcoFiber *reader;

    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    if (strcmp(mode, "last") == 0) {
        AddVectoredExceptionHandler(0, last_veh);
        reader = ico_fiber_create(raise_unhandled, NULL, ICO_FIBER_STACK_SIZE);
        if (reader == NULL) {
            return 2;
        }
        ico_fiber_resume(reader);
        return 0;
    }
    if (strcmp(mode, "cross") == 0) {
        AddVectoredExceptionHandler(1, cross_veh);
    }
    owner = ico_fiber_create(cross_owner, NULL, ICO_FIBER_STACK_SIZE);
    reader = ico_fiber_create(cross_reader, NULL, ICO_FIBER_STACK_SIZE);
    if (owner == NULL || reader == NULL || ico_fiber_resume(owner) != 0 || cross_lo == 0) {
        return 2;
    }
    cross_slot = ico_fiber_slot(owner);
    ico_fiber_resume(reader);
    return cross_read_done && cross_named == cross_slot ? CROSS_RAN_ON : 0;
}

static int cross_cases(void)
{
    DWORD code = run_child("cross-bare");
    int bad = 0;

    /* an observation, not a verdict: how v0.12.6 ended at such a touch */
    printf("another fiber's guard page read from a fiber, no handler: exit 0x%08lx%s\n",
           (unsigned long)code,
           code == 0x80000001u ? " (STATUS_GUARD_PAGE_VIOLATION: issue 251's end code)" : "");
    code = run_child("cross");
    if (code == CROSS_RAN_ON) {
        printf("another fiber's guard page read from a fiber: named, the reader went on\n");
    } else {
        printf("FAIL: another fiber's guard page read from a fiber ended the child (exit "
               "0x%08lx)\n",
               (unsigned long)code);
        bad = 1;
    }
    code = run_child("top");
    if (code == TOP_OK) {
        printf("a fresh fiber's top frame (a stack capture, a four-argument call, a copy to the "
               "top, the note's walk): no guard page touched\n");
    } else {
        printf("FAIL: a fresh fiber's top frame touched a guard page or failed (exit 0x%08lx)\n",
               (unsigned long)code);
        bad = 1;
    }
    code = run_child("last");
    if (code == SEEN_LAST) {
        printf("an exception no frame on a fiber handles: judged by the last vectored handler\n");
    } else {
        printf("FAIL: an exception no frame on a fiber handles was not judged unhandled (exit "
               "0x%08lx)\n",
               (unsigned long)code);
        bad = 1;
    }
    return bad;
}

/* A fiber uses its stack down to the band without a fault: frames of 1 KB
   until the next would reach the guard page's top */
static int band_depth_ok;

static int down_to_band(uintptr_t stop)
{
    volatile char frame[1024];
    frame[0] = 1;
    if ((uintptr_t)&frame[0] < stop) {
        band_depth_ok = 1;
        return frame[0];
    }
    return down_to_band(stop) + frame[0];
}

static void band_fiber(void *arg)
{
    void *lo;
    void *hi;

    (void)arg;
    if (ico_fiber_current_stack(&lo, &hi) == 0) {
        /* two pages above the guard page's top: room for the last frames */
        (void)down_to_band((uintptr_t)lo + ICO_FIBER_GUARD_BAND + 3 * 4096);
    }
}

static int guard_test(void)
{
    IcoFiber *f = ico_fiber_create(band_fiber, NULL, ICO_FIBER_STACK_SIZE);
    int bad;

    if (f == NULL || ico_fiber_resume(f) != 0 || !band_depth_ok) {
        printf("FAIL: a fiber could not use its stack down to the guard band\n");
        return 1;
    }
    ico_fiber_destroy(f);
    printf("a fiber used its stack down to %d KB above its bottom\n",
           ICO_FIBER_GUARD_BAND / 1024 + 12);
    bad = guard_case(0);
    bad += guard_case(1);
    bad += foreign_cases();
    bad += cross_cases();
    bad += teb_case();
    bad += gone_case();
    return bad != 0;
}
#endif

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "guard") == 0) {
        return guard_test();
    }
#if defined(_WIN32)
    if (argc > 2 && strcmp(argv[1], "guard-child") == 0) {
        if (strcmp(argv[2], "host") == 0 || strcmp(argv[2], "pool") == 0) {
            return guard_child(strcmp(argv[2], "host") == 0);
        }
        if (strcmp(argv[2], "top") == 0) {
            return top_child();
        }
        if (strcmp(argv[2], "teb") == 0) {
            return teb_child();
        }
        if (strncmp(argv[2], "gone", 4) == 0) {
            return gone_child(strcmp(argv[2], "gone-bare") == 0);
        }
        if (strncmp(argv[2], "cross", 5) == 0 || strcmp(argv[2], "last") == 0) {
            return cross_child(argv[2]);
        }
        return foreign_child(argv[2]);
    }
#endif
    printf("fiber backend: %s, guard page: %s\n", ico_fiber_backend(),
           ico_fiber_has_guard_page() ? "yes" : "no");
    test_round_robin();
    test_deep_stack();
    test_host_stack();
    test_destroy_suspended();
    test_fp_state();
    if (fails != 0) {
        printf("%d failure(s)\n", fails);
        return 1;
    }
    printf("all passed\n");
    return 0;
}

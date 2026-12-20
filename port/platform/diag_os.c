/*
 * port/platform/diag_os.c
 *
 * What the diagnostics read from the system: the process's and the device's
 * memory (diag_host.h ico_diag_process_memory, ico_diag_device_memory,
 * ico_diag_memory_text; /proc, open and read only, so the crash handler may
 * call them) and, on Windows, the exception codes' names and a code
 * module's name from its export table (diag_internal.h).  Moved out of
 * diag_host.c as they were (diag_host.c is at its file size gate).
 */
#ifndef _WIN32
#define _GNU_SOURCE 1
#endif

#include "diag_host.h"
#include <stdio.h>
#include <string.h>
#include "diag_internal.h"
#ifdef _WIN32
#include "fiber.h" /* ico_fiber_current (the guard page note) */
#include "sched.h" /* ico_sched_current */
#endif
#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

#ifndef _WIN32

/* "Name:   1234 kB" in a /proc status text: the number, or -1 */
static long status_kb(const char *text, const char *name)
{
    const char *p = text;
    const size_t n = strlen(name);
    while (*p != '\0') {
        if (strncmp(p, name, n) == 0) {
            long v = 0;
            p += n;
            while (*p == ' ' || *p == '\t') {
                p++;
            }
            if (*p < '0' || *p > '9') {
                return -1;
            }
            while (*p >= '0' && *p <= '9') {
                v = v * 10 + (*p++ - '0');
            }
            return v;
        }
        while (*p != '\0' && *p != '\n') {
            p++;
        }
        if (*p == '\n') {
            p++;
        }
    }
    return -1;
}

#endif

int ico_diag_process_memory(long *rss_kb, long *peak_kb)
{
    *rss_kb = *peak_kb = -1;
#ifdef _WIN32
    return -1;
#else
    /* open and read only: callable from the crash handler */
    char buf[4096];
    ssize_t got = 0;
    const int fd = open("/proc/self/status", O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return -1;
    }
    while (got < (ssize_t)sizeof buf - 1) {
        const ssize_t r = read(fd, buf + got, sizeof buf - 1 - (size_t)got);
        if (r <= 0) {
            break;
        }
        got += r;
    }
    close(fd);
    buf[got] = '\0';
    *rss_kb = status_kb(buf, "VmRSS:");
    *peak_kb = status_kb(buf, "VmHWM:");
    return *rss_kb >= 0 ? 0 : -1;
#endif
}

int ico_diag_device_memory(long *avail_kb, long *total_kb)
{
    *avail_kb = *total_kb = -1;
#ifdef _WIN32
    return -1;
#else
    /* open and read only, as ico_diag_process_memory: the two lines are
       the file's first three */
    char buf[4096];
    ssize_t got = 0;
    const int fd = open("/proc/meminfo", O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return -1;
    }
    while (got < (ssize_t)sizeof buf - 1) {
        const ssize_t r = read(fd, buf + got, sizeof buf - 1 - (size_t)got);
        if (r <= 0) {
            break;
        }
        got += r;
    }
    close(fd);
    buf[got] = '\0';
    *avail_kb = status_kb(buf, "MemAvailable:");
    *total_kb = status_kb(buf, "MemTotal:");
    if (*avail_kb < 0 || *total_kb < 0) {
        *avail_kb = *total_kb = -1;
        return -1;
    }
    return 0;
#endif
}

void ico_diag_memory_text(char *out, size_t size)
{
    long rss, peak, avail, total;
    if (size == 0) {
        return;
    }
    out[0] = '\0';
    if (ico_diag_process_memory(&rss, &peak) != 0) {
        return;
    }
    if (ico_diag_device_memory(&avail, &total) == 0) {
        snprintf(out, size, "memory %ld MB (most %ld MB); device %ld MB available of %ld MB",
                 rss / 1024, (peak >= 0 ? peak : rss) / 1024, avail / 1024, total / 1024);
    } else {
        snprintf(out, size, "memory %ld MB (most %ld MB); device memory unknown", rss / 1024,
                 (peak >= 0 ? peak : rss) / 1024);
    }
}

#ifdef _WIN32

/* size bytes at the image's base + off into out, through
   ReadProcessMemory on this process: the main thread runs again after the
   sample, and a module may unload before its header is read; an unmapped
   page fails the read instead of faulting this thread. 0 when read whole. */
static int image_read(uintptr_t base, uint32_t off, void *out, size_t size)
{
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), (LPCVOID)(base + off), out, size, &got) &&
                   got == size
               ? 0
               : -1;
}

/* A code module's name from its own export table (the DLL's name as it
   was linked: "DINPUT8.dll", "SDL3.dll"), never through the loader: the
   held main thread may own the loader lock (a device scan loads drivers).
   The DOS header, the NT headers, the export directory and the name are
   copied (bounded) into locals by image_read, never dereferenced in place.
   0 with out set, -1 when the image has none or a read failed. */
int image_export_name(uintptr_t base, char *out, size_t size)
{
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS nt;
    IMAGE_EXPORT_DIRECTORY ed;
    const IMAGE_DATA_DIRECTORY *d;
    char name[49];
    size_t k;
    if (size == 0 || image_read(base, 0, &dos, sizeof dos) != 0 ||
        dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0 || dos.e_lfanew > 4096 ||
        image_read(base, (uint32_t)dos.e_lfanew, &nt, sizeof nt) != 0 ||
        nt.Signature != IMAGE_NT_SIGNATURE ||
        nt.OptionalHeader.NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_EXPORT) {
        return -1;
    }
    d = &nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (d->VirtualAddress == 0 || d->Size == 0 ||
        d->VirtualAddress >= nt.OptionalHeader.SizeOfImage ||
        image_read(base, d->VirtualAddress, &ed, sizeof ed) != 0 || ed.Name == 0 ||
        ed.Name >= nt.OptionalHeader.SizeOfImage) {
        return -1;
    }
    /* the name, at most 48 bytes (the line's width) and not past the
       image; when those cross into a page that is gone, up to the page's
       end */
    k = sizeof name - 1;
    if (k > nt.OptionalHeader.SizeOfImage - ed.Name) {
        k = nt.OptionalHeader.SizeOfImage - ed.Name;
    }
    if (image_read(base, ed.Name, name, k) != 0) {
        const size_t page = 4096 - (size_t)((base + ed.Name) & 4095u);
        if (page >= k || image_read(base, ed.Name, name, page) != 0) {
            return -1;
        }
        k = page;
    }
    name[k] = '\0';
    if (name[0] == '\0') {
        return -1;
    }
    snprintf(out, size, "%s", name);
    return 0;
}

const char *exception_name(DWORD code)
{
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION:
        return "EXCEPTION_ACCESS_VIOLATION";
    case EXCEPTION_STACK_OVERFLOW:
        return "EXCEPTION_STACK_OVERFLOW";
    case EXCEPTION_GUARD_PAGE:
        /* reported at the running game thread's own guard page (fiber.h
           ICO_FIBER_GUARD_BAND), and as any other code no frame on a game
           thread handles (diag_host.c last_vectored_handler, issue 251) */
        return "EXCEPTION_GUARD_PAGE (a guard page touched: at a game thread's own, its stack "
               "overflowed)";
    case EXCEPTION_ILLEGAL_INSTRUCTION:
        return "EXCEPTION_ILLEGAL_INSTRUCTION (a trap: __builtin_trap / ICO_BREAK)";
    case EXCEPTION_PRIV_INSTRUCTION:
        return "EXCEPTION_PRIV_INSTRUCTION";
    case EXCEPTION_INT_DIVIDE_BY_ZERO:
        return "EXCEPTION_INT_DIVIDE_BY_ZERO";
    case EXCEPTION_INT_OVERFLOW:
        return "EXCEPTION_INT_OVERFLOW";
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
        return "EXCEPTION_ARRAY_BOUNDS_EXCEEDED";
    case EXCEPTION_IN_PAGE_ERROR:
        return "EXCEPTION_IN_PAGE_ERROR";
    case EXCEPTION_BREAKPOINT:
        return "EXCEPTION_BREAKPOINT";
    case EXCEPTION_DATATYPE_MISALIGNMENT:
        return "EXCEPTION_DATATYPE_MISALIGNMENT";
    case EXCEPTION_FLT_DIVIDE_BY_ZERO:
        return "EXCEPTION_FLT_DIVIDE_BY_ZERO";
    case EXCEPTION_FLT_INVALID_OPERATION:
        return "EXCEPTION_FLT_INVALID_OPERATION";
    case EXCEPTION_FLT_OVERFLOW:
        return "EXCEPTION_FLT_OVERFLOW";
    case EXCEPTION_FLT_UNDERFLOW:
        return "EXCEPTION_FLT_UNDERFLOW";
    case EXCEPTION_FLT_INEXACT_RESULT:
        return "EXCEPTION_FLT_INEXACT_RESULT";
    case EXCEPTION_FLT_DENORMAL_OPERAND:
        return "EXCEPTION_FLT_DENORMAL_OPERAND";
    case EXCEPTION_FLT_STACK_CHECK:
        return "EXCEPTION_FLT_STACK_CHECK";
    case 0xC00002B5:
        return "STATUS_FLOAT_MULTIPLE_TRAPS";
    case 0xC00002B4:
        return "STATUS_FLOAT_MULTIPLE_FAULTS";
    case 0xC0000409:
        return "STATUS_STACK_BUFFER_OVERRUN (fast fail)";
    case 0xC0000374:
        return "STATUS_HEAP_CORRUPTION";
    case 0xC0000194:
        return "STATUS_POSSIBLE_DEADLOCK";
    case 0xE06D7363:
        return "a C++ exception no handler caught";
    case EXCEPTION_SINGLE_STEP:
        return "EXCEPTION_SINGLE_STEP";
    }
    return "an exception";
}

/* (moved here from diag_host.c at its file size gate)
   A benign exception (ico_diag_benign_exception) was raised on this thread:
   log it once per raising module, at most 8 modules. The raiser is the first
   stack frame outside kernelbase.dll and ntdll.dll (the VEH runs on the
   raising thread). Nothing here allocates or takes the log lock. */
void diag_benign_note(DWORD code, const char *suffix)
{
    static volatile LONG seen_count;
    static HMODULE seen[8];
    void *frames[16];
    USHORT n, i;
    HMODULE who = NULL;
    char path[MAX_PATH];
    const char *name = "unknown module";
    LONG k;

    n = CaptureStackBackTrace(0, 16, frames, NULL);
    for (i = 0; i < n; i++) {
        HMODULE m = NULL;
        const char *b;
        if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                (LPCSTR)frames[i], &m) ||
            GetModuleFileNameA(m, path, sizeof path) == 0) {
            continue;
        }
        b = strrchr(path, '\\');
        b = b != NULL ? b + 1 : path;
        if (_stricmp(b, "kernelbase.dll") == 0 || _stricmp(b, "ntdll.dll") == 0 ||
            _stricmp(b, "kernel32.dll") == 0) {
            continue;
        }
        who = m;
        name = b;
        break;
    }
    for (k = 0; k < seen_count && k < 8; k++) {
        if (seen[k] == who) {
            return;
        }
    }
    k = InterlockedIncrement(&seen_count) - 1;
    if (k >= 8) {
        return;
    }
    seen[k] = who;
    if (code == 0x406D1388u) {
        diag_flog("diag: thread-name exception from %s ignored (thread %lu)%s", name,
                  (unsigned long)GetCurrentThreadId(), suffix);
    } else {
        /* the two OutputDebugString codes (DBG_PRINTEXCEPTION_C / _WIDE_C) */
        diag_flog("diag: debugger message 0x%08lx from %s ignored (thread %lu)%s",
                  (unsigned long)code, name, (unsigned long)GetCurrentThreadId(), suffix);
    }
}

/* A fault in a library that is not the game's (a graphics driver, SDL,
   the system's own), seen before that library's own handlers: one line per
   library, at most 8, written at once (issue 247: a run that ended with
   the fault's code and no crash report; when a library's fault ends the run
   past every handler of ours, this line is the log's last word on it).
   Nothing here allocates or takes the log lock. */
void diag_foreign_note(const EXCEPTION_RECORD *r)
{
    static volatile LONG seen_count;
    static HMODULE seen[8];
    const uintptr_t a = (uintptr_t)r->ExceptionAddress;
    HMODULE m = NULL;
    char where[96];
    char access[64] = "";
    LONG k;

    switch (r->ExceptionCode) {
    case EXCEPTION_ACCESS_VIOLATION:
    case EXCEPTION_IN_PAGE_ERROR:
    case EXCEPTION_ILLEGAL_INSTRUCTION:
    case EXCEPTION_PRIV_INSTRUCTION:
    case EXCEPTION_INT_DIVIDE_BY_ZERO:
        break;
    default:
        return;
    }
    (void)GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                 GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                             (LPCSTR)a, &m);
    for (k = 0; k < seen_count && k < 8; k++) {
        if (seen[k] == m) {
            return;
        }
    }
    k = InterlockedIncrement(&seen_count) - 1;
    if (k >= 8) {
        return;
    }
    seen[k] = m;
    diag_describe(a, where, sizeof where);
    if ((r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION ||
         r->ExceptionCode == EXCEPTION_IN_PAGE_ERROR) &&
        r->NumberParameters >= 2) {
        snprintf(access, sizeof access, ", %s address 0x%llx",
                 r->ExceptionInformation[0] == 1   ? "writing"
                 : r->ExceptionInformation[0] == 8 ? "executing"
                                                   : "reading",
                 (unsigned long long)r->ExceptionInformation[1]);
    }
    diag_flog("diag: %s (0x%lx%s) at %s on thread %lu%s, left to that library's own handling (one "
              "line a library; a crash with no report right after this line is this fault)",
              exception_name(r->ExceptionCode), (unsigned long)r->ExceptionCode, access, where,
              (unsigned long)GetCurrentThreadId(),
              GetCurrentThreadId() == diag_main_tid() ? " (the main thread)" : "");
}

/* The running thread's block (its NT_TIB first).  x86-64 with gcc or clang
   reads the word at gs:0x30 itself: mingw's NtCurrentTeb, inlined at -O2,
   trips gcc 14's -Warray-bounds in the header (a false alarm on the
   segment read), which -Werror makes a build stop. */
static const NT_TIB *diag_tib(void)
{
#if defined(__x86_64__) && defined(__GNUC__)
    const NT_TIB *tib;

    __asm__("movq %%gs:0x30, %0" : "=r"(tib));
    return tib;
#else
    return (const NT_TIB *)NtCurrentTeb();
#endif
}

/* A game thread's guard page touched by code that is not on that thread's
   stack (issue 251, fiber.h ico_fiber_guard_slot): one line a slot, at
   most 8, written at once.  The toucher is the running game thread, the
   host between game threads (the main thread off a fiber) or an OS thread
   of its own (the render and submit threads, a library's); the frames are
   walked on the game thread's stack (ico_fiber_walk) or, off one, within
   the thread block's stack words (ico_stack_walk).  Nothing here
   allocates or takes the log lock. */
void diag_guard_touch_note(const EXCEPTION_POINTERS *ep, int slot)
{
    static volatile LONG seen_count;
    static int seen[8];
    const EXCEPTION_RECORD *r = ep->ExceptionRecord;
    const uintptr_t a = (uintptr_t)r->ExceptionInformation[1];
    const int on_fiber = ico_fiber_current() != NULL;
    const DWORD tid = GetCurrentThreadId();
    char where[96];
    char who[160];
    char tmp[80];
    char tmp2[80];
    char frames[16 * 48];
    uintptr_t pcs[16];
    uintptr_t olo = 0, ohi = 0;
    uintptr_t rsp = 0;
    const NT_TIB *tib = diag_tib();
    uintptr_t dealloc = 0;
    size_t at = 0;
    int n;
    int i;
    LONG k;

    for (k = 0; k < seen_count && k < 8; k++) {
        if (seen[k] == slot) {
            return;
        }
    }
    k = InterlockedIncrement(&seen_count) - 1;
    if (k >= 8) {
        return;
    }
    seen[k] = slot;
    (void)ico_fiber_slot_stack(slot, &olo, &ohi);
#if defined(_M_X64) || defined(__x86_64__)
    rsp = (uintptr_t)ep->ContextRecord->Rsp;
    /* the TEB's DeallocationStack (x64), which minicoro's switch sets with
       StackBase and StackLimit */
    dealloc = *(const uintptr_t *)((const char *)tib + 0x1478);
#endif
    diag_describe((uintptr_t)r->ExceptionAddress, where, sizeof where);
    /* who touched it: ico_sched_current names a game thread only while one
       runs on this (the main) thread */
    if (on_fiber) {
        const int by = ico_sched_current();

        snprintf(who, sizeof who, "game thread #%d %s (OS thread %lu)", by,
                 ico_diag_thread_name(by, tmp2, sizeof tmp2), (unsigned long)tid);
    } else if (tid == diag_main_tid()) {
        snprintf(who, sizeof who, "the host between game threads (OS thread %lu, the main thread)",
                 (unsigned long)tid);
    } else {
        snprintf(who, sizeof who, "OS thread %lu (not a game thread)", (unsigned long)tid);
    }
    diag_flog(
        "diag: game thread #%d %s's stack guard page touched (%s address 0x%llx, its stack's "
        "bottom + 0x%llx of 0x%llx) by code at %s on %s: not that stack's "
        "own overflow; the access goes on as on an ordinary stack page and thread #%d's stack has "
        "no overflow alarm until it ends (issue 251)",
        slot, ico_diag_thread_name(slot, tmp, sizeof tmp),
        r->ExceptionInformation[0] == 1   ? "writing"
        : r->ExceptionInformation[0] == 8 ? "executing"
                                          : "reading",
        (unsigned long long)a, (unsigned long long)(a - olo), (unsigned long long)(ohi - olo),
        where, who, slot);
    /* what pins the cause: where the toucher's own stack and the system's
       idea of it (the TEB's words) were, and the calls that led there */
    frames[0] = '\0';
    n = on_fiber ? ico_fiber_walk(ep->ContextRecord, pcs, 16)
                 : ico_stack_walk(ep->ContextRecord, (uintptr_t)tib->StackLimit,
                                  (uintptr_t)tib->StackBase, pcs, 16);
    for (i = 0; i < n && at + 48 < sizeof frames; i++) {
        char d[96];
        int w;

        diag_describe(pcs[i], d, sizeof d);
        w = snprintf(frames + at, sizeof frames - at, " %.44s", d);
        if (w <= 0) {
            break;
        }
        at += (size_t)w;
    }
    diag_flog("diag:   the touching code's stack pointer 0x%llx; the thread's stack words (TEB): "
              "base 0x%llx, limit 0x%llx, deallocation 0x%llx; its frames, newest first:%s",
              (unsigned long long)rsp, (unsigned long long)(uintptr_t)tib->StackBase,
              (unsigned long long)(uintptr_t)tib->StackLimit, (unsigned long long)dealloc,
              n > 0 ? frames : " (none: the stack pointer is outside those stack words)");
}

int fatal_code(DWORD code)
{
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION:
    case EXCEPTION_STACK_OVERFLOW:
    case EXCEPTION_ILLEGAL_INSTRUCTION:
    case EXCEPTION_PRIV_INSTRUCTION:
    case EXCEPTION_INT_DIVIDE_BY_ZERO:
    case EXCEPTION_INT_OVERFLOW:
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
    case EXCEPTION_IN_PAGE_ERROR:
    case EXCEPTION_DATATYPE_MISALIGNMENT:
    case EXCEPTION_FLT_DIVIDE_BY_ZERO:
    case EXCEPTION_FLT_INVALID_OPERATION:
    case EXCEPTION_FLT_OVERFLOW:
    case EXCEPTION_FLT_UNDERFLOW:
    case EXCEPTION_FLT_DENORMAL_OPERAND:
    case EXCEPTION_FLT_STACK_CHECK:
    case 0xC00002B5:
    case 0xC00002B4:
        return 1;
    }
    return 0;
}

#endif

/* diag_libs.h: the loaded libraries' code ranges and build IDs, for the crash
 * report's addresses outside the game (diag_host.c describe and scan_stack;
 * issue 233).
 *
 * Issue 233's crash at close was inside the Vulkan driver's
 * vkDestroySwapchainKHR, and the report said only "CRASH: SIGSEGV at
 * 0x7f89cf64412b": an address in a library, which on Linux the report could
 * not name (Windows names the module through GetModuleHandleEx).  So the
 * table is filled at a safe time (ico_diag_libs_refresh: dl_iterate_phdr at
 * the diagnostics' start and after every renderer start, port/platform/
 * window_host.c, where the graphics driver's libraries have just been
 * loaded) and read at the crash without a call that is not safe in a signal
 * handler (no loader lock, no allocation): an address is named as the
 * library's file name, the offset from its load address and its GNU build
 * ID, "libvulkan_intel.so+0x1a2b3c (build ID 5e2f...)", which with the same
 * driver package names the function; the stack's words that point into a
 * library's code are listed the same way, after the program's own.
 *
 * Two tables, the one a refresh fills published once it is whole, so a
 * crash during a refresh reads the one before.  Each call below loads the
 * table it reads once; a report pins one (ico_diag_libs_pin, the crash
 * handler's and the watchdog's first step), so every describe, scan and
 * named line of that report reads the same table, and a refresh on another
 * thread then writes only the other table or, when that one is pinned,
 * nothing.  The reads take no lock, allocate nothing and format without
 * stdio (async-signal-safe).
 *
 * A library unloaded since the last refresh keeps its row until the next
 * one, which drops it (the table is made again whole from the loaded
 * objects): an address in its old range in between would be named after
 * it, so the port refreshes where driver libraries come and go: the
 * diagnostics' start, after every renderer start (rd_init, rd_resume) and
 * after a switch destroys the old backend's window (with it SDL unloads
 * that backend's library).  An address in a library loaded since the last
 * refresh is a bare address.  Linux and Android; elsewhere a refresh finds
 * nothing and every lookup misses. */
#ifndef PORT_PLATFORM_DIAG_LIBS_H
#define PORT_PLATFORM_DIAG_LIBS_H

#include <stddef.h>
#include <stdint.h>

#define ICO_DIAG_LIBS_MAX 512

typedef struct IcoDiagLib {
    uintptr_t lo, hi; /* its executable segments' extent, [lo, hi) */
    uintptr_t base;   /* its load address (the offsets are from it) */
    char name[64];    /* the file's name without its folder; "" the program */
    char buildId[41]; /* the GNU build ID in hex, "" when it has none */
} IcoDiagLib;

/* The table made again from the loaded libraries (not in a signal
 * handler); returns the libraries found, -1 when a report has pinned the
 * table it would write (kept as it is). */
int ico_diag_libs_refresh(void);
/* A report's first step (signal-safe): the published table pinned for the
 * rest of the run, every later lookup reads it; NULL when none is
 * published. */
const IcoDiagLib *ico_diag_libs_pin(void);
/* The tests' table in place of the system's (copied; n at most
 * ICO_DIAG_LIBS_MAX). */
void ico_diag_libs_set(const IcoDiagLib *libs, int n);
/* The library whose code holds a, or NULL (safe in a signal handler). */
const IcoDiagLib *ico_diag_libs_find(uintptr_t a);
/* "name+0xoffset (build ID hex)" into out, or "name+0xoffset" without one;
 * 0 (out untouched) when no library's code holds a. */
int ico_diag_libs_describe(uintptr_t a, char *out, size_t size);
/* The words in [lo, hi) that point into a library's code, outside
 * [skipLo, skipHi) (the program's own, listed apart): appended to line as
 * " name+0xoffset", innermost first, at most max; returns the count. */
int ico_diag_libs_scan(const unsigned char *lo, const unsigned char *hi, uintptr_t skipLo,
                       uintptr_t skipHi, char *line, size_t size, int max);
/* n bytes of a live stack copied as they are (signal-safe).  A report's
 * scans read the stack of the crashed or sampled thread from its stack
 * pointer up, whole frames with no regard for their locals; in an
 * AddressSanitizer build those frames keep the poison between their locals,
 * which a checked read would report as an error of its own (issue 247, the
 * sanitizer build on the phone: stack-buffer-underflow in scan_stack after
 * every crash).  This copy is not checked there; every other build reads
 * the same bytes as memcpy would. */
void ico_diag_raw_copy(void *dst, const void *src, size_t n);
/* Each library a describe or scan named since the last call, once, as
 * "name: build ID hex, code at 0x..-0x.." through emit; the marks
 * cleared. */
void ico_diag_libs_named(void (*emit)(const char *line, void *user), void *user);

#endif /* PORT_PLATFORM_DIAG_LIBS_H */

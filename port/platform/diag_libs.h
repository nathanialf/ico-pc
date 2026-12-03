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
 * crash during a refresh reads the one before.  Linux and Android; elsewhere
 * a refresh finds nothing and every lookup misses. */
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
 * handler); returns the libraries found. */
int ico_diag_libs_refresh(void);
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
/* Each library a describe or scan named since the last call, once, as
 * "name: build ID hex, code at 0x..-0x.." through emit; the marks
 * cleared. */
void ico_diag_libs_named(void (*emit)(const char *line, void *user), void *user);

#endif /* PORT_PLATFORM_DIAG_LIBS_H */

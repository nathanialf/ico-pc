/*
 * port/net/os_text.c
 *
 * The operating system's name and version for the User-Agent (net.h,
 * ico_os_text).  Windows: RtlGetVersion (ntdll), which reports the real
 * version whatever the program's manifest says; Windows 11 is version 10.0
 * with build 22000 or later (Microsoft's numbering, the build number being
 * what tells 10 and 11 apart).  Linux: uname's kernel release, major and
 * minor only ("6.14" of "6.14.8-2-pve": the rest can name a distribution's
 * build).  Elsewhere the platform text given.  Nothing else is read: no host
 * name, no user name.
 */
#include "net.h"

#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

/* ntdll's RtlGetVersion takes an OSVERSIONINFOW (RTL_OSVERSIONINFOW) */
typedef LONG(WINAPI *RtlGetVersionFn)(OSVERSIONINFOW *);

static int os_text_system(char *out, size_t n)
{
    HMODULE nt = GetModuleHandleA("ntdll.dll");
    RtlGetVersionFn get =
        nt != NULL ? (RtlGetVersionFn)(void (*)(void))GetProcAddress(nt, "RtlGetVersion") : NULL;
    OSVERSIONINFOW v;

    if (get == NULL) {
        return 0;
    }
    memset(&v, 0, sizeof(v));
    v.dwOSVersionInfoSize = sizeof(v);
    if (get(&v) != 0) {
        return 0;
    }
    if (v.dwMajorVersion == 10 && v.dwMinorVersion == 0) {
        snprintf(out, n, "Windows %s", v.dwBuildNumber >= 22000 ? "11" : "10");
    } else {
        snprintf(out, n, "Windows %lu.%lu", (unsigned long)v.dwMajorVersion,
                 (unsigned long)v.dwMinorVersion);
    }
    return 1;
}

#elif defined(__linux__) && !defined(__ANDROID__)
#include <sys/utsname.h>

static int os_text_system(char *out, size_t n)
{
    struct utsname u;
    unsigned int major = 0, minor = 0;

    if (uname(&u) != 0 || sscanf(u.release, "%u.%u", &major, &minor) != 2) {
        return 0;
    }
    snprintf(out, n, "Linux %u.%u", major, minor);
    return 1;
}

#else
static int os_text_system(char *out, size_t n)
{
    (void)out;
    (void)n;
    return 0;
}
#endif

size_t ico_os_text(char *out, size_t n, const char *platform)
{
    if (out == NULL || n == 0) {
        return 0;
    }
    out[0] = '\0';
    if (!os_text_system(out, n)) {
        snprintf(out, n, "%s", platform != NULL ? platform : "");
    }
    return strlen(out);
}

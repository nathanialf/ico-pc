/*
 * port/net/os_text.c
 *
 * The operating system's name and version for the User-Agent (net.h,
 * ico_os_text).  Windows: RtlGetVersion (ntdll), which reports the real
 * version whatever the program's manifest says; Windows 11 is version 10.0
 * with build 22000 or later (Microsoft's numbering, the build number being
 * what tells 10 and 11 apart).  Linux: uname's kernel release, major and
 * minor only ("6.14" of "6.14.8-2-pve": the rest can name a distribution's
 * build).  Android: the system property ro.build.version.release, which is
 * what Build.VERSION.RELEASE reads (android.os.Build: getString(
 * "ro.build.version.release")), read in C with __system_property_get rather
 * than through JNI: no Java call, no thread to attach, the same text.
 * macOS and iOS: NSProcessInfo's operatingSystemVersion (net_apple.m,
 * Objective-C).  Each as name and major.minor (ico_os_version_text).  When
 * the version cannot be read, the platform text given.  Nothing else is
 * read: no host name, no user name, no device model, no architecture.
 */
#include "net.h"

#include <stdio.h>
#include <string.h>

#include "net_backend.h"

size_t ico_os_version_text(char *out, size_t n, const char *name, const char *release)
{
    unsigned long major = 0, minor = 0;
    int has_minor = 0;
    const char *p = release;
    int w;

    if (out == NULL || n == 0) {
        return 0;
    }
    out[0] = '\0';
    if (name == NULL || p == NULL || !ico_net_header_ok(name) || *p < '0' || *p > '9') {
        return 0;
    }
    while (*p >= '0' && *p <= '9' && major < 100000) {
        major = major * 10 + (unsigned long)(*p++ - '0');
    }
    if (*p == '.' && p[1] >= '0' && p[1] <= '9') {
        p++;
        has_minor = 1;
        while (*p >= '0' && *p <= '9' && minor < 100000) {
            minor = minor * 10 + (unsigned long)(*p++ - '0');
        }
    }
    w = has_minor ? snprintf(out, n, "%s %lu.%lu", name, major, minor)
                  : snprintf(out, n, "%s %lu", name, major);
    if (w < 0 || (size_t)w >= n) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)w;
}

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

#elif defined(__ANDROID__)
#include <sys/system_properties.h>

static int os_text_system(char *out, size_t n)
{
    char release[PROP_VALUE_MAX];

    release[0] = '\0';
    if (__system_property_get("ro.build.version.release", release) <= 0) {
        return 0;
    }
    return ico_os_version_text(out, n, "Android", release) != 0;
}

#elif defined(__APPLE__)
static int os_text_system(char *out, size_t n)
{
    return ico_net_apple_os_text(out, n);
}

#elif defined(__linux__)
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

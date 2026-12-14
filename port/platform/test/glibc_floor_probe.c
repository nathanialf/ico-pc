/* glibc_floor_probe.c: every function port/platform/glibc_floor.h binds,
 * called once through a volatile pointer or value so the compiler keeps the
 * call, and its result printed.  Built twice (port/platform/CMakeLists.txt):
 * glibc_floor_probe with the build's flags (the header force-included) and
 * glibc_floor_probe_unbound with ICO_GLIBC_FLOOR_OFF (the header's lines
 * off: the host's headers pick the versions).  tools/check_elf_floor.py
 * judges the two programs' symbol versions (ctest glibc_floor_probe,
 * glibc_floor_probe_unbound) and ctest glibc_floor_same compares what they
 * print: the same lines, so the older versions give the port's kinds of
 * input the same answers.  The one input they differ on by design, a 0b
 * prefix with base 0, is printed last under its own name and compared by
 * neither test (glibc_floor.h says why nothing in the port depends on it). */
#define _GNU_SOURCE
#include <inttypes.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static int scan_v(const char *s, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    const int n = vsscanf(s, fmt, ap);
    va_end(ap);
    return n;
}

int main(int argc, char **argv)
{
    const char *volatile dec = "-12345 tail";
    const char *volatile hex = "0x7fff";
    const char *volatile oct = "0755";
    const char *volatile big = "18446744073709551615";
    const wchar_t *volatile wide = L"4096";
    volatile double a = 7.25, b = 2.0;
    volatile float af = -7.25f, bf = 2.0f;
    char *end = NULL;

    printf("strtol %ld", strtol(dec, &end, 10));
    printf(" rest \"%s\"\n", end);
    printf("strtol base 0 hex %ld oct %ld\n", strtol(hex, NULL, 0), strtol(oct, NULL, 0));
    printf("strtoul %lu\n", strtoul(hex, NULL, 16));
    printf("strtoll %lld\n", strtoll(dec, NULL, 10));
    printf("strtoull %llu\n", strtoull(big, NULL, 10));
    printf("strtoimax %jd strtoumax %ju\n", strtoimax(dec, NULL, 10), strtoumax(big, NULL, 10));
    printf("wcstol %ld wcstoul %lu wcstoll %lld wcstoull %llu\n", wcstol(wide, NULL, 10),
           wcstoul(wide, NULL, 10), wcstoll(wide, NULL, 10), wcstoull(wide, NULL, 10));
    int i = 0, j = 0;
    unsigned x = 0;
    float f = 0;
    printf("sscanf %d", sscanf("42 0x1f 1.5", "%d %x %f", &i, &x, &f));
    printf(" %d %u %g\n", i, x, (double)f);
    printf("vsscanf %d", scan_v("7,8", "%d,%d", &i, &j));
    printf(" %d %d\n", i, j);
    FILE *t = tmpfile();
    if (t) {
        fputs("31 words\n", t);
        rewind(t);
        char w[16] = "";
        printf("fscanf %d", fscanf(t, "%d %15s", &i, w));
        printf(" %d %s\n", i, w);
        fclose(t);
    }
    printf("fmod %a %a fmodf %a\n", fmod(a, b), fmod(-a, b), (double)fmodf(af, bf));
    if (argc > 1 && strcmp(argv[1], "--binary") == 0) {
        const char *volatile bin = "0b101";
        printf("strtol base 0 of 0b101: %ld\n", strtol(bin, NULL, 0));
    }
    return 0;
}

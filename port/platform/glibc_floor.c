/*
 * port/platform/glibc_floor.c
 *
 * What the Linux program defines itself so that the static libraries the
 * compiler brings need no glibc above the packages' floor (glibc_floor.h;
 * the gate is tools/check_elf_floor.py).  glibc_floor.h's bindings reach
 * only what this build compiles; the build host's own libstdc++.a (linked
 * statically for the one C++ library of the program, FidelityFX) was
 * compiled against the host's glibc and refers to:
 *
 *   arc4random (glibc 2.36)        under std::random_device, which nothing
 *                                  in the program calls.  Here: 32 random
 *                                  bits from the kernel (getrandom, glibc
 *                                  2.25), never a failure returned, as
 *                                  glibc's own.
 *   __isoc23_strtoul and its three siblings (glibc 2.38)
 *                                  the C23 twins of strtol, strtoul,
 *                                  strtoll, strtoull (std::stoul and the
 *                                  like).  Here: the classic functions,
 *                                  which differ only in not taking a 0b
 *                                  prefix with base 0 or 2.
 *
 * Defined in an object of the program, a reference from an archive binds
 * here and the program imports neither.  This file is compiled with
 * ICO_GLIBC_FLOOR_OFF (CMakeLists.txt): glibc_floor.h's lines would rename
 * the very symbols it defines.  It includes no <stdlib.h>, whose glibc 2.38
 * form would send the calls below back to the twins: the classic functions
 * are declared here by their own names.
 */
#if defined(__linux__) && !defined(__ANDROID__)
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/random.h>
#include <sys/types.h>

void abort(void) __attribute__((noreturn));
long ico_classic_strtol(const char *s, char **end, int base) __asm__("strtol");
unsigned long ico_classic_strtoul(const char *s, char **end, int base) __asm__("strtoul");
long long ico_classic_strtoll(const char *s, char **end, int base) __asm__("strtoll");
unsigned long long ico_classic_strtoull(const char *s, char **end, int base) __asm__("strtoull");

uint32_t arc4random(void);
long __isoc23_strtol(const char *s, char **end, int base);
unsigned long __isoc23_strtoul(const char *s, char **end, int base);
long long __isoc23_strtoll(const char *s, char **end, int base);
unsigned long long __isoc23_strtoull(const char *s, char **end, int base);

uint32_t arc4random(void)
{
    uint32_t v = 0;
    size_t got = 0;

    while (got < sizeof v) {
        const ssize_t n = getrandom((unsigned char *)&v + got, sizeof v - got, 0);
        if (n > 0) {
            got += (size_t)n;
        } else if (n < 0 && errno != EINTR) {
            abort(); /* no kernel randomness: glibc's own ends the process too */
        }
    }
    return v;
}

long __isoc23_strtol(const char *s, char **end, int base)
{
    return ico_classic_strtol(s, end, base);
}

unsigned long __isoc23_strtoul(const char *s, char **end, int base)
{
    return ico_classic_strtoul(s, end, base);
}

long long __isoc23_strtoll(const char *s, char **end, int base)
{
    return ico_classic_strtoll(s, end, base);
}

unsigned long long __isoc23_strtoull(const char *s, char **end, int base)
{
    return ico_classic_strtoull(s, end, base);
}
#else
typedef int ico_glibc_floor_unused; /* not an empty file */
#endif

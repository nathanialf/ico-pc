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
 * here and the program imports neither.  Only a package build has this file
 * (CMakeLists.txt ICO_PACKAGE_GLIBC_FLOOR, which a sanitizer build refuses: a
 * sanitizer intercepts these very functions).  It is compiled with
 * ICO_GLIBC_FLOOR_OFF: glibc_floor.h's lines would rename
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

/* Hidden: they serve the program's own link (the archive's references) and
   are not in its dynamic symbol table, so no library loaded into the
   process (the graphics driver, SDL's back ends) ever binds to them in
   place of glibc's own on a system that has those; and a definition of the
   same name in libc.so is no clash for a dynamic link. */
#define ICO_FLOOR_LOCAL __attribute__((visibility("hidden")))
ICO_FLOOR_LOCAL uint32_t arc4random(void);
ICO_FLOOR_LOCAL long __isoc23_strtol(const char *s, char **end, int base);
ICO_FLOOR_LOCAL unsigned long __isoc23_strtoul(const char *s, char **end, int base);
ICO_FLOOR_LOCAL long long __isoc23_strtoll(const char *s, char **end, int base);
ICO_FLOOR_LOCAL unsigned long long __isoc23_strtoull(const char *s, char **end, int base);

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

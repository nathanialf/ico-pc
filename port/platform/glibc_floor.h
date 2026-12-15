/*
 * port/platform/glibc_floor.h
 *
 * The oldest glibc the Linux packages load on (tools/package_linux.sh
 * elf_floor: 2.35, as Ubuntu 22.04 and Debian 12 ship), kept by binding the
 * few functions a newer build host would bind to a newer symbol version to
 * the version every glibc of the architecture has.
 *
 * Force-included (-include) into every C and C++ file of the Linux build
 * (CMakeLists.txt ICO_PACKAGE_GLIBC_FLOOR) and of the SDL3 build
 * (tools/fetch_deps.sh), before any system header: it includes nothing and
 * declares nothing, it only tells the assembler which version a reference
 * takes.  A line for a function the file never calls does nothing.
 *
 * What is bound, and what the older version differs in:
 *
 *   __isoc23_strtol, strtoul, strtoll, strtoull, strtoimax, strtoumax,
 *   wcstol, wcstoul, wcstoll, wcstoull and the scanf family
 *     glibc 2.38's headers send these calls to C23 twins when _GNU_SOURCE
 *     is on (it is, for the port and for SDL).  The twins differ in one
 *     thing: with base 0 or 2 (%i in scanf) they also take a 0b or 0B
 *     binary prefix.  The port passes base 0 once, for a tests-only
 *     environment number (rhi_device_table.c), has no %i conversion, and
 *     writes no binary literal anywhere; the classic functions are what
 *     every build on glibc 2.37 or older ran.
 *   fmod, fmodf
 *     2.38 gave these a second version that sets errno itself instead of
 *     going through the old error wrapper.  The result is the same value
 *     (fmod is exact); nothing in the port reads errno after them.
 *
 * Not bound, because their newer version is at the floor: hypot, hypotf and
 * libgcc's _dl_find_object (2.35), the functions that moved into libc.so in
 * 2.34 (pthread_create, dlopen, __libc_start_main...).  The last of these
 * is why the floor cannot go lower: a program linked against glibc 2.34 or
 * newer starts through __libc_start_main@GLIBC_2.34.
 *
 * What the build host's own static libstdc++ refers to is out of this
 * header's reach (it is not compiled here): arc4random (2.36) and C23 strtol
 * twins; glibc_floor.c defines those in the program.  strlcpy, strlcat, wcslcpy, wcslcat (2.38) are not taken
 * by SDL's build (tools/fetch_deps.sh), which then uses its own.
 */
#ifndef ICO_PLATFORM_GLIBC_FLOOR_H
#define ICO_PLATFORM_GLIBC_FLOOR_H

#if defined(__linux__) && !defined(__ANDROID__) && !defined(__ASSEMBLER__) &&                      \
    !defined(ICO_GLIBC_FLOOR_OFF) && (defined(__x86_64__) || defined(__aarch64__))

/* the version of the functions every glibc of the architecture has */
#if defined(__x86_64__)
#define ICO_GLIBC_BASE "GLIBC_2.2.5"
#else
#define ICO_GLIBC_BASE "GLIBC_2.17"
#endif

#define ICO_GLIBC_BIND(ref, name) __asm__(".symver " #ref "," #name "@" ICO_GLIBC_BASE)

ICO_GLIBC_BIND(__isoc23_strtol, strtol);
ICO_GLIBC_BIND(__isoc23_strtoul, strtoul);
ICO_GLIBC_BIND(__isoc23_strtoll, strtoll);
ICO_GLIBC_BIND(__isoc23_strtoull, strtoull);
ICO_GLIBC_BIND(__isoc23_strtoimax, strtoimax);
ICO_GLIBC_BIND(__isoc23_strtoumax, strtoumax);
ICO_GLIBC_BIND(__isoc23_wcstol, wcstol);
ICO_GLIBC_BIND(__isoc23_wcstoul, wcstoul);
ICO_GLIBC_BIND(__isoc23_wcstoll, wcstoll);
ICO_GLIBC_BIND(__isoc23_wcstoull, wcstoull);
ICO_GLIBC_BIND(__isoc23_scanf, scanf);
ICO_GLIBC_BIND(__isoc23_fscanf, fscanf);
ICO_GLIBC_BIND(__isoc23_sscanf, sscanf);
ICO_GLIBC_BIND(__isoc23_vscanf, vscanf);
ICO_GLIBC_BIND(__isoc23_vfscanf, vfscanf);
ICO_GLIBC_BIND(__isoc23_vsscanf, vsscanf);
ICO_GLIBC_BIND(fmod, fmod);
ICO_GLIBC_BIND(fmodf, fmodf);

#undef ICO_GLIBC_BIND
#undef ICO_GLIBC_BASE

#endif
#endif /* ICO_PLATFORM_GLIBC_FLOOR_H */

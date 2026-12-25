/*
 * port/platform/fpenv_scope.h
 *
 * The simulation's rounding for a few operations on any thread: toward zero,
 * denormals flushed (fpenv.h ico_fpenv_sim_enter), and the caller's mode back
 * after them.  For a value the host works out at the start and the game's
 * thread works out again in play, which has to be the same to the last bit.
 *
 * ico_fpenv_scope_enter() returns the control register as it was, which
 * ico_fpenv_scope_leave() puts back.  No exception is unmasked (ICO_FPTRAP's
 * are the simulation's own).  On the simulation's thread neither changes
 * anything.
 *
 * The register is read itself, not fegetround(): glibc's on x86-64 reads the
 * x87 unit's control word, which the simulation's mode (MXCSR) leaves alone,
 * so it says "to nearest" on the game's thread.
 *
 * The compiler knows nothing of the mode: the operations between the two
 * calls belong in a function of their own that is not inlined
 * (__attribute__((noinline))) and writes its results to memory, or they may
 * be moved out from between them.
 *
 * Header only: port/render uses it and does not link ico_platform.
 */
#ifndef ICO_PLATFORM_FPENV_SCOPE_H
#define ICO_PLATFORM_FPENV_SCOPE_H

#if defined(__x86_64__)

#include <xmmintrin.h>

/* MXCSR: rounding control 11 (toward zero), FTZ, DAZ (fpenv.c) */
#define ICO_FPENV_SCOPE_BITS 0xE040u

static inline unsigned long long ico_fpenv_scope_enter(void)
{
    const unsigned int was = _mm_getcsr();
    if ((was & ICO_FPENV_SCOPE_BITS) != ICO_FPENV_SCOPE_BITS) {
        _mm_setcsr(was | ICO_FPENV_SCOPE_BITS);
    }
    return was;
}

static inline void ico_fpenv_scope_leave(unsigned long long was)
{
    if (((unsigned int)was & ICO_FPENV_SCOPE_BITS) != ICO_FPENV_SCOPE_BITS) {
        _mm_setcsr((unsigned int)was);
    }
}

#elif defined(__aarch64__)

/* FPCR: RMode 11 (toward zero), FZ (fpenv.c) */
#define ICO_FPENV_SCOPE_BITS ((3ull << 22) | (1ull << 24))

static inline unsigned long long ico_fpenv_scope_enter(void)
{
    unsigned long long was;
    __asm__ __volatile__("mrs %0, fpcr" : "=r"(was));
    if ((was & ICO_FPENV_SCOPE_BITS) != ICO_FPENV_SCOPE_BITS) {
        __asm__ __volatile__("msr fpcr, %0" : : "r"(was | ICO_FPENV_SCOPE_BITS) : "memory");
    }
    return was;
}

static inline void ico_fpenv_scope_leave(unsigned long long was)
{
    if ((was & ICO_FPENV_SCOPE_BITS) != ICO_FPENV_SCOPE_BITS) {
        __asm__ __volatile__("msr fpcr, %0" : : "r"(was) : "memory");
    }
}

#else
#error "port/platform/fpenv_scope.h: no floating-point mode code for this architecture"
#endif

#endif /* ICO_PLATFORM_FPENV_SCOPE_H */

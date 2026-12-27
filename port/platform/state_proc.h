/*
 * port/platform/state_proc.h
 *
 * A load's step for the saving process's two values (state_reloc.h, "The
 * saving process's own values"): what the state records against what this
 * program needs, and the guard found in the saved threads where an older
 * program recorded none.  Before anything of the running game changes.
 */
#ifndef ICO_PLATFORM_STATE_PROC_H
#define ICO_PLATFORM_STATE_PROC_H

#include <stddef.h>
#include <stdint.h>

#include "fiber.h"
#include "state_reloc.h"

typedef struct IcoStateProcIn {
    unsigned need;              /* ico_state_proc_needs */
    uint64_t guard_now;         /* this process's guard (ico_state_proc_read) */
    const IcoFiberImage *fiber; /* the state's suspended fibers */
    int n_fiber;
} IcoStateProcIn;

/* The stack guard of the process that saved the fibers, for a state whose
   record has none: an arm64 Linux program before v0.12.9 guarded its frames
   and did not say so.  A thread paused where this process's thread of the
   same slot is paused holds its guard at the same offsets.  Every word that
   the saved threads hold where the live ones hold guard_now is judged, and
   one is taken only when all of this is true:

     - it can be a glibc guard: its low byte is 0 (_dl_setup_stack_chk_guard
       clears it on every little-endian system), its upper 16 bits are not
       (an address, a small number), and at least 5 of its upper 7 bytes
       differ (-1, a pair of small numbers or of round floats; 1 random
       guard in 49,000 is refused by this);
     - of the threads paused at the same stack depth in both processes,
       every one that has a guard there holds it, and they are at least
       ICO_STATE_GUARD_THREADS;
     - no second word that passes the first test is held by half as many.

   Two states of the game itself, saved by two versions in two rooms (on
   Android, whose record says the guard): all 27 threads at one depth hold
   it, and no other word passes.  The game's memory holds copies of it too
   (20 words of the arena in each: locals it never set), so its absence
   there is no test; the load leaves a guard that was found as it is there
   (ico_state_proc_settle).

   The number of threads that hold it, and *old; or 0, *old 0 and `why`.
   Linux with glibc only (the only system with such states; the other C
   libraries' guards have other shapes): 0 elsewhere. */
#define ICO_STATE_GUARD_THREADS 3
int ico_state_guard_find(const IcoStateProcIn *in, uint64_t *old, char *why, size_t n);

/* The step: 0 when `saved` (the state's record; a guard found is put into
   it, and a line logged) has every value `need` names, or -1 with `detail`
   saying which is missing, and why no guard was found.  *found is 1 for a
   guard that was found: the load rewrites it in the threads alone
   (ico_state_proc_threads_only), where a frame compares it, never in the
   game's memory, so that a wrong one could change no game data. */
int ico_state_proc_settle(const IcoStateProcIn *in, IcoStateProc *saved, int slot, int *found,
                          char *detail, size_t n);
/* After the threads are restored and before the memory is scanned: the
   guard's rewrite off for the rest of the load. */
void ico_state_proc_threads_only(IcoStateReloc *r);

#endif /* ICO_PLATFORM_STATE_PROC_H */

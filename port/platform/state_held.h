/*
 * port/platform/state_held.h
 *
 * Where a save state of another build holds a code word, read from the
 * state's own saved bytes at its load (state_xbuild.h ico_xb_check), for a
 * function whose code differs here and that the state's record names as
 * one a word points INSIDE (a position: XU_POSITION).
 *
 * The record keeps a flag per function, not the words that set it.  Two
 * rules of the save set it: a strict word anywhere inside the function past
 * its start, and, on a fiber, a word equal to the start of the NEXT
 * function when the function ends in a call (BL, BLR): the return address
 * of a call that does not return, so a frame of the function on that
 * fiber's stack.  The second rule also read the function pointers in a
 * fiber's control page (minicoro's func and dealloc_cb: fiber_main and
 * slot_dealloc) as such return addresses until v0.12.0, so every state of
 * those versions with a page word on a fiber named ico_fiber_create_host
 * and ico_fiber_slot_restore (each ending in a call of __stack_chk_fail,
 * the next function being fiber_main and slot_dealloc) as positions, and a
 * change of either refused it.
 *
 * The load settles such a flag from the bytes (ico_xb_check, with
 * IcoXbNow.regions and .fibers): when no word of the state, at any byte
 * offset of any saved region or fiber, lies inside the function, and its
 * end word lies on the fibers only in a control page outside the saved
 * registers (never in a live stack word, never in a saved register), no
 * paused thread can sit in the function and nothing points into it: its
 * change does not block the state.  So also when the words inside it lie
 * only in plain data (IcoXbRegion.data: the arena, the game's data, the
 * blocks, the model tables; none on a fiber but in dead stack, none in the
 * scheduler's table)
 * and its end on no fiber: a value some code stored, no frame a thread
 * returns to, kept as it is (translated to itself, so the restore's count of
 * words without a translation agrees with this verdict).  A function gone
 * here is settled the same way.  Any other finding keeps the refusal, and the
 * log says where the state holds the word.
 */
#ifndef ICO_PLATFORM_STATE_HELD_H
#define ICO_PLATFORM_STATE_HELD_H

#include <stddef.h>
#include <stdint.h>

#include "state_xbuild.h"

/* where a word was found */
enum {
    ICO_HELD_NONE = 0,
    ICO_HELD_REGION, /* a saved region (the arena, the game's data...): off its byte offset */
    ICO_HELD_CTRL,   /* a fiber's control page outside its saved registers: off its offset */
    ICO_HELD_REG,    /* a fiber's saved register: off its word (state_frames.h ICO_FRC_*) */
    ICO_HELD_STACK,  /* a fiber's live stack: sp_off its address less the saved sp */
    ICO_HELD_DEAD    /* a fiber's dead stack (below sp's red zone): sp_off as above */
};

typedef struct IcoXbHeld {
    int place;          /* ICO_HELD_* */
    const char *region; /* ICO_HELD_REGION: its name */
    uint32_t fiber;     /* a fiber's slot */
    uint64_t off;
    int64_t sp_off;
    uint64_t word;
} IcoXbHeld;

/* The first word w with lo <= w < hi at ANY byte offset of the regions and
   of the fibers' control pages and live stacks (more places than the save's
   8-aligned scan reads: a live word it saw is never missed; a dead stack
   word is no thread's, the save records it as such and the restore leaves
   it, so it decides nothing here): 1 and *out, or 0 (out->place
   ICO_HELD_NONE). */
int ico_xb_held_in(const IcoXbRegion *rg, size_t nr, const IcoXbFiber *f, size_t nf, uint64_t lo,
                   uint64_t hi, IcoXbHeld *out);

/* The fibers' 8-aligned words equal to w, as the save read them (the bytes
   a restore rewrites left out): *frames the first in a live stack or a saved
   register (the words the save takes as a frame's), *outside the first in a
   control page elsewhere.  Returns how many lie in the frames' places. */
size_t ico_xb_held_fibers(const IcoXbFiber *f, size_t nf, uint64_t w, IcoXbHeld *frames,
                          IcoXbHeld *outside);

/* The place in words: "fiber slot 3's stack at sp+0x1f0 (a live word)",
   "fiber slot 3's control page at +0x38 (outside its saved registers)",
   "fiber slot 3's saved x30", "the arena at +0x1234". */
void ico_xb_held_text(const IcoXbHeld *h, char *out, size_t n);

#endif /* ICO_PLATFORM_STATE_HELD_H */

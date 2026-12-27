/*
 * port/platform/fiber.h
 *
 * The context-switch layer under the EE thread scheduler (sched.c): a thin
 * wrapper over minicoro (port/third_party/minicoro, Unlicense or MIT-0).
 *
 * A fiber is an asymmetric coroutine: ico_fiber_resume() runs it on its own
 * stack until it calls ico_fiber_yield(), which returns to the resumer. The
 * scheduler is the only resumer, so every switch between two game threads
 * goes fiber -> scheduler -> fiber.
 *
 * Backends (minicoro's own selection, minicoro.h "MCO_USE_*"): assembly
 * switch on x86-64 Linux and Windows and arm64. Pooled stacks are
 * ICO_FIBER_STACK_SIZE bytes; the host fiber has a 32 MB stack. Each has a
 * no-access guard page directly
 * below it, so an overflow faults instead of corrupting the fiber's control
 * block.
 *
 * The pool. Every pooled fiber lives in one of ICO_FIBER_POOL_SLOTS slots of one
 * address space reservation, pinned at ICO_FIBER_POOL_BASE (anywhere, with
 * one log line, when that address is taken). A slot is, from its start:
 * a header page (the IcoFiber record, minicoro's mco_coro and its switch
 * context, laid out as minicoro's _mco_create_context expects), the guard
 * page, the stack and minicoro's 16 spare bytes, rounded up to 64 KB (the
 * Windows reservation granularity). A slot is committed when a fiber is
 * created in it and decommitted when the fiber is destroyed, so a long
 * session keeps only the live fibers' pages. The scheduler puts thread id
 * N in slot N (sched.c), which is what lets a save state put a thread's
 * stack back at the same offsets (docs/port/PLATFORM.md, "Fibers and the
 * scheduler").
 *
 * Neither backend is relied on for the floating-point control state: the
 * assembly switch (x86-64 Windows included: minicoro.h picks MCO_USE_ASM for
 * GCC and MSVC there) does not save MXCSR or the x87 control word, and
 * minicoro's Windows fiber path (other Windows targets) creates fibers with
 * FIBER_FLAG_FLOAT_SWITCH (minicoro.h, _mco_create_context), which gives
 * each fiber an FP state of its own. The scheduler therefore runs a start
 * hook (the simulation's FP mode, fpenv.c) at the top of every fiber.
 */
#ifndef ICO_PLATFORM_FIBER_H
#define ICO_PLATFORM_FIBER_H

#include <stddef.h>
#include <stdint.h>

#include "state_reloc.h"

/* The Android AddressSanitizer test build (an rc variant,
   docs/port/ANDROID_DIAGNOSTICS_ASAN.md "The AddressSanitizer build") gives each
   game thread 1 MB: the sanitizer puts a poisoned zone around each local the
   code takes the address of, so frames grow, and a stack the release's
   frames fit could overflow there for that alone (save states, which store
   the size, are off in a sanitizer build) */
#if defined(__ANDROID__) && defined(__has_feature)
#if __has_feature(address_sanitizer)
#define ICO_FIBER_STACK_SIZE (1024 * 1024)
#endif
#endif
#ifndef ICO_FIBER_STACK_SIZE
#define ICO_FIBER_STACK_SIZE (256 * 1024)
#endif
#define ICO_FIBER_HOST_STACK_SIZE (32 * 1024 * 1024)
/* sched.h's ICO_SCHED_MAX_THREADS (sched.c checks they agree) */
#define ICO_FIBER_POOL_SLOTS 256
/* The arena's pinned base (arena.h ICO_ARENA_PIN_BASE) + 256 MB */
#define ICO_FIBER_POOL_BASE 0x3C10000000ull

typedef struct IcoFiber IcoFiber;

/* Creates a suspended fiber that will run fn(arg) in the highest free slot;
   NULL on failure. stack_size is at most ICO_FIBER_STACK_SIZE (0 or less
   gets the pool's stack, which is always ICO_FIBER_STACK_SIZE). A fiber
   whose fn returns is finished and can only be destroyed. */
IcoFiber *ico_fiber_create(void (*fn)(void *arg), void *arg, size_t stack_size);
/* The same in slot `slot` (0..ICO_FIBER_POOL_SLOTS-1); NULL when the slot
   is in use or out of range, or the memory is not there. */
IcoFiber *ico_fiber_create_in_slot(int slot, void (*fn)(void *arg), void *arg);
/* Creates a guarded 32 MB host fiber outside the save-state pool. */
IcoFiber *ico_fiber_create_host(void (*fn)(void *arg), void *arg);
/* Runs the fiber until it yields or finishes. Returns 0, or -1 if the fiber
   cannot be resumed (finished, running, or its stack overflowed). */
int ico_fiber_resume(IcoFiber *f);
/* From inside a fiber: back to the ico_fiber_resume() that ran it. */
void ico_fiber_yield(void);
/* Destroys a suspended or finished fiber and frees its stack. */
void ico_fiber_destroy(IcoFiber *f);
/* 1 once the fiber's function has returned. */
int ico_fiber_finished(IcoFiber *f);
/* The running fiber, or NULL on the host (scheduler) context. */
IcoFiber *ico_fiber_current(void);
/* The backend's name: "asm", "ucontext" or "windows-fibers". */
const char *ico_fiber_backend(void);
/* 1 when stacks have a guard page of ours below them. */
int ico_fiber_has_guard_page(void);
/* The running fiber's stack bounds on this OS thread; -1 on the host
   context or when the backend does not expose them (Windows fibers). */
int ico_fiber_current_stack(void **lo, void **hi);

/* Windows: a stack overflow on a fiber must reach the crash report (issue
 * 247).  The fault an overflow makes is handled on the faulting stack: the
 * system writes the exception's record below the stack pointer, and when
 * that lands in the no-access guard page it cannot, so it ends the process
 * with the fault's code (0xC0000005) and no handler of ours runs, no
 * "CRASH:" line, no box.  So each Windows stack (pool and host) also has a
 * one-shot guard page (PAGE_GUARD) ICO_FIBER_GUARD_BAND bytes above its
 * bottom, the band under it committed: an overflow trips that page first,
 * with the band's room under the stack pointer for the system's record and
 * the handlers.  The system either takes the page as the stack's guard
 * (the TEB's stack words, which minicoro's switch swaps, name the fiber's
 * stack), moves it down through the band and raises
 * EXCEPTION_STACK_OVERFLOW near its bottom, or raises
 * STATUS_GUARD_PAGE_VIOLATION (0x80000001) at the page itself;
 * diag_host.c's handler reports either (ico_fiber_guard_hit).  In the
 * second case the stack a fiber can use is its size less the band and the
 * page (236 KB of 256 KB); an overflow of the rest was the silent end
 * before.  POSIX needs none of it: the crash signal runs on its own stack
 * (sigaltstack). */
#define ICO_FIBER_GUARD_BAND (16 * 1024)
/* 1 when addr is in the running fiber's guard band or guard page (Windows;
   0 elsewhere, on the host context and for any other address). */
int ico_fiber_guard_hit(uintptr_t addr);
/* Windows x64: how many times setting a guard page moved the calling
   thread's TEB stack words and they were put back (fiber.c guard_arm,
   issue 251); 0 elsewhere. */
unsigned long ico_fiber_guard_limit_put_back(void);
/* Windows: the pool slot whose guard band or guard page holds addr (any
 * fiber's, running or not), -1 for any other address and elsewhere.
 * Issue 251: a touch of another fiber's guard page (a read or write of a
 * stack that is not the running one's, at the depth where the page lies)
 * raises STATUS_GUARD_PAGE_VIOLATION on the toucher; ico_fiber_guard_hit
 * names only the running fiber's, so before v0.12.7 the fault went to the
 * system with no handler on the fiber's stack and the run ended with code
 * 0x80000001 and nothing in the log.  The page was an ordinary stack page
 * before v0.12.6, and the system has already taken the guard off by the
 * time the handler runs, so diag_host.c logs the touch and lets the access
 * go on as it did then. */
int ico_fiber_guard_slot(uintptr_t addr);
/* A live pool slot's stack bounds [lo, hi) (minicoro's stack_base and
   size); -1 for a free slot. */
int ico_fiber_slot_stack(int slot, uintptr_t *lo, uintptr_t *hi);
/* Windows x86-64: the running fiber's frames from a fault's CONTEXT, as
   ico_fiber_fault_unhandled walks them, into pcs (at most max): their
   count; 0 elsewhere and on the host.  For the guard-page note (issue
   251), which names the call that reached into another stack. */
int ico_fiber_walk(const void *context, uintptr_t *pcs, int max);
/* The same walk on any stack [lo, hi) (an OS thread's, from its thread
   block's StackLimit and StackBase): the frames' count, 0 off Windows
   x86-64 and when the context's stack pointer is not in the range. */
int ico_stack_walk(const void *context, uintptr_t lo, uintptr_t hi, uintptr_t *pcs, int max);
/* Windows x86-64: 1 when a fault on the running fiber (context: the
 * fault's CONTEXT) will reach no handler of the system's.  A thread's
 * unhandled filter is called from the thread's first frame (the system's
 * thread start), which a fiber's stack does not hold: its last frame
 * returns to minicoro's dummy address.  So a fault there that no frame on
 * the fiber's stack handles ends the process with the fault's code and no
 * report (issue 247), unless the vectored handler reports it; this says
 * when: no frame from the fault up to the stack's top has an exception
 * handler (each frame unwound as the system's dispatcher unwinds it).
 * 0 elsewhere, on the host context, and when a frame has a handler. */
int ico_fiber_fault_unhandled(const void *context);

/* --- The pool ---------------------------------------------------------------- */

/* Reserves the pool at `base` exactly (NULL: anywhere) and gives the old
   reservation back, the new one taken first so the two never share an
   address. -1 while any slot is in use or when the address is taken. The
   first fiber reserves the pool at ICO_FIBER_POOL_BASE by itself; this is
   for the tests (a second pool elsewhere). */
int ico_fiber_pool_init_at(void *base_or_NULL);
/* The pool's first byte (reserving it at the pinned base on the first
   call); NULL when no memory could be reserved. */
void *ico_fiber_pool_base(void);
/* One slot's bytes (a multiple of 64 KB); the pool is
   ICO_FIBER_POOL_SLOTS of them. */
size_t ico_fiber_pool_slot_bytes(void);
/* 1 when the pool sits at ICO_FIBER_POOL_BASE. */
int ico_fiber_pool_pinned(void);
/* The fiber in a slot, NULL when the slot is free. */
IcoFiber *ico_fiber_in_slot(int slot);
/* The slot a fiber lives in, or -1 for a host fiber. */
int ico_fiber_slot(const IcoFiber *f);

/* --- Save states --------------------------------------------------------------
 * A suspended fiber is its slot's header page (the control block) and its
 * stack from the deepest word it ever held (a slot's stack starts zeroed;
 * the dead frames under the stack pointer are kept, since the game's code
 * reads them when it reads a local it never set), and at least from the
 * saved stack pointer minus 128 bytes (the System V red zone), to the
 * stack's top. Restored into the zeroed slot, so the stack is the saved one
 * byte for byte, into the same slot
 * of this process's pool, at the same offsets, with the addresses in it
 * moved: the saved return address (rip; lr and x30 on arm64) by the
 * MODULE delta, the stack pointer (rsp; sp) and the Windows TEB stack words
 * (stack_base, stack_limit, dealloc_stack) by the POOL delta, minicoro's
 * own pointers recomputed for the slot (and checked against the old value
 * plus its delta), then the conservative scan (ico_state_reloc_word) over
 * the other callee-saved registers (rbx, rbp, r12-r15, and rdi, rsi on
 * Windows; x19-x29 on arm64) and every 8-byte word of the restored stack,
 * which also rewrites the saving process's thread pointer and stack guard
 * to this process's (state_reloc.h, "The saving process's own values": the
 * protector's frames hold both).
 * The vector registers (xmm6-15, d8-15) are never touched. Host context
 * only (no fiber running). The asm backend on x86-64 and arm64 only: the
 * calls return -1 elsewhere. */
typedef struct IcoFiberImage {
    uint64_t slot_base; /* the slot's address in the saving process */
    uint32_t slot;
    uint32_t ctrl_bytes;  /* the header page */
    uint32_t stack_off;   /* the first saved stack byte's offset in the slot */
    uint32_t stack_bytes; /* from there to the stack's top */
    const void *ctrl;     /* the bytes; a save points into the live slot */
    const void *stack;
} IcoFiberImage;

/* Describes a suspended fiber's slot. No copy: out's pointers are the live
   slot's, valid until the fiber runs or is destroyed, so a caller copies
   them before either (and before any restore, which discards slots).
   Returns 0, or -1 for a free slot, a running or finished fiber, or a
   stack pointer outside the slot's stack. */
int ico_fiber_slot_save(int slot, IcoFiberImage *out);
/* The stack pointer an image's switch context holds (the saving process's
   address; the stack words below it are dead frames), or 0 when the image
   is not of this pool's layout. */
uint64_t ico_fiber_image_sp(const IcoFiberImage *img);
/* The bytes of an image's control page that a restore rewrites whatever
   they held: the switch context's back_ctx (the resumer's registers, zeroed
   by ico_fiber_slot_restore and written by the next resume), at *off for *n
   bytes: 0, or -1 when the image is not of this pool's layout. */
int ico_fiber_image_rewritten(const IcoFiberImage *img, size_t *off, size_t *n);
/* arm64: the offset in an image's control page of the switch's saved
   registers (minicoro's _mco_ctxbuf: x19-x30, sp, lr, d8-d15, 22 words;
   state_frames.h): 0 and *off, or -1 on another architecture or when the
   image is not of this pool's layout. */
int ico_fiber_image_regs(const IcoFiberImage *img, size_t *off);
/* their size (22 words; fiber.c asserts it against _mco_ctxbuf) */
#define ICO_FIBER_IMAGE_REGS_BYTES 176u
/* Commits the free slot `slot` and puts `in` back into it, moved by `r`
   (above): in->slot must be `slot`, the layout this build's, r's POOL
   range the saving process's pool (in->slot_base inside it, even when the
   pool did not move) and its delta the one that takes in->slot_base to the
   slot's address now; r's MODULE range, when not empty, must cover the
   saving program's code (the return addresses are checked against it).
   A translation with places for the slot (state_reloc.h IcoStateXlate
   fiber_place: page words resolved by where they are held) has each place
   checked to hold its old word, left out of the scan and set to its own
   value.
   Returns 0 with the fiber suspended where it was saved
   (ico_fiber_in_slot gives it), or -1 with the slot free again and nothing
   else changed. */
int ico_fiber_slot_restore(int slot, const IcoFiberImage *in, const IcoStateReloc *r);
/* The stack guard of the process that saved the n images, for a state whose
   record has none (arm64 Linux before v0.12.9: saved by a program with
   guarded frames that did not say so).  Every suspended fiber here holds
   guard_now where a guarded frame keeps it; the saving process's fiber of
   the same slot, paused in the same call, holds its own guard at the same
   offset from the slot's start.  A word counts once a slot, in live frames
   of both only, and not when its upper 16 bits are 0 (an address, a small
   number).  Returns how many slots hold the word found and *old, or 0 when
   fewer than ICO_FIBER_GUARD_SLOTS do or another word comes near it (the
   caller refuses the exact resume).  Not on Android, whose states carry
   the record. */
#define ICO_FIBER_GUARD_SLOTS 3
int ico_fiber_guard_find(const IcoFiberImage *saved, int n, uint64_t guard_now, uint64_t *old);
/* Drops a slot's fiber without running anything of it (a load replaces
   every live fiber): decommits the slot and frees it. No-op on a free
   slot. */
void ico_fiber_slot_discard(int slot);

#endif /* ICO_PLATFORM_FIBER_H */

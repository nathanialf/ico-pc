/*
 * port/platform/state_frames.h
 *
 * A paused fiber's frames, read from its saved bytes, for a save state of
 * another build (state_xbuild.h: an arm64 page word whose ADRPs make two
 * pages in the loading build is resolved by WHERE it is held, not by its
 * value).  Everything here is arm64 and pure: it reads the loading build's
 * copy of each function (the same instructions as the saving build's, its
 * code hash compared: code_hash.h, rules 3, so every register, frame offset
 * and branch inside the function is the saving build's) and the saved
 * stack bytes, never the running program's own state.
 *
 * One function (IcoFrameFn).  Its frame must be set up by the run of words
 * at its entry, before the first branch or call (the frame setup): stores
 * through sp of x19-x28, of d8-d15 and of the frame record (x29, x30; x29
 * set to its address by `add x29, sp, #imm`), and moves of sp by an
 * immediate.  Then:
 *   - the record is there and x29 points at it, the frame is a multiple of
 *     16 bytes (ICO_FR_RECORD, ICO_FR_ALIGN); no word signs the return
 *     address (ICO_FR_PAC: its saved x30 would not be an address);
 *   - every x19-x28 any word of it may write (code_hash.h
 *     ico_code_a64_writes, which over-claims and misses none) is saved by
 *     the setup, and before the function writes it (ICO_FR_UNSAVED,
 *     ICO_FR_EARLY): so each save slot holds the caller's register;
 *   - the stack pointer is followed over the function's own branches (B,
 *     B.cond, CBZ, TBZ inside it; a BR with the frame set is a jump table
 *     and leads to every word after the setup, one with the frame popped a
 *     tail call; any other is refused): after the setup sp only moves up
 *     (an epilogue; a move down is a frame set up away from the entry,
 *     shrink-wrapping, ICO_FR_SHRINK), never by a register (alloca,
 *     ICO_FR_SP), and two paths into one word agree (ICO_FR_SPJOIN);
 *   - no store after the setup through sp or x29 at a known offset covers
 *     the record or a save slot (ICO_FR_SAVEOVER), and every word is one
 *     the decoder knows (ICO_FR_UNKNOWN).
 *
 * Unwinding (ico_frames_unwind).  minicoro's switch saves x19-x30, sp and
 * the return address (lr) before it writes anything (minicoro.h
 * _mco_switch), so the saved registers are frame 0's at its paused call.
 * From frame 0 (lr, sp, x29) each frame's function is the one its return
 * address lies in (the caller's lookup: a function the record names whose
 * code hashes alike here), the return address follows a BL or BLR, the
 * stack pointer there is the frame's (its size above it is the frame's
 * canonical frame address, CFA), x29 is CFA less the record's offset, and
 * the record gives the caller's return address and x29; the caller's sp is
 * this frame's CFA (frames are contiguous: a function that tail-calls,
 * such as iosThreadSleep, SleepThread or fiber_main, has popped its frame
 * before its branch and leaves none).  The chain ends at the frame whose
 * saved return address is minicoro's dummy (0xdeaddeaddeaddead, set by
 * _mco_makectx and moved into x30 by _mco_wrap_main), whose CFA is the
 * stack's top and whose saved x29 is 0: _mco_main's.  Any other end, or
 * more than ICO_FRAMES_MAX frames, refuses.
 *
 * A register's sources (ico_frames_reg_sources): the definitions of
 * x<reg> that reach a word, by the function's own predecessors: an ADRP
 * of it (ICO_SRC_ADRP); a MOV Xd, Xm or an ADD Xd, Xn, #0 is followed to
 * its source; reaching the entry is ICO_SRC_ENTRY for x19-x28 (the
 * caller's register: AAPCS64 makes a call keep them, and a function that
 * does not write one leaves the caller's value in it, a tail-calling
 * function included, since it restored them before its branch) and
 * FOREIGN for any other (an argument); a 32-bit write is excluded and
 * counted (its value is below 4 GB, which an image address never is:
 * state_xbuild.c refuses a word below 4 GB when one was), a copy of xzr
 * excluded uncounted (0 is no page);
 * every other write is FOREIGN (a 64-bit load, a call's result, an ADD of
 * an offset, a frame address, anything else).  A call does not write
 * x19-x28.
 *
 * A dead frame word (ico_frames_slot_dead): no instruction of the
 * function can read it (what other functions may read is the form's:
 * state_xbuild.c asks slot_dead and ico_frames_quiet_after).  Its frame's
 * address never leaves the function's own loads and stores through sp and
 * x29: a register made from sp or x29 (MOV, ADD/SUB #imm), or loaded from
 * the frame record's x29 slot (the caller's frame pointer), may only be
 * compared (CMP, CMN, TST, CCMP) or copied, never stored, used as a base,
 * handed to a call in any of x0-x28 (a callee may read every register it
 * is handed, not only its arguments), to a branch out or a return in
 * x0-x8, or read otherwise; and no load through sp or x29 at a known
 * offset covers its 8 bytes, and none at an unknown one exists.  Its
 * callers hold no pointer to it either (C has none to a callee's frame).
 * A branch that leaves the function with its frame set (a cold part that
 * comes back: no path through it would be seen) is refused (ICO_FR_OUT),
 * and so is a write of x29 after the setup other than its reload from the
 * record's slot (ICO_FR_FP).
 *
 * tools/code_hash_a64.py has the function analysis in Python (FrFn,
 * fr_sources, fr_slot_dead); the corpus' frame, sources and dead lines
 * keep the two alike (code_hash_corpus_test).
 */
#ifndef ICO_PLATFORM_STATE_FRAMES_H
#define ICO_PLATFORM_STATE_FRAMES_H

#include <stddef.h>
#include <stdint.h>

#define ICO_FRAMES_MAX 64
/* minicoro's arm64 context (_mco_ctxbuf): x19-x30, sp, lr, d8-d15 */
#define ICO_FRAMES_CTX_WORDS 22

enum {
    ICO_FRC_X19 = 0,
    ICO_FRC_X29 = 10,
    ICO_FRC_X30 = 11,
    ICO_FRC_SP = 12,
    ICO_FRC_LR = 13,
    ICO_FRC_D8 = 14
};

#define ICO_FRAMES_DUMMY_RA 0xDEADDEADDEADDEADull

/* why a function's frame cannot be followed */
enum {
    ICO_FR_OK = 0,
    ICO_FR_UNKNOWN,  /* a word the decoder does not know */
    ICO_FR_PAC,      /* it signs its return address */
    ICO_FR_RECORD,   /* no frame record with x29 at it set up at its entry */
    ICO_FR_UNSAVED,  /* it writes one of x19-x28 that it does not save */
    ICO_FR_EARLY,    /* it writes one of x19-x28 before it saves it */
    ICO_FR_SP,       /* it moves sp some other way (by a register: alloca) */
    ICO_FR_SHRINK,   /* it sets up (more of) its frame away from its entry */
    ICO_FR_SPJOIN,   /* sp differs between two paths, or a branch by register is unclear */
    ICO_FR_SAVEOVER, /* a store covers its frame record or a save slot */
    ICO_FR_FP, /* x29 set other than from sp at its entry, or written after it but by a reload of its record */
    ICO_FR_ALIGN,   /* its frame is empty or not a multiple of 16 bytes */
    ICO_FR_OUT,     /* a branch leaves it with its frame set (a cold part, not a tail call) */
    ICO_FR_CALLPOP, /* a call made with its frame not at its size (popped) */
    ICO_FR_SETUPST, /* a setup word stores a register that is not the save or record it sets up */
    ICO_FR_UNREACHED, /* a word its branches do not reach (a C++ landing pad, entered by the unwinder) */
    ICO_FR_NOMEM
};

/* the error's words for a log line */
const char *ico_frames_err_text(int err);

typedef struct IcoFrameSetup {
    uint32_t size;     /* CFA - sp after the setup */
    uint32_t fp;       /* CFA - x29 */
    uint32_t rec;      /* CFA - the record (x29 there, x30 above it) */
    uint32_t save[10]; /* x19-x28: CFA - its save slot, 0 not saved */
    uint32_t dsaved;   /* d8-d15 saved (bits 0-7) */
    uint32_t end;      /* the setup's words: [0, end) */
} IcoFrameSetup;

/* One function's analysis (above).  ws must stay valid while it is used. */
typedef struct IcoFrameFn {
    const uint32_t *ws;
    size_t n; /* the words up to the last that is not padding (zero, NOP) */
    int err;  /* ICO_FR_*: the function cannot be followed (at: the word) */
    size_t at;
    IcoFrameSetup su;
    int32_t *state;           /* per word: CFA - sp before it, -1 not reached */
    uint8_t *is_setup;        /* per word: a word of the setup */
    uint32_t *succ_at, *succ; /* successors: succ[succ_at[j] .. succ_at[j + 1]) */
    uint32_t *pred_at, *pred;
    /* ico_frames_slot_dead's facts, made on its first call */
    int reads_made, escapes, every;
    size_t n_reads;
    int32_t *reads; /* pairs: CFA - first byte, width */
} IcoFrameFn;

/* 0, or -1 (no memory, f->err ICO_FR_NOMEM); the verdict is f->err. */
int ico_frames_fn_init(IcoFrameFn *f, const uint32_t *ws, size_t words);
void ico_frames_fn_free(IcoFrameFn *f);

enum { ICO_SRC_ADRP = 1, ICO_SRC_ENTRY, ICO_SRC_FOREIGN };

/* a FOREIGN source's kind (IcoRegSrc.x) */
enum { ICO_SRC_LOAD = 1, ICO_SRC_CALL, ICO_SRC_ARG, ICO_SRC_FRAME, ICO_SRC_ADD, ICO_SRC_OTHER };

typedef struct IcoRegSrc {
    uint8_t kind; /* ICO_SRC_* */
    uint8_t x;    /* ENTRY: the register at the entry; FOREIGN: ICO_SRC_LOAD... */
    uint32_t at;  /* ADRP: its word; FOREIGN: the writing word (0 for an argument) */
} IcoRegSrc;

/* x<reg>'s sources at word k (before it runs), sorted by (kind, at, x),
   distinct: their count (at most cap written; a larger count says how many
   there are), -1 when f cannot be followed or no memory.  *excluded (not
   NULL): the words whose write cannot be a page (a 32-bit write, a copy of
   xzr). */
int ico_frames_reg_sources(const IcoFrameFn *f, size_t k, unsigned reg, IcoRegSrc *out, size_t cap,
                           unsigned *excluded);

/* The form a function must have for a word of its frame, or of its caller's
   frame, to be left as it was (state_xbuild.c): from word k + 1 (its paused
   call's return) on, every word it can reach is one of these, checked word
   by word, the first other one refusing:
     1. NOP or BTI;
     2. a B, B.cond, CBZ or TBZ to a word inside the function;
     3. RET, with sp back at the CFA and x29 and x30 reloaded from the
        frame record on every path to it (so the caller resumes with the sp,
        x29 and return address it paused with);
     4. a load or store with an immediate offset through sp, or through x29
        (never after x29's reload: ico_frames_fn_init refuses that), whose
        bytes lie inside the frame as it is set at that word (between sp and
        the CFA), moving sp only up (an epilogue's pop);
     5. data processing (immediate, register, SIMD and floating point) that
        neither reads nor writes sp or x29, or an ADD/SUB of sp from sp or
        x29 that moves sp up (the epilogue);
   and the function's frame address never leaves it (no register made from
   sp or x29, or loaded from its frame record's x29, is stored, passed or
   used as a base; no access of its frame at an offset not known).
   Everything else refuses: a call (BL, BLR), a branch out of the function
   (a tail call), BR, an exception or system word, a PAC hint, an
   exclusive, ordered or atomic access, an access of the stack outside the
   frame, and any load or store through a register other than sp and x29
   (whatever that register holds: a frame pointer loaded from a record, a
   frame address kept in x19-x28 by a caller, minicoro's x10, which holds
   the stack pointer after the switch, or a pointer read from memory that
   an earlier function may have made from its own frame).  So once resumed
   the function runs only its own code and touches memory only inside its
   own frame.  1 when it has the form (*at 0), 0 (*at the first word that
   is not), -1 no memory.  tools/code_hash_a64.py fr_quiet_after. */
int ico_frames_quiet_after(IcoFrameFn *f, size_t k, size_t *at);

/* the frame word at CFA - off is dead (above): 1, 0, or -1 (no memory).
   Only the function's own reads: its callee's are ico_frames_reads_above's. */
int ico_frames_slot_dead(IcoFrameFn *f, uint32_t off);

/* the function may read the 8 bytes at CFA + at (at >= 0: its caller's
   frame, where AAPCS64 passes the arguments after the eighth and large
   by-value ones, and Apple every variadic one): 1 when its frame's address
   leaves it, a load of its frame lies at an offset not known, or a load
   through sp or x29 covers them; 0; -1 (no memory) */
int ico_frames_reads_above(IcoFrameFn *f, uint32_t at);

/* a word of the function after its setup may store into the frame word at
   CFA - off: a store through sp or x29 at a known offset covering it, or any
   other access through sp or x29 (its offset not known): 1, else 0 (also
   0 for a function that cannot be followed: ask f->err first).  What its
   callees may read as their stack arguments. */
int ico_frames_slot_stored(const IcoFrameFn *f, uint32_t off);

/* a tail call of the function: a reached branch out of it with its frame
   popped (sp at its CFA) */
typedef struct IcoFrameTail {
    uint32_t at;  /* the word */
    uint8_t kind; /* 1: B, B.cond, CBZ or TBZ out of it; 2: BR (target not known) */
    int32_t disp; /* kind 1: the target's offset from the word, in words */
} IcoFrameTail;

/* the function's tail calls in word order: their count (at most cap
   written), -1 when it cannot be followed */
int ico_frames_tail_calls(const IcoFrameFn *f, IcoFrameTail *out, size_t cap);

/* --- unwinding ---------------------------------------------------------------- */

/* The function a saved return address lies in, as the caller knows it: 1
   with *fn (its analysis, the caller's to keep), *start (its start in the
   saving build) and *name, or 0 when no function the record names alike
   holds it. */
typedef int (*IcoFrameLookup)(void *user, uint64_t ra, IcoFrameFn **fn, uint64_t *start,
                              const char **name);

typedef struct IcoFrame {
    IcoFrameFn *fn;
    uint64_t start; /* the function's start in the saving build */
    const char *name;
    uint64_t ra;  /* the return address into it */
    uint64_t sp;  /* its stack pointer at the paused call (saving process) */
    uint64_t cfa; /* sp + its frame's size */
    size_t call;  /* the paused call's word */
} IcoFrame;

typedef struct IcoFrameStack {
    const uint64_t *regs;       /* ICO_FRAMES_CTX_WORDS saved words */
    const unsigned char *stack; /* the saved stack bytes, of addresses [lo, hi) */
    uint64_t lo, hi;            /* hi: the stack's top */
} IcoFrameStack;

/* 0 and out[0 .. *n) from frame 0 (the switch's caller) to _mco_main's,
   or -1 with why. */
int ico_frames_unwind(const IcoFrameStack *st, IcoFrameLookup look, void *user, IcoFrame *out,
                      size_t cap, size_t *n, char *why, size_t why_n);

#endif /* ICO_PLATFORM_STATE_FRAMES_H */

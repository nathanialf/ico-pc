/*
 * port/platform/state_xbuild.h
 *
 * Save states that cross versions: the state's "syms" section, written at
 * every save, read when a state of another build is loaded.
 *
 * One build's state holds host addresses into that build's program: return
 * addresses and the callee-saved registers of every suspended fiber,
 * function pointers in the game's memory and the port's blocks, pointers
 * to the game's globals, the port's blocks and the program's constant
 * strings.  The same build moves them all by one delta (state_reloc.h).  A
 * later build has its functions and variables elsewhere, so each word is
 * translated by WHAT it points into, which the save records:
 *
 *   units   a word inside the code: the unit holding it (state_syms.h) by
 *           name, ordinal, old start, size and code hash (code_hash.h),
 *           with what pointed into it: a POSITION (a return address, any
 *           word past the unit's start: the unit must hash alike in the
 *           later build, or the frame would resume in other code) or only
 *           its START (a function pointer: the unit must exist, and when its
 *           name is not unique it must also hash alike).  Words in the dead
 *           part of a fiber's stack (below its saved stack pointer less the
 *           128-byte red zone) are SOFT: translated when the unit is still
 *           there and alike, left as they were otherwise, never a refusal.
 *   game    a word inside the game's data or bss range: moved with its
 *           range, valid when the game data layout hash (state_syms.h) is
 *           the same.
 *   blocks  a word inside a registered block (state_registry.h): moved with
 *           the block, matched by name.  Every block's name, size, flags,
 *           old address and offset in its packed section are recorded, so a
 *           later build maps the reg and audio sections by name (the order
 *           may differ); a block missing on either side or of another size
 *           refuses the state.
 *   data    a word inside a named data symbol whose name is unique: by name,
 *           old start and size (exact when the file gave it); in data that
 *           is read-only once loaded (read-only data, .data.rel.ro*,
 *           .rodata*, .rdata*) also one whose name repeats (two statics of
 *           one name in files of one name, a compiler's private table the
 *           symbol file names by its section, "<file>:.Lswitch.table.<fn>"):
 *           by name and ordinal, its exact size and the XXH3-64 of its bytes
 *           with every word that lies in the image masked (XD_MASKED: a
 *           relocated pointer differs in every build and run, its place in
 *           the object does not).  A symbol the
 *           file gave no size (a GNU ld map names globals only) spans to
 *           the next item, so a word past it may point at a static of the
 *           same object: its input section's size and the symbol's offset
 *           in it are recorded and must be the same in the later build.
 *   points  any other word: when it equals one of the game data's values at
 *           start-up (an initialised pointer of a game table, a string or a
 *           function the game copied from one), the offset of that value,
 *           taken in the later build from its own start-up values; else,
 *           when it points into read-only data, its WINDOW: bytes around it
 *           and its offset in them, found again in the later build's
 *           read-only data (format 3; below).
 *
 * The code and the read-only data are where the symbol file's sections say
 * (ico_xb_image, state_syms.h's code range), not where the loader's segment
 * flags put them: Android's library maps .rodata and its string literals
 * in its one executable segment (issue 217).  A word in the code is a
 * unit's or nothing's; a word in read-only data that no unique variable
 * holds goes on to the start-up values and the windows.
 *
 * A window.  A text (the bytes from the word to the first NUL inside the
 * read-only range, none of them a control character but tab, newline,
 * carriage return and escape: a C string literal in any encoding, EUC-JP,
 * UTF-8 or Korean included) starts as its whole content, any length; any
 * other word starts with the 8 bytes either side of it (only where the
 * image's upper half is above 1: under Windows' fixed base a float next to
 * the integer 1 lands in read-only data as well, and only a text of at
 * least one character is taken for an address there, as before; the rest
 * is kept as a number, ICO_XB_WHY_NUMBER).  The save grows the
 * window, doubling both ways inside its read-only range, until its bytes
 * occur exactly once in the saving image's read-only data, and records the
 * bytes whole while they fit the record's pool (ICO_XB_POOL_BYTES less the
 * room every point's prefix may need), else their length, XXH3-64 and first
 * ICO_XB_CONTENT bytes.  A load finds every place in its own read-only data
 * that holds them (by the prefix and the hash for the second form): one
 * place translates the word to it plus the offset; none refuses ("the text
 * ... is missing here"), more than one refuses ("... is in more than one
 * place here"): a load never picks one.  The window holds the bytes before
 * the word too: the word may name an object starting at it or one ending at
 * it (C's end pointer), and only the same bytes on both sides here prove
 * one translation serves both.  The linker merges and orders the program's
 * anonymous constants (.rodata.cst8, .rodata.cst16) anew in every link, so
 * a word at the start of one (most likely a stale page value in a live
 * frame: 0x294000 in the owner's v0.11.15-rc6 state) finds no window in a
 * later build.  Only then a second attempt (the owner's choice, by
 * content, NOT proven): the window's bytes from the word on (at least 8)
 * found exactly once in this build's read-only data place the word there,
 * when they are not one repeated byte (fill: zeros, 0xff, padding, whose
 * place says nothing of an object) and the word is no page word of the
 * record (a page an ADRP of a function with a live frame makes: the page
 * rule decides those, never this).  Each such placement is counted and
 * logged (IcoXbVerdict.fwd); an 8-byte coincidence could misplace a live
 * pointer, which would show as wrong behaviour after the resume.  Else the
 * refusal says where the save found the word and whether its bytes from the
 * word on lie here once (or twice).  The points do not stop at the first
 * that blocks: every one is counted and named (IcoXbVerdict.more).
 *
 * Page words (arm64).  clang keeps an ADRP's page address in a
 * callee-saved register across calls and adds a variable's offset in its
 * page (the next instruction's low 12 bits) to it; a suspended fiber's saved
 * registers and live stack hold several.  The later build's code adds its
 * own offsets, so the word must become the page the later build's ADRP
 * makes, which a range's or a symbol's move does not give.  C forms a page
 * address no other way, and a callee-saved register's value was set by a
 * function still on that fiber's stack (a returned function restored it),
 * so the save takes, per fiber (ico_xb_frames), the units its return
 * addresses lie in (positions: the code hash, code_hash.h, requires them
 * alike, ADRP immediates and the low 12 bits after them masked, so every
 * instruction keeps its offset) and decodes their ADRPs: each one whose page
 * is a page-aligned word of that fiber outside the code is a PRODUCER
 * (unit, offset, page).  The load decodes the same offsets in its units:
 * the producers of one word on one fiber must make one page, which the word
 * becomes ("... which ADRPs in f+0x.. and g+0x.. make: here they make two
 * pages ..." refuses otherwise: no frame tells which one set the register
 * without unwinding).  A page-aligned word with no producer on its fiber is
 * an ordinary address (in the owner's state: an element of texTable and of
 * stageAnimTable, sgHeadContext's start), named by the ordinary rules and
 * not recorded as a page word.  A word that
 * is also an ordinary address (seen outside the fibers' frames, or a symbol,
 * block or start-up value starts at it) keeps both readings and must get
 * the same from both.  Every reading of one word must agree.  Bounds
 * ICO_XB_MAX_PAGES words, ICO_XB_MAX_PRODS producers (more pins the state:
 * ICO_XB_OVERFLOW).  Other architectures record none.
 *
 * By where it is held (a load given the fibers' saved bytes, IcoXbNow
 * .fibers).  Where a word's producers make two pages here and neither
 * agreement nor the saving version's table settles it, each place on its
 * fiber that holds the word is resolved by itself: the fiber's frames are
 * unwound from its saved registers (state_frames.h) and each place is a
 * register of one frame at its paused call: the switch's saved xN is frame
 * 0's xN; the save slot frame i's setup gave xN holds frame i+1's xN (its
 * caller's, at the call that is still running).  That register's sources
 * at the call (state_frames.h ico_frames_reg_sources) decide it: an ADRP
 * the record names for this page on this fiber is a candidate (its page
 * here); one it names only for other pages cannot have made this one and
 * is passed over; one it does not name refuses (the save's and the load's
 * readings would differ); the function's entry, for x19-x28, hands the
 * place to the caller's same register (AAPCS64: a function that does not
 * write a callee-saved register leaves the caller's value in it), and at
 * the last frame (_mco_main's: minicoro's starting registers, no page)
 * refuses; anything else (a 64-bit load, a call's result, an argument, an
 * ADD of an offset, a frame address, any other write) refuses.  32-bit
 * writes are passed over (the word is above 4 GB).  The place resolves to
 * its candidates' one page here, or refuses when they make two.  A stack
 * word below frame 0's sp is left as it is (no frame's); any other place
 * refuses (a frame record, any other word of a frame: a local, a spill,
 * padding or an outgoing argument, d8-d15 or another word of the control
 * page).  A word that is also an ordinary address must get the same at
 * every place.  Every place resolved, the word is set place by place at
 * the restore (state_reloc.h IcoStatePlace) and the same value at any
 * other place of that fiber has no translation (a miss: refused live).
 *
 * A word only these confirm is translated.  A word in the code that no
 * unit holds, or in the image that nothing above names, is confirmed by
 * nothing (ICO_XB_UNNAMED, counted, the first one recorded, and in format
 * 3 the first ICO_XB_LIST of them with where they were found, their
 * section and their nearest symbol, ico_xb_where).  Where the
 * saving image's addresses have an upper half of 0 or 1 such words are
 * ordinary data (under Windows' fixed base 0x140000000 any float from 2.0
 * to about 572 followed by the integer 1 lies in the image), so they are
 * kept as the numbers they are: the load has no span or point for them.
 * Above that (Android's library at a randomised 64-bit base) no float
 * next to a small integer reaches the image, so such a word is an address
 * the table does not name and the state is refused, pinned to its build.
 * A word in a section of the unwinder's tables (ico_xb_plain_section) is
 * not counted here: no pointer aims there, so the record keeps it as the
 * number it is (a plain point) and a load leaves it as it is.
 * A state is pinned to its
 * build by more references than the bounds (ICO_XB_OVERFLOW), a saving
 * build without a symbol file (no ICO_XB_TABLE) and a program image below
 * 4 GB (ICO_XB_LOW_IMAGE: there a program address cannot be told from a
 * number, such as the PS2 addresses the game keeps, which then land on
 * named code and data too, so translating every word that looks like one
 * is not safe).  The same build never reads this section: its build id
 * pins the one-delta path.
 *
 * The section (little-endian): a 64-byte header (80 in version 3: the
 * pool's size and the list's count after it), then the units (48 bytes
 * each), data (48; 40 in a version 1 record, without the input section),
 * points (48; 64 in version 3, a window's length, offset, hash, pool place
 * and nearest symbol, and since rules 3 where the save found the word: its
 * region's name at 44 and its address at 56, zeros before; from v0.12.6 a
 * plain point, kind 4, holds the word, its section's name at 40 and where
 * it was found: a build before v0.12.6 refuses the record for a point of
 * another kind) and blocks (40) records, in version 3 the list of
 * words nothing names (40 each), then the names, and in version 3 the pool
 * of the windows' bytes.  The header's word at 60 counts the words nothing
 * names (0 in a record from before it was counted).  Versions 1 and 2 are
 * read as they were written (a version 2 text point holds at most 24
 * bytes, found at the first place that holds them).
 */
#ifndef ICO_PLATFORM_STATE_XBUILD_H
#define ICO_PLATFORM_STATE_XBUILD_H

#include <stddef.h>
#include <stdint.h>

#include "state_legacy.h"
#include "state_reloc.h"
#include "state_syms.h"

#define ICO_XB_MAGIC 0x534D5953u /* "SYMS" */
#define ICO_XB_VERSION 3         /* 1 and 2 are read too (above) */
#define ICO_XB_MAX_UNITS 16384
#define ICO_XB_MAX_DATA 4096
#define ICO_XB_MAX_POINTS 4096
#define ICO_XB_MAX_BLOCKS 128
#define ICO_XB_MAX_VALUES 262144 /* distinct words looked at (a power of two) */
#define ICO_XB_MAX_SEARCHES 512  /* content points found again at a load */
#define ICO_XB_CONTENT 24 /* a version 2 text point's bytes; a version 3 hashed window's prefix */
#define ICO_XB_LIST 16    /* words nothing names, listed with where they are */
#define ICO_XB_MAX_PAGES 4096        /* arm64 page words (ADRP's) a state holds */
#define ICO_XB_MAX_PRODS 16384       /* the ADRPs that make them */
#define ICO_XB_POOL_BYTES (4u << 20) /* the windows' bytes at most */
/* the section's size at most (a load's bound before it inflates it): the
   records, 4 MB of names and the pool */
#define ICO_XB_MAX_BYTES                                                                           \
    (80u + ICO_XB_MAX_UNITS * 48u + ICO_XB_MAX_DATA * 48u + ICO_XB_MAX_POINTS * 64u +              \
     ICO_XB_MAX_BLOCKS * 40u + ICO_XB_LIST * 40u + ICO_XB_MAX_PAGES * 16u +                        \
     ICO_XB_MAX_PRODS * 24u + (4u << 20) + ICO_XB_POOL_BYTES)

/* the header's flags */
#define ICO_XB_TABLE 1u     /* the saving build had a symbol table */
#define ICO_XB_OVERFLOW 2u  /* more references than the bounds */
#define ICO_XB_UNNAMED 4u   /* words nothing in the table names: kept as numbers */
#define ICO_XB_LOW_IMAGE 8u /* the saving program's image lies below 4 GB */
#define ICO_XB_PAGES 16u    /* arm64: the fibers' page words were recorded (state_xbuild.c) */
/* arm64: the producers are only the ADRPs whose page a paused thread can
   hold, judged on the saving build's own words (code_hash.h
   ico_code_a64_page_carried) */
#define ICO_XB_CARRIED 32u

/* why a word is named by nothing (IcoXbUnnamed.reason) */
enum {
    ICO_XB_WHY_CODE = 1, /* in the code, in no unit */
    ICO_XB_WHY_DATA,     /* in writable data no block or unique variable holds */
    ICO_XB_WHY_READONLY, /* in read-only data whose window is not unique even whole */
    ICO_XB_WHY_IMAGE,    /* in the image outside every section the file names */
    ICO_XB_WHY_NUMBER,   /* in read-only data, no text (or ""), under an upper half of 0 or 1 */
    ICO_XB_WHY_NOBYTES,  /* in read-only data the version's legacy table keeps no bytes of */
    ICO_XB_WHY_NOHASH,   /* a function with a thread inside whose code hash its record lacks */
    ICO_XB_WHY_PAGE      /* a page a frame's ADRP of a target this build cannot place may make */
};

/* A word named by nothing, as the save found it. */
typedef struct IcoXbUnnamed {
    uint64_t word;
    uint64_t at;      /* where it was found (its address then; 0: not known) */
    uint64_t sym_off; /* word minus the nearest symbol's start */
    unsigned reason;  /* ICO_XB_WHY_* */
    char where[48];   /* what held it (ico_xb_where; "" not known) */
    char section[32]; /* the section holding the word ("" none named) */
    char sym[80];     /* the nearest symbol at or below it ("" none) */
} IcoXbUnnamed;

/* the reason's words for a log line */
const char *ico_xb_why_text(unsigned reason);

/* 1 when a section of this name holds only the unwinder's tables
   (.eh_frame, .eh_frame_hdr, .gcc_except_table): the compiler's call frame
   and exception data, which no C pointer of the game or the port aims into
   (only the unwinder reads them, from its own frames, during an unwind; no
   thread is paused inside one at a save).  A word that lies there is a
   number whose bytes happen to fall in the image's range: the text "proto"
   of a stage's name in the game's bss was 0x6f746f7270, in .eh_frame of
   the Android library mapped at 0x6f73342000 (v0.12.5).  The save keeps
   such a word as the number it is (a plain point, state_xbuild.c
   XP_PLAIN) and a load leaves it as it is; a record that left such words
   unnamed (up to v0.12.5) is read the same way when its list names each
   one in such a section (ico_xb_check). */
int ico_xb_plain_section(const char *name);

/* The image as the symbol table places it: [text_lo, text_hi) narrowed to
   the table's code range (state_syms.h) when the file names its code
   sections inside it, the rest of the loader's code range added as
   read-only data.  Unchanged without a table or code sections. */
void ico_xb_image(const IcoSymTab *t, IcoStateImage *im);

/* --- saving ------------------------------------------------------------------- */

/* A format 2 record of an earlier version read again (state_legacy.h): the
   save's rules run at the load against that version's program as its
   legacy table describes it.  IcoXbProc.tab is then that version's table
   (ico_legacy_symtab), image its ranges from the state's own record, game
   its game ranges, snap NULL. */
typedef struct IcoXbLegacy {
    const IcoLegacyTable *lt;
    uint64_t old_lo; /* the saving image's start */
    const void *v2;  /* the record the version saved: its units' code hashes */
    size_t v2_n;
    IcoSymTab *now_tab; /* this build's table: what the page words' ADRPs aim at */
    uint64_t now_game_lo[2], now_game_hi[2];
    /* this build's game data words at start-up (IcoXbProc.snap), or NULL:
       the version's are not in its state; each one that points into this
       image and that the version's table places back by name stands for
       the version's start-up word at the same offset (one layout) */
    const uint64_t *now_snap;
    size_t now_snap_words;
} IcoXbLegacy;

/* The saving process (this one, at a save). */
/* The windows worked out so far in this process (above): a save holds
   hundreds of words that need one, and neither the read-only data nor a
   word's window changes while the program runs, so each word is searched for
   once and its window kept for the next save.  The record's
   bytes are the same with and without it.  For one image (another one
   empties it); one record at a time may use it (state_host.c: the symbols
   lock). */
typedef struct IcoXbWindows IcoXbWindows;
IcoXbWindows *ico_xb_windows_create(void); /* NULL when no memory */
void ico_xb_windows_free(IcoXbWindows *k); /* NULL is fine */

typedef struct IcoXbProc {
    IcoSymTab *tab;      /* NULL: no symbol table (the section says so) */
    IcoStateImage image; /* ico_state_image_range (its read-only data holds the strings) */
    uint64_t game_lo[2], game_hi[2];
    const uint64_t *snap; /* the game data range's words at start-up, or NULL */
    size_t snap_words;
    int any_address; /* tests: a synthetic image below 4 GB is not ICO_XB_LOW_IMAGE */
    /* tests: the image start the number rule judges by (0: image.lo; a
       synthetic image on the heap stands for Windows' 0x140000000) */
    uint64_t judge_lo;
    const IcoXbLegacy *legacy; /* NULL, or the version whose record is read again */
    IcoXbWindows *kept;        /* NULL, or the windows kept between saves (not read by a
                                  legacy record) */
} IcoXbProc;

typedef struct IcoXbRefs IcoXbRefs;

/* NULL when no memory. */
IcoXbRefs *ico_xb_begin(const IcoXbProc *p);
/* The n bytes at p, a copy of what lies (or lay) at `addr`: every word at
   an 8-byte-aligned address that lies in the image; strict 0 for the dead
   part of a stack (above). */
void ico_xb_scan(IcoXbRefs *r, const void *p, size_t n, uint64_t addr, int strict);
void ico_xb_word(IcoXbRefs *r, uint64_t w, int strict);
/* What the next scans read (a block's name, "the arena", "fiber 5's
   stack"): kept with each word's first sighting for the list of words
   nothing names (at most 1024 such texts; later ones are not kept). */
void ico_xb_where(IcoXbRefs *r, const char *what);
/* The next scans read a suspended fiber's saved registers and live stack:
   `fiber` 1 and up names the fiber (state_host.c: its slot + 1), 0 ends
   them (the page words, above). */
void ico_xb_frames(IcoXbRefs *r, int fiber);
/* The next scans of the fiber (ico_xb_frames) read its control page outside
   its saved registers (1) or its registers and stack again (0; each
   ico_xb_frames call resets it): such a word is named and strict as any,
   but a unit's start there is a function pointer, never the return address
   of a call that does not return (plan_pages' rule for a frame's word). */
void ico_xb_frames_outside(IcoXbRefs *r, int outside);
/* A registered block: its name, size, flags, address now and offset in
   its packed section (reg or audio, by the AUDIO flag). */
void ico_xb_block(IcoXbRefs *r, const char *name, uint64_t size, unsigned flags, uint64_t addr,
                  uint64_t offset);

typedef struct IcoXbStats {
    unsigned units, positions, data, points, blocks, values;
    unsigned windows;     /* of the points: windows into read-only data */
    unsigned data_masked; /* of the data: of a repeated name, by ordinal and contents */
    unsigned pages;       /* arm64 page words recorded (one per word and fiber) */
    unsigned producers;   /* the ADRPs that make them */
    unsigned texts;       /* of the windows: texts */
    unsigned flags;
    unsigned left;          /* the words nothing names (ICO_XB_UNNAMED) */
    uint64_t first_unnamed; /* the first of them */
    unsigned listed;        /* the first ICO_XB_LIST of them */
    IcoXbUnnamed list[ICO_XB_LIST];
    int code_from; /* the table's code range from its sections (1) or the loader (0) */
    size_t bytes;
    /* of the windows: whole pieces of a merged constant pool (XW_PIECE in
       state_xbuild.c; the symbol file's "pool" lines) */
    unsigned pieces;
    /* words in the unwinder's tables kept as numbers (ico_xb_plain_section),
       the first of them and its section */
    unsigned plain;
    uint64_t first_plain;
    char plain_section[32];
    /* of the words whose window was needed: searched for in the read-only
       data now, and known from an earlier record (IcoXbProc.kept) */
    unsigned searched, known;
    unsigned passes; /* the times all of the read-only data was read for them */
} IcoXbStats;

/* The section's bytes (malloc'd, *n long) and what it holds.  0, or -1
   (no memory).  r is freed. */
int ico_xb_finish(IcoXbRefs *r, void **out, size_t *n, IcoXbStats *st);

/* An earlier version's format 2 record against that version's legacy
   table: 0, or -1 and why (the table is another version's: another layout
   hash, a unit the record names that the table does not hold at its place,
   or one whose code hash is not the table's for that function; the record
   is no format 2 arm64 one, or its rules are not verify_rules).  hash: the
   table's n_hash triples (state_legacy.h: offset from the image start, the
   hash under verify_rules (the record's own, 1), under the table's rules). */
int ico_xb_legacy_verify(const void *v2, size_t n, const IcoSymTab *old_tab, uint64_t old_lo,
                         const uint64_t *hash, size_t n_hash, int verify_rules, char *why,
                         size_t why_n);
/* Each block a record holds (any format): its name, size, flags, old
   address and offset in its packed section.  0, or -1 (damaged). */
typedef void (*IcoXbBlockFn)(void *user, const char *name, uint64_t size, unsigned flags,
                             uint64_t addr, uint64_t offset);
int ico_xb_record_blocks(const void *sec, size_t n, IcoXbBlockFn fn, void *user);

/* --- loading ------------------------------------------------------------------ */

/* A suspended fiber's saved bytes, as its state holds them (for page words
   resolved by where they are held; arm64). */
typedef struct IcoXbFiber {
    uint32_t slot;
    uint64_t slot_base; /* the slot's address in the saving process */
    const unsigned char *ctrl;
    uint32_t ctrl_bytes;
    uint32_t regs_off; /* the switch's saved registers in ctrl (fiber.h ico_fiber_image_regs) */
    uint32_t skip_off, skip_n;  /* ctrl's bytes a restore rewrites (ico_fiber_image_rewritten) */
    const unsigned char *stack; /* its bytes from slot_base + stack_off to the stack's top */
    uint32_t stack_off, stack_bytes;
} IcoXbFiber;

/* One region of a state's saved bytes as its file holds them (the arena,
   the game's data and bss, the registry's blocks, the model tables, the
   scheduler's table), for state_held.h.  Not the fibers' section: its dead
   stack would count as held (IcoXbNow.fibers gives the fibers). */
typedef struct IcoXbRegion {
    const char *name;
    const unsigned char *p;
    size_t n;
    /* 1: plain data no thread's frame or saved context lies in (the arena,
       the game's data and bss, the registered blocks, the model tables):
       a code word there is a value some code stored, never a return
       address a thread will take (state_held.h); 0: the scheduler's table,
       or not said.  The fibers' bytes are no region: IcoXbNow.fibers */
    int data;
} IcoXbRegion;

/* This process and the saving one's ranges (from the state's own record). */
typedef struct IcoXbNow {
    IcoSymTab *tab; /* NULL: no symbol table here */
    IcoStateImage image;
    uint64_t game_lo[2], game_hi[2];
    const uint64_t *snap;
    size_t snap_words;
    int n_blocks; /* this build's registry, in its order */
    const char *const *block_name;
    const uint64_t *block_size;
    const unsigned *block_flags;
    const uint64_t *block_addr;
    uint64_t old_game_lo[2], old_game_hi[2]; /* the saving process's game ranges */
    /* the saving process's image start (0: not known, the first word
       nothing names stands for it) */
    uint64_t old_image_lo;
    /* a format 3 record of earlier code hash rules (an Android version
       before this build's rules): its build's legacy table's hashes
       (state_legacy.h IcoLegacyTable.hash, n_xlate triples: offset from the
       image start, the hash under xlate_rules, under the current rules), or
       NULL.  When every function of the record has its row there with the
       record's own hash (so the table is the saving build's), the check
       compares the table's current-rules hash with this build's; else the
       record's rules with this build's code, as without it. */
    const uint64_t *xlate;
    size_t n_xlate;
    int xlate_rules;
    const char *xlate_name; /* the table's name, for the log */
    /* the saving version's legacy table when it judges its ADRPs (its
       carry.z: IcoLegacyTable.carry), or NULL: for a page word whose
       producers make two pages here (a record without ICO_XB_CARRIED) */
    const IcoLegacyTable *carry_lt;
    /* the saving version's own functions, for a changed one of a repeated
       name whose start alone the state holds (ICO_XB_NAMESAKE_RULE): its
       legacy table's symbol table placed at its image (old_image_lo) and
       that table's hashes (n_old_hash triples as in xlate, the third under
       the current rules), or NULL: such a function is then refused with
       IcoXbVerdict.want_namesakes set, and the caller gives them and checks
       again */
    const IcoSymTab *old_tab;
    const uint64_t *old_hash;
    size_t n_old_hash;
    /* per old_hash row, whether a paused thread can sit in that function
       (IcoLegacyTable.holds, ICO_XB_STALE_RULE); NULL when the table does
       not say */
    const uint8_t *old_holds;
    /* the caller looked for the saving version's legacy table and there is
       none: nothing is asked for again */
    int no_table;
    /* the fibers' saved bytes (NULL: not read; a check that needs them says
       so, IcoXbVerdict.want_fibers) */
    const IcoXbFiber *fibers;
    size_t n_fibers;
    /* every other region of the state's saved bytes (NULL: not read; a check
       that needs them says so, IcoXbVerdict.want_regions): a function that
       differs here and that the record names as one a word points inside is
       settled by them (state_held.h) */
    const IcoXbRegion *regions;
    size_t n_regions;
    /* the state is Android's (a state loads only on its own platform:
       state_host.c sets it from this build's tag).  Two readings are its
       alone, the owner's choice for his Android states and the only code
       they were measured on: a read-only word placed by its forward bytes,
       and a page word resolved by where it is held (Linux arm64's GCC
       splits functions into cold parts; Apple passes variadic arguments on
       the stack and keeps a red zone) */
    int android;
    /* the saving build's merged strings (its legacy table's "strings"
       lines, state_legacy.h ico_legacy_strings): n_old_str ranges
       [old_str_lo[i], old_str_hi[i]) as offsets from its image start
       (old_image_lo); 0 when its table records none or it has no table.
       A text window inside one is found by its literal alone
       (ICO_XB_LITERAL_RULE) */
    const uint64_t *old_str_lo;
    const uint64_t *old_str_hi;
    int n_old_str;
    /* the saving build's compiler-private read-only objects (its legacy
       table's locals.z, state_legacy.h ico_legacy_locals), in address order,
       offsets from old_image_lo; none when its table records none or it has
       no table.  A window word inside one is found by the object alone
       (ICO_XB_LOCAL_RULE) */
    const IcoLegacyLocal *old_local;
    size_t n_old_local;
} IcoXbNow;

/* what blocks a state (the first blocker found) */
enum {
    ICO_XB_OK = 0,
    ICO_XB_CODE,   /* a function a frame sits in (or a pointer needs) changed or is gone */
    ICO_XB_DATA,   /* the game data layout, a variable or a start-up value changed */
    ICO_XB_BLOCKS, /* a registered block is missing, new or of another size */
    ICO_XB_PINNED, /* nothing to translate with: the state loads only into its own build */
    ICO_XB_BAD     /* the section is damaged */
};

/* a read-only word placed by its forward bytes alone (ico_xb_check: its
   two-sided window found nowhere here; not proven, logged) */
#define ICO_XB_FORWARD_LOG 16

typedef struct IcoXbForward {
    uint64_t old, now; /* the word in the saving build, its place here */
    char old_sym[48];  /* the symbol nearest at or below old there ("" none) */
    uint64_t old_off;  /* old minus that symbol */
    char now_sym[48];  /* the same here */
    uint64_t now_off;
    char where[48];         /* where the save found the word ("" not recorded) */
    uint64_t where_at;      /* the word's address there */
    unsigned char bytes[8]; /* the first forward bytes (n_bytes of them shown) */
    unsigned n_bytes;       /* how many forward bytes matched in all */
    /* how many places here hold those bytes: 1, or more when the one taken
       is the only one with the saving build's neighbour (the read-only item
       old_sym nearest below it here too, one of that name, and the place
       inside no named item, as the record's window says it lay there) */
    unsigned places;
} IcoXbForward;

/* a page word whose producers make two pages here, taken from the ones
   whose page a paused thread can hold by the saving version's legacy table
   (code_hash.h ico_code_a64_page_carried on that build's words; logged) */
#define ICO_XB_PAGE_LOG 16

typedef struct IcoXbPageRes {
    uint32_t fiber;    /* the fiber's slot */
    uint64_t old, now; /* the page in the saving build, here */
    char by[64];       /* the first ADRP it is taken from (function+offset) */
    /* its producers: all, those the version's table says a paused thread can
       hold (all of them make the page taken), those it says cannot, and
       those it does not judge (counted among the held) */
    unsigned n_prod, n_live, n_dead, n_unknown;
} IcoXbPageRes;

/* a place a page word was resolved at (logged) */
#define ICO_XB_PLACE_LOG 16

typedef struct IcoXbPlaceRes {
    uint32_t fiber;    /* the fiber's slot */
    uint64_t old, now; /* the word, its value here at this place */
    char where[112];   /* the place: "its saved x25 (subBirdBrainMain's x25, waiting in its call
                          at +0xa8)" */
    char by[64];       /* the ADRP it is taken from (function+offset) */
    unsigned n_prod;   /* the ADRPs that make the word on its fiber */
    unsigned n_reach;  /* of them, those that reach the place */
} IcoXbPlaceRes;

/* a page word that could not be resolved by where it is held either */
typedef struct IcoXbPlaceWhy {
    uint32_t fiber;
    uint64_t old;
    char why[200];
} IcoXbPlaceWhy;

typedef struct IcoXbVerdict {
    int kind;      /* ICO_XB_* */
    char why[384]; /* the log's words for the blocker ("" when ok); 200 bytes cut a page
                      word's places' reason at 12-digit addresses */
    /* when ok: the translation (state_reloc.h IcoStateXlate) */
    IcoStateSpan *span;
    size_t n_span;
    IcoStateSpan *point;
    size_t n_point;
    /* per this build's block: its offset in the saved packed section, or
       ICO_XB_BLOCK_ABSENT for a FRESH block the state lacks (it keeps this
       run's bytes) */
    uint64_t *block_off;
    unsigned units, data, points, searches, soft_left;
    unsigned fresh; /* the FRESH blocks the state lacks */
    /* the words the save found nothing to name (kept as numbers), the
       first of them */
    unsigned left;
    uint64_t first_left;
    unsigned version; /* the record's */
    int by_unnamed;   /* refused (ICO_XB_PINNED) for the words nothing names */
    /* words in the saving build's unwinder tables (ico_xb_plain_section),
       kept as the numbers they are: the record's plain points and, in a
       record that left them unnamed, its listed words; the first of them
       and its section */
    unsigned plain;
    uint64_t first_plain;
    char plain_section[32];
    unsigned windows;     /* the points that were windows */
    unsigned data_masked; /* the data matched by ordinal and contents */
    unsigned pages;       /* page words translated by their producers */
    /* IcoXbNow.xlate: 1 when its table compared the record's functions
       under the current rules, -1 when it was given but refused (why in
       xlate_why), 0 when none was given */
    int xlated;
    char xlate_why[120];
    /* a refusal for a changed function (ICO_XB_CODE): 1 when it was
       compared under rules that hash an erratum patch site as a branch and
       this build's copy holds one (the difference may be the linker's
       alone), 2 when compared under the current rules (the instructions
       differ: a patch site compares as the load it stands for), 0 else */
    int code_patch;
    /* the words placed by their forward bytes alone (all counted; the first
       ICO_XB_FORWARD_LOG kept for the log) */
    unsigned forward;
    IcoXbForward fwd[ICO_XB_FORWARD_LOG];
    /* the points that blocked it: their count, the first in why, the others
       (as many as fit) in more */
    unsigned blocked;
    char more[480];
    /* page words resolved among producers that make two pages here */
    unsigned page_resolved;
    IcoXbPageRes pres[ICO_XB_PAGE_LOG];
    /* text windows of whole literals found at several literal starts, all
       the same bytes: the first in address order taken (state_xbuild.c) */
    unsigned twins;
    /* their points per fiber slot (state_reloc.h IcoStateXlate.fiber_point:
       the translation's own lists; freed by ico_xb_verdict_free) */
    IcoStateSpan **fiber_point;
    size_t *fiber_n_point;
    size_t n_fiber;
    /* a version 3 record's list of those words (filled before any check,
       so a refusal has it too) */
    unsigned listed;
    IcoXbUnnamed list[ICO_XB_LIST];
    /* page words resolved by where they are held (above): per fiber slot
       (below n_fiber, NULL none) the places (state_reloc.h IcoStatePlace,
       sorted by offset) and the words (sorted); freed by
       ico_xb_verdict_free */
    IcoStatePlace **fiber_place;
    size_t *fiber_n_place;
    uint64_t **fiber_mark;
    size_t *fiber_n_mark;
    unsigned page_placed;                  /* the words */
    unsigned places;                       /* their places */
    unsigned places_left;                  /* of them, left as they were (below frame 0's sp) */
    unsigned place_logged;                 /* of them, the registers' kept in plres */
    IcoXbPlaceRes plres[ICO_XB_PLACE_LOG]; /* the first resolved register places */
    unsigned place_refused;                /* page words refused by place too */
    IcoXbPlaceWhy plwhy[ICO_XB_PAGE_LOG];  /* the first of them, why */
    /* a word could have been tried by where it is held, but the fibers'
       bytes were not given (IcoXbNow.fibers): the caller reads them and
       checks again */
    int want_fibers;
    /* a function that differs here was named as one a word points inside,
       and the state's bytes were not given (IcoXbNow.regions and .fibers):
       the caller reads them and checks again (state_held.h) */
    int want_regions;
    /* a changed function of a repeated name whose start alone the state
       holds was refused because the saving version's functions were not
       given (IcoXbNow.old_tab): the caller reads its legacy table and checks
       again (ICO_XB_NAMESAKE_RULE); so also a changed function with a word
       inside it (ICO_XB_STALE_RULE) and one of a repeated name whose number
       may be another's here (ICO_XB_NUMBER_RULE) */
    int want_namesakes;
    /* changed functions of a repeated name whose start alone the state
       holds, told apart from their namesakes by those namesakes' unchanged
       code (ICO_XB_NAMESAKE_RULE): their count and the first's name */
    unsigned namesakes;
    char namesake_txt[96];
    /* the first changed function that blocks it: where the state holds the
       word that names it ("" none, or the bytes were not read) */
    char held[256];
    /* functions that differ here which the record named as positions, each
       cleared by the state's bytes (state_held.h): their count, the first's
       name and where its end word is held */
    unsigned not_held;
    char not_held_txt[256];
    /* functions that differ here with a word inside them that no paused
       thread can return to (ICO_XB_STALE_RULE): their count, the first's
       name */
    unsigned stale;
    char stale_txt[128];
    /* window points found again as a whole piece of a merged constant pool
       (XW_PIECE) */
    unsigned pieces;
    /* named data that grew at its end since the saving build, as
       port/platform/state_grown.h records (its old bytes keep their meaning):
       their count and the first's name */
    unsigned grown;
    char grown_txt[96];
    /* named data found by a "was" line of the symbol file (its key given
       otherwise here: state_syms.h IcoSymTab.was) */
    unsigned data_was;
    /* text windows found again by their whole literal alone
       (ICO_XB_LITERAL_RULE): the word lay at a literal's start inside the
       saving build's merged strings (IcoXbNow.old_str_lo) */
    unsigned literals;
    /* window words found by the compiler-private object that held them in
       the saving build (ICO_XB_LOCAL_RULE) */
    unsigned locals;
} IcoXbVerdict;

/* A text window whose word lay at the start of a literal inside the saving
   build's merged strings (the linker's SHF_MERGE | SHF_STRINGS section, as
   the version's legacy table records it: IcoXbNow.old_str_lo) and whose
   window holds the literal's zero byte is found again by that literal
   alone, at the first literal start that holds it here, else as the tail
   of a longer one.  The linker splits such a section at every zero byte and
   places, merges and drops the pieces freely, so the bytes a program reads
   through a pointer to a piece's start are its own up to its zero byte and
   nothing around it: the neighbours the window grew into (lld orders the
   pieces anew whenever a string is added) never mattered.  The window
   itself is tried first.  The package gate mirrors the rule
   (tools/state_legacy_table.py gate) and names this define to know the
   load has it. */
#define ICO_XB_LITERAL_RULE 1

/* A window word that lay inside one of the saving build's compiler-private
   read-only objects (a switch table, a relative lookup table, a constant
   initialiser: lld's .rodata..L* input sections, which hold no symbol; the
   version's legacy table records each, IcoXbNow.old_local) is found by that
   object alone: the object of its key (its file and name) and ordinal here,
   of its size and with its bytes (XXH3-64 in full), else the one object of
   its key with its size and bytes; the word goes to the same offset in it.
   The object is gone or changed, or two of its key hold its bytes: the
   state is refused, and the window is not tried (it may have grown into a
   neighbour that has nothing to do with the word, which is how v0.12.7's
   padding before pac_MakePacket's switch table lost a v0.12.6 window).  A
   later build's own records name such an object as data, by its ordinal
   and contents, the same way (the save's compiler-private names).  The
   package gate mirrors the rule (tools/state_legacy_table.py gate) and
   names this define to know the load has it. */
#define ICO_XB_LOCAL_RULE 1

/* The object rule above also takes a function's jump tables: the input
   section .rodata.<function> that holds no symbol (clang's switch jump
   tables, byte or halfword offsets from the function's code; the symbol
   file names it as relro's "r" lines name the .L objects, and its key is
   "<file>:.rodata.<function>").  Their identity is the function's and their
   bytes are its code's: a window word into one is found by the section of
   its key and ordinal with its size and whole contents (XXH3-64), else
   refused, whatever the window's bytes say.  The window may reach past the
   section into neighbours whose bytes moved (v0.12.6's window 20 00 ad on
   file_LoadFile's second table turned up again by chance in v0.12.7-rc4,
   where comp_mark.c's kHead ended with a space and a relative table after
   it began with 0xad); those bytes say nothing about the word, which reads
   only its own table.  A version recorded before this rule keeps these
   rows in jumps.z beside its locals.z (state_legacy.h ico_legacy_locals);
   a later table's locals.z holds them.  The package gate mirrors the rule
   (tools/state_legacy_table.py gate) and names this define to know the
   load has it. */
#define ICO_XB_JUMP_RULE 1

/* A function pointer (a word at a function's start, XU_START) to a function
   whose code changed is translated by the function's name: calling the new
   code from its start is what the game would do with it in this build.  A
   return address or any word inside it (XU_POSITION) is another matter: a
   thread would resume in the middle of other instructions, so that still
   refuses (state_held.h settles only the words no thread can take).  The
   name must say which function it is.  A name held once in both builds
   does.  For a repeated name (two statics of one name in two files) the
   state's record gives the name and its ordinal (address order among the
   namesakes), which no hash can confirm once the code changed; it is taken
   when the saving version's functions (its legacy table: IcoXbNow.old_tab,
   old_hash) hold as many of that name as this build, each with its row
   there, the changed one's own code there unlike every namesake's there,
   and every other one unchanged at its own ordinal, their code distinct
   from each other and from the changed one here: the changed one is then
   the one left.  Else refused as before (ICO_XB_CODE, "the function X changed").
   The package gate mirrors the rule (tools/state_legacy_table.py gate: a
   changed function of a repeated name whose address the code or data
   takes, not told apart so, fails it unless code_changes.txt records it)
   and names this define to know the load has it. */
#define ICO_XB_NAMESAKE_RULE 1
/* the namesakes the rule compares at most (more: refused); the gate's
   NAMESAKE_MAX (tools/state_legacy_table.py) */
#define ICO_XB_NAMESAKE_MAX 16

/* A word inside a function (XU_POSITION) that no paused thread can sit in
   is a leftover: a return address some finished call left in a buffer or in
   a stack slot the waiting functions never wrote.  Nothing jumps to it, so
   it is kept as it is (translated to itself) whatever became of the
   function here: changed, gone, or at another number of its name (bionic's
   inline snprintf has a copy in every file that uses it, 479 in v0.12.7, and
   their numbers move in every release).  Which functions those are comes
   from the saving version's own code (its legacy table's frames.z,
   IcoXbNow.old_holds: tools/state_legacy_table.py frame_words): none that
   can reach the fiber switch or that calls or jumps through a pointer, by
   its own branches or its callees'.  The table must be the saving build's
   (the record's hash in the function's row).  A page address inside such a
   function that a fiber holds is not covered: an ADRP of a waiting function
   may have made it.
   A word inside any other function goes to this build's function of that
   name and number when its code is the same (and ICO_XB_NUMBER_RULE holds),
   never to one found by its code at another number: the hash masks what a
   function calls, so two files' thread_start hash alike and run different
   threads, and nothing in a record tells which of them the saver's was. */
#define ICO_XB_STALE_RULE 1

/* A function's number among the functions of its name means the same
   function here only when both builds hold as many of that name: one more
   in an earlier file moves every later number, and one with the same shape
   takes a number whose code hash still agrees.  The saving build's count is
   the record's (XU_COUNT), 1 for a unique name, or its legacy table's
   (IcoXbNow.old_tab).  An older record of a build that has no legacy table
   (IcoXbNow.no_table: a desktop program's, or an Android build that was
   never released) is taken at its number when the record itself names as
   many of them as are here, or when one function alone of that name has that
   code here: likely, not proven.  Else the function counts as changed.
   One static gone and another of its shape added in an earlier file keep
   count, number and hash alike, which no record shows: the package gate
   fails such a build (tools/state_legacy_table.py gate_homes). */
#define ICO_XB_NUMBER_RULE 1

#define ICO_XB_BLOCK_ABSENT UINT64_MAX

/* The load's verdict on one function a state's record names (its name,
   ordinal among its namesakes, start and code hash in the saving build),
   as ico_xb_check judges every unit, and the package's own check of the
   saving release's functions (state_carry_probe.c's legacy mode, run by
   tools/state_carry_check.py legacy) through the same code. */
enum {
    ICO_XB_UNIT_SAME = 0, /* its code is the saving build's */
    ICO_XB_UNIT_UNIQUE,   /* changed; its name is held once in both builds */
    ICO_XB_UNIT_TOLD,     /* changed; a repeated name told apart (ICO_XB_NAMESAKE_RULE) */
    ICO_XB_UNIT_MISSING,  /* no function of that name and ordinal here */
    ICO_XB_UNIT_CHANGED,  /* changed and not named, or its number may be another function's
                             here (ICO_XB_NUMBER_RULE): a word at it is refused */
    ICO_XB_UNIT_ASK,      /* as CHANGED, the saving version's functions not given
                             (IcoXbNow.old_tab): the caller gives them and asks again */
    ICO_XB_UNIT_VERDICTS
};

typedef struct IcoXbUnitIn {
    uint64_t name_hash; /* ico_symtab_name_hash of name */
    const char *name;
    uint32_t ordinal;
    uint64_t old_start; /* in the saving process */
    uint64_t hash;      /* its code hash under `rules`, as the record holds it */
    int rules;
    int start;  /* a word at its start (a function pointer) is held: the namesake rule applies */
    int inside; /* a word inside it is held */
    int unique; /* its name was unique in the saving build */
    /* how many functions of its name the saving build held (0: the record
       does not say), and, read only then and without a legacy table, one
       more than the highest number of that name the record holds */
    uint32_t count, seen;
    /* 1: compare through IcoXbNow.xlate (IcoXbVerdict.xlated), else by
       hash under rules */
    int xlated;
} IcoXbUnitIn;

/* ICO_XB_UNIT_*; *w (when not NULL) this build's function of that name and
   ordinal, or NULL */
int ico_xb_unit_verdict(const IcoXbNow *now, IcoSymTab *t, const IcoXbUnitIn *u,
                        const IcoSymUnit **w);

/* ICO_XB_STALE_RULE: 1 when no paused thread of the saving build can sit in
   the function, 0 when one can or its table does not say, -1 when that
   table was not given. */
int ico_xb_unit_stale(const IcoXbNow *now, const IcoXbUnitIn *u);

/* The load's object rule (ICO_XB_LOCAL_RULE, ICO_XB_JUMP_RULE): this
   build's compiler-private object for the saving build's one of `key`,
   ordinal, size and XXH3-64 `hash`: the one of its key and ordinal when it
   is exact with that size and those bytes, else the one object of its key
   that is; NULL when none or (*count > 1) more than one is.  im: this
   build's image (ico_xb_image). */
const IcoSymData *ico_xb_local_find(IcoSymTab *t, const IcoStateImage *im, const char *key,
                                    uint32_t ordinal, uint64_t size, uint64_t hash,
                                    unsigned *count);

/* Checks a saved section against this build and, when nothing blocks it,
   builds the translation.  Returns out->kind. */
int ico_xb_check(const void *sec, size_t n, const IcoXbNow *now, IcoXbVerdict *out);
void ico_xb_verdict_free(IcoXbVerdict *v);

/* the kind's words for a log line: "the code", "the game's data", ... */
const char *ico_xb_kind_text(int kind);

#endif /* ICO_PLATFORM_STATE_XBUILD_H */

# Save states across versions

A part of [PLATFORM.md](PLATFORM.md#save-states), "Save states", kept on its own page (the file cap of
`tools/check_no_rom.sh`).

## Across versions

A later build has its functions and variables elsewhere, so the one MODULE delta does not apply. A
save therefore records, in its `syms` section (`port/platform/state_xbuild.h`), what every word
that points into the program points into, and a later build loads the state when each of those
things is unchanged here, translating word by word (`IcoStateXlate` in `state_reloc.h`:
`ico_state_reloc_word` and `ico_state_reloc_typed` take a MODULE word to its translation instead of
moving it by the delta, so the fibers' registers and stacks, the scheduler's table and every
scanned region need no other change).

**The symbol table** (`port/platform/state_syms.h`): the symbol file the program ships for its
crash reports (`ico_pc.map` beside the Linux program, `ico_pc_x64.map` beside the Windows one,
Android's `assets/libmain.syms.gz`, which `tools/package_android.sh` writes with the data
symbols and their sizes in four columns, a fifth column with the source file on a local whose
name is not unique (from the symbol table's FILE entries; the table names it `<file>:<name>`),
the compiler's private objects in `.data.rel.ro` and `.rodata` that nm cannot name (switch
lookup tables, relative lookup tables, aggregate initialisers, compound literals:
`tools/android_syms_lines.py relro` reads them from the link map as `<file>:<section without
.data.rel.ro. and its trailing counter>`, such as `vk_device.c:.Lswitch.table.vkr_create_device`,
or `<file>:<section without its trailing counter>` for a `.rodata..L` one, such as
`Packet.c:.rodata..Lswitch.table.pac_MakePacket`),
and the library's allocated sections from its section headers as `section <address> <size>
<ELF flags> <name>` lines, all of which the crash reader passes over; macOS and iOS ship none),
read whole once, at the first save, load or listing that needs it, through `diag_host.c`
(`ico_diag_symbols_info`, `ico_diag_symbols_read`, a positional read that leaves the crash
report's position alone), placed by `ico_diag_init` and checked by `ico_diag_log` (a file of
another build is not used). It sorts the code into units (a function symbol up to the next
symbol, its input section's end or its own size; an input section's start without a symbol starts
a unit named `<object>:<section>`, so a static function a GNU ld map does not name is part of the
unit before it), the named data outside the game's ranges, and the game's data layout: the
symbols and input sections inside the two game data ranges as (range, offset, size, kind, name),
whose XXH3-64 is the layout hash (a symbol's own name: the nm file column's `<file>:`, which
depends on whether any other symbol of the library shares the name, is left out). It keeps the
output sections the file names (a map's own
output section lines, the nm table's `section` lines) and takes the code range from the code
sections among them (`.text`, `.text.*`, `.init`, `.fini`, `.plt*` in a map, the ELF X flag in a
`section` line), so the code and the read-only data are where the sections say, not where the
loader's segment flags put them: Android's library is linked with `-Wl,--no-rosegment` below API
30 (the NDK's flags), so its one read and execute segment holds the headers, `.rodata` with every
string literal, `.eh_frame` and the code, and the loader's code range would hold all of them. The
rest of the executable range becomes read-only data (`ico_xb_image`). A file without a code
section keeps the loader's ranges: deriving the code's start from the first function symbol
would judge code before it as data. Logged once: `state: symbols: N functions, M data symbols, K
game data items (layout <hash>) from <file> in T ms, S KB; the code 0x..-0x.. from <its code
sections|the loader's segments (it names no code section)> (C sections)`, or `state: symbols:
none (<file>: <why>); ...`.

**The code hash** (`port/platform/code_hash.h`): XXH3-64 of a unit's code with every field that
depends on where the code and its data were linked set to zero: on x86-64 a branch displacement
leaving the unit, every RIP-relative displacement, and a 32-bit displacement or immediate whose
value lies in the image (the instruction lengths from a decoder of the legacy, REX, VEX and EVEX
forms); on arm64 the offsets of B/BL, B.cond, CBZ, TBZ, LDR literal and ADR that leave the unit,
every ADRP's page, and the low 12 bits of an ADD or a load/store whose base register an ADRP set
(never x29 or sp, so frame offsets stay in). Trailing padding is left out. The rules have a
version (`ICO_CODE_HASH_RULES`, in the record's header). Rules 1 found the ADRP's register only
by reading forward from it until something wrote the register. Rules 2 follow the
function's own branches to a fixed point (`ico_code_a64_flow`): a page reaches every instruction
some path carries it to, a MOV copies it, a BR (a jump table) leads to every word. clang keeps a
page in a callee-saved register and uses it after a branch back, before the ADRP in the
function's order. Under rules 1, 521 of the 13,857 functions that two consecutive Android builds
share hashed apart with no change to their source, six of them holding threads in the owner's
state. Under rules 2, 88 hash apart, and each lies in a file changed between the two builds or
is a fortify `snprintf` wrapper paired by ordinal. Rules 3 close two gaps that still made
identical game code hash apart, about two functions with a thread inside per Android release
(the bird's brain thread in one, so every state saved in a room with birds took its
checkpoint):

- **The linker's erratum 843419 patch.** The NDK links with `--fix-cortex-a53-843419`: where an
  ADRP lands at page offset 0xff8 or 0xffc and a load or store through its register follows 8 or
  12 bytes later, lld moves that load into a stub (the load, then a B back to the word after it)
  and puts a B to the stub in its place. Whether it happens depends on the address alone, so any
  size change earlier in the code adds or removes patches. Under rules 3 such a B hashes as the
  stub's load in its place, masked as that load would be. The shape must be exact: a B (not BL)
  that leaves the function, 8 or 12 bytes after an ADRP at page offset 0xff8 or 0xffc, to a stub
  in the code range whose first word is a load or store (unsigned offset) based on that ADRP's
  register and whose second is a B to the word after the patch. Any other branch, a real tail
  call included, hashes as itself, and a different stub instruction changes the hash. The
  running program reads the stub from its own code range (`IcoA64Text`, the symbol table's
  text range); `tools/code_hash_a64.py` reads it from the library's bytes. A frame never sits
  in a stub (it holds no call), so a return address lies at the same offset in either build.
- **The registers an instruction writes** (`ico_code_a64_writes`). A false write ended a page
  early and left its later use's link-time offset in the hash: an FMOV (immediate) and an LDP
  of SIMD registers counted as writing the general registers their fields name, and a CCMP's
  flags field as a register. A missed write left an offset masked after its register stopped
  being a page, which a change of that offset would then not show: the conversions to a
  general register (FCVTZS and the like, fixed point too), UMOV and SMOV, BLR (a call, like
  BL), an exclusive store's status register, the PAC hints, and the write-back of a PAC load
  or a SIMD structure load or store. Rules 3 decode the A64 encoding classes one by one (the
  branches, exceptions and system instructions, data processing by immediate and by register,
  every load and store class, SIMD and floating point); a load or store of a class it does not
  know, SVE and SME words count as writing every register.

Rules 1 and 2 are still computed exactly as before (their decoder is kept apart), so a record
of those rules compares this build's code under them. A record states its rules, and the load
compares this build's functions under them, so a format 3 state from a rules-1 build still
loads. Android states of rules 2 compare through their version's legacy table where one is
packaged (below). A suspended frame
needs the same instructions at the same offsets with the same frame; a changed address constant
changes none of that, every other byte does. A prototype of these rules run over the shipped
binaries of two consecutive releases (with real changes between them) found, of the 10,709
functions both Android libraries name, 1,640 with the same raw bytes and 9,896 with the same masked
hash; of the Linux program's 10,239, 1,904 and 9,884 (the game's own functions: 4,967 of 4,971).

**The record.** At a save `build_syms` (`state_host.c`) walks the copy it is about to write: every
8-byte-aligned word of the arena, the game's data and bss, the SCAN blocks, the pobj block, the
scheduler's tables and each fiber's control block and stack whose value lies in the image. A word
below a fiber's saved stack pointer less 128 bytes (a dead frame) is soft: translated when it can
be, left otherwise. The split point is one function, `ico_state_stack_dead_bytes`
(`port/platform/state_reloc.h`, `ICO_STATE_RED_ZONE` 128): `xb_scan_stack` splits the copied stack
with it at a save, and `ico_fiber_slot_restore` splits the restored stack with it at a load, so the
part the save calls dead is exactly the part the load counts as dead. A fiber's control page and
saved registers and its stack from the stack pointer less 128 bytes up are live. At a load of
another build's state each MODULE word without a translation is counted by its place
(`IcoStateMiss`; the walkers name their region before its words: the scheduler's table in
`sched.c`, the control page, the saved registers and the stack in `fiber.c`, the arena, the game's
data and bss, each SCAN block by its name and the model tables in `scan_all`): one in a dead frame
is left as it was by design; one anywhere else is live, a stale pointer the resumed game could
follow, which only a save and a load that walk different regions or a hole in the rules could
leave. A live one makes the load fail its self-check before anything commits: the restore is
rolled back (`roll_back`, the game goes on as before) and the state continues from its checkpoint
(`ICO_STATE_SELF_CHECK` through `load_refused`, [SAVES.md](SAVES.md#loading-a-state-from-its-checkpoint)),
logged `state: slot N from version <commit>: L program words in live memory had no translation,
the first: <place> holds 0x.. (offset 0x.. in the saving build's image) (and D in dead stack
frames): not resumed exactly, the game went on as before (backup restored)`, where the place is
`the arena at offset 0x..` (or the game's data, the game's bss, a block's name, the model tables,
the scheduler's table), `fiber slot N's saved registers at offset 0x..`, `fiber slot N's control
page at offset 0x..` or `fiber slot N's stack, B bytes below (above) its saved stack pointer,`. A
state of this build carries no translation (`rel.xlate` NULL): nothing is counted and its load is
unchanged. Each distinct word is classed:

| the word points | recorded as | a later build needs |
| --- | --- | --- |
| inside a code unit, past its start (a return address) | the unit: name, ordinal, old start and size, code hash; POSITION | the unit by name and ordinal, with the same code hash, both builds holding as many of that name (below); one no paused thread can sit in: kept as it is, below |
| on a fiber, at a unit's start right after a call (BL, BLR) that ends the unit before it, in its stack or saved registers (the return address of a call that does not return) | the unit before it; POSITION | as above |
| at a unit's start (a function pointer) | the unit; START | the unit; repeated: the same hash or [its namesakes'](../../port/state_legacy/README.md#function-pointers) |
| into the game's data or bss range (the end included) | nothing: the range moves whole | the same layout hash |
| into a registered block | the block (every block is recorded: name, size, flags, old address, offset in its packed section) | the block by name, with the same size and flags; every block of either build in the other |
| into a named variable of a unique name | the variable: name, ordinal, old start, size (exact when the file gave one); without a size (a GNU ld map names globals only, so its span runs to the next item and may hold the object's statics) also its input section's size and its offset in it | the variable (or the one a `was` line names for it), still unique, of the same exact size, or of a larger one that `state_grown.h` lists for that name and pair of sizes (grown at its end, its old bytes where they were); without one, in an input section of the same size at the same offset (`the data around the variable <name> changed`) |
| into a sized variable of a repeated name in data read-only once loaded (the read-only data, a section named `.data.rel.ro*`, `.rodata*` or `.rdata*`) | the variable by name and ordinal, its size and the XXH3-64 of its bytes with every 8-byte-aligned word that lies in the image masked (a relocated pointer: another value in every build and run; where the pointers lie stays in the hash) | the variable of that name and ordinal, of the same size and masked hash (`the read-only data <name> (number N of its name) changed`) |
| into a compiler-private object (a name `.L...` or `.rodata..L...`: a switch table, a relative lookup table, a constant initialiser), even when its name is held once | the object by name and ordinal, its size and the masked XXH3-64 of its bytes, as above (`ICO_XB_LOCAL_RULE`) | the object of that name and ordinal with that size and hash, else the one of its name with them (`the read-only data <name> (number N of its name) is in more than one place here`, or `changed`) |
| at a value the game's data held at start-up (an initialised table's pointer, or one the game copied from it) | a point: the value's offset in the data range | its own start-up value at that offset, in its image |
| into a merged constant pool (Android: the symbol file's `pool <start> <size> <piece>` lines, lld's `.rodata.cst4`, `cst8`, `cst16` and `cst32`) | a window of the whole piece the word lies in, flagged as a piece | the piece's bytes at a piece's place in a pool of that piece size, once (`the merged constant at <symbol>+0x.. (N bytes) is missing here` or `... in more than one place`); a build whose symbol file has no pool lines searches its read-only data as for any window |
| into read-only data (a text of any length or encoding, a constant without a symbol, a sized constant's end address) | a window: bytes around it, grown until they occur once in the saving image's read-only data, and the word's offset in them (the bytes whole, or their length, hash and first 24 bytes past the record's pool) | the bytes in exactly one place of its read-only data (`the text "<text>" is missing here`, `... is in more than one place here`; `the read-only data at <symbol>+0x.. (N bytes) ...` for no text, then where the save found the word, `, a word of <region> at 0x..`, and for a missing window, how often its bytes from the word on lie here (`; its N bytes from the word on lie here more than once`); found once, they place the word, not proven (below)) |

A window word of a state whose saving build's legacy table records that build's compiler-private
objects (its `locals.z`), lying inside one of them, is found by the object alone, never by its window: the object of
its name and ordinal here, else the one of its name, with its size and its bytes' XXH3-64, the
word at the same offset in it (`ICO_XB_LOCAL_RULE`, [the legacy tables](../../port/state_legacy/README.md#compiler-private-objects-and-the-object-rule);
the load's `O words found by the compiler-private object that held them` count).

The start-up values are a copy of the game data range taken by a constructor in `state_host.c`,
after the loader relocated the initialised pointers and before any game code.

**A function pointer read as a return address** (`state_held.c`). A fiber's control page
outside its saved registers holds minicoro's `func` and `dealloc_cb` (`fiber_main`,
`slot_dealloc`), and each of those follows a function that ends in a call of
`__stack_chk_fail` (`ico_fiber_create_host`, `ico_fiber_slot_restore`). The save reads that part
of the page as such (`ico_xb_frames_outside`): its words are named as any, but never taken as
a return address after a call. Earlier saves took them so, and named both functions as ones a
paused thread sits in, so a change of either refused every such state. When a function that
differs here is named as a position, the load reads the state's saved bytes (every region the
save scans, and the fibers) and clears it when no word at any byte offset lies inside the
function and its end word lies on the fibers only in a control page outside the saved
registers (never in a live stack word or a saved register), logged as `state: N functions that
differ here were named by its record as ones a paused thread may sit in, and its saved bytes
show none can; the first, <function>: its end ... is held only in fiber slot N's control page
at +0x..`. Any other finding keeps the refusal and says where the state holds the word: `state:
the changed function <function>: the state holds its end (just past the call that ends it in the
saving build: a return address after a call) in fiber slot N's stack at sp+0x.. (a live word)`,
`... a word inside it (+0x..) in the arena at +0x..`, `... in fiber slot N's saved x30`, `the
state holds its start ... in ...`.

A word inside such a function that only plain data holds does not refuse the state: the arena,
the game's data and bss, the registered blocks, the audio blocks and the model tables, never a
fiber's stack, saved registers or control page, nor the scheduler's table, and the function's end
on no fiber. That word is a value some code stored (a texture finder's last address, for one),
not a frame a thread returns to. The load keeps it as it is and names it in the not-a-position
line: `... a word inside it (+0x..) lies only in <region>, plain data (a value some code stored,
no thread's frame): kept as it is`. The verdict's translation takes every word inside that function
to itself, because the restore refuses a state for any live word that has no translation: a word
kept without one would make the log say `it resumes exactly` and the restore then send the same
state to its checkpoint. A function that is gone here is settled the same way.

**A word inside a function no paused thread sits in** (`ICO_XB_STALE_RULE`). Such a word is a
leftover: a return address some finished call left in a buffer, or in a stack slot the waiting
functions never wrote. Nothing jumps to it, so it is kept as it is wherever it lies, whatever
became of the function here: changed, gone or at another number of its name. Which functions those
are comes from the saving version's own code, `frames.z` of its legacy table
([port/state_legacy/README.md](../../port/state_legacy/README.md)): none that can reach the fiber
switch, or call or jump through a pointer, by its own branches or its callees'. Not covered: a
page address inside such a function that a fiber holds live, which a waiting function's ADRP may
have made. The log: `state: N functions that differ here have a word inside them that no paused
thread returns to (by the saving version's code none can sit there), kept as it is; the first,
<function> (number N)`. A table without `frames.z` allows none of this.

**A function's number among its name** (`ICO_XB_NUMBER_RULE`). The record gives a function of a
repeated name by its number among them in address order, so one more static of that name in an
earlier file moves every later number. The copies of bionic's inline `snprintf`, one for each file
that calls it, about 500, move so in every release. The code hash leaves out what a function
calls, so two files' thread functions can hash alike and run different threads: an equal hash at
an equal number is the same function only when both builds hold as many of that name. The saving
build's count is in the record (each function's flags, from bit 8), or 1 for a name held once, or
in its legacy table when the record is older. With none of these the function is refused, except
for an older record of a build that has no legacy table at all (a desktop program, or a build that
was never released): it is taken at its number when the record itself names as many of them as are
here, or when one function alone of that name has that code here, which is likely and not proven.
One static gone and another of its shape added in an earlier file keep count, number and hash
alike, which no record shows; the package gate compares the source files of such functions with
the last release's and fails (`gate_homes`, `homes.z`).
A function that a thread may sit in is never looked for at another number: nothing in a record
says which of several alike was the saver's.

**The windows.** A text is the bytes from the word to the first NUL inside its read-only range, none
of them a control character but tab, newline, carriage return and escape: what C's string
functions read, so EUC-JP, UTF-8 and Korean literals are texts too; it starts as its whole
content. Any other word starts with the 8 bytes either side of it. The save doubles the window
both ways inside its read-only range until its bytes occur once in the saving image's read-only
data (the search anchors on the window's rarest byte), so a literal that the linker merged into
another's tail is named with that tail's neighbours, and a literal that occurs once is named by
itself alone. The bytes are stored whole while the pool has room (`ICO_XB_POOL_BYTES`, 4 MB, less
24 bytes for every point the record may hold); past it the window is stored as its length, XXH3-64
and first 24 bytes, and the load counts the places that start with those bytes and hash alike. A
load that finds one place translates the word to it plus the offset; none or more than one refuses
the state with that reason, as the game's data: it never picks one of two.

**The section.** A 64-byte header (magic `SYMS`, its version, flags, the hash rules' version, the
architecture, the counts, the layout hash, the first word nothing names and their count; 80 bytes
in version 3, the pool's size and the list's count after them), then the units (48 bytes each),
variables (48; 40 without the input section in a version 1 record), points (48; 64 in version 3:
a window's length, offset, flags, hash, place in the pool and nearest symbol) and blocks (40), in
version 3 the list of words nothing names (40 each: the word, where it was found, its offset from
the nearest symbol, the texts of where, the section and the symbol, the reason), the names, and
in version 3 the pool of the windows' bytes. Version 3 is written; versions 1 and 2 are read as
they were written (a version 2 point holds a text of at most 24 bytes, found at the first place
that holds them). The save's line gives the size.

**Merged constants.** lld merges the 4, 8, 16 and 32-byte constants of every object into one pool
per size and drops repeats, so each value lies once in its pool, at a multiple of its size from
the pool's start. Its neighbours there come from other objects in an order every link reshuffles.
A window grown across two pieces until it is unique then names bytes that the next build may not
hold side by side: a 16-byte window across two such pieces refuses a state that way. The save
therefore names a word in a pool by its whole piece and no more. The code that reads a merged
constant reads that piece (the compiler put it in the pool by its size), so no byte outside it
can matter. The load looks for the piece only at piece places in its own pools of that size, where
it lies at most once, and translates the word there. Records saved before the pool lines keep
their windows and their refusal.

**A name the earlier build held once** (Android: the symbol file's `was <old key> <old address>
<old size> <new key>` lines). A static whose name a new file repeats gets its file in the
symbol file (`<file>:<name>`), so an earlier state's record, which names it alone, finds nothing
by that name. A `was` line for that name, the earlier build's address (from its image start)
and size gives the name it has here, and the load looks the variable up by it.

**Data grown at its end** (`port/platform/state_grown.h`). A row names a variable and its size in
an earlier release and now, for a struct whose fields were only added after its last one (the
region tables, `IcoRegionInfo`, from 560 to 672 bytes). The load keeps the old extent where it
was and counts it.

**Page words (arm64).** clang keeps an ADRP's page address in a callee-saved register across
calls and adds a variable's offset in its page (the next load's or add's low 12 bits) to it, so a
suspended fiber's saved registers and live stack hold page words. The owner's Android state held
13 different ones on 119 fibers, ten of them pages of the game's bss. Moving such a word with its
range or symbol is wrong whenever the range starts at another place in a page in the later build,
because the later build's code adds its own offsets. A page word is translated by the instructions
that made it:

- **Why those instructions are known.** C forms a page address no other way. A callee-saved
  register's value was set by a function still on that fiber's stack, since a function that
  returned restored it, and a spill sits in a live frame. Each function with a frame on the stack
  holds a return address in it. The code hash requires those functions alike: it masks ADRP
  immediates and the low 12 bits after them, nothing else, so every instruction keeps its offset.
- **Save.** For each fiber (`ico_xb_frames`, the slot + 1), the units its live return addresses
  lie in are decoded. Every ADRP whose page is one of the fiber's page-aligned words outside the
  code is a producer (its unit, its offset, the page). The record holds the page words (word,
  fiber, flags; at most 4,096) and the producers (at most 16,384); more pins the state.
- **Load.** The same offsets of this build's units are decoded. The producers of one word on one
  fiber must make one page, and that page becomes the word's translation for that fiber alone:
  `IcoStateXlate.fiber_point`, which `ico_fiber_slot_restore` (`fiber.c`) selects by setting the
  slot on its own copy of the translation. Two fibers may hold one old page for two variables that
  now lie on two pages. In the owner's state, page 0x2589000 becomes 0x258d000 on fibers 87 and 90
  and 0x258e000 on fiber 94.
- **Refusals.**
  - The save's verdict counts every register a branch out of the function holds as handed on
    when the function branches to a part of itself placed elsewhere (a unit named `*.cold*`,
    GCC's; `ico_code_a64_page_carried_out`), since such a part may come back.
  - Producers on one fiber that make two pages: `fiber slot N holds the page 0x.., which ADRPs in
    f+0x.. and g+0x.. make: here they make two pages, and which one it came from cannot be told`.
    Only unwinding the frames with the call frame information could say which frame set the
    register. Only some ADRPs can have made the word at all. A thread pauses in a call (the
    fiber switch is one: minicoro's saves x19-x30, sp and d8-d15), and AAPCS64 lets a call destroy
    x9-x18 and lets the callee keep what its arguments hold. So a page reaches a paused thread
    only through a call or a branch out of the function (BL, BLR, BR, RET, a tail call) with the
    page in x0-x8 or x19-x28, a store of it, or a use the rule does not understand (an unknown
    word, any read other than a base use, a MOV or an ADD of 0, which it follows as copies), on
    some path through the function's own branches (`ico_code_a64_page_carried`, code_hash.h;
    `page_carried` in tools/code_hash_a64.py, the twins kept equal by the shared corpus). A
    register stops holding the page only where an instruction surely writes it. The rule reads an
    ADD's immediate, which the code hash masks, so it is judged on the saving build's own words:
    the save records only such producers (`ICO_XB_CARRIED` in the record's flags), and for a
    state saved before this rule the legacy table made from its build's package holds the
    verdict of every ADRP of its functions (`carry.z`). When the producers a record names make
    two pages here, a record saved this way is refused (each of them can be held); an older
    version's record keeps the producers its table says can be held (one it does not judge counts
    as held), and the word takes their page when they agree, logged: `state: fiber slot N's page
    0x.. is taken here as 0x.., from the ADRP in f+0x..: of the N ADRPs that made it there, its
    version's table says L can be held by a paused thread (... K of them not judged ...) and D
    cannot`. Otherwise, or with no such table, it is refused, every producer counted and the first
    ones named. The memory card manager's thread (`iosMcManager`) has two ADRPs of one page: one
    of a message buffer that an ADD turns into the call's argument (x1, not the page), and one
    kept in x25 across its wait, the only one a paused thread can hold.
  - **By where it is held** (`state_frames.c`, `state_xbuild.h`; Android states alone, the
    platform its code was measured on: Linux arm64's GCC splits functions into cold parts, Apple
    passes variadic arguments on the stack). When neither settles it and the
    load has the fibers' saved bytes (the Save states list reads them only for such a state),
    every place on the fiber that holds the word is resolved by itself. The fiber is unwound
    from minicoro's saved registers (each frame's function one the record names alike, its
    return address after a BL or BLR, its frame set up at its entry and every x19-x28 it may
    write saved there, sp followed over its branches, x29 the frame's, the frames contiguous to
    `_mco_main`'s at the stack's top). The switch's saved xN is frame 0's xN at its call; a save
    slot frame i's setup gave xN holds frame i+1's. That register's definitions at the call
    decide: an ADRP the record names for this page on this fiber is a candidate (its page here),
    one named only for other pages is passed over, one not named refuses; MOV and ADD #0 are
    followed; the entry hands x19-x28 to the caller (AAPCS64: a function that does not write a
    callee-saved register leaves the caller's value in it, a tail-calling one too), and at
    `_mco_main` refuses (minicoro's starting registers hold no page); a 32-bit write is passed
    over (the word is above 4 GB); anything else refuses (a 64-bit load, a call's result, an
    argument, an ADD of an offset). The candidates must make one page. A stack word below frame
    0's sp is left as it is (no frame's); any other word of a frame that holds the page (a local, a
    spill, padding, an outgoing argument) refuses, logged as `a stale page word in a stack slot
    that no rule resolves: fiber slot N, stack offset 0x.., CFA-0x.. of F's frame (waiting in its
    call at +0x..)`. No argument about which code reads such a word is made: six reviews in a
    row broke one, and on every release measured no word was ever left by it (frame 0 of every
    fiber, `ico_fiber_yield`, never qualified). A branch out of a function with its frame set (a
    cold part) and a write of x29 after the setup other than its reload from the record refuse
    the frame; a frame record, d8-d15 and any other
    word of the control page refuse. The restore checks each place holds its old word and sets
    it (`IcoStatePlace`); the same value elsewhere on that fiber has no translation, so a live
    one is a miss. Logged per place: `state: fiber slot N's page 0x.. at its saved x25
    (subBirdBrainMain's x25, waiting in its call at +0x..) is taken here as 0x.., from the ADRP
    at subBirdBrainMain+0x..: of M ADRPs that make it, 1 reaches it there`, then `state: K page
    words taken by where they are held: P places, L of them left as they were ...`; a refusal
    adds `; nor by where it is held: <the first place's reason>` and `state: fiber slot N's page
    0x.. cannot be taken by where it is held: <reason>`. A bird's thread waits in `_ACTWait`:
    at its four per-frame waits no register holds a page; at the four first waits after it
    starts, five or six of x19-x28 do, each from one ADRP.
  - A word that is both a page word and an ordinary address (seen outside the fibers' frames, or a
    symbol, a block or a start-up value starts at it) whose producers make one page here but whose
    address lies elsewhere cannot be read fiber-wide, so each place on its fiber is resolved by
    where it is held, as for two pages. A place traced to its ADRP holds that ADRP's page, whatever
    else the value names: the resumed function reads the register with this build's own offsets
    into the page, and the value at any other place on that fiber has no translation (a miss when
    live). Off the fibers the value keeps its ordinary reading. Without its fibers' bytes, or with
    a place no rule resolves, it is refused: `0x.. is both the page an ADRP in f+0x.. makes and an
    address of its own, and here the two lie apart (..); nor by where it is held: <reason>`. A
    phone state of an earlier release held such a word: the scheduler thread's x26, `adrp x26` of
    the page of `vsyncCount` (read at `[x26, #0x41c]`), whose page starts with `exit_no`; the value
    lay nowhere else in the state. In the next build `vsyncCount` and `exit_no` lie 0x9dc and 0x5c0
    into their page, so the old fiber-wide check refused it.
  - A page-aligned word with no producer on its fiber is an ordinary address, named by the ordinary
    rules and not recorded. In the owner's state: an element of `texTable`, one of
    `stageAnimTable`, and `sgHeadContext`'s start; two of them would land inside a page in the
    later build, and they are correct there.
- **Records without page words.** An arm64 record without `ICO_XB_PAGES` (format 2, or this
  format from a release candidate made before page words were recorded) is refused: `it was made
  before the pages its threads keep in registers were recorded`. Its fibers' pages cannot be told
  from addresses. A format 2 Android state of a version with a legacy table is read again first
  (below).
- **Scope.** Other architectures record nothing. GOT pages (`adrp :got:`) and read-only data
  pages follow the same rule; a page and its offset already added together are an ordinary address.

**Older Android states (legacy tables, issue 217).** Android builds before this format saved
format 2 records. Those records left words into read-only data and page words unnamed, so
every such state was refused. A released build whose game data layout equals this one's has a legacy table under `port/state_legacy/` (`state_legacy.h`, `port/state_legacy/README.md`).
`tools/state_legacy_table.py` builds the table from the released APK. Android packages it as
assets. A release candidate's table goes only into release candidate APKs. The table holds:

- the version's symbol file (`syms.gzip`: an Android asset ending in `.gz` is un-gzipped and
  renamed by the packaging, so the file must not have that name) and section lines;
- the text runs of its `.rodata`, each marked when it starts a literal (the byte before it is
  zero, or it is the section's first byte: the table holds only the runs' bytes). The manifest's
  `text_index 2` names this format, and a table without it is refused (`the table must be
  rebuilt`);
- every function's code hash, under rules 1 and under the current rules
  (`tools/code_hash_a64.py`, the C rules in Python). A table whose release APK was not at hand
  when the rules changed keeps its earlier rules (its manifest's `hash_rules_kept` line says
  why); its states are then read under those rules, as before the change.

At load, `state_host.c` (`legacy_record`) finds the table by the state's commit text and runs the
save's naming again over the state's own bytes (its blocks, arena, game data, model tables,
scheduler table, and each fiber's control page and stack) against the old program as the table
describes it (`IcoXbProc.legacy`):

- **Proof that the table is the saver's.** Every unit the record names must lie where the table
  puts a function, and its rules-1 hash must equal the table's rules-1 hash of that function
  (`ico_xb_legacy_verify`). The record's layout hash must equal the table's. For the owner's
  state, all 1,181 code units match. Otherwise: `the legacy table is another build's` or
  `another version's`.
- **Functions.** The table's current-rules hashes stand for the old code, which this process does
  not hold. The load compares them with this build's functions as for any record.
- **Texts and anonymous read-only data.** The ordinary window rule applies (the bytes from the word
  to the end of its text, widened until unique in its run). It reads the old bytes from the
  table's runs. A window that starts a literal (a zero byte before it) is matched only where a
  literal starts here (`XW_LSTART`). A window at the start of a run takes the run's mark from
  the table, since the byte before the run is not in it.
- **Page words.** The old code is not here, but each function with a frame hashes alike, so this
  build's same function holds the same ADRPs at the same offsets. Each ADRP's target here is placed
  back in the old program by name and ordinal (`old_of`: the game ranges, a unit, or a data
  symbol). The target comes from the first user found reading forward or, failing that, from
  every user the ADRP's own page reaches through the branches (`adrp_users_page`, the rules-2
  flow seeded with that ADRP alone). All of them must lie on one old page. Each word then goes
  through the ordinary page-word rules. A page word that an ADRP with no placeable target could
  have made is refused.
- **Start-up values.** The state does not hold the old version's start-up words, so this build's
  are placed back by name (`legacy_snap`). The pairing is the name rule's own: a start-up value
  names a word only where no unique name does, such as a repeated name's data, which a legacy read
  cannot tell apart by contents.

The result is a format 3 record of the table's rules, checked against this build as usual. A format 2 Android state of
this layout with no table gets the pinned refusal: `its build has no legacy table here`. A state
of another layout is refused for the layout first: `the game's data layout changed`. The check
names another layout before any other reason. Two more changes came with this work:

- The read-only range this build searches starts at its first section that is not a
  dynamic-linking table (`.dynsym`, `.dynstr`, `.gnu.hash`, `.rela.dyn`, the notes). It ends at
  the end of its last section before the code that is not an unwind or exception table
  (`.eh_frame`, `.eh_frame_hdr`, `.gcc_except_table`). No C pointer aims into these tables, and
  their bytes can spell exported names or short texts that a text window would otherwise find
  twice.
- A text window that is one or more whole literals can be found at several literal starts with
  the same bytes. Such a window starts where a literal starts (`XW_LSTART`) and ends in a zero
  byte. The first copy in address order is taken, and the load's line counts these
  (`texts had identical twins`). C code reads both copies alike, and every word of one value
  takes the same copy, because the translation maps by value. A copy can only be told apart by
  comparing its address with a pointer the code computes afresh, and no game source compares a
  literal's address (`== "` found nowhere). A window into the middle of a literal, or one that
  does not end in a zero byte, is still refused when found twice.
- A text window found nowhere, or more than once, whose word lay in the saving build's merged
  strings (its legacy table's `strings` lines, `port/state_legacy/README.md`), is found again by
  its whole literal: the bytes from the word to the first zero byte, at a literal start, else as
  the tail of a longer literal. The linker orders the merged literals anew whenever one is added,
  so a short text's window (its neighbours) can be gone while the text is not. Every literal there
  is a whole C string, so any copy reads the same.
- `port/data/reserved/tables.c` reproduces the released builds' loader statics (names, sizes,
  kinds and order) in the game's bss, so the layout hash is again `0x7e3463baa76b43a8`. Its
  function `ico_tables_room`, which `state_host.c` calls so the archive member joins the link,
  returns the room's address. The Android link drops with `--gc-sections` any input section no
  kept section refers to, and a version of the function that returned its own address left the
  room out: the bss ended 0x607 bytes short and the layout hash changed.
- `tools/package_android.sh` and the CI android job open every file the game asks for in the
  built APK, by its exact name, and compare it with the repository's
  (`tools/state_legacy_table.py apkcheck`). A file the loader cannot read is named in the log
  with the reader's reason (`cannot read <table>/sections.txt: ...`).
- The symbols lock in `state_host.c` (`xb_lock`) covers the program's table, which is read
  once, and its units' code hashes, which are computed on first use. It also covers the work
  arrays of the save's record (`build_syms`) and of the check (`xb_probe`, with the legacy
  read). The game thread and one worker, such as the Save states listing's verdict, may
  therefore both check states. `state_xbuild.c` and `state_legacy.c` keep no statics, and a
  legacy table is loaded for each check and freed after it.
- `tools/package_android.sh` fails when the carry-over guard's layout hash is not the one
  `port/state_legacy/layout.txt` records (`tools/android_syms_lines.py layout`).
  `tools/package_win.sh` and CI's `linux` job do the same for the Windows program
  (`layout-windows-x64`), and `tools/package_linux.sh` for the arm64 Linux program
  (`layout-linux-arm64`; `none` for a platform without a released state that can resume
  exactly prints the hash to record). `gamesec` fails a map with no object in the game's data sections or
  without the reserved room. Given the program's link map, the Windows gate also compares the
  game's sections with the ones the recorded hash's build had
  (`port/state_legacy/layout-windows-x64.txt`, written by `tools/android_syms_lines.py
  layout-rows` from that build's map) and says which: `the same objects at other offsets: the
  range's start alignment` with the first object that moved and the start's residue
  ([Game data ranges](PLATFORM.md#game-data-ranges)), the first object of another name or size, or the same
  objects where they were (an item inside one changed). If the game's
  data did not change, the link lost or moved an item. If it changed on purpose, the maintainer
  records the new hash there, knowing that the legacy tables' states then cannot resume
  exactly and take the checkpoint path.
- `tools/package_android.sh` then runs the gate on the game's code (above): a game function
  that can hold a paused frame and hashes apart from the newest release table's with no change
  to its source fails the package.

**Format 3 states of earlier code hash rules.** A format 3 record names its own words, but its
code hashes are of the rules of its build's day (rules 2 before rules 3). This build's code
under rules 2 still carries the two gaps above, so a function with a linker patch site in only
one of the two builds would refuse the state. A released Android build of this game data
layout therefore also has a table of format 3 records (`record 3` in its manifest): every
function's code hash under the records' rules (`hash_verify_rules 2`) and the current ones, no
texts, about 160 KB (`tools/state_legacy_table.py build --record 3 --hashes-only`); the newest
release's keeps its symbol file too, which the package gate reads, and an earlier release's the
lines of it the load's namesake rule reads (`namesakes.gzip`,
[port/state_legacy/README.md](../../port/state_legacy/README.md#function-pointers)). At the check
(`state_host.c` `xb_probe_locked`, `IcoXbNow.xlate`), when the state's commit text names such a
table: every function of the record must have its row there with the record's own hash, which
proves the table is the saving build's; the table's current-rules hash of each function is then
compared with this build's. The log says which way it went: `state: its code compared through
the legacy table <name>: rules 2 hashes checked, rules 3 compared`, or `state: the legacy table
<name> was not used: it is another build's (the function <f> of the record differs from it);
its code compared under rules 2`. The state file is unchanged: such a table only changes how a
record is compared.

**The package gate on the game's code** (`tools/state_legacy_table.py gate`, run by
`tools/package_android.sh` after the layout gate). Every game function (one whose input
section the link map gives an `ico2/` or `ico/` file) that can hold a paused frame (it reaches
`ico_fiber_yield`, or makes an indirect call, by BL or B through the functions it calls: PLT
entries by the symbol they bind, linker thunks by their target) and whose name is unique in
both, hashed under the current rules from the new library, is compared with the newest release
table's hash. One that differs while its source file did not change since that release
(`git diff <its commit> HEAD -- ico2 ico`) fails the package, named with both hashes: its
release's states saved inside it would take their checkpoint for a change of the build, not of
the game. A gap in the hash rules is fixed in both twins (the tables rebuilt). A game code change
made on purpose with no source change (a compiler or flag change) is recorded in
`port/state_legacy/code_changes.txt` (`changed <table> <function> <hash>`), as
`layout.txt` records a layout change made on purpose. The port's functions a paused game thread
can sit in are gated too: those on the yield chain (they reach `ico_fiber_yield` by BL or B) that
are reached by BL or B from a game function, from `_mco_main` or `fiber_main`, or from a function
whose address the library takes (ADR, an ADRP and a later ADD, a dynamic relocation: a thread's
entry, a callback) unless the next call after the taking is SDL's or `pthread_create` (a host
thread's entry). The graph is of units, never of names: two statics of one name (the render
code's `begin` and the game's) are two units. Linker thunks and erratum patch stubs are left
out. One that differs fails the package (`FAIL the port's <function>`) unless
`code_changes.txt` records it with its new hash: a port change is never explained by its source
file, since the release's states paused inside it take their checkpoint whatever the reason.
`port/state_legacy/not_positions.txt` lists the ones the graph reaches but no state can be saved
inside, each with its proof (the only way it reaches the yield, and why no save is taken then:
a state is saved at the host loop's quiescent point with the game paused past the title); the
gate names them with the proof and does not compare them. A
function ending in a call right before one whose address the code takes is only noted when it
differs ([function pointers](../../port/state_legacy/README.md#function-pointers)). After each Android release, its
`--record 3` table is added (the next release's gate compares with it, and its states compare
through it if the rules change again).

**Windows and Linux.** The erratum patch and the decoder are arm64 matters: x86-64 has no ADRP,
and its masking (`mask_x64`) is the same under every rule (a record of rules 2 compares exactly
as one of rules 3). The x86-64 linkers make no address-dependent patch of this kind; the
x86-64 equivalent risk is an instruction the length decoder does not know (then the rest of
the function hashes raw: it can only hash apart, never alike wrongly) or misreads (a field
masked that is no address, or the reverse), which only a pair of builds shows, as it did here
for arm64. The arm64 Linux program and macOS use rules 3 as Android does. A program linked by
GNU ld with its erratum 843419 fix gets a stub of the same shape, or its ADRP turned into an
ADR, which still hashes apart (whether that link uses the fix is not checked here).

**A word at the start of an anonymous constant.** The linker merges the program's anonymous
constants (`.rodata.cst8`, `.rodata.cst16`) and can order them anew in each link. A word equal to
the address where one such constant starts, after another, gets a window over both (the word
may name the one starting there, or be the end pointer of the one before), and in a later build
the two lie apart: the window is found nowhere. A page-aligned word that no ADRP of a function
on its thread's stack makes (most likely a stale value in a live frame's unwritten slot) is read
this way. Only then, by the owner's choice (made for his Android states: only an Android state
gets it), a second attempt places the word **by content, not proven**: the window's bytes from the word on (at least 8) found exactly once in this build's
read-only data place it there, when they are not one repeated byte (zeros, 0xff or other fill,
whose place says nothing of an object; "exactly once" turns away most other common patterns
itself) and the record holds no page word of that value (an ADRP of a function with a live
frame makes such a page: the page rule decides it, never the bytes). When those bytes lie at
two to eight places here, the one place with the saving build's neighbour is taken, when exactly
one has it: the named item nearest below it is the one the record names for the word (one item
of that name here, ending at or before the word's offset from it there), and the place lies
inside no named item (the end of a sized item counts as outside it). The record's window itself
says the word lay inside no named item in the saving build, since a word inside a variable or a
named constant is recorded by its name; a place inside a named item here (a new shader's code
words that happen to hold the same 8 bytes) is another object. An 8-byte coincidence
could misplace a live pointer, which would show as wrong behaviour after the resume. Each
placement is logged: `state: the read-only word 0x.. (<symbol>+0x.. in the saving build), a word
of <region> at 0x.., placed at 0x.. (<symbol>+0x.. here) by its N bytes from the word on (<bytes>...)
alone (not proven): its two-sided window is found nowhere here`, with `(not proven; they lie at N
places here, this one alone after <symbol> as in the saving build and inside no named item)`
when the neighbour chose among places, and the resume's line counts
them (`N words placed by forward bytes alone, not proven`). The Save states page's verdict
goes through the same check, so such a slot is listed as resuming. Otherwise the refusal says
where the save found the word and whether its bytes from the word on lie here once or more
than once. The check goes on through every function, variable, point and page word, so a refusal names
every obstacle of those kinds: the first in the slot's line, the others in `state: N things block
it, the first named in the slot's refusal line; the others: ...` (a damaged record, another
layout, a block or a pinned record still stops it at once). This applies to every format 3 record (Android, the
Linux and Windows programs) and to an earlier Android version's format 2 record named again with
its legacy table, whose words reach the same check.

**Words nothing names.** Only a word the record confirms is translated: a word in a unit (the
hash rule above), in a game range, a block or a unique variable, or at a start-up value or a
window. A word that lies in the image's range and that nothing in the table names (a code
address outside every unit, a word into writable data that is no block and no unique variable,
such as a static of a repeated name in `.data` or `.bss` (`tools/android_syms_lines.py check`
fails the Android package when one exists), a word into the GOT, a word into the image's headers outside
every section) is counted by the save (`ICO_XB_UNNAMED`, the count and the first such word in the
header; in version 3 the first 16, `ICO_XB_LIST`, with the reason, the section holding it, the
nearest symbol and offset, and what held it: `ico_xb_where` labels each scan with the block's
name, the arena, the game's data or bss, the model tables, the scheduler's table, a fiber slot's
control page or stack), and what it means depends on the saving image's upper half (the `ranges`
record's image start; `ico_xb_check`):

- 0 or 1 (Windows' fixed base 0x140000000, `--disable-dynamicbase` in `CMakeLists.txt`): such
  words are data more often than addresses, since any float from 2.0 to about 572 followed by the
  integer 1 lies in the image (2.0 then 1 is 0x140000000 itself); a headless PAL state laid
  against the Windows program's sections held 203 such words, 140 of them in the DWARF sections
  the range leaves out, none a pointer. They are kept as the numbers they are: the load has no
  span or point for them, so each is left and counted with the words without a translation.
  Such a number lands in read-only data as well (a float from about 2.0 to 5.0 next to a 1 falls in
  the program's sections), so there only a text of at least one character is taken for an address;
  a word into read-only data that is no text, or the empty one (any zero byte), is kept as a number
  (`ICO_XB_WHY_NUMBER`). A number that lands on a text is named as that text, as an address would
  be: translated when the later build holds the text once, refused when it does not.
- Above 1 (Android's library at a randomised 64-bit base): no float next to a small integer
  reaches the image, so such a word is an address the table does not name, and the state is
  refused, pinned to its build (`it holds a program address no symbol names (0x.., N such words):
  the version that saved it left them unnamed`; the save's line already says it loads only into
  its build, and both the save and the refused load list the words, the load from the record).
  Every read-only word is named there by its window, so what pins a state is a code address
  outside every unit or a writable word no symbol of a unique name holds. A version 2 state saved
  by Android's library holds the text words its loader-flag ranges left unnamed (every one did:
  the game's initialised tables hold over two hundred pointers to literals), so it stays refused
  with this reason and no list.
- In the unwind and exception tables (`.eh_frame`, `.eh_frame_hdr`, `.gcc_except_table`, exact
  section names, `ico_xb_plain_section`), at any base: a number. Only the unwinder reads these
  tables, from its own frames during an unwind, and no thread is paused inside one at a save, so no
  word the save scans points there. The save keeps such a word as a plain point (kind 4, its
  section's name in the point) and a load keeps it as the number it is. A phone's state held one:
  a stage's key `proto` in `stageData` (in the game's bss, `stageData+0xB60`, a record's `key`
  field) read as the word `0x6f746f7270`, inside `.eh_frame` of the library mapped at
  `0x6f73342000`. A record made before the plain points left such a word unnamed and its save
  said it loads only into its build; a load reads such a record as kept numbers when its list
  holds every unnamed word, each with the section the saving build's symbol file gave it among
  these three and the reason `in writable data` or `in read-only data`. Any other unnamed word, or
  more than the list's 16, still refuses as above. A build made before the plain points refuses a
  record that holds one (`a point of another kind`) and continues the state from its checkpoint.

What the first case leaves: a number that happens to land on named code or data is read as an
address (translated when that function or variable moved, or a refusal when the function a word
lands in changed). Issue 218 measured it against a released Windows program's map: in five real
states' data (arena, game data, registered blocks; their own host addresses left out), 19 to 152
words a state lie in the Windows image, `{float, 1}` pairs (a keyframe's `{3.149, 1}` reads
0x140498c94), none on a symbol's first byte: 1 to 15 a state inside `.text`, 0 to 17 in the
game's data ranges, the rest in `.rdata` (kept unless a text) and the port's `.bss` (kept unless a
variable). The ones inside the code are kept now: a data structure holds a function's start, never
a byte inside it, so for a state of an image whose upper half is below 0x10 every word of the
arena, the game's data and the registered blocks that lies inside the old code at no span's start
and no point becomes an identity point of the translation (`keep_code_numbers` in `state_host.c`,
`ico_state_code_numbers`), logged `state: slot N from version V: K values in its data lie inside
that version's code at no function's start, numbers next to a small integer rather than addresses
(first 0x.., last 0x..): kept as they are`. Such a value that a thread's stack or the scheduler's
table also holds (it may be a return address there), or more than 4096 of them, sends the state to
its checkpoint instead (`state: slot N: <why>: it continues from its checkpoint`). A number inside
the game's data ranges is still translated by the ranges' displacement (a real pointer into a game
array is the same kind of word): the residue of this case, nothing when the ranges did not move.

**Pinned states.** A state loads only into its own build when its record says so, and the save's
line names why: no symbol table where it was made (`ICO_XB_TABLE` unset: macOS, iOS, a build
without a map); its image below 4 GB (`ICO_XB_LOW_IMAGE`: the Linux program is linked at
0x400000 with `ICO_STATE_FIXED_IMAGE`, and there a PS2 address or a size the game keeps, such as
0x2000000, falls inside the program's named code and data as well, so translating every word that
looks like an address would change numbers; the Windows program sits at 0x140000000 and Android's
library at a 64-bit address, where the game's own 32-bit numbers never reach); or more than the
bounds (`ICO_XB_OVERFLOW`: 16,384 units, 4,096 variables, 4,096 points, 128 blocks, 196,608
distinct words); or, from an image above an upper half of 1, a word nothing names (above).

**A load of another build** (`other_build`, `xb_probe` in `state_host.c`): the header passes
`ico_state_header_check_other_build`; the `syms` and `ranges` sections are read alone and
`ico_xb_check` compares them with this build in this order, the first failure naming the blocker:
the blocks both ways (`the block <name> is missing here`, `exists only here`, `changed size`; a
FRESH block the state lacks is not refused: its offset is `ICO_XB_BLOCK_ABSENT`, the unpack leaves
it as it is and the sections check counts the saved reg and audio sections without it), the
record's flags (pinned, above), this build's table (`this build has no symbol file`), the hash
rules, the layout hash (`the game's data layout changed`), each unit (`the function <name> is
missing here`, `the function <name> changed`), each variable, each point (`the game's start-up
data changed`, `the text "<text>" is missing here`, `the text "<text>" is in more than one place
here`, `the read-only data at <symbol>+0x.. (N bytes) is missing here`, `the symbols record's
window is damaged`). Passed, it builds
the spans (old `[lo, hi]` to new start: a unit `[start, start + size - 1]`, a variable, a block and
the two game ranges with their end included, an overlap cut so the later start wins) and the
points (exact words), and the load runs as for the same build with `rel.xlate` set: the reg and
audio sections unpacked by the blocks' saved offsets, the conservative scan always on. A MODULE
word without a translation is left as it was and counted by its place (a dead frame's word into a
unit this build lacks, a word nothing names); one outside the dead frames refuses the exact resume
(above, **The record**). A size the sections check then refuses (the scheduler's table, a fiber slot) is
another build's change, not damage: refused as `ICO_STATE_OTHER_BUILD`. The self-checks still run
and the backup still comes back on a failure. The listing makes the same check for every slot of
another build, so a slot that would translate shows as loadable.

**What this cannot see.** The check is of the code a frame sits in and the layout of the game's
globals; it is not a proof that the later build means the same by the state:

- A version that changes a function a suspended thread sits in (an actor's loop, a loader, the
  scheduler's own wait, `ico_fiber_yield`) refuses that state. A callee is checked only when a
  frame sits in it: a return address into it is what makes it referenced. A function only
  pointed at is checked for presence, so the later build calls its own version of it.
- A data layout is compared by the symbols and sections the file names: a GNU ld map names global
  variables only, so two static variables of one object that swap places with equal sizes are
  not seen, nor is a variable whose type changes at the same size. The registered blocks are
  compared by name, size and flags: a block whose fields are reordered at the same size is not
  seen. The scheduler's table and the fiber slots are compared by size. Structures in the arena
  are the game's, whose layout the PS2's fixes (`tools/offset_audit.py`).
- A pointer into unnamed writable data is no block, no variable and no point: such a state is
  pinned. A C string found again by its bytes may be another literal with the same text (the same
  bytes, so the game sees the same text).
- A simulation key the later build adds is read as its default in an older state, which loads
  under this run's value either way (the load's line names it, `key=(absent) (now cur)`, once
  the player changed it). A block the later build adds loads only when
  registered FRESH ([The registry](PLATFORM.md#the-registry)), keeping this run's value.
- Host addresses that are rebuilt rather than saved are untouched by any of this: the vsync hook
  list, the SIF server table and the other host callbacks set up at start-up, files, the
  renderer's handles (the [registry](PLATFORM.md#the-registry) lists them).

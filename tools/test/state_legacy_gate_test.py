"""tools/test/state_legacy_gate_test.py -- tools/state_legacy_table.py gate, the Android
package gate on the game's code hashes, over a fake pair: a "release" library and table and
a "new" library, each a small ELF with a game function that yields (by BL to
ico_fiber_yield), one that makes an indirect call, one that can hold no frame, and a port
function, with their symbol files and lld-style link maps naming real game source files.
The same code passes; a yielding game function changed while its source file did not fails
naming it and saying what to do; the same change passes when its file is in the changed
list (unless a thread is started with the function, iosThreadCreate: every state holds its frame), or when port/state_legacy/code_changes.txt (a copy under $TMPDIR) records it with
its new hash; a change of the function that can hold no frame is not gated; the indirect
caller is gated; the new library holding the linker's erratum 843419 patch site where the
release had the load (the bird's case, v0.11.16-rc8) passes, as rules 3 hash it as the
load, while rules 2 count the branch. A port function a game function calls that yields (pWait)
is gated too: changed, it fails naming it; recorded in code_changes.txt, or listed in
not_positions.txt (no state saves inside it), it passes. A port
function that ends in a call right before one whose address the code takes (pEnd before pNext,
ico_fiber_slot_restore before slot_dealloc) is only noted when it changes. The other classes
(carry_cases): port data whose address a gated port function makes, resized, fails; recorded,
or a port/platform/state_grown.h row in the new tree, passes; the same where not_positions.txt
proves that function never paused at a save is a note; a save state block gone, resized, or
new and not FRESH fails naming its code_changes.txt line (recorded, passes; new and FRESH,
named only); a name the release held once that this build repeats fails without this
build's was line and passes with it (by the release's local line, exact, or by name, type,
size and source); a variable gone fails only when the release's held lines list it
(recorded, passes; without held lines it is listed as not judged); against a table with
ro.z, the pool's pieces in another order, a piece gone and a unique read-only symbol's
contents changed are counted as notes; against one without ro.z the gate says it compares
none. The read-only windows (rohold_cases): a table with rohold.z holding the window of a
short text ("0" between two other literals, as build --map records it) and a strings line;
a new library where another literal came between them fails naming the text and its
code_changes.txt line while the new tree's state_xbuild.h lacks ICO_XB_LITERAL_RULE, and
passes found by its literal with it; recorded, it passes; the release's own library finds
the window; a table without rohold.z judges none.  dead_at_make, registers only: an address
made into x8 and used only as a relative table's base before a call is dead there; stored,
kept in x19 or passed in x0, it is held. On every path (dead_paths_cases): both ways of a cbz
or tbz reaching a call, a loop's way back and a value gone before the branch are dead, a
store on one way is held; cset's condition is no register and MRS writes its own; left in x9
at a return, a blr or a tail call to a function's start, dead; in x0 to x7 at a bl, blr, tail
call or ret, held whatever the callee does (a save windows the stack's unwritten slots, which
a variadic prologue fills from x0 to x7); an indirect branch, a branch out to no function's
start, an unknown or SIMD instruction, or more words than DEAD_WORDS: held. The decoder:
CCMP and CCMN and SETF8 and RMIF write no register, PRFM loads none, an LSE atomic's Rs, EXTR's
Rm, MADD's Ra and BFXIL's Rd are sources. The object rule (local_cases): a word inside a
switch table the release's locals.z records, whose window grew into the constant before it,
the new library padding the table and changing the object after it: without locals.z it
fails naming the window; with it, found by its object at its key and ordinal, or by its bytes
when numbered second; with this tree's state_xbuild.h lacking ICO_XB_LOCAL_RULE, its bytes
changed, the object gone (its window's bytes still there), two of its key with its bytes, or
an object the symbol file gives no size at its ordinal (never taken, as the loader's exact),
it fails naming the object; rohold_rows on a build whose symbol file names the table records
the word made into it with the object as its window, grown into the constant when unnamed;
locals.z's rows and local_at; android_syms_lines' private objects from a small map. A function
pointer (namesake_cases): a changed static of a repeated name whose start the data holds by a
relocation fails while the new tree's state_xbuild.h lacks ICO_XB_NAMESAKE_RULE and passes with
it when its namesake is unchanged; both changed fail; the release's two of one code fail;
recorded passes; a function the release's taken.z lists and this build lacks fails as gone, and
passes proven in not_held.txt; start_verdict's table of the load's rule. objcheck's functions
gone from the objects (gone_cases): a static the release's text of an object's source defined
and its code took the address of, under another name in the objects (v0.12.7-rc7's
pipeline_progress as window_pipeline_progress), fails; kept under its name with a forward, moved
to another object given, never taken, or only declared and called in that source, it does not;
proven in not_held.txt it is listed; a name two files of the release define while its library
held one is not judged; an object's source by its path under CMakeFiles. The sources alone
(source_cases): a function gone, a second static of its name, one of two gone and both of two
changed fail; one of two changed, a comment, a prototype, a call, a name proven in not_held.txt
and a function kept behind an attribute do not; an unchanged game file's function fails when a
port header makes a function it calls a macro or changes its prototype, a macro or an inline body. The load's own answer (inside_cases): a word
inside a function that a state's saved data alone holds and the load refuses fails
state_carry_check.py legacy for a release and is listed for a release candidate; one on a
waiting thread's stack, its function's code here, fails for a release whose table has frames.z,
and a table without it fails for the last. A repeated name's function from another file at the
same number with the same code fails the gate (home_cases). The functions a paused thread can sit in (frame_cases), on hand-made code. The files are written
under $TMPDIR."""
import argparse
import contextlib
import gzip
import io
import os
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TOOL = os.path.join(ROOT, "tools", "state_legacy_table.py")
sys.path.insert(0, os.path.join(ROOT, "tools"))
import code_hash_a64  # noqa: E402
import state_carry_check  # noqa: E402
import state_legacy_table  # noqa: E402

TEXT_LO, TEXT_HI = 0x1000, 0x4000
# the functions: name, address, the file whose object holds it (None: a port function)
FUNCS = [("ico_fiber_yield", 0x1000, None), ("gYield", 0x1ff0, "act_bird.c"),
         ("gIndirect", 0x2400, "camera-root.c"), ("gLeaf", 0x2800, "camera-root.c"),
         ("pPort", 0x2c00, None), ("gRep", 0x3000, "camera-root.c"), ("gRep", 0x3200, "camera-root.c"),
         ("pTail", 0x3600, None), ("pWait", 0x3880, None), ("gCall", 0x3900, "camera-root.c"),
         ("pEnd", 0x39f8, None), ("pNext", 0x3a00, None), ("pTake", 0x3a80, None)]
STUB = 0x3800


def ins(*ws):
    return list(ws)


def b_to(pc, t, link=False):
    return (0x94000000 if link else 0x14000000) | (((t - pc) // 4) & 0x3FFFFFF)


RO = 0x3c00  # the read-only data: kRo (16 bytes), then a pool of four 16-byte constants at POOL
POOL = 0x3d00


STR = 0x3e00  # merged strings (library's text), in .rodata after the pool


HOLD = 0x3f00  # the data word a relocation fills with a function's start (library's hold)
RELA = 0x3f20  # its R_AARCH64_RELATIVE entry; the section headers at SHDR
SHDR = 0x3f80


def library(patch=False, change=None, kro=0x11, pool=(0x21, 0x22, 0x23, 0x24), text=b"", hold=None):
    """the ELF bytes; gYield's ADRP x9 at page offset 0xff8 and the load through it 8 bytes
    later (lld's erratum sequence), patched into a B to a stub when patch; kRo's bytes kro,
    the pool's pieces' bytes pool in their order, text at STR; change one (name or "name#N",
    word index, word) or a list of them; hold: a function's address the data word at HOLD
    holds by a relative relocation (a menu table's entry: section headers with one SHT_RELA)"""
    img = bytearray(TEXT_HI)
    img[RO:RO + 16] = bytes([kro]) * 16
    img[STR:STR + len(text)] = text
    for k, b in enumerate(pool):
        img[POOL + 16 * k:POOL + 16 * k + 16] = bytes([b]) * 16
    code = {
        "ico_fiber_yield": ins(0xD503201F, 0xD65F03C0),
        # stp x29, x30; mov x29, sp; adrp x9 (0x1ff8); ldr x8, [sp, #16] (0x1ffc);
        # ldr x9, [x9, #0x448] (0x2000); bl ico_fiber_yield; ldr x0, [x9]; ldp; ret
        "gYield": ins(0xA9BF7BFD, 0x910003FD, 0x90000009, 0xF9400BE8, 0xF9422529, None, 0xF9400120,
                      0xA8C17BFD, 0xD65F03C0),
        "gIndirect": ins(0xA9BF7BFD, 0x910003FD, 0xD63F0100, 0xF9400420, 0xA8C17BFD, 0xD65F03C0),
        "gLeaf": ins(0xF9400420, 0xD65F03C0),
        "pPort": ins(0xF9400820, 0xD65F03C0),
        # a static of one name in two places (thStart's case): both yield
        "gRep": ins(0xA9BF7BFD, 0x910003FD, None, 0xF9400420, 0xA8C17BFD, 0xD65F03C0),
        "pTail": ins(0xD65F03C0),
        # a port wait a game function calls: it yields; adrp x9, 0x5000; add x9, x9, #0x10
        # (pdat's address); adrp x10, 0x3000; add x10, x10, #0xc00 (kRo's)
        "pWait": ins(0xA9BF7BFD, 0x910003FD, None, 0xF9400420, 0xD0000009, 0x91004129, 0x9000000A,
                     0x9130014A, 0xA8C17BFD, 0xD65F03C0),
        "gCall": ins(0xA9BF7BFD, 0x910003FD, b_to(0x3908, 0x3880, link=True), 0xA8C17BFD, 0xD65F03C0),
        # ends in a call (of gLeaf), right before pNext, whose address pTake takes
        "pEnd": ins(0xAA0103E0, b_to(0x39fc, 0x2800, link=True)),
        "pNext": ins(0xD65F03C0),
        "pTake": ins(0x10000000 | (((0x3a00 - 0x3a80) & 3) << 29) | ((((0x3a00 - 0x3a80) >> 2) & 0x7FFFF) << 5),
                     0xD65F03C0),
    }
    for i, (name, at, _) in enumerate(FUNCS):
        ws = list(code[name])
        for k, w in enumerate(ws):
            if w is None:
                ws[k] = b_to(at + 4 * k, 0x1000, link=True)
        if patch and name == "gYield":
            ws[4] = b_to(at + 16, STUB)
            struct.pack_into("<II", img, STUB, 0xF9422529, b_to(STUB + 4, at + 20))
        for ch in ([change] if change and isinstance(change[0], str) else change or []):
            if ch[0] in (name, "%s#%d" % (name, i - 5)):
                ws[ch[1]] = ch[2]
        for k, w in enumerate(ws):
            struct.pack_into("<I", img, at + 4 * k, w)
    # the ELF header and one LOAD segment over the whole file
    struct.pack_into("<4sBBBBB7xHHIQQQIHHHHHH", img, 0, b"\x7fELF", 2, 1, 1, 0, 0, 3, 183, 1, 0x1000,
                     64, 0, 0, 64, 56, 1, 64, 0, 0)
    struct.pack_into("<IIQQQQQQ", img, 64, 1, 5, 0, 0, 0, TEXT_HI, TEXT_HI, 0x1000)
    if hold is not None:
        struct.pack_into("<QQq", img, RELA, HOLD, 1027, hold)
        struct.pack_into("<IIQQQQIIQQ", img, SHDR + 64, 0, 4, 2, RELA, RELA, 24, 0, 0, 8, 24)
        struct.pack_into("<Q", img, 0x28, SHDR)
        struct.pack_into("<HHH", img, 0x3A, 64, 2, 0)
    return bytes(img)


# the port's data: pdat (pWait makes its address), blk and gvar (two blocks' variables)
DATA = {"pdat": (0x5010, 16), "blk": (0x5100, 32), "gvar": (0x5200, 8)}


def syms(sizes=None, extra=""):
    """the symbol file; sizes: the data's sizes by name (DATA's by default); extra: more lines"""
    lines = ["%016x T %s" % (at, name) for name, at, _ in FUNCS]
    lines.append("0000000000001000 T ico_diag_init")
    lines.append("%016x t __CortexA53843419_%x" % (STUB, STUB))  # lld names its patch stubs
    lines.append("section %016x %06x AX .text" % (TEXT_LO, RO - TEXT_LO))
    lines.append("section %016x %06x A .rodata" % (RO, TEXT_HI - RO))
    lines.append("%016x %016x r kRo" % (RO, 16))
    for name, (at, z) in sorted(DATA.items()):
        lines.append("%016x %016x b %s" % (at, (sizes or {}).get(name, z), name))
    lines.append("pool %016x %06x 16" % (POOL, 0x40))
    return "\n".join(lines) + "\n" + extra


# the port's sources: one file registering two blocks (blk's and gvar's)
BLOCK_C = ("static char blk[32];\nstatic long gvar;\n\nvoid reg(void)\n{\n"
           "    ico_state_register(\"x.blk\", &blk, sizeof blk, ICO_STATE_SCAN);\n"
           "    ico_state_register(\"x.gone\", &gvar, sizeof(gvar), 0);\n}\n")


def tree(path, block_c=BLOCK_C, grown=None, more=()):
    """a source tree with port/x/blk.c (block_c), given grown a state_grown.h row, and more
    (path, text) files"""
    shutil.rmtree(path, ignore_errors=True)
    os.makedirs(os.path.join(path, "port", "x"))
    os.makedirs(os.path.join(path, "port", "platform"))
    write(os.path.join(path, "port", "x", "blk.c"), block_c)
    if grown:
        write(os.path.join(path, "port", "platform", "state_grown.h"), "    {\"%s\", %d, %d},\n" % grown)
    for f, text in more:
        os.makedirs(os.path.dirname(os.path.join(path, f)), exist_ok=True)
        write(os.path.join(path, f), text)


def link_map(objs=None):
    """lld's link map of FUNCS; objs: {address: object} for the ones another object holds"""
    out = ["             VMA              LMA     Size Align Out     In      Symbol"]
    for name, at, src in FUNCS:
        obj = "libico_game.a(%s.o)" % src if src else "libico_platform.a(fiber.c.o)"
        obj = (objs or {}).get(at, obj)
        out.append("%16x %16x %8x %5d         %s:(.text.%s)" % (at, at, 16, 4, obj, name))
        out.append("%16x %16x %8x %5d                 %s" % (at, at, 16, 1, name))
    return "\n".join(out) + "\n"


def write(path, data):
    with open(path, "wb" if isinstance(data, bytes) else "w") as f:
        f.write(data)


def table(root, so, ro=False, extra="", rohold=None, strings=(), locals_=None, jumps=None):
    """a record 3 table "v9.9.9-android" of the release library so, as build --record 3 makes it
    (with ro.z, its read-only contents, given ro; with rohold.z of the rows rohold and the
    manifest's strings lines (start, size), as build --map makes them)"""
    d = os.path.join(root, "v9.9.9-android")
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(d)
    sy = syms(extra=extra)
    if ro:
        write(os.path.join(d, "ro.z"), state_legacy_table.ro_pack(state_legacy_table.ro_rows(sy, so)))
    sec = [l for l in sy.splitlines() if l.startswith("section ")]
    hs = state_legacy_table.unit_hashes(sy, sec, so, 2)
    # in two parts, as build keeps a symbol file over the repository's cap for one file
    gz = gzip.compress(sy.encode())
    write(os.path.join(d, "syms.gzip"), gz[:len(gz) // 2])
    write(os.path.join(d, "syms.gzip.1"), gz[len(gz) // 2:])
    write(os.path.join(d, "hashes.z"), state_legacy_table.deflate(b"".join(struct.pack("<IQQ", *h) for h in hs)))
    if rohold is not None:
        write(os.path.join(d, "rohold.z"), state_legacy_table.rohold_pack(rohold))
    if locals_ is not None:
        write(os.path.join(d, "locals.z"), state_legacy_table.locals_pack(locals_))
    if jumps is not None:
        write(os.path.join(d, "jumps.z"), state_legacy_table.locals_pack(jumps))
    # the release's own link map gives its repeated names' objects
    write(os.path.join(root, "rel.map"), link_map())
    write(os.path.join(d, "homes.z"), state_legacy_table.homes_pack(
        state_legacy_table.home_rows(so, sy, os.path.join(root, "rel.map"), set())))
    write(os.path.join(d, "manifest.txt"), "commit v9.9.8-1-g0123456789\nplatform android-arm64\nkind release\n"
          "record 3\nhash_rules %d\nhash_verify_rules 2\nhashes %d\n" % (state_legacy_table.HASH_RULES, len(hs)) +
          "".join("strings %x %x\n" % st for st in strings))
    write(os.path.join(root, "index.txt"), "android-arm64 release v9.9.9-android v9.9.8-1-g0123456789\n")


def gate(tmp, root, so, changed=(), sizes=None, extra="", objs=None):
    write(os.path.join(tmp, "new.so"), so)
    write(os.path.join(tmp, "new.syms.gz"), gzip.compress(syms(sizes, extra).encode()))
    write(os.path.join(tmp, "new.map"), link_map(objs))
    write(os.path.join(tmp, "changed.txt"), "\n".join(changed) + "\n")
    p = subprocess.run([sys.executable, "-I", TOOL, "gate", "--so", os.path.join(tmp, "new.so"),
                        "--syms", os.path.join(tmp, "new.syms.gz"), "--map", os.path.join(tmp, "new.map"),
                        "--changed", os.path.join(tmp, "changed.txt"), "--root", root,
                        "--old-tree", os.path.join(tmp, "old"), "--new-tree", os.path.join(tmp, "new")],
                       capture_output=True, text=True)
    return p.returncode, p.stdout + p.stderr


def carry_cases(tmp, root, rel):
    """the gate's other classes: the port's named data, the blocks, the read-only contents"""
    bad = []
    changes = os.path.join(root, "code_changes.txt")
    # resized data a game thread's code makes the address of: fails; recorded, or a row of
    # state_grown.h for it, passes; a size change of data nothing reaches is not gated
    rc, out = gate(tmp, root, rel, sizes={"pdat": 24})
    if rc == 0 or "FAIL the port's pdat (b) is 24 bytes, v9.9.9-android's 16" not in out or \
            "'resized v9.9.9-android pdat 24' in port/state_legacy/code_changes.txt" not in out:
        bad.append("resized data: exit %d: %s" % (rc, out))
    write(changes, "resized v9.9.9-android pdat 24\n")
    rc, out = gate(tmp, root, rel, sizes={"pdat": 24})
    if rc != 0 or "recorded in code_changes.txt: pdat resized to 24" not in out:
        bad.append("resized data, recorded: exit %d: %s" % (rc, out))
    os.remove(changes)
    tree(os.path.join(tmp, "new"), grown=("pdat", 16, 24))
    rc, out = gate(tmp, root, rel, sizes={"pdat": 24})
    if rc != 0 or "grown at its end (port/platform/state_grown.h): pdat, 16 -> 24" not in out:
        bad.append("resized data, a state_grown.h row: exit %d: %s" % (rc, out))
    tree(os.path.join(tmp, "new"))
    # a block gone, resized, new and not FRESH: each fails naming it; recorded, passes; a
    # new FRESH block is named only
    gone = BLOCK_C.replace('    ico_state_register("x.gone", &gvar, sizeof(gvar), 0);\n', "")
    tree(os.path.join(tmp, "new"), block_c=gone)
    rc, out = gate(tmp, root, rel)
    if rc == 0 or "FAIL the save state block x.gone: gone" not in out or \
            "'block v9.9.9-android x.gone gone'" not in out:
        bad.append("a block gone: exit %d: %s" % (rc, out))
    write(changes, "block v9.9.9-android x.gone gone\n")
    rc, out = gate(tmp, root, rel)
    if rc != 0 or "recorded in code_changes.txt: the block x.gone (gone)" not in out:
        bad.append("a block gone, recorded: exit %d: %s" % (rc, out))
    os.remove(changes)
    tree(os.path.join(tmp, "new"))
    rc, out = gate(tmp, root, rel, sizes={"blk": 40})
    if rc == 0 or "FAIL the save state block x.blk: 40 bytes, v9.9.9-android's 32" not in out:
        bad.append("a block resized: exit %d: %s" % (rc, out))
    for flags, fails in (("0", True), ("ICO_STATE_FRESH", False)):
        tree(os.path.join(tmp, "new"), block_c=BLOCK_C.replace(
            "}\n", '    ico_state_register("x.new", &gvar, sizeof gvar, %s);\n}\n' % flags))
        rc, out = gate(tmp, root, rel)
        if fails and (rc == 0 or "FAIL the save state block x.new: new and not FRESH" not in out) or \
                not fails and (rc != 0 or "a new block x.new (8 bytes), FRESH" not in out):
            bad.append("a new block (%s): exit %d: %s" % (flags, rc, out))
    tree(os.path.join(tmp, "new"))
    # the read-only contents: the load compares a unique name's size alone and finds a merged
    # constant by its bytes, so contents and pieces are counted, never failed
    table(root, rel, ro=True)
    rc, out = gate(tmp, root, library(pool=(0x24, 0x23, 0x21, 0x22)))
    if rc != 0 or "notes: 0 named symbols' contents changed" not in out or \
            "0 merged constants of v9.9.9-android in no pool here" not in out:
        bad.append("the pool's pieces in another order: exit %d: %s" % (rc, out))
    rc, out = gate(tmp, root, library(pool=(0x21, 0x22, 0x25, 0x24), kro=0x12))
    if rc != 0 or "notes: 1 named symbols' contents changed" not in out or \
            "1 merged constants of v9.9.9-android in no pool here" not in out or "16 bytes at 0x3d20" not in out:
        bad.append("a piece gone, kRo's contents changed: exit %d: %s" % (rc, out))
    # a name the release held once that this build repeats: its was line finds it (the release's
    # "local" line names its file: exact; without one, by name, type, size and source); without
    # the line the gate fails, as the load would not find it
    new2 = ("0000000000005300 0000000000000008 b pdup a.c\n"
            "0000000000005400 0000000000000010 b pdup b.c\n")
    srcs = (("port/y/a.c", "static long pdup;\n"), ("port/y/b.c", "static char pdup[16];\n"))
    tree(os.path.join(tmp, "old"), more=srcs[:1])
    tree(os.path.join(tmp, "new"), more=srcs)
    for old_extra, how in (("", "by name, type, size and source"), ("local 0000000000005300 a.c\n", "exact")):
        table(root, rel, extra="0000000000005300 0000000000000008 b pdup\n" + old_extra)
        rc, out = gate(tmp, root, rel, extra=new2)
        if rc == 0 or "FAIL this build's symbol file has no line 'was pdup 5300 8 a.c:pdup'" not in out:
            bad.append("a repeated name, no was line (%s): exit %d: %s" % (how, rc, out))
        rc, out = gate(tmp, root, rel, extra=new2 + "was pdup 5300 8 a.c:pdup\n")
        if rc != 0 or "v9.9.9-android's pdup is a.c:pdup here (%s;" % how not in out:
            bad.append("a repeated name, its was line (%s): exit %d: %s" % (how, rc, out))
    tree(os.path.join(tmp, "old"))
    tree(os.path.join(tmp, "new"))
    # the release's held lines: a variable gone fails only when it lists it (recorded, passes);
    # without held lines one gone with no namesake is listed as not judged; a resized one that
    # only a proven non-position (not_positions.txt) makes the address of is a note
    table(root, rel, extra="0000000000005500 0000000000000008 b pgone\n")
    rc, out = gate(tmp, root, rel)
    if rc != 0 or "1 variables gone with no namesake here, not judged" not in out:
        bad.append("a variable gone, no held lines: exit %d: %s" % (rc, out))
    table(root, rel, extra="0000000000005500 0000000000000008 b pgone\nheld pgone\n")
    rc, out = gate(tmp, root, rel)
    if rc == 0 or "FAIL the port's pgone (b, 8 bytes in v9.9.9-android)" not in out or \
            "'gone v9.9.9-android pgone'" not in out:
        bad.append("a held variable gone: exit %d: %s" % (rc, out))
    write(changes, "gone v9.9.9-android pgone\n")
    rc, out = gate(tmp, root, rel)
    if rc != 0 or "recorded in code_changes.txt: pgone gone" not in out:
        bad.append("a held variable gone, recorded: exit %d: %s" % (rc, out))
    os.remove(changes)
    table(root, rel, extra="0000000000005500 0000000000000008 b pgone\nheld pdat\n")
    rc, out = gate(tmp, root, rel)
    if rc != 0 or "note: 1 variables not found under their name and no was line names" not in out:
        bad.append("a variable gone the release does not hold: exit %d: %s" % (rc, out))
    table(root, rel)
    write(os.path.join(root, "not_positions.txt"), "not_position pWait only on the title\n")
    rc, out = gate(tmp, root, rel, sizes={"pdat": 24})
    if rc != 0 or "note: 1 variables resized" not in out or "pdat 16->24" not in out:
        bad.append("resized data only a proven non-position reaches: exit %d: %s" % (rc, out))
    os.remove(os.path.join(root, "not_positions.txt"))
    table(root, rel)
    return bad


# the merged strings: "0" twice, so its window takes its neighbours; the new build put another
# literal between " (out of memory)" and "Xbox" (v0.12.3's "stop-color")
TEXT_REL = b"Yes\0" b"0\0" b"No\0" b" (out of memory)\0" b"0\0" b"Xbox\0"
TEXT_NEW = b"Yes\0" b"0\0" b"No\0" b" (out of memory)\0" b"0\0" b"stop-color\0" b"Xbox\0"
WORD = STR + TEXT_REL.index(b"y)\0") + 3  # the second "0"


def rohold_cases(tmp, root):
    """the read-only windows the release's states hold by construction (rohold.z)"""
    bad = []
    rel_t = library(text=TEXT_REL)
    img = state_legacy_table.RoImage(rel_t, syms())
    g = state_legacy_table.grow_window(img, WORD, 2)
    if g is None or g[0] >= WORD or g[1] <= WORD + 2:
        return ["the window of \"0\" did not take its neighbours: %r" % (g,)]
    a, z = g
    row = (1, WORD, a, 4 if rel_t[a - 1] == 0 else 0, rel_t[a:z], "pWait+0x20")
    table(root, rel_t, rohold=[row], strings=[(STR, 0x100)])
    new_t = library(text=TEXT_NEW)
    rc, out = gate(tmp, root, new_t)
    if rc == 0 or 'FAIL v9.9.9-android\'s the text "0" at 0x%x (held by construction: pWait+0x20) is missing ' \
            'here' % WORD not in out or "'window v9.9.9-android %x'" % WORD not in out or \
            "the load's literal rule off" not in out:
        bad.append("a text whose window is gone, no literal rule: exit %d: %s" % (rc, out))
    tree(os.path.join(tmp, "new"), more=(("port/platform/state_xbuild.h", "#define ICO_XB_LITERAL_RULE 1\n"),))
    rc, out = gate(tmp, root, new_t)
    if rc != 0 or "0 unrecorded failures; found by its literal 1" not in out or \
            "the load's literal rule on" not in out:
        bad.append("a text whose window is gone, the literal rule: exit %d: %s" % (rc, out))
    # outside the merged strings the literal rule does not apply
    table(root, rel_t, rohold=[row], strings=[(STR + 0x80, 0x80)])
    rc, out = gate(tmp, root, new_t)
    if rc == 0 or "FAIL v9.9.9-android's the text \"0\"" not in out:
        bad.append("a text outside the merged strings: exit %d: %s" % (rc, out))
    tree(os.path.join(tmp, "new"))
    write(os.path.join(root, "code_changes.txt"), "window v9.9.9-android %x\n" % WORD)
    rc, out = gate(tmp, root, new_t)
    if rc != 0 or "recorded in code_changes.txt: v9.9.9-android's the text \"0\"" not in out:
        bad.append("a text whose window is gone, recorded: exit %d: %s" % (rc, out))
    os.remove(os.path.join(root, "code_changes.txt"))
    rc, out = gate(tmp, root, rel_t)
    if rc != 0 or "0 unrecorded failures; found by its window 1" not in out:
        bad.append("the release's own library: exit %d: %s" % (rc, out))
    table(root, rel_t)
    rc, out = gate(tmp, root, new_t)
    if rc != 0 or "read-only windows not judged: the table v9.9.9-android records none" not in out:
        bad.append("a table without rohold.z: exit %d: %s" % (rc, out))
    # dead_at_make: add x8, x8, #0x10 then ...; bl
    bl = 0x94000000
    for name, ws, dead in (("a relative table's base (ldrsw x10, [x8, x11, lsl #2]; add x1, x8, x10)",
                            (0xB8AB790A, 0x8B0A0101), 1),
                           ("stored (str x8, [sp, #8])", (0xF90007E8,), 0),
                           ("kept in x19 (mov x19, x8)", (0xAA0803F3,), 0),
                           ("passed (mov x0, x8)", (0xAA0803E0,), 0)):
        c = struct.pack("<%dI" % (len(ws) + 2), 0x91004108, *ws, bl)
        if state_legacy_table.dead_at_make(c, 0, 8, 0) != dead:
            bad.append("dead_at_make, %s: want %d" % (name, dead))
    bad += dead_paths_cases()
    bad += local_cases(tmp, root)
    bad += jump_cases(tmp, root)
    return bad


JUMP_CASES = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))),
                          "port", "platform", "test", "jump_rule_cases.txt")
JUMP_KEY = "FileManager.c:.rodata.f"


def jump_fixture():
    """port/platform/test/jump_rule_cases.txt: (release bytes, (section offset, size), word offset,
    [(what, given, {offset: bytes}, [(offset, size)], want offset or None)])"""
    rel, sec, word, cases = b"", None, None, []
    for line in open(JUMP_CASES):
        t = line.split()
        if not t or t[0].startswith("#"):
            continue
        if t[0] == "release":
            rel = bytes(int(t[1])) + bytes.fromhex("".join(t[2:]))
        elif t[0] == "jumps":
            sec = (int(t[1]), int(t[2]))
        elif t[0] == "word":
            word = int(t[1])
        elif t[0] == "case":
            what, given, put, lines, want = [x.strip() for x in line[5:].split(";")]
            put = {int(c.split(":")[0]): bytes.fromhex(c.split(":")[1]) for c in put.split()}
            lines = [] if lines == "-" else [(int(c.split(":")[0]), None if c.split(":")[1] == "-" else
                                              int(c.split(":")[1])) for c in lines.split()]
            cases.append((what, given == "1", put, lines, int(want.split()[1]) if want.startswith("ok") else None))
    return rel, sec, word, cases


def jump_cases(tmp, root):
    """the load's object rule on a function's jump tables (ICO_XB_JUMP_RULE), by the fixture the
    load's test (state_name test_jump) reads too"""
    bad = []
    rel, (so_, sz), word, cases = jump_fixture()
    rel_t = library(text=rel + b"\0" * 64)
    img = state_legacy_table.RoImage(rel_t, syms())
    w = STR + word
    g = state_legacy_table.grow_window(img, w, state_legacy_table.text_len(img.at(w)[2], w - img.at(w)[0]))
    if g is None:
        return ["jump rule: the word's window is not unique in the release"]
    row = (1 if rel[word] == 0 else 0, w, g[0], 4 if rel_t[g[0] - 1] == 0 else 0, rel_t[g[0]:g[1]], "f+0x20")
    jrow = (STR + so_, sz, code_hash_a64.xxh3_64(rel[so_:so_ + sz]), 0, JUMP_KEY)
    lrow = (STR + 0x100, 8, code_hash_a64.xxh3_64(bytes(8)), 0, TAB_KEY)  # another object, elsewhere
    rules = "#define ICO_XB_LITERAL_RULE 1\n#define ICO_XB_LOCAL_RULE 1\n#define ICO_XB_JUMP_RULE 1\n"
    tree(os.path.join(tmp, "new"), more=(("port/platform/state_xbuild.h", rules),))
    for what, given, put, lines, want in cases:
        table(root, rel_t, rohold=[row], locals_=[lrow], jumps=[jrow] if given else None)
        text = bytearray(0x100)
        for o, b in put.items():
            text[o:o + len(b)] = b
        extra = "".join("%016x %016x r .rodata.f FileManager.c\n" % (STR + o, z) if z is not None else
                        "%016x r %s\n" % (STR + o, JUMP_KEY) for o, z in lines)
        rc, out = gate(tmp, root, library(text=bytes(text)), extra=extra)
        ok = rc == 0 and ("found by its object" in out if given else True)
        if ok != (want is not None) or (want is None and "FAIL v9.9.9-android's" not in out):
            bad.append("the jump rule, %s: exit %d: %s" % (what, rc, out))
        if want is not None:
            # where the gate's verdict puts the word: its section here at the same offset, or the window
            k = [(a, z) for a, z, _, e in state_legacy_table.private_ro(syms(extra=extra), library(
                text=bytes(text))).get(JUMP_KEY, []) if e]
            if given and not any(a + (w - jrow[0]) == STR + want for a, z in k):
                bad.append("the jump rule, %s: the word does not go to %d" % (what, want))
    tree(os.path.join(tmp, "new"))
    table(root, rel_t)
    return bad


# v0.12.6's pac_MakePacket in small: a 2-byte constant, then a switch table of values (no symbol
# names it), whose first 16 bytes another table repeats, so the window of a word into it grows into
# the constant; the new library pads the table by 8 bytes and changes the object after it
TAB = bytes([0x44, 0, 0, 0, 0x80, 0, 0, 0, 0x48, 0, 0, 0, 0x80, 0, 0, 0, 0x42, 0, 0, 0, 0x80, 0, 0, 0])
TAB_KEY = "Packet.c:.rodata..Lswitch.table.f"


def local_text(pad, after, tab=TAB, twin=TAB):
    return b"\0" * 6 + b"\x8b\0" + b"\0" * pad + tab + after * 8 + twin[:16] + b"\x43"


def local_cases(tmp, root):
    """the load's object rule (ICO_XB_LOCAL_RULE) on a window word inside a compiler-private
    object the release's locals.z records; android_syms_lines' relro lines for such objects"""
    bad = []
    rel_t = library(text=local_text(0, b"\x05"))
    tab_at, word = STR + 8, STR + 16
    img = state_legacy_table.RoImage(rel_t, syms())
    g = state_legacy_table.grow_window(img, word, 0)
    if g is None or g[0] >= tab_at:
        return ["the window of the table's word did not grow into the constant before it: %r" % (g,)]
    row = (0, word, g[0], 0, rel_t[g[0]:g[1]], "f+0x10")
    lrow = (tab_at, len(TAB), code_hash_a64.xxh3_64(TAB), 0, TAB_KEY)
    both = (("port/platform/state_xbuild.h", "#define ICO_XB_LITERAL_RULE 1\n#define ICO_XB_LOCAL_RULE 1\n"),)

    def line(at):
        return "%016x %016x r .rodata..Lswitch.table.f Packet.c\n" % (at, len(TAB))

    cases = (
        # (what, locals.z, the define, the new library's text, its symbol lines, want, in the output)
        ("no locals.z: the window grown into the constant", False, True, local_text(8, b"\x06"),
         line(STR + 16), 1, ("FAIL v9.9.9-android's the read-only data at 0x%x" % g[0],
                             "its object rule off: the table has no locals.z")),
        ("its object at its key and ordinal", True, True, local_text(8, b"\x06"), line(STR + 16), 0,
         ("found by its object 1", "its object rule on (ICO_XB_LOCAL_RULE; 1 compiler-private")),
        ("no ICO_XB_LOCAL_RULE in the new tree", True, False, local_text(8, b"\x06"), line(STR + 16), 1,
         ("its object rule off: this tree's state_xbuild.h has no ICO_XB_LOCAL_RULE",)),
        ("its bytes changed", True, True, local_text(8, b"\x06", tab=TAB[:16] + b"\x41" + TAB[17:]),
         line(STR + 16), 1, ("FAIL v9.9.9-android's the read-only data %s (number 1 of its name) at 0x%x "
                             "(held by construction: f+0x10) is changed here" % (TAB_KEY, word),)),
        ("gone, its window's bytes still there", True, True, rel_t[STR:STR + 0x100], "", 1,
         ("(number 1 of its name) at 0x%x (held by construction: f+0x10) is missing here" % word,)),
    )
    for what, with_l, define, text, extra, want, needles in cases:
        table(root, rel_t, rohold=[row], locals_=[lrow] if with_l else None)
        tree(os.path.join(tmp, "new"), more=both if define else ())
        rc, out = gate(tmp, root, library(text=text), extra=extra)
        if (rc != 0) != bool(want) or any(n not in out for n in needles):
            bad.append("the object rule, %s: exit %d: %s" % (what, rc, out))
    # numbered second, then two of its key with its bytes: by placing the table twice
    text = local_text(8, b"\x06") + b"\0" * 7
    at2 = STR + len(text)
    other = bytes(range(1, 25))
    for what, first, second, want, needle in (
            ("numbered second here", other, TAB, 0, "found by its object (another of its name, by its bytes) 1"),
            ("two of its key with its bytes, neither at its ordinal", other, TAB, 1,
             "is in more than one place here")):
        t = local_text(8, b"\x06", tab=first) + b"\0" * 7 + second + (TAB if want else b"")
        ex = line(STR + 16) + line(at2) + (line(at2 + 24) if want else "")
        table(root, rel_t, rohold=[row], locals_=[lrow])
        tree(os.path.join(tmp, "new"), more=both)
        rc, out = gate(tmp, root, library(text=t), extra=ex)
        if (rc != 0) != bool(want) or needle not in out:
            bad.append("the object rule, %s: exit %d: %s" % (what, rc, out))
    # an object the symbol file gives no size (never exact, as the loader's IcoSymData.exact) is no
    # candidate but counts in the ordinals: unsized at its ordinal and two sized copies of its bytes
    # is refused as the loader refuses it (taking the first sized one would have passed)
    t = local_text(8, b"\x06") + b"\0" * 7 + TAB + TAB
    unsized = "%016x r %s\n" % (STR + 16, TAB_KEY)
    for what, ex, needle in (
            ("unsized at its ordinal, two sized copies", unsized + line(at2) + line(at2 + 24),
             "is in more than one place here"),
            ("unsized alone", unsized, "is changed here")):
        table(root, rel_t, rohold=[row], locals_=[lrow])
        tree(os.path.join(tmp, "new"), more=both)
        rc, out = gate(tmp, root, library(text=t), extra=ex)
        if rc == 0 or needle not in out:
            bad.append("the object rule, %s: exit %d: %s" % (what, rc, out))
    tree(os.path.join(tmp, "new"))
    # the forward path: a build whose symbol file names the table (relro's r line) records a word
    # the code of a paused frame makes into it (pWait's add x19, x10, #0xe10) with the object as its
    # window; unnamed, with the window grown into the constant before it
    m = os.path.join(tmp, "fwd.map")
    write(m, link_map())
    lib = library(change=("pWait", 7, 0x91000000 | (0xE10 << 10) | (10 << 5) | 19), text=local_text(8, b"\x06"))
    for what, ex, want in (
            ("named", line(STR + 16), (0, STR + 16, STR + 16, 0, TAB, "pWait+0x1c")),
            ("unnamed", "", (1, STR + 16, STR + 14, 4, b"\0\0" + TAB[:4], "pWait+0x1c"))):
        rows, _ = state_legacy_table.rohold_rows(lib, syms(extra=ex), m, ROOT, set())
        if rows != [want]:
            bad.append("rohold_rows, the table %s: %r, want %r" % (what, rows, [want]))
    # locals.z's rows, and the row holding a word
    rows = [(0x100, 24, 5, 0, "a.c:.rodata..Lswitch.table.f"), (0x118, 8, 6, 1, "a.c:.rodata..Lswitch.table.f")]
    if state_legacy_table.locals_unpack(state_legacy_table.locals_pack(rows)) != rows or \
            [state_legacy_table.local_at(rows, x) for x in (0xff, 0x100, 0x117, 0x118, 0x11f, 0x120)] != \
            [None, rows[0], rows[0], rows[1], rows[1], None]:
        bad.append("locals.z's rows: %r" % (state_legacy_table.locals_unpack(state_legacy_table.locals_pack(rows)),))
    # the relro lines: a .data.rel.ro object and .rodata ones holding no symbol (an ARM mapping
    # symbol is none: a .L object, a function's jump tables), named without their counters; one
    # holding a symbol (a relative table's reltable.<name>) and the merged strings and constants
    # are not lines
    import android_syms_lines
    m = os.path.join(tmp, "relro.map")
    write(m, "             VMA              LMA     Size Align Out     In      Symbol\n"
             "            3000             3000      100    16 .rodata\n"
             "            3000             3000       18     8         libico_game.a(Packet.c.o):"
             "(.rodata..Lswitch.table.pac_MakePacket.61)\n"
             "            3000             3000        0     1                 $d.37\n"
             "            3018             3018       10     8         libico_game.a(Packet.c.o):"
             "(.rodata..L__const.f.x)\n"
             "            3018             3018       10     1                 kNamed\n"
             "            3028             3028       20     1         <internal>:(.rodata.str1.1)\n"
             "            3048             3048       34     4         libico_game.a(FileManager.c.o):"
             "(.rodata.file_LoadFile)\n"
             "            3048             3048        0     1                 $d.5\n"
             "            307c             307c        8     4         libico_platform.a(y.c.o):"
             "(.rodata.h)\n"
             "            307c             307c        8     1                 reltable.h\n"
             "            3090             3090       10    16         <internal>:(.rodata.cst16)\n"
             "            4000             4000       10    16 .data.rel.ro\n"
             "            4000             4000       10     8         libico_platform.a(x.c.o):"
             "(.data.rel.ro..Lswitch.table.g.3)\n")
    got = android_syms_lines.private_objects(m)
    want = [(0x3000, 0x18, ".rodata..Lswitch.table.pac_MakePacket", "Packet.c", "r"),
            (0x3048, 0x34, ".rodata.file_LoadFile", "FileManager.c", "r"),  # a function's jump tables
            (0x4000, 0x10, ".Lswitch.table.g", "x.c", "d")]
    if got != want:
        bad.append("android_syms_lines private_objects: %r, want %r" % (got, want))
    return bad


NAMESAKE_H = "#define ICO_XB_NAMESAKE_RULE 1\n"
GDATA = "section %016x %06x WA ico_gdata\n" % (HOLD, 0x20)  # the game's data around HOLD


REL1 = ("gRep#1", 3, 0xF9400C20)  # the release's gRep#1: ldr x0, [x1, #24] (its own code, unlike gRep#0's)


def with_taken(root, rows):
    """the table's taken.z of rows (start, class, game, name), as build --map or taken writes it"""
    d = os.path.join(root, "v9.9.9-android")
    b = state_legacy_table.taken_pack(rows)
    write(os.path.join(d, "taken.z"), b)
    with open(os.path.join(d, "manifest.txt"), "a") as f:
        f.write("file taken.z %d %s\n" % (len(b), state_legacy_table.sha(b)))


def namesake_cases(tmp, root, files):
    """the load's verdict on a function pointer (gate_starts): gRep#0's start held in the data
    by a relocation (a menu table's entry, the v0.12.6 Way Test's group_select), the release's
    gRep#0 and gRep#1 of different code, gRep#0 changed with its file (so its frames are
    explained): the gate fails while the new tree's state_xbuild.h lacks ICO_XB_NAMESAKE_RULE (the
    load refuses such a state: rc3's), passes with it (gRep#1 unchanged tells them apart), fails
    with it when both changed, and when the release's two had one code (which was which is not
    known), passes recorded. With the release's taken.z: a function it took and this build lacks
    fails as gone (passes with a not_held.txt proof); a changed namesake neither build takes: no
    start line. start_verdict's table of the load's rule, each refusal a case of its own."""
    bad = []
    cam = [files["camera-root.c"]]
    one = library(change=[REL1, ("gRep#0", 3, 0xF9400820)], hold=0x3000)
    both = library(change=[("gRep#0", 3, 0xF9400820), ("gRep#1", 3, 0xF9400920)], hold=0x3000)
    table(root, library(change=[REL1], hold=0x3000))
    tree(os.path.join(tmp, "new"))
    rc, out = gate(tmp, root, one, cam, extra=GDATA)
    if (rc == 0 or "FAIL v9.9.9-android's states holding the start of gRep#0" not in out or
            "here in the game's data at 0x3f00" not in out or "the namesake rule off" not in out):
        bad.append("a held changed namesake, the load without the rule: exit %d: %s" % (rc, out))
    rc, out = gate(tmp, root, library(change=[REL1], hold=0x3000), cam)
    if rc != 0 or "start of a changed function" in out or " same" not in out:
        bad.append("held namesakes unchanged: exit %d: %s" % (rc, out))
    tree(os.path.join(tmp, "new"), more=[("port/platform/state_xbuild.h", NAMESAKE_H)])
    rc, out = gate(tmp, root, one, cam)
    if (rc != 0 or "translated (its namesakes unchanged at their own numbers): gRep#0" not in out or
            "1 told apart" not in out or "the namesake rule on" not in out):
        bad.append("a held changed namesake, the rule on: exit %d: %s" % (rc, out))
    rc, out = gate(tmp, root, both, cam)
    if rc == 0 or "holding the start of gRep#0" not in out or "holding the start of gRep#1" not in out:
        bad.append("both namesakes changed, the rule on: exit %d: %s" % (rc, out))
    # the release's two of one code: B's first changed, its second the release's code (the probe)
    table(root, library(hold=0x3000))
    rc, out = gate(tmp, root, library(change=[("gRep#0", 3, 0xF9400820)], hold=0x3000), cam)
    if rc == 0 or "FAIL v9.9.9-android's states holding the start of gRep#0" not in out:
        bad.append("the release's two namesakes of one code, the rule on: exit %d: %s" % (rc, out))
    table(root, library(change=[REL1], hold=0x3000))
    tree(os.path.join(tmp, "new"))
    new = [h for h in state_legacy_table.unit_hashes(syms(), [l for l in syms().splitlines()
                                                               if l.startswith("section ")], one, 3)
           if h[0] == 0x3000][0][2]
    write(os.path.join(root, "code_changes.txt"), "changed v9.9.9-android gRep#0 %016x\n" % new)
    rc, out = gate(tmp, root, one, cam)
    if rc != 0 or "refused, recorded in code_changes.txt: gRep#0" not in out:
        bad.append("a held changed namesake, recorded: exit %d: %s" % (rc, out))
    os.remove(os.path.join(root, "code_changes.txt"))
    # the release's taken.z: gGone (its code took it) is not in this build
    table(root, library(change=[REL1]), extra="0000000000003b00 T gGone\n")
    with_taken(root, [(0x3b00, "c", 1, "gGone")])
    rc, out = gate(tmp, root, library(change=[REL1, ("gRep#0", 3, 0xF9400820)]), cam)
    if (rc == 0 or "FAIL v9.9.9-android's states holding the start of gGone (the release's code took its "
            "address)" not in out or "is gone here" not in out or "start of gRep" in out):
        bad.append("a function the release took, gone here: exit %d: %s" % (rc, out))
    write(os.path.join(root, "not_held.txt"), "# proofs\nnot_held gGone only ever passed to qsort\n")
    rc, out = gate(tmp, root, library(change=[REL1, ("gRep#0", 3, 0xF9400820)]), cam)
    if rc != 0 or "no state holds it (not_held.txt): gGone: only ever passed to qsort" not in out:
        bad.append("a function the release took, gone here, proven not held: exit %d: %s" % (rc, out))
    os.remove(os.path.join(root, "not_held.txt"))
    # one more gRep in front, each number's code as it was: its start refused when the release took
    # its address, a note when only this build does
    keep = FUNCS[3]
    for row, want in (((0x3000, "c", 1, "gRep"), 1), ((0x3a00, "c", 0, "pNext"), 0)):
        table(root, library())
        with_taken(root, [row])
        FUNCS[3] = ("gRep", 0x2800, "camera-root.c")
        rc, out = gate(tmp, root, library(hold=0x3000), cam)
        FUNCS[3] = keep
        if (rc != 0) != bool(want) or ("FAIL v9.9.9-android's states holding the start of gRep#0" in out) != \
                bool(want) or ("note: gRep#0 has its code here" in out) == bool(want):
            bad.append("one more of the name in front, taken %s: exit %d: %s" % (row[3], rc, out))
    table(root, library())
    # the load's predicate itself: every refusal a case of its own
    sv = state_legacy_table.start_verdict
    many = list(range(1, 18))
    cases = [(([1, 2], [1, 2], 0, True), "same"), (([1], [5], 0, False), "unique"),
             (([1, 2], [5, 2], 0, True), "told apart"), (([1, 2], [5, 2], 0, False), "refused"),
             (([1, 2], [5, 6], 0, True), "refused"), (([1, 2], [2, 2], 0, True), "refused"),
             (([1, 2, 2], [5, 2, 2], 0, True), "refused"), (([1, 2], [5], 0, True), "refused"),
             (([1, 2], [1], 1, True), "missing"), (([1], [5, 1], 0, True), "refused"),
             # the release's two of one code (which was which is not known)
             (([1, 1], [5, 1], 0, True), "refused"), (([1, 2, 1], [5, 2, 1], 0, True), "refused"),
             # the counts differ: a namesake added (two then three)
             (([1, 2], [5, 2, 7], 0, True), "refused"),
             # its code at its number, but one more of the name: the number proves nothing
             (([1, 2], [1, 2, 7], 0, True), "refused"),
             # an unknown hash: the changed one's own, a namesake's
             (([None, 2], [5, 2], 0, True), "refused"), (([1, None], [5, None], 0, True), "refused"),
             # more namesakes than the load compares (NAMESAKE_MAX), and as many
             ((many, [99] + many[1:], 0, True), "refused"),
             ((many[:16], [99] + many[1:16], 0, True), "told apart")]
    for args, want in cases:
        if sv(*args) != want:
            bad.append("start_verdict%r: %s, want %s" % (args, sv(*args), want))
    return bad


def gone_cases():
    """objcheck's judgment of a function the release's states can hold by its start that the
    objects given no longer define (state_legacy_table.gone_starts, defines_function,
    object_source), on texts in the repository's own layout"""
    bad = []
    slt = state_legacy_table
    old = {
        "port/platform/window_host.c": (
            "static int pipeline_progress(void *ctx, uint32_t done, uint32_t total);\n"
            "static const char *s_title;\n"
            "void open_it(void)\n{\n    set_progress(pipeline_progress, 0);\n    other_progress(1);\n}\n\n"
            "static int pipeline_progress(void *ctx, uint32_t done,\n"
            "                             uint32_t total)\n{\n    return done < total;\n}\n\n"
            "static void SDLCALL log_out(void *user, int category)\n{\n}\n\n"
            "static int cmp(const void *a, const void *b)\n{\n    return 0;\n}\n"),
        "port/platform/window_loss.c": (
            "int other_progress(int x);\n"
            "static int bisect_progress(void *ctx)\n{\n    return other_progress(0);\n}\n"),
        "port/render/rd_x.c": "int other_progress(int x)\n{\n    return x;\n}\n",
        "port/platform/win_only.c": "static int cmp(const void *a, const void *b)\n{\n    return 1;\n}\n",
    }
    for text, nm, want in ((old["port/platform/window_host.c"], "pipeline_progress", True),
                           (old["port/platform/window_host.c"], "log_out", True),
                           (old["port/platform/window_host.c"], "set_progress", False),
                           (old["port/platform/window_host.c"], "other_progress", False),
                           (old["port/platform/window_host.c"], "s_title", False),
                           (old["port/platform/window_loss.c"], "other_progress", False),
                           ("typedef int progress(void *ctx)\n{", "progress", False),
                           ("int f(void);\nint g(void)\n{\n    return f();\n}\n", "f", False),
                           (None, "f", False)):
        if slt.defines_function(text, nm) != want:
            bad.append("defines_function: %s: want %s" % (nm, want))
    paths = sorted(old)
    for obj, want in (("/b/port/platform/CMakeFiles/ico_platform.dir/window_host.c.o", "port/platform/window_host.c"),
                      ("/b/x/window_loss.c.o", "port/platform/window_loss.c"),
                      ("/b/port/render/CMakeFiles/rd.dir/rd_x.c.o", "port/render/rd_x.c"),
                      ("/b/new_file.c.o", None)):
        if slt.object_source(obj, paths) != want:
            bad.append("object_source: %s: %s, want %s" % (obj, slt.object_source(obj, paths), want))
    if slt.object_source("/b/x/a.c.o", ["port/a.c", "ico2/a.c"]) is not None:
        bad.append("object_source: a file name two paths have: want none")
    taken = {"pipeline_progress": "c", "bisect_progress": "c", "other_progress": "d", "cmp": "c"}
    count = {"pipeline_progress": 1, "bisect_progress": 1, "other_progress": 1, "cmp": 1, "log_out": 1}

    def files(nm):
        return [p for p in paths if slt.defines_function(old[p], nm)]

    both = ["port/platform/window_host.c", "port/platform/window_loss.c"]
    kept = {"pipeline_progress", "window_pipeline_progress", "bisect_progress", "open_it", "cmp"}
    for name, sources, defined, proofs, want in (
            ("kept under its name, with a forward", both, kept, {}, []),
            ("renamed", both, kept - {"pipeline_progress"}, {},
             [("port/platform/window_host.c", "pipeline_progress", "c", "FAIL")]),
            ("renamed, proven not held", both, kept - {"pipeline_progress"}, {"pipeline_progress": "why"},
             [("port/platform/window_host.c", "pipeline_progress", "c", "not held")]),
            ("moved to another object given (bisect_progress into window_host.c's)",
             both, kept, {}, []),
            ("moved to an object not given", ["port/platform/window_loss.c"], {"other"}, {},
             [("port/platform/window_loss.c", "bisect_progress", "c", "FAIL")]),
            ("a function never taken gone (log_out, open_it)", both, kept, {}, []),
            ("a name two files define and the library held once", both, kept - {"cmp"}, {},
             [("port/platform/window_host.c", "cmp", "c", "not judged")]),
            ("a taken function its source only calls", both, kept, {}, [])):
        got = slt.gone_starts(taken, count, sources, defined, old.get, files, proofs)
        if got != want:
            bad.append("gone_starts, %s: %s, want %s" % (name, got, want))
    return bad


def source_cases():
    """state_legacy_table.source_starts, the sources' part of the function pointer rule"""
    slt = state_legacy_table
    bad = []
    core = ("static void remade(void *arg);\n"
            "static void remade(void *arg)\n{\n    (void)arg;\n    again();\n}\n\n"
            "void open_it(void)\n{\n    on_host(remade, 0);\n}\n")
    a = "static void tick(void)\n{\n    one();\n}\n"
    b = "static void tick(void)\n{\n    two();\n}\n"
    old = {"port/core.c": core, "port/a.c": a, "port/b.c": b}
    kept = core.replace("static void remade(void *arg)\n{", "__attribute__((noinline)) static void remade(void *arg)\n{")
    for name, change, settled, want in (
            ("unchanged", {}, (), []),
            ("gone, its prototype and a call left",
             {"port/core.c": "static void remade(void *arg);\nvoid f(void)\n{\n    remade(0);\n}\n"}, (), ["remade"]),
            ("gone, settled", {"port/core.c": "void f(void)\n{\n}\n"}, ("remade",), []),
            ("kept behind an attribute", {"port/core.c": kept}, (), []),
            ("changed, the name once", {"port/core.c": core.replace("again", "anew")}, (), []),
            ("moved to another file", {"port/core.c": "", "port/moved.c": core}, (), []),
            ("a second static of the name", {"port/new.c": "static int remade(int x,\n                  int y)\n{\n}\n"},
             (), ["remade"]),
            ("a third namesake", {"port/new.c": a}, (), ["tick"]),
            ("one of two gone", {"port/b.c": "int x;\n"}, (), ["tick"]),
            ("one of two changed", {"port/b.c": b.replace("two", "three")}, (), []),
            ("one of two changed, a comment in the other",
             {"port/a.c": a.replace("one();", "one(); /* now */"), "port/b.c": b.replace("two", "three")}, (), []),
            ("both of two changed", {"port/a.c": a.replace("one", "zero"), "port/b.c": b.replace("two", "three")},
             (), ["tick"])):
        new = dict(old)
        new.update(change)
        got = [nm for nm, _ in slt.source_starts({"remade", "tick", "library_fn"}, slt.source_functions(old.items()),
                                                 slt.source_functions(new.items()), settled)]
        if got != want:
            bad.append("source_starts, %s: %s, want %s" % (name, got, want))
    # a waiting thread's stack: one more function of a name it can hold a word inside fails,
    # as many or fewer do not, nor a name it cannot, nor one the release's text does not define
    for name, change, want in (
            ("unchanged", {}, []),
            ("a second static of the name", {"port/new.inc": "static int remade(int x)\n{\n    return x;\n}\n"},
             ["remade"]),
            ("only called in a new file", {"port/new.c": "void f(void)\n{\n    remade(0);\n}\n"}, []),
            ("gone", {"port/core.c": ""}, []),
            ("a third of a name no thread sits in", {"port/new.c": a}, []),
            ("a new name twice", {"port/new.c": "void lib(void)\n{\n}\n", "port/n2.c": "void lib(void)\n{\n}\n"}, [])):
        got = [nm for nm, _ in slt.source_namesakes({"remade", "lib"}, slt.source_functions(old.items()),
                                                    slt.source_functions({**old, **change}.items()))]
        if got != want:
            bad.append("source_namesakes, %s: %s, want %s" % (name, got, want))
    # a port header's change that changes an unchanged game file's code
    head = "/* reads */\nbool rd_read(void *dst,\n             int *w);\n#define WIDE(x) ((x) * 2)\n" \
        "static inline int twice(int x)\n{\n    return x + x;\n}\n"
    game = "#include \"game.h\"\n\nvoid shot(void)\n{\n    if (rd_read(0, 0)) {\n        use(WIDE(twice(1)));\n    }\n}\n\n" \
        "void leaf(void)\n{\n    rd_read(0, 0);\n}\n"
    tree_was = {"ico2/a.c": game, "ico2/game.h": "#include \"rd.h\"\n", "port/rd.h": head, "port/other.h": "int own(int x);\n"}
    for name, change, settled, want in (
            ("unchanged", {}, (), []),
            ("a function made a macro", {"port/rd.h": head.replace(
                "bool rd_read(void *dst,", "#define rd_read(...) rd_read_at(HERE, __VA_ARGS__)\nbool rd_read_at(P p, void *dst,")},
             (), ["shot"]),
            ("the same, recorded", {"port/rd.h": head.replace("bool rd_read(", "bool rd_read2(")}, ("shot",), []),
            ("a macro over the prototype", {"port/rd.h": head + "#define rd_read(d, w) (rd_read)(d, w)\n"}, (), ["shot"]),
            ("a parameter's type", {"port/rd.h": head.replace("int *w", "long *w")}, (), ["shot"]),
            ("a macro's text", {"port/rd.h": head.replace("* 2", "* 3")}, (), ["shot"]),
            ("an inline body", {"port/rd.h": head.replace("x + x", "2 * x")}, (), ["shot"]),
            ("a function gone", {"port/rd.h": head.replace("rd_read", "rd_read2")}, (), ["shot"]),
            ("comments, line ends and a new function", {"port/rd.h": head.replace("reads", "a read").replace(
                "\n             int", " int") + "int more(void);\n"}, (), []),
            ("the prototype in another header", {"port/rd.h": "#include \"reads.h\"\n", "port/reads.h": head}, (), []),
            ("a header the game does not include", {"port/other.h": "#define use(x) other(x)\n"}, (), []),
            ("the game's file changed too", {"port/rd.h": head.replace("* 2", "* 3"), "ico2/a.c": game + "int n;\n"},
             (), [])):
        got = [nm for nm, _ in slt.source_port_calls({"shot", "use"}, tree_was, {**tree_was, **change}, settled)]
        if got != want:
            bad.append("source_port_calls, %s: %s, want %s" % (name, got, want))
    # frames.z's bits by the symbol file's order
    with tempfile.TemporaryDirectory() as d:
        syms = "".join("%016x t f%d\n" % (0x1000 + 16 * i, i) for i in range(10)) + \
            "section 0000000000001000 0000a0 AX .text\n"
        with open(os.path.join(d, slt.FRAMES), "wb") as f:
            f.write(slt.deflate(bytes([0b10000001, 0b10])))
        got = slt.frame_names(d, syms)
    if got != {"f0", "f7", "f9"}:
        bad.append("frame_names: %s" % sorted(got))
    # the files a release candidate alone compiles are no part of it: the CMake block's, not its
    # comments' nor the next block's, and the bench's in the renderer's library
    with tempfile.TemporaryDirectory() as d:
        write(os.path.join(d, "CMakeLists.txt"),
              "    if(ICO_RC_TOOLS AND ANDROID)\n        # port/a/said.c\n"
              "        target_sources(ico_pc PRIVATE port/a/one.c\n                                      port/a/two.c)\n"
              "        if(NOT X)\n            target_sources(ico_pc PRIVATE port/a/three.c)\n        endif()\n"
              "    endif()\n    target_sources(ico_pc PRIVATE port/a/kept.c)\n")
        got = slt.rc_sources(d) - set(slt.RC_LINKED)
    if got != {"port/a/one.c", "port/a/two.c", "port/a/three.c"}:
        bad.append("rc_sources: %s" % sorted(got))
    return bad


def thread_cases(tmp):
    """state_legacy_table.thread_functions: the functions threads are started with, as the game's
    sources write the call, and the waits the gate names, still in the game's sources"""
    bad = []
    path = os.path.join(tmp, "threads")
    for name, text, want in (
            ("plain", "    iosThreadCreate(&th, 1, body, 0, stack, 64, 15);\n", {"body"}),
            ("a cast thread", "    iosThreadCreate((IOSThread *)th, 6, body, 0, stack, 64, 27);\n", {"body"}),
            ("a member, over two lines", "    iosThreadCreate(&th->th, 4,\n                    body, th, stack, 64, 1);\n",
             {"body"}),
            ("another call", "    iosThreadStart(&th);\n    other(&th, 1, body, 0);\n", set())):
        tree(path, more=[("ico2/t.c", "void f(void)\n{\n" + text + "}\n")])
        got = state_legacy_table.thread_functions(path)
        if got != want:
            bad.append("thread_functions, %s: %s, want %s" % (name, sorted(got), sorted(want)))
    shutil.rmtree(path, ignore_errors=True)
    got = state_legacy_table.thread_functions(ROOT)
    if not {"scheduler", "Main", "iosCdvdManager", "iosCdvdStManager"} <= got:
        bad.append("thread_functions of the game's sources: %s" % sorted(got))
    text = "".join(open(os.path.join(ROOT, "ico2/fumi/ios", f), errors="replace").read()
                   for f in ("message.c", "thread.c"))
    for nm in state_legacy_table.WAIT_FUNCTIONS:
        if not state_legacy_table.defines_function(text, nm):
            bad.append("the wait %s is not in the game's sources" % nm)
    return bad


def inside_cases(tmp):
    """state_carry_check.py legacy on the load's answer for a word inside a function that the saved
    data alone holds (state_legacy_judge.c judge_insides): one refused fails for the last release and
    for an earlier one, is listed for a release candidate; none refused passes; an answer without
    the count is an error, not a pass"""
    bad = []
    counts = ("starts 1 same 1 unique 0 told 0 refused 0 from taken.z\n"
              "locals windows 0 inside 0 found 0 refused 0 objects 0\n")
    refused = "inside refused snprintf#133 1 program words in live memory had no translation\n"
    stack = "stack refused thStart#1 the check refuses it: the function thStart changed\n"
    clean = "insides 9 refused 0 stacks 7 refused 0 stale 2 gone 2\n"
    args = argparse.Namespace(records=os.path.join(tmp, "none"), binary="lib.so")
    keep = state_carry_check.run_legacy_probe

    def judge(answer, kind, newest):
        state_carry_check.run_legacy_probe = lambda *_a, **_k: (0, answer)
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            n = state_carry_check.legacy_one(args, None, None, tmp, None, None, kind, "v9.9.9-android", "c", newest)
        return n, out.getvalue()

    try:
        lost = counts + refused + clean.replace("9 refused 0", "9 refused 1")
        for kind, newest, want in (("release", True, 1), ("release", False, 1), ("rc", False, 0)):
            n, out = judge(lost, kind, newest)
            if n != want or ("FAIL" in out) != bool(want) or "snprintf#133" not in out:
                bad.append("a word inside a function refused (%s, newest %s): %d: %s" % (kind, newest, n, out))
        # on a waiting thread's stack, a function whose code is here: fails for each release whose
        # table says where a thread can sit, listed for one whose table does not
        lost = counts + stack + clean.replace("7 refused 0", "7 refused 1")
        for kind, newest, says, want in (("release", True, True, 1), ("release", False, True, 1),
                                         ("release", False, False, 0), ("rc", False, True, 0)):
            n, out = judge(lost if says else lost.replace("gone 2", "gone 2 no-frames"), kind, newest)
            if n != want or ("FAIL" in out) != bool(want) or "thStart" not in out:
                bad.append("a word on a stack refused, its function here (%s, newest %s, frames %s): %d: %s" % (
                    kind, newest, says, n, out))
        n, out = judge(counts + clean, "release", True)
        if n != 0 or "FAIL" in out or "in dead stack 9, 0 refused" not in out:
            bad.append("no word inside a function refused: %d: %s" % (n, out))
        # a table that does not say where a thread can sit: the last release's must
        for newest in (True, False):
            n, out = judge(counts + clean.replace("gone 2", "gone 2 no-frames"), "release", newest)
            if n != newest or ("FAIL the newest release's table must have frames.z" in out) != newest:
                bad.append("a table without frames.z (newest %s): %d: %s" % (newest, n, out))
        try:
            judge(counts, "release", True)
            bad.append("an answer without the count of words inside a function passes")
        except state_carry_check.Fail:
            pass
    finally:
        state_carry_check.run_legacy_probe = keep
    return bad


def home_cases(tmp, root, rel):
    """a repeated name's number and code hash the same here, its function another file's
    (gate_homes): one static gone and one of its shape added elsewhere"""
    bad = []
    one = "libico_game.a(camera-root.c.o)"
    gone = {0x3000: "libico_game.a(way_new.c.o)"}
    rc, out = gate(tmp, root, rel)
    if rc != 0 or "2 functions of a repeated name its states can hold and the load finds by their " \
            "number, 0 from another file" not in out:
        bad.append("the release's own objects: exit %d: %s" % (rc, out))
    rc, out = gate(tmp, root, rel, objs=gone)
    if rc == 0 or "FAIL gRep#0 is libico_game.a:way_new.c's here and libico_game.a:camera-root.c's in " \
            "v9.9.9-android" not in out or "FAIL gRep#1" in out:
        bad.append("another file's function at its number: exit %d: %s" % (rc, out))
    changes = os.path.join(root, "code_changes.txt")
    for obj, want in (("libico_game.a:way_new.c", 0), ("libico_game.a:other.c", 1)):
        write(changes, "home v9.9.9-android gRep#0 %s\n" % obj)
        rc, out = gate(tmp, root, rel, objs=gone)
        if (rc != 0) != bool(want) or ("recorded in code_changes.txt: gRep#0" in out) == bool(want):
            bad.append("the same, recorded as %s: exit %d: %s" % (obj, rc, out))
    os.remove(changes)
    # its code changed too: the load refuses it by its hash, nothing to tell
    rc, out = gate(tmp, root, library(change=("gRep#0", 3, 0xF9400820)), ["ico2/x.c"], objs=gone)
    if "FAIL gRep#0 is " in out:
        bad.append("another file's function, its code another: exit %d: %s" % (rc, out))
    # the last release's table must have the rows
    os.rename(os.path.join(root, "v9.9.9-android", "homes.z"), os.path.join(tmp, "homes.keep"))
    rc, out = gate(tmp, root, rel)
    if rc == 0 or "FAIL v9.9.9-android has no homes.z" not in out:
        bad.append("no homes.z: exit %d: %s" % (rc, out))
    os.rename(os.path.join(tmp, "homes.keep"), os.path.join(root, "v9.9.9-android", "homes.z"))
    # a file moved to another target or folder is the same source; one of two alike is not known
    same = state_legacy_table.same_home
    for old, now, olds, nows, want in (
            (one, one, [one, one], [one, one], True),
            ("libico_game.a:way.c", "port/x/way.c", ["libico_game.a:way.c", "clip.c"], ["port/x/way.c", "clip.c"],
             True),
            ("a/way.c", "b/way.c", ["a/way.c", "c/way.c"], ["b/way.c", "c/way.c"], False),
            ("a/way.c", "a/clip.c", ["a/way.c"], ["a/clip.c"], False), ("-", "-", ["-"], ["-"], False)):
        if same(old, now, olds, nows) != want:
            bad.append("same_home(%s, %s): not %s" % (old, now, want))
    return bad


def frame_cases():
    """state_legacy_table.frame_words on hand-made units: the functions a paused thread can sit in.
    A leaf, one that calls plain imports and one that only another such calls cannot; the yield,
    whatever reaches it by a call, a tail branch, a conditional branch or by running on into it,
    a call or a jump through a register, a call of an import that calls back or is not known, a
    branch into no function and, once funopen is imported, stdio can"""
    ret, nop = 0xD65F03C0, 0xD503201F
    base, step = 0x1000, 0x10
    names = ["ico_fiber_yield", "leaf", "calls", "tails", "cond", "tests", "runs_on", "after", "blr", "br",
             "caller_of_br", "plain", "calls_plain", "sorts", "unknown", "nowhere", "prints", "same", "same"]
    at = {n: base + step * i for i, n in enumerate(names)}  # "same": its second
    plt = {0x8000: "vsnprintf", 0x8010: "qsort", 0x8020: "SDL_Delay", 0x8030: "fputs"}

    def b(op, i, to):  # a B or BL as the unit's second word
        return op | ((to - (base + step * i + 4)) // 4) & 0x3FFFFFF

    def words(i, n):
        bl, tail = 0x94000000, 0x14000000
        two = {"calls": b(bl, i, at["ico_fiber_yield"]), "tails": b(tail, i, at["calls"]),
               "cond": 0x54000000 | (((at["calls"] - (base + step * i + 4)) // 4) & 0x7FFFF) << 5,
               "tests": 0x36000000 | (((at["calls"] - (base + step * i + 4)) // 4) & 0x3FFF) << 5,
               "blr": 0xD63F0100, "br": 0xD61F0100, "caller_of_br": b(bl, i, at["br"]),
               "plain": b(bl, i, 0x8000), "calls_plain": b(bl, i, at["plain"]), "sorts": b(bl, i, 0x8010),
               "unknown": b(bl, i, 0x8020), "nowhere": b(bl, i, 0x9000), "prints": b(bl, i, 0x8030)}.get(n, nop)
        if n == "same" and i == len(names) - 1:
            two = b(bl, i, at["calls"])  # the second of the name alone
        # runs_on has no return: it goes on into the unit after it, a caller of the yield
        last = nop if n == "runs_on" else ret
        if n == "after":
            two = b(bl, i, at["ico_fiber_yield"])
        return [nop, two, last, nop]

    so = b"".join(struct.pack("<4I", *words(i, n)) for i, n in enumerate(names))
    units = [(base + step * i, base + step * (i + 1), n) for i, n in enumerate(names)]
    loads = [(base, 0, len(so))]
    keep = state_legacy_table.plt_names
    bad = []
    try:
        for more, prints in (({}, False), ({0x8040: "funopen"}, True)):
            state_legacy_table.plt_names = lambda _so, _m=more: {**plt, **_m}
            held = state_legacy_table.frame_words(units, so, loads)
            got = [n + ("#2" if n == "same" and a == at["same"] else "") for a, _, n in units if a in held]
            want = ["ico_fiber_yield", "calls", "tails", "cond", "tests", "runs_on", "after", "blr", "br",
                    "caller_of_br", "sorts", "unknown", "nowhere"] + (["prints"] if prints else []) + ["same#2"]
            if got != want:
                bad.append("the functions a paused thread can sit in: %s, not %s" % (got, want))
    finally:
        state_legacy_table.plt_names = keep
    return bad


def dead_paths_cases():
    """dead_at_make, main's conservative rules (straight-line from the making word, held at any
    conditional branch, at a branch out of the unit and with the value in x0 to x7 or x19 to x30)
    with an exact decoder underneath: each case must stay held but the few dead ones"""
    bad = []
    add8, bl, ret, nop = 0x91004108, 0x94000000, 0xD65F03C0, 0xD503201F
    out = 0x14000040  # b +0x100: out of the unit
    # each: the code from the making word, the register made, want
    for name, ws, rd, dead in (
            ("a cbz (held at a conditional branch)", (add8, 0x34000049, bl, bl), 8, 0),
            ("a tbz", (add8, 0x36180049, bl, bl), 8, 0),
            ("a loop's way back (ldr x10, [x8]; cbnz w9 back)", (add8, 0xF940010A, 0x35FFFFE9, bl), 8, 0),
            ("madd's Ra is a source (madd x12, x10, x11, x9; mov x19, x12)",
             (0x91004129, 0x9B0B254C, 0xAA0C03F3, bl), 9, 0),
            ("mrs (a system instruction)", (add8, 0xD53BD048, 0xAA0803F3, bl), 8, 0),
            ("ccmp writes no register (mov x4, x8; ccmp w1, #0, #4, ne; mov x19, x4)",
             (add8, 0xAA0803E4, 0x7A401824, 0xAA0403F3, bl), 8, 0),
            ("prfm writes no register (mov x0, x8; prfm pldl1keep, [x1]; mov x19, x0)",
             (add8, 0xAA0803E0, 0xF9800020, 0xAA0003F3, bl), 8, 0),
            ("prfm, register offset (mov x0, x8; prfm [x1, x2]; mov x19, x0)",
             (add8, 0xAA0803E0, 0xF8A26820, 0xAA0003F3, bl), 8, 0),
            ("prfum (mov x0, x8; prfum [x1, #1]; mov x19, x0)", (add8, 0xAA0803E0, 0xF8801020, 0xAA0003F3, bl), 8, 0),
            ("swp stores Rs (swp x8, x9, [x10])", (add8, 0xF8288149, ret), 8, 0),
            ("stadd stores Rs (stadd x8, [x10])", (add8, 0xF828015F, ret), 8, 0),
            ("extr reads Rm (extr x19, x9, x8, #0)", (add8, 0x93C80133, bl), 8, 0),
            ("bfxil keeps the rest of Rd (bfxil x8, x10, #0, #1; mov x19, x8)",
             (add8, 0xB3400148, 0xAA0803F3, bl), 8, 0),
            ("setf8 writes no register (in x13; setf8 w1; mov x19, x13)",
             (0x910041AD, 0x3A00082D, 0xAA0D03F3, bl), 13, 0),
            ("rmif writes no register (in x10; rmif x1, #3, #10; mov x19, x10)",
             (0x9100414A, 0xBA01842A, 0xAA0A03F3, bl), 10, 0),
            ("stur to the stack (stur x8, [sp, #-8])", (add8, 0xF81F83E8, ret), 8, 0),
            ("stlr (mov x0, x8; stlr x0, [x10])", (add8, 0xAA0803E0, 0xC89FFD40, ret), 8, 0),
            ("fmov to a SIMD register (fmov d0, x8)", (add8, 0x9E670100, bl), 8, 0),
            ("ins to a SIMD register (mov v0.d[1], x8)", (add8, 0x4E181D00, bl), 8, 0),
            ("an instruction it does not know (udf)", (add8, 0x00000000, bl), 8, 0),
            ("kept in x28 at a call (mov x28, x8; bl)", (add8, 0xAA0803FC, bl), 8, 0),
            ("kept in x30 at a return (mov x30, x8; ret)", (add8, 0xAA0803FE, ret), 8, 0),
            ("returned in x0 (mov x0, x8; ret)", (add8, 0xAA0803E0, ret), 8, 0),
            ("returned in x1 (mov x1, x8; ret)", (add8, 0xAA0803E1, ret), 8, 0),
            ("left in x2 at a return (mov x2, x8; ret)", (add8, 0xAA0803E2, ret), 8, 0),
            ("left in x9 at a return", (add8, 0xAA0803E9, ret), 8, 1),
            ("in x2 at a call (mov x2, x8; bl)", (add8, 0xAA0803E2, bl, ret), 8, 0),
            ("in x0 at a blr (mov x0, x8; blr x9)", (add8, 0xAA0803E0, 0xD63F0120), 8, 0),
            ("in x9 at a blr", (add8, 0xAA0803E9, 0xD63F0120), 8, 1),
            ("a br (br x9)", (add8, 0xD61F0120), 8, 0),
            ("in x9 at a branch out of the unit (mov x9, x8; b out)", (add8, 0xAA0803E9, out), 8, 0),
            ("more words than DEAD_STEPS before the call",
             (add8,) + (nop,) * state_legacy_table.DEAD_STEPS + (bl,), 8, 0),
            ("fewer words than DEAD_STEPS before the call",
             (add8,) + (nop,) * (state_legacy_table.DEAD_STEPS - 2) + (bl,), 8, 1)):
        c = struct.pack("<%dI" % len(ws), *ws)
        if state_legacy_table.dead_at_make(c, 0, rd, 0) != dead:
            bad.append("dead_at_make, %s: want %d" % (name, dead))
    return bad


def main():
    bad = []
    tmp = tempfile.mkdtemp(prefix="state_legacy_gate-")
    try:
        root = os.path.join(tmp, "legacy")
        rel = library()
        table(root, rel)
        tree(os.path.join(tmp, "old"))
        tree(os.path.join(tmp, "new"))
        files = {}
        for dp, _, fs in os.walk(os.path.join(ROOT, "ico2")):
            for f in fs:
                if f in ("act_bird.c", "camera-root.c"):
                    files[f] = os.path.relpath(os.path.join(dp, f), ROOT)
        if len(files) != 2:
            sys.exit("state_legacy_gate_test: the game sources act_bird.c and camera-root.c are not in ico2/")
        rc, out = gate(tmp, root, rel)
        if (rc != 0 or "5 game functions that can hold a paused frame, 0 differ" not in out or
                "2 port functions a paused game thread can sit in, 0 differ" not in out or
                "2 save state blocks there, 2 here, 0 differ unrecorded" not in out or
                "the port's named data: 0 unrecorded failures" not in out or
                "read-only contents not compared: the table v9.9.9-android records none" not in out):
            bad.append("the same code: exit %d: %s" % (rc, out))
        # gYield's ldr x0, [x9] -> [x9, #8]: a real change, its file unchanged
        changed = library(change=("gYield", 6, 0xF9400520))
        rc, out = gate(tmp, root, changed)
        if rc == 0 or "FAIL gYield" not in out or files["act_bird.c"] not in out or "code_changes.txt" not in out:
            bad.append("a changed yielding function, its file unchanged: exit %d: %s" % (rc, out))
        rc, out = gate(tmp, root, changed, [files["act_bird.c"]])
        if rc != 0 or "changed with its source %s: gYield" % files["act_bird.c"] not in out:
            bad.append("the same, its file changed: exit %d: %s" % (rc, out))
        # the same where gYield is a thread's own function: every state holds its frame
        tree(os.path.join(tmp, "new"), more=[("ico2/t.c", "void f(void)\n{\n    iosThreadCreate(&th, 1, gYield, 0,\n"
                                              "                    stack, 64, 15);\n}\n")])
        rc, out = gate(tmp, root, changed, [files["act_bird.c"]])
        if rc == 0 or "FAIL gYield (%s) is a thread's own function" % files["act_bird.c"] not in out:
            bad.append("the same, a thread's own function: exit %d: %s" % (rc, out))
        bad += thread_cases(tmp)
        bad += inside_cases(tmp)
        bad += frame_cases()
        tree(os.path.join(tmp, "new"))
        bad += home_cases(tmp, root, rel)
        tree(os.path.join(tmp, "new"))
        # the same function under the name of a wait the threads sleep in, no thread started
        keep = FUNCS[1]
        for wait in state_legacy_table.WAIT_FUNCTIONS:
            FUNCS[1] = (wait,) + keep[1:]
            table(root, rel)
            rc, out = gate(tmp, root, changed, [files["act_bird.c"]])
            if rc == 0 or "FAIL %s (%s) is a wait the game's threads sleep in" % (wait, files["act_bird.c"]) not in out:
                bad.append("a changed wait, %s: exit %d: %s" % (wait, rc, out))
            rc, out = gate(tmp, root, rel)
            if rc != 0:
                bad.append("the wait %s unchanged: exit %d: %s" % (wait, rc, out))
        FUNCS[1] = keep
        table(root, rel)
        new = [h for h in state_legacy_table.unit_hashes(syms(), [l for l in syms().splitlines()
                                                                   if l.startswith("section ")], changed, 3)
               if h[0] == 0x1ff0][0][2]
        write(os.path.join(root, "code_changes.txt"), "# made on purpose\nchanged v9.9.9-android gYield %016x\n" % new)
        rc, out = gate(tmp, root, changed)
        if rc != 0 or "recorded in code_changes.txt: gYield" not in out:
            bad.append("the same, recorded: exit %d: %s" % (rc, out))
        write(os.path.join(root, "code_changes.txt"), "changed v9.9.9-android gYield %016x\n" % (new ^ 1))
        rc, out = gate(tmp, root, changed)
        if rc == 0 or "FAIL gYield" not in out:
            bad.append("the same, recorded with another hash: exit %d: %s" % (rc, out))
        os.remove(os.path.join(root, "code_changes.txt"))
        # the indirect caller is gated, the leaf is not
        rc, out = gate(tmp, root, library(change=("gIndirect", 3, 0xF9400820)))
        if rc == 0 or "FAIL gIndirect" not in out:
            bad.append("a changed indirect caller: exit %d: %s" % (rc, out))
        # a repeated name: compared by its ordinal; the second one changed fails naming it
        rc, out = gate(tmp, root, library(change=("gRep#1", 3, 0xF9400820)))
        if rc == 0 or "FAIL gRep#1" not in out or "FAIL gRep#0" in out:
            bad.append("a changed repeated name, by ordinal: exit %d: %s" % (rc, out))
        rc, out = gate(tmp, root, library(change=("gLeaf", 0, 0xF9400820)))
        if rc != 0:
            bad.append("a changed function that can hold no frame: exit %d: %s" % (rc, out))
        # a port function a paused game thread can sit in: gated, recorded
        changed = library(change=("pWait", 3, 0xF9400820))
        rc, out = gate(tmp, root, changed)
        if rc == 0 or "FAIL the port's pWait" not in out or "1 unrecorded" not in out:
            bad.append("a changed port wait: exit %d: %s" % (rc, out))
        new = [h for h in state_legacy_table.unit_hashes(syms(), [l for l in syms().splitlines()
                                                                   if l.startswith("section ")], changed, 3)
               if h[0] == 0x3880][0][2]
        write(os.path.join(root, "code_changes.txt"), "changed v9.9.9-android pWait %016x\n" % new)
        rc, out = gate(tmp, root, changed)
        if rc != 0 or "recorded in code_changes.txt: the port's pWait" not in out:
            bad.append("a changed port wait, recorded: exit %d: %s" % (rc, out))
        os.remove(os.path.join(root, "code_changes.txt"))
        # the same, proven no position at a save (not_positions.txt): passes, named with its proof
        write(os.path.join(root, "not_positions.txt"), "# proofs\nnot_position pWait only on the title\n")
        rc, out = gate(tmp, root, changed)
        if (rc != 0 or "not a position at a save (not_positions.txt): the port's pWait: only on the title"
                not in out or "1 port functions a paused game thread can sit in" not in out):
            bad.append("a changed port wait, not a position: exit %d: %s" % (rc, out))
        os.remove(os.path.join(root, "not_positions.txt"))
        # a function before a pointer's target, ending in a call: noted, not failed
        rc, out = gate(tmp, root, library(change=("pEnd", 0, 0xD503201F)))
        if rc != 0 or "through a function pointer (the load reads the state's bytes for it): pEnd" not in out:
            bad.append("a changed function before a pointer's target: exit %d: %s" % (rc, out))
        # the linker's patch site: rules 3 hash it as the load (the gate passes), rules 2 do not
        patched = library(patch=True)
        rc, out = gate(tmp, root, patched)
        if rc != 0 or "0 differ" not in out:
            bad.append("the new library with an erratum patch site: exit %d: %s" % (rc, out))
        bad += namesake_cases(tmp, root, files)
        bad += gone_cases()
        bad += source_cases()
        table(root, rel)
        tree(os.path.join(tmp, "new"))
        bad += carry_cases(tmp, root, rel)
        bad += rohold_cases(tmp, root)
        table(root, rel)
        t_rel = code_hash_a64.Text(rel[TEXT_LO:TEXT_HI], TEXT_LO)
        t_new = code_hash_a64.Text(patched[TEXT_LO:TEXT_HI], TEXT_LO)
        r2 = [code_hash_a64.code_hash(lib[0x1ff0:0x2014], 0x1ff0, 2, t) for lib, t in ((rel, t_rel), (patched, t_new))]
        r3 = [code_hash_a64.code_hash(lib[0x1ff0:0x2014], 0x1ff0, 3, t) for lib, t in ((rel, t_rel), (patched, t_new))]
        if r2[0] == r2[1] or r3[0] != r3[1]:
            bad.append("the patch site: rules 2 %s, rules 3 %s (want apart, alike)" % (r2, r3))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    for b in bad:
        print("state_legacy_gate_test: FAIL " + b)
    print("state_legacy_gate_test: %s" % ("ok" if not bad else "%d failures" % len(bad)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

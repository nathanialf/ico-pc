#!/usr/bin/env python3
"""tools/check_elf_floor.py --glibc X.Y [--glibcxx none|X.Y.Z] [--expect-above] FILE...
tools/check_elf_floor.py --selftest

The Linux packages' system floor, as a gate: every FILE is an ELF the
package ships, and none may need a glibc symbol version above --glibc, nor
(with --glibcxx none, the default) any libstdc++ version at all: the
packages link libstdc++ statically.  tools/package_linux.sh runs it on the
program, its tool, the SDL3 library and the AppImage's runtime; ctest
glibc_floor_probe runs it on a small program built with the build's own
flags (port/platform/glibc_floor.h is what keeps the versions down).

The file is read directly (the version-needs section, SHT_GNU_verneed, with
the dynamic symbols and their version indices), so it works on an ELF of
any architecture with no binutils.  A static program has no version needs
and passes; that is said in its line.

Output, one line a file:
  <file>: needs glibc 2.35 (floor 2.35), libstdc++ none: ok
  <file>: needs glibc 2.38 (floor 2.35): ABOVE THE FLOOR: GLIBC_2.38: fmod, __isoc23_strtol
--expect-above inverts the verdict for the tests' sabotage arm: exit 0 only
when every FILE is above the floor.

Exit 0 when every file is at or under the floor, 1 when one is not, 2 for a
file that is not an ELF or cannot be read.
"""
import argparse
import struct
import sys

SHT_GNU_VERNEED = 0x6FFFFFFE
SHT_GNU_VERSYM = 0x6FFFFFFF
SHT_DYNSYM = 11


class NotElf(Exception):
    pass


def vkey(text):
    """'2.2.5' -> (2, 2, 5); raises ValueError for anything else."""
    return tuple(int(p) for p in text.split("."))


def cstr(blob, at):
    end = blob.index(b"\0", at)
    return blob[at:end].decode("ascii", "replace")


def read_needs(data):
    """The version needs of an ELF image: {version name: [symbol, ...]}."""
    if len(data) < 64 or data[:4] != b"\x7fELF":
        raise NotElf("not an ELF file")
    is64 = data[4] == 2
    end = "<" if data[5] == 1 else ">"
    if is64:
        shoff, = struct.unpack_from(end + "Q", data, 0x28)
        shentsize, shnum = struct.unpack_from(end + "HH", data, 0x3A)
    else:
        shoff, = struct.unpack_from(end + "I", data, 0x20)
        shentsize, shnum = struct.unpack_from(end + "HH", data, 0x2E)
    secs = []
    for i in range(shnum):
        at = shoff + i * shentsize
        if is64:
            _, typ, _, _, off, size, link, info = struct.unpack_from(end + "IIQQQQII", data, at)
            entsize, = struct.unpack_from(end + "Q", data, at + 0x38)
        else:
            _, typ, _, _, off, size, link, info, _, entsize = struct.unpack_from(
                end + "IIIIIIIIII", data, at)
        secs.append((typ, off, size, link, info, entsize))
    needs = {}
    index_name = {}
    for typ, off, size, link, info, _ in secs:
        if typ != SHT_GNU_VERNEED:
            continue
        strtab = data[secs[link][1]:secs[link][1] + secs[link][2]]
        at = off
        for _ in range(info):
            _, cnt, _, aux, nxt = struct.unpack_from(end + "HHIII", data, at)
            a = at + aux
            for _ in range(cnt):
                _, _, other, name, anext = struct.unpack_from(end + "IHHII", data, a)
                text = cstr(strtab, name)
                needs.setdefault(text, [])
                index_name[other & 0x7FFF] = text
                if anext == 0:
                    break
                a += anext
            if nxt == 0:
                break
            at += nxt
    # the symbols behind each version (for the failure's line)
    versym = [s for s in secs if s[0] == SHT_GNU_VERSYM]
    if versym and needs:
        _, voff, vsize, vlink, _, _ = versym[0]
        dtyp, doff, dsize, dlink, _, dent = secs[vlink]
        if dtyp == SHT_DYNSYM and dent:
            strtab = data[secs[dlink][1]:secs[dlink][1] + secs[dlink][2]]
            for i in range(min(vsize // 2, dsize // dent)):
                idx, = struct.unpack_from(end + "H", data, voff + 2 * i)
                text = index_name.get(idx & 0x7FFF)
                if text is None:
                    continue
                st_name, = struct.unpack_from(end + "I", data, doff + i * dent)
                needs[text].append(cstr(strtab, st_name))
    return needs


def judge(needs, glibc_floor, glibcxx_floor):
    """(ok, text) for one file's needs. glibcxx_floor: None means no
    libstdc++ version may be needed."""
    worst = None
    above = []
    cxx = []
    for name in sorted(needs):
        if name.startswith("GLIBC_"):
            try:
                v = vkey(name[6:])
            except ValueError:
                continue  # GLIBC_PRIVATE and the like: never in a shipped file's needs
            if worst is None or v > worst:
                worst = v
            if v > glibc_floor:
                above.append(name)
        elif name.startswith("GLIBCXX_") or name.startswith("CXXABI_"):
            if glibcxx_floor is None:
                above.append(name)
            elif name.startswith("GLIBCXX_"):
                try:
                    if vkey(name[8:]) > glibcxx_floor:
                        above.append(name)
                except ValueError:
                    above.append(name)
            cxx.append(name)
    floor = ".".join(str(p) for p in glibc_floor)
    head = "needs glibc %s (floor %s), libstdc++ %s" % (
        ".".join(str(p) for p in worst) if worst else "none", floor,
        ", ".join(cxx) if cxx else "none")
    if not above:
        return True, head + ": ok"
    parts = []
    for name in sorted(above, key=lambda n: (n.split("_")[0], n)):
        syms = sorted(set(needs[name]))
        parts.append("%s: %s" % (name, ", ".join(syms) if syms else "(no symbol named)"))
    return False, head + ": ABOVE THE FLOOR: " + "; ".join(parts)


# ---- self-test: ELF images made here -------------------------------------
def make_elf(versions):
    """A minimal ELF64 with one needed library and (version, [symbols])."""
    strs = b"\0libc.so.6\0"
    offs = {}
    for ver, syms in versions:
        offs[ver] = len(strs)
        strs += ver.encode() + b"\0"
        for s in syms:
            offs[s] = len(strs)
            strs += s.encode() + b"\0"
    dynsym = b"\0" * 24
    versym = struct.pack("<H", 0)
    aux = b""
    for i, (ver, syms) in enumerate(versions):
        last = i == len(versions) - 1
        aux += struct.pack("<IHHII", 0, 0, 2 + i, offs[ver], 0 if last else 16)
        for s in syms:
            dynsym += struct.pack("<IBBHQQ", offs[s], 0x12, 0, 0, 0, 0)
            versym += struct.pack("<H", 2 + i)
    verneed = struct.pack("<HHIII", 1, len(versions), 1, 16, 0) + aux
    body = b""
    base = 64

    def put(blob):
        nonlocal body
        at = base + len(body)
        body += blob + b"\0" * (-len(blob) % 8)
        return at, len(blob)

    s_str = put(strs)
    s_sym = put(dynsym)
    s_ver = put(versym)
    s_need = put(verneed)
    shoff = base + len(body)
    sh = b"\0" * 64

    def shdr(typ, at, link, info, entsize):
        return struct.pack("<IIQQQQIIQQ", 0, typ, 0, 0, at[0], at[1], link, info, 8, entsize)

    sh += shdr(3, s_str, 0, 0, 0)                                           # 1 .dynstr
    sh += shdr(SHT_DYNSYM, s_sym, 1, 1, 24)                                 # 2 .dynsym
    sh += shdr(SHT_GNU_VERSYM, s_ver, 2, 0, 2)                              # 3 .gnu.version
    sh += shdr(SHT_GNU_VERNEED, s_need, 1, 1 if versions else 0, 0)         # 4 .gnu.version_r
    ehdr = b"\x7fELF" + bytes([2, 1, 1, 0]) + b"\0" * 8
    ehdr += struct.pack("<HHIQQQIHHHHHH", 3, 62, 1, 0, 0, shoff, 0, 64, 0, 0, 64, 5, 0)
    return ehdr + body + sh


def selftest():
    cases = 0
    bad = 0

    def expect(name, cond):
        nonlocal cases, bad
        cases += 1
        if not cond:
            bad += 1
            print("check_elf_floor: self-test FAILED: %s" % name)

    f235 = (2, 35)
    at = make_elf([("GLIBC_2.2.5", ["strtol", "fmod"]), ("GLIBC_2.35", ["hypot"])])
    ok, text = judge(read_needs(at), f235, None)
    expect("a file at the floor passes", ok and "needs glibc 2.35 (floor 2.35)" in text)
    over = make_elf([("GLIBC_2.2.5", ["puts"]), ("GLIBC_2.38", ["__isoc23_strtol", "fmod"]),
                     ("GLIBC_2.36", ["arc4random"])])
    ok, text = judge(read_needs(over), f235, None)
    expect("a file above the floor fails", not ok)
    expect("its line names each version above and its symbols",
           "GLIBC_2.36: arc4random" in text and "GLIBC_2.38: __isoc23_strtol, fmod" in text
           and "GLIBC_2.2.5:" not in text)
    ok, _ = judge(read_needs(over), (2, 38), None)
    expect("the same file passes a floor of 2.38", ok)
    ok, text = judge(read_needs(make_elf([("GLIBC_2.10", ["x"]), ("GLIBC_2.9", ["y"])])),
                     (2, 9), None)
    expect("2.10 is above 2.9 (numbers, not text)", not ok and "GLIBC_2.10: x" in text)
    cxx = make_elf([("GLIBC_2.2.5", ["puts"]), ("GLIBCXX_3.4.30", ["_ZSt4cout"])])
    ok, text = judge(read_needs(cxx), f235, None)
    expect("any libstdc++ need fails with --glibcxx none", not ok and "GLIBCXX_3.4.30" in text)
    ok, _ = judge(read_needs(cxx), f235, (3, 4, 30))
    expect("a libstdc++ need at its floor passes", ok)
    ok, _ = judge(read_needs(cxx), f235, (3, 4, 29))
    expect("a libstdc++ need above its floor fails", not ok)
    ok, text = judge(read_needs(make_elf([])), f235, None)
    expect("a file with no version needs passes and says none",
           ok and "needs glibc none" in text)
    try:
        read_needs(b"#!/bin/sh\n" + b" " * 64)
        expect("a script is refused", False)
    except NotElf:
        expect("a script is refused", True)
    print("check_elf_floor: self-test %d of %d cases right" % (cases - bad, cases))
    return 1 if bad else 0


def main():
    ap = argparse.ArgumentParser(add_help=True)
    ap.add_argument("--glibc")
    ap.add_argument("--glibcxx", default="none")
    ap.add_argument("--expect-above", action="store_true")
    ap.add_argument("--selftest", action="store_true")
    ap.add_argument("files", nargs="*")
    args = ap.parse_args()
    if args.selftest:
        return selftest()
    if not args.glibc or not args.files:
        ap.error("--glibc X.Y and at least one FILE (or --selftest)")
    try:
        gfloor = vkey(args.glibc)
        xfloor = None if args.glibcxx == "none" else vkey(args.glibcxx)
    except ValueError:
        ap.error("a floor is a dotted number (2.35), or none for --glibcxx")
    worst = 0
    for path in args.files:
        try:
            with open(path, "rb") as f:
                needs = read_needs(f.read())
        except (OSError, NotElf, struct.error, ValueError, IndexError) as e:
            print("check_elf_floor: %s: %s" % (path, e))
            return 2
        ok, text = judge(needs, gfloor, xfloor)
        print("check_elf_floor: %s: %s" % (path, text))
        if args.expect_above:
            if ok:
                print("check_elf_floor: %s: expected above the floor (--expect-above), "
                      "and it is not" % path)
                worst = 1
        elif not ok:
            worst = 1
    return worst


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""tools/state_legacy_table.py -- the legacy tables that let this build read save
states an earlier Android version saved (format 2: port/platform/state_legacy.h).

  state_legacy_table.py build --apk APK --commit TEXT --name NAME [--kind release|rc]
                              [--record 2|3] [--out port/state_legacy]
      Writes port/state_legacy/NAME/ from a released APK (run by a maintainer;
      the outputs are committed): the APK's own assets/libmain.syms.gz as it is
      (syms.gzip: not .gz, which Android's asset packaging un-gzips and renames), its library's allocated sections from its section headers
      (sections.txt: the symbol file's "section" lines, which versions before
      v0.11.9 did not write), the text runs of its .rodata (every run of one or
      more C string literals, each its non-control bytes and a NUL: what a
      state's pointers into its read-only data can hold) as an index
      (texts.idx: per run its offset from the image start and its length,
      little-endian 32-bit pairs, raw deflate; the length's top bit LSTART is set
      when the run starts a literal: the byte before it is zero or it is .rodata's
      first; the manifest's "text_index 2" names this format, and the game refuses
      a table without it) and the runs' bytes in order
      (texts.<k>.z, raw deflate, each under the repository's 256 KiB file cap),
      every function's code hash under the rules its states' records hold and the current
      rules (hashes.z: per function, as port/platform/state_syms.c cuts the code into units,
      its offset from the image start and the two hashes, 32 + 64 + 64 bits little-endian, raw
      deflate; a state's own hashes are checked against the first at load, which proves the
      table is its build's; tools/code_hash_a64.py hashes as port/platform/code_hash.c does,
      reading an erratum patch site's stub from the library),
      every ADRP's verdict (carry.z: per function in hashes.z's order, its ADRPs' count and a
      bit each, set when a paused thread can hold the page it makes: code_hash_a64 page_carried
      on that build's own words, the C twin's ico_code_a64_page_carried; a function longer than
      16384 words is not judged),
      and manifest.txt: the commit text a state of that version carries in
      its header (checked against the library's bytes), the platform, the
      kind (release, or rc: a release candidate's table, packaged into
      release-candidate APKs only), the APK's file name and SHA-256, and
      every file's size and SHA-256.  Then rewrites port/state_legacy/index.txt.
      --record 2 (the default: versions before v0.11.9, whose records' hashes are of rules
      1) writes all of the above; --record 3 (v0.11.9 and later: a format 3 record names its
      own words, its hashes are of rules 2) writes the symbol file, the code hashes and the
      manifest alone ("record 3", "hash_verify_rules 2"), and carry.z; with --hashes-only no symbol file (the
      loader reads the code hashes alone; the gate reads the newest release table's symbol file,
      so only that one keeps it, which check enforces) but its namesakes file (namesakes.gzip:
      the lines of it the load's namesake rule reads, namesakes_text), and, for the newest
      release and the one before it, the locals.z the table had (keeps_locals).  With the symbol file, when it has pool
      lines, also ro.z: every named .rodata symbol's and every merged constant pool piece's
      address, size and contents hash (the gate's read-only check; the tables before v0.12.2
      have none).
      Needs the NDK's llvm-readelf (tools/toolchain/android.env).

  state_legacy_table.py check [--root port/state_legacy]
      Exit 1 unless every table's files match its manifest (sizes, SHA-256),
      the texts inflate to the index's total, the runs lie in .rodata's
      section line and do not overlap, the index is of format 2 (text_index) with as many
      literal-start runs as the manifest's lstarts, the symbol file inflates and names
      ico_diag_init, and index.txt lists exactly the tables (the
      state_legacy_tables test).

  state_legacy_table.py apkcheck APK [--rc]
      Every file the game asks for (manifest.txt and the files each manifest lists)
      under assets/state_legacy/<table>/ by that exact name and with the repository's
      bytes (Android's packaging un-gzips a .gz asset and drops the extension:
      v0.11.9-rc5 shipped "syms" for "syms.gz"); the release tables, an rc's only
      with --rc; the APK's index lists exactly those.

  state_legacy_table.py was --syms SYMS [--git WT | --old-tree DIR] [--against NAME]
      This build's "was <old key> <old address> <old size> <new key>" lines (was_rows): the
      newest release table's named data this build's symbol file names otherwise.

  state_legacy_table.py held --so LIB --syms SYMS --map MAP [--git WT]
      This build's "held <key>" lines (held_keys): the data its states hold by construction,
      which the next release's gate judges them by.

  state_legacy_table.py namesakes --name TABLE --apk APK [--root DIR]
      Adds namesakes.gzip to an existing earlier release's record 3 table from its released APK
      (its SHA-256 the manifest's): its symbol file's section lines, its ico_diag_init and every
      symbol at an address where a symbol of a repeated name lies, which the load's namesake rule
      reads as it reads the whole file (proven when written: namesake_units).

  state_legacy_table.py taken --name TABLE (--so LIB --syms SYMS.gz --map MAP | --apk APK) [--root DIR]
      Adds taken.z to an existing table from its release's staged library (the functions whose
      address the release's code or data takes, by class: g its game data by construction, d
      other data, c the code; build --map writes it for a new table): the gate's function
      pointers (gate_starts), checked to be that release's by its symbol file.  With --apk (an
      earlier release's table, its SHA-256 the manifest's) from the released APK's own library
      and symbol file, without the link map: the same rows (v0.12.6's equal its map-built ones)
      with "-" for the game column, which the package's check of every table
      (tools/state_carry_check.py legacy) reads as the functions its states can hold.

  state_legacy_table.py frames --name TABLE (--so LIB --syms SYMS.gz | --apk APK) [--root DIR]
      Adds frames.z to an existing table from its release's staged library or its released APK,
      checked to be that release's by every function's code hash: one bit per hashes.z row, set when a
      paused thread can sit in that function (frame_words), by which the load knows a word
      inside any other for a leftover (state_xbuild.h ICO_XB_STALE_RULE).  build --record 3
      writes it for a new table; a table without it does not say, and its states load as before.

  state_legacy_table.py homes --name TABLE --so LIB --syms SYMS.gz --map MAP [--root DIR]
      Adds homes.z to the newest release's table from its staged library: each function of a
      repeated name that its states can hold (a paused frame, or its start), with the object the
      link map says it came from (home_rows).  The gate fails when one the load finds by its
      number and code hash comes from another source file here (gate_homes).  build --map writes
      it for a new table.

  state_legacy_table.py jumps --name TABLE --so LIB --syms SYMS.gz --map MAP [--root DIR]
      Adds jumps.z to an existing table with locals.z from its release's staged library: its
      functions' jump tables (.rodata.<function> input sections that hold no symbol), which a
      locals.z recorded before the jump-table rule lacks (state_xbuild.h ICO_XB_JUMP_RULE).

  state_legacy_table.py objcheck OBJ... [--positions LOG] [--against NAME] [--git WT | --old-tree DIR]
      A package author's check before a merge (README.md "Before a merge"): the functions of
      Android object files hashed against the release table's by name (an object's unrelocated
      fields are zero, which the hash masks alike), the data objects' sizes against the
      release's; exit 1 on a differing function in the gate's port functions list (the line
      'the port functions judged' of a package log LOG), a resized held data object, or a
      function the release's states can hold by its start (taken.z) that the release's text of
      an object's source defined and none of the objects given defines now (renamed, removed
      or moved away: the gate's "gone here"; the release's sources by git show of the table's
      commit, or --old-tree).

  state_legacy_table.py sources [--against NAME] [--git WT] [--tree DIR]
      The part of the gate's function pointer rule that the sources alone show (ctest
      state_legacy_sources, no Android build): of the functions whose start the newest release's
      states can hold (taken.z), one that the release's sources define and this tree's no longer
      do, or do fewer or more times (a new static of the name: the load may not tell them apart),
      or a repeated name with more than one definition changed.  And a function of an unchanged
      game source that a paused thread can sit in, using a name of the port's headers whose macro,
      prototype or inline body is another now (source_port_calls).  Exit 77 where the repository
      lacks the release's commit (a shallow clone).

  state_legacy_table.py gate --so LIB --syms SYMS.gz --map MAP (--git WT | --changed FILE)
                             [--against NAME] [--root port/state_legacy]
                             [--old-tree DIR] [--new-tree DIR]
      The package gate on the game's code hashes (tools/package_android.sh): every game
      function (an ico2/ or ico/ file's, by the link map MAP) that can hold a paused frame
      (it calls ico_fiber_yield or makes an indirect call, directly or through the functions
      it calls by BL or B; LIB's own code) and whose name is unique in both (a repeated name by
      its ordinal, "name#N", when both hold as many of it; else listed as not compared), hashed under the
      current rules from LIB, against the newest release table's hash (or NAME's).  Exit 1,
      naming them, when one differs while its source file did not change since that release
      (git diff of the table's commit against HEAD in WT, or the file list FILE) and
      port/state_legacy/code_changes.txt records no such change: a state of that release
      saved inside it would then go to its checkpoint for a change of the build, not of the
      game (v0.11.16-rc8: subBirdBrainMain, a linker patch site).
      The same for the port functions a paused game thread can sit in.  Then, where the load
      would refuse that release's states and no wider, each failing unless code_changes.txt
      records it (the line the message names):
        the save state blocks (every ico_state_register call of the release's port/ sources,
          git show of its commit in WT or --old-tree, and of this tree's or --new-tree's,
          sized by the variable the call's sizeof names in each symbol file, or by
          port/state_legacy/blocks.txt): gone, resized, or new and not FRESH;
          "block <table> <name> <gone|new|size>";
        the port's named data a state of the release holds by construction (the table's
          "held" lines; a table without them, this build's held set, held_keys): resized,
          "resized <table> <key> <size>", unless port/platform/state_grown.h has its row;
          not found under its name and no "was" line names it, "gone <table> <key>";
        a held read-only variable of a repeated name whose contents (pointers masked)
          changed, from the first table with ro.z, "rodata <table> <key> <hash>".
      The rest (resized or gone data nothing holds by construction, unique read-only
      contents, merged constants gone) is counted as notes.
      A key is the symbol's name, or "<file>:<name>" for a repeated one.
"""
import argparse
import bisect
import gzip
import hashlib
import io
import os
import re
import struct
import subprocess
import sys
import tarfile
import tempfile
import zipfile
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import android_syms_lines  # noqa: E402
import code_hash_a64  # noqa: E402

HASH_RULES = 3  # port/platform/code_hash.h ICO_CODE_HASH_RULES
RECORD_RULES = {2: 1, 3: 2}  # a record format's code hash rules in the versions a table is made for

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CAP = 250000  # bytes per compressed text file (the repository's cap is 262144)
TEXT_INDEX = 2  # texts.idx's format (port/platform/state_legacy.h ICO_LEGACY_TEXT_INDEX)
LSTART = 0x80000000  # a run length's top bit: the run starts a literal (state_legacy.h)
TEXT_RUN = re.compile(rb"(?:[\t\n\r\x1b\x20-\xff]+\x00)+")


def readelf():
    env = {}
    with open(os.path.join(ROOT, "tools/toolchain/android.env")) as f:
        for line in f:
            m = re.match(r'(\w+)="(.*)"', line.strip())
            if m:
                env[m.group(1)] = m.group(2)
    p = os.path.join(env["ANDROID_NDK_ROOT"], "toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-readelf")
    if not os.access(p, os.X_OK):
        sys.exit("state_legacy_table: no llvm-readelf at " + p)
    return p


def sections(re_path, so_path):
    out = subprocess.run([re_path, "-S", "-W", so_path], capture_output=True, text=True,
                         check=True).stdout
    lines, ro = [], None
    for line in out.splitlines():
        m = re.match(r"\s*\[\s*\d+\]\s+(.*)", line)
        if not m:
            continue
        t = m.group(1).split()
        if len(t) < 7 or "A" not in t[6] or "T" in t[6]:
            continue
        addr, off, size = int(t[2], 16), int(t[3], 16), int(t[4], 16)
        if size == 0:
            continue
        lines.append("section %016x %06x %s %s" % (addr, size, t[6], t[0]))
        if t[0] == ".rodata":
            ro = (addr, off, size)
    if ro is None:
        sys.exit("state_legacy_table: the library has no .rodata")
    return lines, ro


def load_map(so):
    """the library's LOAD segments: (vaddr, file offset, file size)"""
    phoff, = struct.unpack_from("<Q", so, 0x20)
    phn, = struct.unpack_from("<H", so, 0x38)
    out = []
    for i in range(phn):
        t, _, off, va, _, fs, _, _ = struct.unpack_from("<IIQQQQQQ", so, phoff + 56 * i)
        if t == 1:
            out.append((va, off, fs))
    return out


def va_bytes(so, loads, a, e):
    """the library's bytes of addresses [a, e) (b"" when no LOAD segment holds them whole)"""
    for va, off, fs in loads:
        if va <= a and e <= va + fs:
            return so[off + a - va:off + e - va]
    return b""


def code_range(sec_lines):
    code = [l.split() for l in sec_lines if "X" in l.split()[3]]
    if not code:
        sys.exit("state_legacy_table: the symbol file has no executable \"section\" line: "
                 "give the whole symbol file, its section lines included")
    return (min(int(t[1], 16) for t in code), max(int(t[1], 16) + int(t[2], 16) for t in code))


def read_syms(d):
    """a table's symbol file, whole: syms.gzip, and syms.gzip.1 after it when the file is over the
    repository's cap for one file (build cuts it in two; the bytes together are the release's)"""
    b = open(os.path.join(d, "syms.gzip"), "rb").read()
    more = os.path.join(d, "syms.gzip.1")
    if os.path.isfile(more):
        b += open(more, "rb").read()
    return b


NAMESAKES = "namesakes.gzip"  # port/platform/state_legacy.h ICO_LEGACY_NAMESAKES
NM_TYPES = "TtWwDdBbRrVvSsGg"  # port/platform/state_syms.c nm_type


def nm_items(syms_text):
    """port/platform/state_syms.c parse_line on a symbol file's column-0 nm lines: per line, None
    or ("section", None, None) for a section line, or ("sym", address, name) for a symbol
    (a five-token line's name is "<its fifth>:<its fourth>", as item_add joins them); address 0
    is dropped, as item_add drops it"""
    out = []
    for line in syms_text.splitlines():
        t = line.split()
        if not t or line[0] in " \t":
            out.append(None)
        elif len(t) == 5 and t[0] == "section":
            out.append(("section", None, None))
        elif len(t) in (4, 5) and t[0] in ("pool", "was"):
            out.append(None)
        elif len(t) == 3 and len(t[1]) == 1 and t[1] in NM_TYPES and re.fullmatch(r"[0-9a-fA-F]+", t[0]):
            out.append(("sym", int(t[0], 16), t[2]) if int(t[0], 16) else None)
        elif len(t) == 4 and len(t[2]) == 1 and t[2] in NM_TYPES and re.fullmatch(r"[0-9a-fA-F]+", t[0]):
            out.append(("sym", int(t[0], 16), t[3]) if int(t[0], 16) else None)
        elif len(t) == 5 and len(t[2]) == 1 and t[2] in NM_TYPES and re.fullmatch(r"[0-9a-fA-F]+", t[0]):
            out.append(("sym", int(t[0], 16), "%s:%s" % (t[4], t[3])) if int(t[0], 16) else None)
        else:
            out.append(None)
    return out


def namesake_units(syms_text):
    """the functions of every name the code holds more than once, as port/platform/state_syms.c
    build_units names them (the code symbols inside the executable sections' span, the file's
    first at one address naming the unit): {name: [start, ...] in address order}, the order being
    the ordinal the namesake rule reads"""
    lines = syms_text.splitlines()
    lo, hi = code_range([l for l in lines if l.split()[:1] == ["section"]])
    first = {}
    for seq, it in enumerate(nm_items(syms_text)):
        if it is not None and it[0] == "sym" and lo <= it[1] < hi and it[1] not in first:
            first[it[1]] = it[2]
    by = {}
    for a in sorted(first):
        by.setdefault(first[a], []).append(a)
    return {n: v for n, v in by.items() if len(v) > 1}


def namesakes_text(syms_text):
    """an earlier release table's namesakes.gzip text (port/platform/state_legacy.h): the symbol
    file's section lines, its ico_diag_init (the anchor) and every symbol at an address where a
    symbol of a name the file holds more than once lies, in the file's order.  Placed as the whole
    file is (ico_legacy_symtab), it gives every repeated name's functions with the same starts,
    ordinals and count (namesake_units of both are equal: checked here, else exit)"""
    lines = syms_text.splitlines()
    items = nm_items(syms_text)
    count = {}
    for it in items:
        if it is not None and it[0] == "sym":
            count[it[2]] = count.get(it[2], 0) + 1
    keep_at = {it[1] for it in items if it is not None and it[0] == "sym" and
               (count[it[2]] > 1 or it[2] == "ico_diag_init")}
    out = [l for l, it in zip(lines, items)
           if it is not None and (it[0] == "section" or it[1] in keep_at)]
    text = "".join(l + "\n" for l in out)
    if b" T ico_diag_init\n" not in text.encode():
        sys.exit("state_legacy_table: the symbol file names no ico_diag_init")
    if namesake_units(text) != namesake_units(syms_text):
        sys.exit("state_legacy_table: the namesakes file would place a repeated name's functions "
                 "otherwise than the symbol file")
    return text


def namesakes_gzip(syms_text):
    """namesakes_text, gzip with no name or time (the same bytes for the same file)"""
    buf = io.BytesIO()
    with gzip.GzipFile(fileobj=buf, mode="wb", compresslevel=9, mtime=0, filename="") as g:
        g.write(namesakes_text(syms_text).encode())
    return buf.getvalue()


def unit_starts(syms_text, lo, hi):
    """state_syms.c build_units for an nm table with section lines: the code symbols inside the
    code sections' span, sorted by address (the file's first at one address), each up to the
    next or the span's end: [(start, end, name)]"""
    items, seen = [], set()
    for seq, line in enumerate(syms_text.splitlines()):
        t = line.split()
        if len(t) == 3 and len(t[1]) == 1 and t[1] in "TtWwDdBbRrVvSsGg":
            a = int(t[0], 16)
            if a and lo <= a < hi:
                items.append((a, seq, t[2]))
        elif len(t) in (4, 5) and t[0] != "section" and len(t[2]) == 1 and t[2] in "TtWwDdBbRrVvSsGg":
            a = int(t[0], 16)
            if a and lo <= a < hi:
                items.append((a, seq, t[3]))
    items.sort()
    starts = []
    for a, _, nm in items:
        if a not in seen:
            seen.add(a)
            starts.append((a, nm))
    out = []
    for i, (a, nm) in enumerate(starts):
        e = starts[i + 1][0] if i + 1 < len(starts) else hi
        if e > a:
            out.append((a, e, nm))
    return out


def unit_hashes(syms_text, sec_lines, so, verify_rules=1, names=None):
    """every unit's (start, hash under verify_rules, hash under HASH_RULES); names: only those
    units (by name), for the gate"""
    lo, hi = code_range(sec_lines)
    loads = load_map(so)
    text = code_hash_a64.Text(va_bytes(so, loads, lo, hi), lo, hi)
    out = []
    for a, e, nm in unit_starts(syms_text, lo, hi):
        if names is not None and nm not in names:
            continue
        c = va_bytes(so, loads, a, e)
        out.append((a, code_hash_a64.code_hash(c, a, verify_rules, text),
                    code_hash_a64.code_hash(c, a, HASH_RULES, text)))
    return out


CARRY_MAX_WORDS = 16384  # a longer unit (the code after the last symbol: the PLT) is not judged
UNJUDGED = 0xFFFF         # state_legacy.h ICO_LEGACY_UNJUDGED


def unit_has_cold(ws, a, e, units, starts):
    """state_xbuild.c unit_has_cold: the unit at [a, e) is a ".cold" unit or branches (B, B.cond,
    CBZ, TBZ) into one (GCC's cold parts; none in clang's Android builds)"""
    sx = code_hash_a64.sext
    i = bisect.bisect_right(starts, a) - 1
    if i >= 0 and units[i][0] == a and ".cold" in units[i][2]:
        return True  # a cold part itself: it branches back into its function
    for k, w in enumerate(ws):
        if w & 0xFC000000 == 0x14000000:
            d = sx(w & 0x3FFFFFF, 26)
        elif w & 0xFF000000 == 0x54000000 or w & 0x7E000000 == 0x34000000:
            d = sx((w >> 5) & 0x7FFFF, 19)
        elif w & 0x7E000000 == 0x36000000:
            d = sx((w >> 5) & 0x3FFF, 14)
        else:
            continue
        t = a + 4 * k + 4 * d
        if a <= t < e:
            continue
        i = bisect.bisect_right(starts, t) - 1
        if i >= 0 and t < units[i][1] and ".cold" in units[i][2]:
            return True
    return False


def carry_rows(syms_text, sec_lines, so):
    """carry.z's bytes before deflate (state_legacy.h): per unit, in hashes.z's order, its ADRPs'
    count (16 bits) and one bit each, set when a paused thread can hold its page (code_hash_a64
    page_carried on this build's own words, patch sites replaced)"""
    lo, hi = code_range(sec_lines)
    loads = load_map(so)
    text = code_hash_a64.Text(va_bytes(so, loads, lo, hi), lo, hi)
    out = bytearray()
    units = unit_starts(syms_text, lo, hi)
    starts = [u[0] for u in units]
    for a, e, nm in units:
        c = va_bytes(so, loads, a, e)
        ws = [code_hash_a64.rd32(c, 4 * k) for k in range(len(c) // 4)]
        ks = [k for k, w in enumerate(ws) if w & 0x9F000000 == 0x90000000]
        if len(ws) > CARRY_MAX_WORDS or len(ks) >= UNJUDGED:
            out += struct.pack("<H", UNJUDGED)
            continue
        cold = unit_has_cold(ws, a, e, units, starts)
        ws = code_hash_a64.unpatch(ws, a, text)[0]
        bits = bytearray((len(ks) + 7) // 8)
        for i, k in enumerate(ks):
            if code_hash_a64.page_carried(ws, k, cold):
                bits[i // 8] |= 1 << (i % 8)
        out += struct.pack("<H", len(ks)) + bits
    return bytes(out)


def carry_count(raw):
    """carry.z's rows (check)"""
    at, n = 0, 0
    while at + 2 <= len(raw):
        c, = struct.unpack_from("<H", raw, at)
        at += 2 + (0 if c == UNJUDGED else (c + 7) // 8)
        n += 1
    return n if at == len(raw) else -1


def deflate(b):
    c = zlib.compressobj(9, zlib.DEFLATED, -15)
    return c.compress(b) + c.flush()


def inflate(b):
    return zlib.decompress(b, -15)


def sha(b):
    return hashlib.sha256(b).hexdigest()


def write_index(root):
    names = sorted(d for d in os.listdir(root) if os.path.isfile(os.path.join(root, d, "manifest.txt")))
    rows = []
    for d in names:
        m = manifest(os.path.join(root, d))
        rows.append("%s %s %s %s" % (m["platform"], m["kind"], d, m["commit"]))
    with open(os.path.join(root, "index.txt"), "w") as f:
        f.write("# platform kind table commit (tools/state_legacy_table.py writes it)\n")
        f.write("".join(r + "\n" for r in rows))


def manifest(d):
    m = {"files": {}}
    for line in open(os.path.join(d, "manifest.txt")):
        line = line.rstrip("\n")
        if not line or line.startswith("#"):
            continue
        k, _, v = line.partition(" ")
        if k == "file":
            name, size, digest = v.split()
            m["files"][name] = (int(size), digest)
        else:
            m[k] = v
    return m


def build(a):
    apk = open(a.apk, "rb").read()
    with zipfile.ZipFile(io.BytesIO(apk)) as z:
        so = z.read("lib/arm64-v8a/libmain.so")
        syms = z.read("assets/libmain.syms.gz")
    fd, tmp = tempfile.mkstemp(suffix="-libmain.so")  # under $TMPDIR
    with os.fdopen(fd, "wb") as f:
        f.write(so)
    try:
        sec_lines, (ro_addr, ro_off, ro_size) = sections(readelf(), tmp)
    finally:
        os.remove(tmp)
    if a.commit.encode() + b"\x00" not in so:
        sys.exit("state_legacy_table: the library does not hold the commit text %r" % a.commit)
    if b" T ico_diag_init\n" not in gzip.decompress(syms):
        sys.exit("state_legacy_table: the APK's symbol file names no ico_diag_init")
    vrules = RECORD_RULES[a.record]
    hashes = unit_hashes(gzip.decompress(syms).decode(), sec_lines, so, vrules)
    out = os.path.join(a.out, a.name)
    os.makedirs(out, exist_ok=True)
    # the merged strings (the load's literal rule, state_legacy.h ico_legacy_strings): from the
    # release's link map, else as the table being rebuilt recorded them
    if a.map is not None:
        strings = map_strings(a.map)
        if not strings:
            sys.exit("state_legacy_table: the link map %s names no merged strings section" % a.map)
    elif os.path.isfile(os.path.join(out, "manifest.txt")):
        strings = manifest_strings(open(os.path.join(out, "manifest.txt")).read())
    else:
        strings = []
    # its compiler-private objects, when it is one of the two newest releases': as the table being
    # rebuilt recorded them
    kept = {}
    if a.record == 3 and a.hashes_only and os.path.isfile(os.path.join(out, "manifest.txt")) and \
            os.path.isfile(os.path.join(a.out, "index.txt")) and keeps_locals(a.out, a.name):
        om = manifest(out)
        if om.get("apk_sha256") == sha(apk):
            for f in ("locals.z", JUMPS):
                if f in om["files"]:
                    kept[f] = open(os.path.join(out, f), "rb").read()
    for f in os.listdir(out):
        os.remove(os.path.join(out, f))
    hz = deflate(b"".join(struct.pack("<IQQ", a0, h1, h) for a0, h1, h in hashes))
    cz = deflate(carry_rows(gzip.decompress(syms).decode(), sec_lines, so))
    if a.record == 3:
        files = {"hashes.z": hz, "carry.z": cz}
        # the functions a paused thread can sit in (the load's leftover rule)
        files[FRAMES], held, units = frames_bytes(so, gzip.decompress(syms).decode(), sec_lines)
        print("state_legacy_table: %s: a paused thread can sit in %d of its %d functions (%s)" %
              (a.name, held, units, FRAMES))
        if a.map is not None and not a.hashes_only:
            # the read-only windows its states hold by construction (the next package gate's)
            rows, dead = rohold_rows(so, gzip.decompress(syms).decode(), a.map, a.root_tree,
                                     not_positions(a.out))
            files["rohold.z"] = rohold_pack(rows)
            # its compiler-private read-only objects, by which a load finds a window word
            # inside one (port/platform/state_legacy.h ico_legacy_locals)
            lrows = local_rows(a.map, so)
            files["locals.z"] = locals_pack(lrows)
            # the functions whose start its states can hold (the next package gate's)
            trows = taken_rows(so, gzip.decompress(syms).decode(), a.map, a.root_tree)
            files[TAKEN] = taken_pack(trows)
            # the source of each function of a repeated name its states can hold (the same gate's)
            files[HOMES] = homes_pack(home_rows(so, gzip.decompress(syms).decode(), a.map,
                                                {r[0] for r in trows}))
            print("state_legacy_table: %s: %d compiler-private read-only objects (locals.z), %d of the windows "
                  "lie in one" % (a.name, len(lrows), sum(1 for r in rows if local_at(lrows, r[1]) is not None)))
            print("state_legacy_table: %s: %d read-only windows its states hold by construction (%d texts), "
                  "%d made where no state can hold them (dead_at_make)" %
                  (a.name, len(rows), sum(1 for r in rows if r[0] == 1), dead))
        if a.hashes_only:
            # the part of its symbol file the load's namesake rule reads
            files[NAMESAKES] = namesakes_gzip(gzip.decompress(syms).decode())
            files.update(kept)
            if kept:
                print("state_legacy_table: %s: keeps its %s (the newest release's table or the one before it)" %
                      (a.name, " and ".join(sorted(kept))))
        else:
            files["syms.gzip"] = syms[:CAP]
            if len(syms) > CAP:
                files["syms.gzip.1"] = syms[CAP:]
            st = gzip.decompress(syms).decode()
            if pool_rows(st):
                # the read-only contents the next package gate compares (a symbol file
                # without pool lines, before them: none)
                files["ro.z"] = ro_pack(ro_rows(st, so))
        for name, b in files.items():
            if len(b) > CAP + 12000:
                sys.exit("state_legacy_table: %s is %d bytes" % (name, len(b)))
            with open(os.path.join(out, name), "wb") as f:
                f.write(b)
        with open(os.path.join(out, "manifest.txt"), "w") as f:
            f.write("# tools/state_legacy_table.py build --record 3 from %s\n" % os.path.basename(a.apk))
            f.write("commit %s\nplatform android-arm64\nkind %s\nrecord 3\n" % (a.commit, a.kind))
            f.write("apk %s\napk_sha256 %s\n" % (os.path.basename(a.apk), sha(apk)))
            f.write("hash_rules %d\nhash_verify_rules %d\nhashes %d\n" % (HASH_RULES, vrules, len(hashes)))
            for lo, z in strings:
                f.write("strings %x %x\n" % (lo, z))
            for name in sorted(files):
                f.write("file %s %d %s\n" % (name, len(files[name]), sha(files[name])))
        write_index(a.out)
        print("state_legacy_table: %s: %d code hashes (rules %d and %d); %d files, %d bytes" %
              (out, len(hashes), vrules, HASH_RULES, len(files), sum(len(b) for b in files.values())))
        return
    ro = so[ro_off:ro_off + ro_size]
    runs = [(m.start(), m.end()) for m in TEXT_RUN.finditer(ro) if m.end() - m.start() >= 4]
    blob = b"".join(ro[s:e] for s, e in runs)
    if any(e - s >= LSTART for s, e in runs):
        sys.exit("state_legacy_table: a text run of 2 GiB or more")
    lstarts = sum(1 for s, _ in runs if s == 0 or ro[s - 1] == 0)
    idx = b"".join(struct.pack("<II", ro_addr + s, (e - s) | (LSTART if s == 0 or ro[s - 1] == 0 else 0))
                   for s, e in runs)
    files = {"syms.gzip": syms, "sections.txt": ("".join(l + "\n" for l in sec_lines)).encode(),
             "texts.idx": deflate(idx), "hashes.z": hz, "carry.z": cz}
    k, at, step = 0, 0, 400000
    while at < len(blob):
        n = min(step, len(blob) - at)
        z = deflate(blob[at:at + n])
        while len(z) > CAP:
            n //= 2
            z = deflate(blob[at:at + n])
        files["texts.%d.z" % k] = z
        k, at = k + 1, at + n
    for name, b in files.items():
        if len(b) > CAP + 12000:
            sys.exit("state_legacy_table: %s is %d bytes" % (name, len(b)))
        with open(os.path.join(out, name), "wb") as f:
            f.write(b)
    with open(os.path.join(out, "manifest.txt"), "w") as f:
        f.write("# tools/state_legacy_table.py build from %s\n" % os.path.basename(a.apk))
        f.write("commit %s\nplatform android-arm64\nkind %s\n" % (a.commit, a.kind))
        f.write("apk %s\napk_sha256 %s\n" % (os.path.basename(a.apk), sha(apk)))
        f.write("texts %d %d\n" % (len(runs), len(blob)))
        f.write("text_index %d\nlstarts %d\n" % (TEXT_INDEX, lstarts))
        f.write("text_files %d\n" % k)
        f.write("hash_rules %d\nhashes %d\n" % (HASH_RULES, len(hashes)))
        if vrules != 1:
            f.write("hash_verify_rules %d\n" % vrules)
        for name in sorted(files):
            f.write("file %s %d %s\n" % (name, len(files[name]), sha(files[name])))
    write_index(a.out)
    print("state_legacy_table: %s: %d text runs (%d start a literal), %d bytes; %d files, %d bytes" %
          (out, len(runs), lstarts, len(blob), len(files), sum(len(b) for b in files.values())))


def newest_kept(want):
    """check's file list is the newest release table's (the one keeping its symbol file)"""
    return "syms.gzip" in want


def check(a):
    root = a.root
    bad = []
    names = sorted(d for d in os.listdir(root) if os.path.isfile(os.path.join(root, d, "manifest.txt")))
    listed = []
    for line in open(os.path.join(root, "index.txt")):
        if line.strip() and not line.startswith("#"):
            listed.append(line.split()[2])
    if sorted(listed) != names:
        bad.append("index.txt lists %s, the tables are %s" % (listed, names))
    for d in names:
        p = os.path.join(root, d)
        m = manifest(p)
        for name, (size, digest) in m["files"].items():
            b = open(os.path.join(p, name), "rb").read()
            if len(b) != size or sha(b) != digest:
                bad.append("%s/%s does not match its manifest" % (d, name))
        gz = [f for f in m["files"] if f.endswith(".gz")]
        if gz:
            bad.append("%s: %s end in .gz, which Android's asset packaging un-gzips and renames" % (d, gz))
        extra = set(os.listdir(p)) - set(m["files"]) - {"manifest.txt"}
        if extra:
            bad.append("%s: files the manifest does not list: %s" % (d, sorted(extra)))
        try:
            record = int(m.get("record", "2"))
            rules, vrules = int(m["hash_rules"]), int(m.get("hash_verify_rules", "1"))
            if record not in RECORD_RULES or vrules != RECORD_RULES[record]:
                bad.append("%s: record %s with hashes to check its states by of rules %d" % (d, record, vrules))
                continue
            if rules != HASH_RULES and not (2 <= rules < HASH_RULES and "hash_rules_kept" in m):
                bad.append("%s: its code hashes are of rules %d, this build's of %d (rebuild the table, or "
                           "say why it cannot be in a hash_rules_kept line)" % (d, rules, HASH_RULES))
            elif rules != HASH_RULES:
                print("state_legacy_table: %s: kept at rules %d (%s)" % (d, rules, m["hash_rules_kept"]))
            if "syms.gzip" in m["files"] and \
                    b" T ico_diag_init\n" not in gzip.decompress(read_syms(p)):
                bad.append("%s: the symbol file names no ico_diag_init" % d)
            if NAMESAKES in m["files"]:
                nt = gzip.decompress(open(os.path.join(p, NAMESAKES), "rb").read()).decode()
                if b" T ico_diag_init\n" not in nt.encode():
                    bad.append("%s: its %s names no ico_diag_init" % (d, NAMESAKES))
                elif any(it is None for it in nm_items(nt)):
                    bad.append("%s: its %s holds lines other than sections and symbols" % (d, NAMESAKES))
            hz = inflate(open(os.path.join(p, "hashes.z"), "rb").read())
            if len(hz) != 20 * int(m["hashes"]) or not hz:
                bad.append("%s: the code hashes do not hold what the manifest says" % d)
            offs = [struct.unpack_from("<I", hz, i)[0] for i in range(0, len(hz), 20)]
            if "carry.z" not in m["files"]:
                bad.append("%s: no carry.z (its ADRPs' verdicts: rebuild the table)" % d)
            elif carry_count(inflate(open(os.path.join(p, "carry.z"), "rb").read())) != len(offs):
                bad.append("%s: carry.z does not hold a row per code hash" % d)
            if any(x >= y for x, y in zip(offs, offs[1:])):
                bad.append("%s: the code hashes are not in address order" % d)
            if record == 3:
                # the loader reads hashes.z alone; the newest release's also keeps its symbol
                # file, which the package gate names the functions by
                # file, which the package gate names the functions by; an earlier release's keeps
                # the part of it the load's namesake rule reads (an rc's when its APK was at hand)
                # and the functions whose start its states can hold, from its own library (taken
                # --apk), which the package's check of every table judges
                want = ["carry.z", "hashes.z", "syms.gzip"] if d == newest_release(root) else \
                    ["carry.z", "hashes.z", NAMESAKES, TAKEN] if m["kind"] == "release" or NAMESAKES in m["files"] \
                    else ["carry.z", "hashes.z"]
                if FRAMES in m["files"]:
                    # where a thread can sit (tables from v0.12.7's on)
                    want.append(FRAMES)
                    if len(inflate(open(os.path.join(p, FRAMES), "rb").read())) != (len(offs) + 7) // 8:
                        bad.append("%s: %s does not hold a bit per code hash" % (d, FRAMES))
                elif newest_kept(want):
                    bad.append("%s: no %s (the functions a thread can sit in: the frames subcommand)" % (d, FRAMES))
                if not newest_kept(want) and TAKEN in m["files"]:
                    taken_unpack(open(os.path.join(p, TAKEN), "rb").read())
                newest = newest_kept(want)
                if newest and HOMES in m["files"]:
                    want.append(HOMES)  # its repeated names' source files (build --map)
                    if any(r[0] not in offs for r in homes_unpack(open(os.path.join(p, HOMES), "rb").read())):
                        bad.append("%s: %s names an address no code hash has" % (d, HOMES))
                elif newest:
                    bad.append("%s: no %s (the sources of its repeated names: the homes subcommand)" % (d, HOMES))
                if not newest and m["kind"] == "release" and keeps_locals(root, d):
                    # the release before the newest: its objects too (keeps_locals)
                    want.append("locals.z")
                    if "locals.z" in m["files"]:
                        lr = locals_unpack(open(os.path.join(p, "locals.z"), "rb").read())
                        if JUMPS in m["files"]:
                            want.append(JUMPS)
                            lr = sorted(lr + locals_unpack(open(os.path.join(p, JUMPS), "rb").read()))
                        if any(x[0] + x[1] > y[0] for x, y in zip(lr, lr[1:])):
                            bad.append("%s: its locals.z rows overlap or are out of order" % d)
                if newest and "ro.z" in m["files"]:
                    want.insert(2, "ro.z")  # its read-only contents (tables built from v0.12.2 on)
                if newest and "rohold.z" in m["files"]:
                    want.insert(2, "rohold.z")  # its held read-only windows (build --map)
                    rohold_unpack(open(os.path.join(p, "rohold.z"), "rb").read())
                    if TAKEN in m["files"]:
                        want.insert(2, TAKEN)  # the functions whose start its states can hold
                        taken_unpack(open(os.path.join(p, TAKEN), "rb").read())
                    if "locals.z" in m["files"]:
                        want.insert(2, "locals.z")  # its compiler-private objects (v0.12.7's rule on)
                        lr = locals_unpack(open(os.path.join(p, "locals.z"), "rb").read())
                        if JUMPS in m["files"]:
                            want.insert(2, JUMPS)  # its jump tables, recorded after it (jumps)
                            jr = locals_unpack(open(os.path.join(p, JUMPS), "rb").read())
                            if any(x[0] + x[1] > y[0] for x, y in zip(jr, jr[1:])) or \
                                    {r[4] for r in jr} & {r[4] for r in lr}:
                                bad.append("%s: its %s rows overlap, are out of order or repeat a locals.z "
                                           "key" % (d, JUMPS))
                            lr = sorted(lr + jr)
                        if any(x[0] + x[1] > y[0] for x, y in zip(lr, lr[1:])):
                            bad.append("%s: its locals.z rows overlap or are out of order" % d)
                strs = manifest_strings(open(os.path.join(p, "manifest.txt")).read())
                if any(x[0] + x[1] > y[0] for x, y in zip(strs, strs[1:])):
                    bad.append("%s: its strings lines overlap" % d)
                if sorted(f for f in m["files"] if f != "syms.gzip.1" or not newest) != sorted(want):
                    bad.append("%s: a record 3 table holds %s, not %s (the newest release's keeps its "
                               "symbol file for the gate, the others keep its namesakes file in its place: "
                               "build --hashes-only, or namesakes; the release before the newest keeps its "
                               "locals.z, the older ones drop it)" %
                               (d, ", ".join(want), sorted(m["files"])))
                continue
            nruns, nbytes = map(int, m["texts"].split())
            if int(m.get("text_index", "1")) != TEXT_INDEX:
                bad.append("%s: its texts.idx is of format %s, not %d (rebuild the table)" %
                           (d, m.get("text_index", "1"), TEXT_INDEX))
                continue
            idx = inflate(open(os.path.join(p, "texts.idx"), "rb").read())
            raw = [struct.unpack_from("<II", idx, i) for i in range(0, len(idx), 8)]
            runs = [(a0, n & ~LSTART) for a0, n in raw]
            flags = [n & LSTART != 0 for _, n in raw]
            blob = b"".join(inflate(open(os.path.join(p, "texts.%d.z" % k), "rb").read())
                            for k in range(int(m["text_files"])))
            ro = [l.split() for l in open(os.path.join(p, "sections.txt"))
                  if l.split()[-1] == ".rodata"][0]
            lo, hi = int(ro[1], 16), int(ro[1], 16) + int(ro[2], 16)
            if len(runs) != nruns or sum(n for _, n in runs) != nbytes or len(blob) != nbytes:
                bad.append("%s: the texts do not hold what the manifest says" % d)
            prev = 0
            for a0, n in runs:
                if a0 < lo or a0 + n > hi or a0 < prev:
                    bad.append("%s: a text run outside .rodata or out of order" % d)
                    break
                prev = a0 + n
            if sum(flags) != int(m["lstarts"]):
                bad.append("%s: %d runs start a literal, the manifest says %s" % (d, sum(flags), m["lstarts"]))
            if runs and runs[0][0] == lo and not flags[0]:
                bad.append("%s: the run at .rodata's start starts a literal, its flag is clear" % d)
        except (OSError, KeyError, ValueError, IndexError, zlib.error) as e:
            bad.append("%s: %s" % (d, e))
    for b in bad:
        print("state_legacy_table: " + b)
    print("state_legacy_table: %d tables, %s" % (len(names), "ok" if not bad else "%d problems" % len(bad)))
    sys.exit(1 if bad else 0)


def apkcheck(a):
    """every file the game asks for (state_legacy.c: manifest.txt and the files the manifest
    lists) in the APK's assets/state_legacy/<table>/ under that exact name, with the
    repository's bytes; the release tables always, the rc tables only in an rc APK, the APK's
    index naming exactly those"""
    root = os.path.join(ROOT, "port/state_legacy")
    bad, want = [], []
    for line in open(os.path.join(root, "index.txt")):
        t = line.split()
        if len(t) == 4 and not line.startswith("#") and (t[1] != "rc" or a.rc):
            want.append(t)
    with zipfile.ZipFile(a.apk) as z:
        have = {i.filename: i for i in z.infolist()}
        idx = "assets/state_legacy/index.txt"
        if idx not in have:
            bad.append("the APK lacks %s" % idx)
        else:
            listed = sorted(l.split()[2] for l in z.read(idx).decode().splitlines()
                            if len(l.split()) == 4 and not l.startswith("#"))
            if listed != sorted(t[2] for t in want):
                bad.append("the APK's index lists %s, expected %s" % (listed, sorted(t[2] for t in want)))
        for t in want:
            m = manifest(os.path.join(root, t[2]))
            names = ["manifest.txt"] + sorted(m["files"])
            for f in names:
                path = "assets/state_legacy/%s/%s" % (t[2], f)
                src = open(os.path.join(root, t[2], f), "rb").read()
                if path not in have:
                    bad.append("the APK lacks %s (the game asks for it by this name)" % path)
                elif z.read(path) != src:
                    bad.append("the APK's %s is not the repository's bytes" % path)
        for n in have:
            if n.startswith("assets/state_legacy/") and n.split("/")[2] not in [t[2] for t in want] \
                    and n != idx:
                bad.append("the APK holds %s, which no table it lists has" % n)
    for b in bad:
        print("state_legacy_table: apkcheck: " + b)
    print("state_legacy_table: apkcheck %s: %d tables, %s" % (os.path.basename(a.apk), len(want),
                                                            "ok" if not bad else "%d problems" % len(bad)))
    sys.exit(1 if bad else 0)


CHANGES = "code_changes.txt"  # port/state_legacy: the game code changes made on purpose
MAP_SECTION = re.compile(r"^\s*[0-9a-f]+\s+[0-9a-f]+\s+[0-9a-f]+\s+\d+\s{9}(\S.*)$")
MAP_SYMBOL = re.compile(r"^\s*[0-9a-f]+\s+[0-9a-f]+\s+[0-9a-f]+\s+\d+\s{17}(\S+)$")
GAME_MEMBER = re.compile(r"\(([^()/]+\.c)\.o\):\(\.text[.$]")


def game_functions(map_path, root):
    """the game's functions by lld's link map: {name: source file} for the symbols of each code
    input section of an archive member that names one ico2/ or ico/ file of the repository (lld
    gives a member its file name alone; a name two such files share is left out)"""
    files = {}
    for d in ("ico2", "ico"):
        for dp, _, fs in os.walk(os.path.join(root, d)):
            for f in fs:
                if f.endswith(".c"):
                    files.setdefault(f, []).append(os.path.relpath(os.path.join(dp, f), root))
    out, cur = {}, None
    for line in open(map_path, errors="replace"):
        m = MAP_SECTION.match(line)
        if m:
            g = GAME_MEMBER.search(m.group(1))
            cur = files[g.group(1)][0] if g and len(files.get(g.group(1), ())) == 1 else None
            continue
        m = MAP_SYMBOL.match(line)
        if m and cur is not None and not m.group(1).startswith("$"):
            out[m.group(1)] = cur
            GAME_FILES.setdefault(m.group(1), set()).add(cur)
    return out


GAME_FILES = {}  # game_functions' every file of a name (a static repeated in several files)


def plt_names(so):
    """{address of a .plt entry: the dynamic symbol it calls} from the library's section headers
    (lld's PLT: a 32-byte header, then one 16-byte entry per .rela.plt entry in its order)"""
    shoff, = struct.unpack_from("<Q", so, 0x28)
    shn, shstr = struct.unpack_from("<HH", so, 0x3C)
    if shoff == 0 or shn == 0:
        return {}
    sh = [struct.unpack_from("<IIQQQQIIQQ", so, shoff + 64 * i) for i in range(shn)]
    strtab = sh[shstr][4]

    def name(off):
        return so[strtab + off:so.index(b"\0", strtab + off)].decode(errors="replace")

    by = {name(h[0]): h for h in sh}
    if not all(k in by for k in (".plt", ".rela.plt", ".dynsym", ".dynstr")):
        return {}
    plt, rela, dsym, dstr = by[".plt"], by[".rela.plt"], by[".dynsym"], by[".dynstr"]
    out = {}
    for i in range(rela[5] // 24):
        _, info, _ = struct.unpack_from("<QQq", so, rela[4] + 24 * i)
        st_name, = struct.unpack_from("<I", so, dsym[4] + 24 * (info >> 32))
        out[plt[3] + 32 + 16 * i] = so[dstr[4] + st_name:so.index(b"\0", dstr[4] + st_name)].decode(
            errors="replace")
    return out


def frame_holders(units, so, loads, indirect=True):
    """the units' names that can hold a paused frame: ico_fiber_yield, every unit with an
    indirect call (BLR, BLRAA...), and every unit that reaches one by BL or B (the library's own
    words: a call through the PLT by the symbol it binds, through a linker thunk by the thunk's
    target; a call through a pointer to a function that yields is the indirect call's).
    indirect False: the yield chain alone (ico_fiber_yield and the units that reach it by BL or
    B), the port's units a paused thread sits in (port_positions)"""
    starts = [a for a, _, _ in units]
    import bisect
    plt = plt_names(so)
    callers, seeds = {}, set()
    for a, e, nm in units:
        c = va_bytes(so, loads, a, e)
        for k in range(len(c) // 4):
            w = code_hash_a64.rd32(c, 4 * k)
            if w & 0xFE000000 == 0xD6000000 and (w >> 21) & 3 == 1:
                if indirect:
                    seeds.add(nm)
            elif w & 0x7C000000 == 0x14000000:
                t = a + 4 * k + code_hash_a64.sext(w & 0x3FFFFFF, 26) * 4
                if a <= t < e:
                    continue
                i = bisect.bisect_right(starts, t) - 1
                if t in plt:
                    callee = plt[t]
                elif i >= 0 and units[i][0] <= t < units[i][1]:
                    callee = re.sub(r"^__AArch64(ADRP|AbsLong)Thunk_", "", units[i][2])
                else:
                    continue
                callers.setdefault(callee, set()).add(nm)
        if nm == "ico_fiber_yield":
            seeds.add(nm)
    seen, work = set(seeds), list(seeds)
    while work:
        for c in callers.get(work.pop(), ()):
            if c not in seen:
                seen.add(c)
                work.append(c)
    return seen


FRAMES = "frames.z"  # port/platform/state_legacy.h ICO_LEGACY_FRAMES
# the library's imports that return without running any code of the game's: no callback, no
# signal, no thread switch (stdio among them: the library imports no funopen; frame_words checks)
PLAIN_IMPORT = re.compile(
    r"^(?:__(?:v?s?n?printf|mem\w+|str\w+|fread|fwrite)_chk\d?|__stack_chk_fail|abort|__errno|"
    r"v?[sf]?n?printf|vasprintf|sscanf|fputs|fputc|puts|fwrite|fread|fgets|fflush|fopen|fclose|"
    r"fseeko?|ftello?|feof|ferror|fileno|rewind|mem(?:cpy|move|set|cmp|chr)|"
    r"str(?:len|cmp|ncmp|casecmp|ncasecmp|cpy|ncpy|cat|chr|rchr|str|spn|cspn|pbrk|tok|to\w+|dup|"
    r"error|ftime)|ato[if]|malloc|calloc|realloc|free|a?(?:sin|cos|tan)f?|sincosf|atan2f?|"
    r"exp2?f?|log(?:10)?|powf?|fmodf|hypotf?|ldexpf?|frexp|clock_gettime|clock|time|gmtime|"
    r"localtime(?:_r)?|difftime|getenv|pthread_(?:mutex_(?:un)?lock|self|equal|getspecific)|"
    r"gettid|getpid)$")


def frame_words(units, so, loads):
    """the starts of the units a paused thread can have a word of its own inside: a frame's
    return address.  Stricter than frame_holders, for the load takes a word inside any other unit
    for a leftover (state_xbuild.h ICO_XB_STALE_RULE), so whatever is not known counts as one that
    can: ico_fiber_yield and the switch itself; every unit with an indirect call or an indirect
    jump (a tail call through a pointer returns to its caller's caller, which it must reach); one
    that calls an import not known to be plain (PLAIN_IMPORT: qsort calls back) or branches to an
    address in no unit; and every unit that reaches one of these by a branch of any kind, by
    running on into the next unit, or through the PLT by the name it binds.  By unit, not by
    name."""
    starts = [a for a, _, _ in units]
    plt = plt_names(so)
    by_name = {}
    for a, _, nm in units:
        by_name.setdefault(nm, []).append(a)
    stdio = not any(re.match(r"^(?:funopen(?:64)?|fopencookie)$", n) for n in plt.values())
    sx, callers, seeds = code_hash_a64.sext, {}, set()
    for i, (a, e, nm) in enumerate(units):
        if nm in ("ico_fiber_yield", "mco_yield", "_mco_switch"):
            seeds.add(a)
        c = va_bytes(so, loads, a, e)
        last = 0
        for k in range(len(c) // 4):
            w = code_hash_a64.rd32(c, 4 * k)
            if w not in (0, 0xD503201F):
                last = w
            if w & 0xFE000000 == 0xD6000000:
                if (w >> 21) & 3 != 2:  # BR, BLR (and their authenticated kin), not RET
                    seeds.add(a)
                continue
            if w & 0x7C000000 == 0x14000000:  # B, BL
                t = a + 4 * k + sx(w & 0x3FFFFFF, 26) * 4
            elif w & 0x7E000000 == 0x36000000:  # TBZ, TBNZ
                t = a + 4 * k + sx((w >> 5) & 0x3FFF, 14) * 4
            elif w & 0x7E000000 == 0x34000000 or w & 0xFF000000 == 0x54000000:  # CBZ, CBNZ, B.cond
                t = a + 4 * k + sx((w >> 5) & 0x7FFFF, 19) * 4
            else:
                continue
            if a <= t < e:
                continue
            if t in plt:
                to = by_name.get(plt[t], [])
                if not to and not (PLAIN_IMPORT.match(plt[t]) and (stdio or not re.search(
                        r"^(?:v?f?printf|f\w+|puts|__f\w+|rewind)$", plt[t]))):
                    seeds.add(a)
            else:
                j = bisect.bisect_right(starts, t) - 1
                to = [units[j][0]] if j >= 0 and units[j][0] <= t < units[j][1] else []
                if not to:
                    seeds.add(a)
            for x in to:
                callers.setdefault(x, set()).add(a)
        if i + 1 < len(units) and not (last & 0x7C000000 == 0x14000000 or last & 0xFE000000 == 0xD6000000 or
                                       last & 0xFFE00000 == 0xD4200000):
            callers.setdefault(units[i + 1][0], set()).add(a)  # it runs on
    seen, work = set(seeds), list(seeds)
    while work:
        for x in callers.get(work.pop(), ()):
            if x not in seen:
                seen.add(x)
                work.append(x)
    return seen


def frames_bytes(so, syms_text, sec_lines):
    """frames.z's bytes (state_legacy.h): a bit per hashes.z row, set when a paused thread can sit
    in that unit (frame_words); with the counts of the set ones and of all"""
    lo, hi = code_range(sec_lines)
    units = unit_starts(syms_text, lo, hi)
    held = frame_words(units, so, load_map(so))
    if not any(nm == "ico_fiber_yield" for _, _, nm in units):
        sys.exit("state_legacy_table: the library names no ico_fiber_yield: where a thread waits is not known")
    bits = bytearray((len(units) + 7) // 8)
    for i, (a, _, _) in enumerate(units):
        if a in held:
            bits[i // 8] |= 1 << (i % 8)
    return deflate(bytes(bits)), len(held), len(units)


def frames(a):
    """adds frames.z to an existing table from its release's own library: the package's staged
    libmain.so and libmain.syms.gz, or the released APK's (its SHA-256 the manifest's), checked to
    be that release's by the code hashes of every function (hashes.z)"""
    d = os.path.join(a.root, a.name)
    m = manifest(d)
    if a.apk is not None:
        apk = open(a.apk, "rb").read()
        if sha(apk) != m.get("apk_sha256"):
            sys.exit("state_legacy_table: frames: %s is not the APK %s was built from (its SHA-256 differs)" %
                     (a.apk, a.name))
        with zipfile.ZipFile(io.BytesIO(apk)) as z:
            so = z.read("lib/arm64-v8a/libmain.so")
            st = gzip.decompress(z.read("assets/libmain.syms.gz")).decode()
    elif a.so is None or a.syms is None:
        sys.exit("state_legacy_table: frames: give --apk, or --so and --syms")
    else:
        so = open(a.so, "rb").read()
        st = gzip.decompress(open(a.syms, "rb").read()).decode()
    if not any(l.startswith("section ") for l in st.splitlines()) and \
            os.path.isfile(os.path.join(d, "sections.txt")):
        st += open(os.path.join(d, "sections.txt")).read()  # a format 2 table's (before v0.11.9)
    sec_lines = [l for l in st.splitlines() if l.startswith("section ")]
    rows = b"".join(struct.pack("<IQQ", a0, h1, h) for a0, h1, h in
                    unit_hashes(st, sec_lines, so, int(m.get("hash_verify_rules", "1"))))
    if rows != inflate(open(os.path.join(d, "hashes.z"), "rb").read()):
        sys.exit("state_legacy_table: frames: %s is not the library of %s (its code hashes differ from the "
                 "table's)" % (a.apk or a.so, a.name))
    b, held, units = frames_bytes(so, st, sec_lines)
    with open(os.path.join(d, FRAMES), "wb") as f:
        f.write(b)
    lines = [l for l in open(os.path.join(d, "manifest.txt")) if not l.startswith("file %s " % FRAMES)]
    lines.append("file %s %d %s\n" % (FRAMES, len(b), sha(b)))
    head = [l for l in lines if not l.startswith("file ")]
    with open(os.path.join(d, "manifest.txt"), "w") as f:
        f.write("".join(head + sorted(l for l in lines if l.startswith("file "))))
    print("state_legacy_table: %s: a paused thread can sit in %d of its %d functions (%s)" %
          (a.name, held, units, FRAMES))


HOMES = "homes.z"  # a table's functions of a repeated name a state can hold, each with its object
MAP_CODE = re.compile(r"^\s*([0-9a-f]+)\s+[0-9a-f]+\s+([0-9a-f]+)\s+\d+\s{9}(\S.*):\(\.text[^()]*\)$")


def map_objects(map_path):
    """lld's link map's code input sections in address order: [(start, end, object)], an object by
    its archive's and its own file name ("libico_game.a:way_tool.c") or by its path from its
    target's directory ("port/data/tables.c")"""
    out = []
    for line in open(map_path, errors="replace"):
        m = MAP_CODE.match(line)
        if m is None or int(m.group(2), 16) == 0:
            continue
        obj = m.group(3)
        g = re.search(r"([^/()]+)\(([^()]+)\)$", obj)
        obj = "%s:%s" % g.groups() if g else re.sub(r"^.*?\.dir/", "", obj)
        lo = int(m.group(1), 16)
        out.append((lo, lo + int(m.group(2), 16), re.sub(r"\.o$", "", obj).replace(" ", "_")))
    return sorted(out)


def object_at(objs, x):
    """the object of map_objects whose code holds address x, "-" for none"""
    i = bisect.bisect_right(objs, (x, float("inf"), "")) - 1
    return objs[i][2] if i >= 0 and objs[i][0] <= x < objs[i][1] else "-"


def home_rows(so, syms_text, map_path, taken):
    """homes.z's rows [(start, taken, object, name)]: the functions of a name the library holds
    more than once that a state can hold, by a paused thread's frame (frame_words) or by their
    start (taken: the starts of taken.z), each with the object the link map says it came from.
    The code hash leaves out what a function calls, so two files' statics can hash alike: the
    next package gate tells by the objects whether a number still means the same one (gate_homes)"""
    lo, hi = code_range([l for l in syms_text.splitlines() if l.startswith("section ")])
    units = unit_starts(syms_text, lo, hi)
    count = {}
    for _, _, nm in units:
        count[nm] = count.get(nm, 0) + 1
    held = frame_words(units, so, load_map(so))
    objs = map_objects(map_path)
    return [(st, int(st in taken), object_at(objs, st), nm) for st, _, nm in units
            if count[nm] > 1 and (st in held or st in taken)]


def homes_pack(rows):
    return deflate("".join("%x %d %s %s\n" % r for r in rows).encode())


def homes_unpack(b):
    return [(int(t[0], 16), int(t[1]), t[2], t[3]) for t in
            (l.split() for l in inflate(b).decode().splitlines())]


def same_home(old, now, olds, nows):
    """whether two objects are one source: the same object, or (a file moved to another target or
    folder) the same file name, held by no other of that name's functions in either build"""
    def base(o):
        return re.split(r"[/:]", o)[-1]
    if old == "-" or now == "-":
        return False
    return old == now or (base(old) == base(now) and
                          [base(o) for o in olds].count(base(old)) == 1 and
                          [base(o) for o in nows].count(base(now)) == 1)


def gate_homes(name, root, old_units, old_hash, units, syms, sec_lines, so, map_path):
    """fails for each function of a repeated name that the release's states can hold (homes.z) and
    that the load takes for the function of its number here, when that one comes from another
    source file: as many of the name in both builds and the same code hash there (state_xbuild.h
    ICO_XB_NUMBER_RULE), or its start held and told apart from its namesakes.  One static gone and
    another of its shape in an earlier file leave both as they were, and a paused thread would go
    on in the other file's function.  code_changes.txt's 'home <table> <name#N> <object here>'
    records one that is the same function (its file renamed).  The failing keys."""
    p = os.path.join(root, name, HOMES)
    if not os.path.isfile(p):
        print("state_legacy_table: gate:%s %s has no %s: which file each function of a repeated name came from "
              "is not judged (the homes subcommand adds it)" %
              (" FAIL" if name == newest_release(root) else "  ", name, HOMES))
        return [HOMES] if name == newest_release(root) else []
    old_by, now_by = {}, {}
    rows = {r[0]: r for r in homes_unpack(open(p, "rb").read())}
    names = {r[3] for r in rows.values()}
    for by, us in ((old_by, old_units), (now_by, units)):
        for st, _, nm in us:
            if nm in names:
                by.setdefault(nm, []).append(st)
    now_h = {st: h for st, _, h in unit_hashes(syms, sec_lines, so, HASH_RULES, names)}
    objs = map_objects(map_path)
    rec = recorded_lines(root, name, "home")
    bad, noted, judged = [], 0, 0
    for nm in sorted(names):
        ost, nst = old_by.get(nm, []), now_by.get(nm, [])
        if len(ost) != len(nst):
            continue  # its number is no proof: the load refuses it, or keeps a leftover
        olds, nows = [old_hash.get(x) for x in ost], [now_h.get(x) for x in nst]
        ohome = [rows[x][2] if x in rows else "" for x in ost]
        nhome = [object_at(objs, x) for x in nst]
        for j, x in enumerate(ost):
            if x not in rows or start_verdict(olds, nows, j, True) not in (
                    ("same", "told apart") if rows[x][1] else ("same",)):
                continue
            judged += 1
            if same_home(ohome[j], nhome[j], ohome, nhome):
                continue
            key = "%s#%d" % (nm, j)
            if rec.get(key) == nhome[j]:
                noted += 1
                print("state_legacy_table: gate:   recorded in %s: %s is %s's, in %s's %s" %
                      (CHANGES, key, nhome[j], name, ohome[j]))
                continue
            bad.append(key)
            print("state_legacy_table: gate: FAIL %s is %s's here and %s's in %s, with the same number and "
                  "code hash: a state holding it would go on in the other file's function. Give the new "
                  "static another name; only if it is the same function (its file renamed), record "
                  "'home %s %s %s' in port/state_legacy/%s" %
                  (key, nhome[j], ohome[j], name, name, key, nhome[j], CHANGES))
    print("state_legacy_table: gate against %s: %d functions of a repeated name its states can hold and the "
          "load finds by their number, %d from another file (%d recorded in %s, %d unrecorded)" %
          (name, judged, noted + len(bad), noted, CHANGES, len(bad)))
    return bad


def homes(a):
    """adds homes.z to an existing table with taken.z from its release's staged library and link
    map, checked to be that release's by its symbol file (the table's own)"""
    d = os.path.join(a.root, a.name)
    m = manifest(d)
    syms = gzip.decompress(open(a.syms, "rb").read())
    if "syms.gzip" not in m["files"] or gzip.decompress(read_syms(d)) != syms:
        sys.exit("state_legacy_table: homes: %s is not the library of %s (its symbol file differs from the "
                 "table's)" % (a.syms, a.name))
    if TAKEN not in m["files"]:
        sys.exit("state_legacy_table: homes: %s has no %s" % (a.name, TAKEN))
    starts = {r[0] for r in taken_unpack(open(os.path.join(d, TAKEN), "rb").read())}
    rows = home_rows(open(a.so, "rb").read(), syms.decode(), a.map, starts)
    b = homes_pack(rows)
    with open(os.path.join(d, HOMES), "wb") as f:
        f.write(b)
    lines = [l for l in open(os.path.join(d, "manifest.txt")) if not l.startswith("file %s " % HOMES)]
    lines.append("file %s %d %s\n" % (HOMES, len(b), sha(b)))
    head = [l for l in lines if not l.startswith("file ")]
    with open(os.path.join(d, "manifest.txt"), "w") as f:
        f.write("".join(head + sorted(l for l in lines if l.startswith("file "))))
    print("state_legacy_table: %s: %d functions of a repeated name its states can hold, %d without an object "
          "(%s)" % (a.name, len(rows), sum(r[2] == "-" for r in rows), HOMES))


def relative_holders(so):
    """{target: [the data addresses holding it]} by the library's dynamic relocations (rela_pairs):
    a pointer the library's data holds from its start (a table's function pointer), held by every
    state that saves that data"""
    out = {}
    for off, t in rela_pairs(so):
        out.setdefault(t, []).append(off)
    return out


def relative_targets(so):
    """the addresses the library's data holds once loaded, by its dynamic relocations (.rela.dyn,
    .rela.plt): a relative one's addend, an absolute or GOT one's symbol value plus addend
    (function pointers in tables and the GOT among them)"""
    shoff, = struct.unpack_from("<Q", so, 0x28)
    shn, = struct.unpack_from("<H", so, 0x3C)
    sh = [struct.unpack_from("<IIQQQQIIQQ", so, shoff + 64 * i) for i in range(shn if shoff else 0)]
    out = set()
    for h in sh:
        if h[1] != 4:  # SHT_RELA
            continue
        dsym = sh[h[6]] if h[6] < len(sh) else None
        for j in range(h[5] // 24):
            _, info, add = struct.unpack_from("<QQq", so, h[4] + 24 * j)
            kind, sym = info & 0xFFFFFFFF, info >> 32
            if kind == 1027:  # R_AARCH64_RELATIVE
                out.add(add)
            elif kind in (257, 1025) and dsym is not None and sym != 0:  # ABS64, GLOB_DAT
                value, = struct.unpack_from("<Q", so, dsym[4] + 24 * sym + 8)
                if value != 0:
                    out.add(value + add)
    return out


def port_positions(units, so, loads, game):
    """the port's units a paused game thread can sit in, by unit (its start), never by name (two
    statics of one name, such as the render code's begin and the game's, are two units): on the
    yield chain (they reach ico_fiber_yield by BL or B, a call through the PLT by the units of
    the name it binds, through a linker thunk by its target's) and reached by BL or B from a game
    function, from minicoro's start (_mco_main, fiber_main) or from a unit whose address the
    library takes (ADR, or an ADRP and the ADD after it, or a relative relocation's addend: a
    thread's entry, a callback) unless the next call after the taking is SDL's or
    pthread_create (a host thread's entry or an SDL callback: never on a game thread); the
    linker's thunks and erratum patch stubs (a branch, a load and a branch: no frame) left out.
    Also the names of the units whose address the code or data takes (every one)."""
    import bisect
    starts = [a for a, _, _ in units]
    plt = plt_names(so)
    by_start = {a: nm for a, _, nm in units}
    by_name = {}
    for a, _, nm in units:
        by_name.setdefault(nm, []).append(a)
    sx = code_hash_a64.sext
    callees, taken, host = {}, set(), set()
    refs = {}  # each unit's ADRP-made data addresses (an ADD, a load or store through the page)

    def host_entry(c, k, a):
        """the next call within 12 words of word k is SDL's or pthread_create"""
        for j in range(k + 1, min(k + 13, len(c) // 4)):
            x = code_hash_a64.rd32(c, 4 * j)
            if x & 0xFC000000 == 0x94000000:
                t = a + 4 * j + sx(x & 0x3FFFFFF, 26) * 4
                return plt.get(t, "").startswith(("SDL_", "pthread_create"))
        return False

    def target(t):
        """the units a branch to t enters"""
        if t in plt:
            return by_name.get(plt[t], [])
        i = bisect.bisect_right(starts, t) - 1
        if i < 0 or not units[i][0] <= t < units[i][1]:
            return []
        m = re.match(r"^__AArch64(ADRP|AbsLong)Thunk_(.*)$", units[i][2])
        return by_name.get(m.group(2), []) if m else [units[i][0]]

    for a, e, nm in units:
        c = va_bytes(so, loads, a, e)
        n = len(c) // 4
        page = {}  # each register's last ADRP page in the unit (any path: more taken, never fewer)
        pg = {}  # the same for the data addresses (refs), dropped when the register is written
        for k in range(n):
            w = code_hash_a64.rd32(c, 4 * k)
            pc = a + 4 * k
            t = None
            ref_page(w, pc, pg, refs.setdefault(a, set()))
            if w & 0x7C000000 == 0x14000000:
                t = pc + sx(w & 0x3FFFFFF, 26) * 4
                if not a <= t < e:
                    callees.setdefault(a, set()).update(target(t))
                continue
            if w & 0x9F000000 == 0x10000000:  # ADR
                t = pc + sx(((w >> 5) & 0x7FFFF) << 2 | (w >> 29) & 3, 21)
            elif w & 0x9F000000 == 0x90000000:  # ADRP
                page[w & 31] = ((pc & ~0xFFF) + (sx(((w >> 5) & 0x7FFFF) << 2 | (w >> 29) & 3, 21) << 12)
                                ) & ((1 << 64) - 1)
            elif w & 0xFF800000 == 0x91000000 and (w >> 5) & 31 in page:  # ADD Xd, Xn, #imm
                imm = (w >> 10) & 0xFFF
                t = (page[(w >> 5) & 31] + (imm << 12 if (w >> 22) & 1 else imm)) & ((1 << 64) - 1)
            if t is not None and t in by_start:
                taken.add(t)
                if host_entry(c, k, a):
                    host.add(t)
    taken |= relative_targets(so) & set(by_start)
    # the yield chain, by unit
    rev = {}
    for a, cs in callees.items():
        for c in cs:
            rev.setdefault(c, set()).add(a)
    chain = set(by_name.get("ico_fiber_yield", []))
    work = list(chain)
    while work:
        for c in rev.get(work.pop(), ()):
            if c not in chain:
                chain.add(c)
                work.append(c)
    roots = {a for nm in ("fiber_main", "_mco_main") for a in by_name.get(nm, [])}
    roots |= {a for a, _, nm in units if nm in game} | (taken - host)
    seen, work = set(roots), list(roots)
    while work:
        for c in callees.get(work.pop(), ()):
            if c not in seen:
                seen.add(c)
                work.append(c)
    # the addresses a paused frame (a unit on the yield chain) or the game's own code makes
    frame = (seen & chain) | {a for a, _, nm in units if nm in game}
    PORT_REACH["frame"] = [(by_start[a], refs.get(a, set())) for a in frame]
    PORT_REACH["frame_starts"] = sorted(frame)
    PORT_REACH["taken_starts"] = set(taken)
    return ({by_start[a] for a in seen & chain if by_start[a] not in game and
             not by_start[a].startswith(("__AArch64", "__CortexA53843419_"))},
            {by_start[a] for a in taken})


PORT_REACH = {}  # port_positions' "frame": each unit a paused frame or the game's code runs, with its data addresses


def ref_page(w, pc, pg, out):
    """port_positions' data addresses of one instruction w at pc: an ADRP sets its register's
    page in pg; an ADD or a load or store through a register holding one adds the address to
    out; any other write of a register (a data-processing result, a load's target) drops its
    page, and a call drops the registers it may change (x0 to x18): a register's page from an
    earlier ADRP no longer stands once the code reused the register"""
    sx = code_hash_a64.sext
    rd, rn = w & 31, (w >> 5) & 31
    if w & 0x9F000000 == 0x90000000:  # ADRP
        pg[rd] = ((pc & ~0xFFF) + (sx(((w >> 5) & 0x7FFFF) << 2 | (w >> 29) & 3, 21) << 12)) & ((1 << 64) - 1)
        return
    if w & 0xFC000000 == 0x94000000 or w & 0xFFFFFC1F == 0xD63F0000:  # BL, BLR
        for r in range(19):
            pg.pop(r, None)
        return
    if w & 0xFF800000 == 0x91000000 and rn in pg:  # ADD Xd, Xn, #imm
        imm = (w >> 10) & 0xFFF
        out.add((pg[rn] + (imm << 12 if (w >> 22) & 1 else imm)) & ((1 << 64) - 1))
        pg.pop(rd, None)
        return
    if w & 0x3B000000 == 0x39000000:  # LDR/STR Rt, [Xn, #imm]
        if rn in pg:
            scale = (w >> 30) & 3
            if (w >> 26) & 1 and (w >> 23) & 1:
                scale = 4  # a 128-bit SIMD register
            out.add((pg[rn] + (((w >> 10) & 0xFFF) << scale)) & ((1 << 64) - 1))
        if (w >> 22) & 3 and not (w >> 26) & 1:  # a load into a general register
            pg.pop(rd, None)
        return
    if w & 0x3A000000 == 0x28000000:  # LDP/STP
        if (w >> 22) & 1 and not (w >> 26) & 1:
            pg.pop(rd, None)
            pg.pop((w >> 10) & 31, None)
        return
    if w & 0x1C000000 == 0x10000000 or w & 0x0E000000 == 0x0A000000:  # data processing
        pg.pop(rd, None)
    elif w & 0x3B000000 == 0x38000000 and (w >> 22) & 3 and not (w >> 26) & 1:
        pg.pop(rd, None)  # a load (register offset, pre/post index, unscaled) into a general register


def after_call_units(units, so, loads, taken):
    """the units an earlier version's record may name as positions through a function pointer:
    each ends in a call (BL, BLR) right before the next unit, whose address the code takes (the
    save before this version read a fiber's minicoro func and dealloc_cb as the return address of
    a call that does not return: ico_fiber_create_host before fiber_main, ico_fiber_slot_restore
    before slot_dealloc).  The load settles them by the state's bytes (state_held.h)."""
    out = set()
    for i in range(len(units) - 1):
        a, e, nm = units[i]
        if e != units[i + 1][0] or units[i + 1][2] not in taken or e - a < 4:
            continue
        w = code_hash_a64.rd32(va_bytes(so, loads, e - 4, e), 0)
        if w & 0xFC000000 == 0x94000000 or w & 0xFFFFFC1F == 0xD63F0000:
            out.add(nm)
    return out


NAMESAKE_RULE = "#define ICO_XB_NAMESAKE_RULE"  # port/platform/state_xbuild.h: the load has the rule
NAMESAKE_MAX = 16  # port/platform/state_xbuild.c namesake_told: the namesakes it compares at most


def start_verdict(olds, nows, j, rule):
    """the load's verdict on a word at the start of the release's function number j of a name
    (state_xbuild.c ico_xb_check's units, ICO_XB_NAMESAKE_RULE), olds and nows that name's units in
    address order, each its hash under the current rules (None: not known): "same" (its code is the
    release's, as many of the name in both: translated), "unique" (changed, the name held once in both: translated by it),
    "told apart" (changed, a repeated name, its own code in the release unlike every namesake's
    there, every namesake unchanged at its own ordinal, their code distinct from each other and
    from the changed one here: translated), "missing" (no unit of that
    ordinal here: refused), "refused" (changed and not told apart); rule False: the load without
    the namesake rule (a changed function of a repeated name refused)"""
    if j >= len(nows):
        return "missing"
    oh, nh = olds[j], nows[j]
    if oh is not None and nh == oh:
        # its number means the same function only while the name's count holds (ICO_XB_NUMBER_RULE)
        return "same" if len(olds) == len(nows) else "refused"
    if len(olds) == 1 and len(nows) == 1:
        return "unique"
    if not rule or len(olds) < 2 or len(olds) != len(nows) or len(olds) > NAMESAKE_MAX:
        return "refused"
    # the changed one's own code in the release, unlike every namesake's there (else which was
    # which is not known)
    if oh is None or oh in olds[:j] + olds[j + 1:]:
        return "refused"
    seen = set()
    for k in range(len(olds)):
        if k == j:
            continue
        h = olds[k]
        if h is None or nows[k] != h or nh == h or h in seen:
            return "refused"
        seen.add(h)
    return "told apart"


def data_name_at(syms_text):
    """a lookup (address -> "symbol+0xoff" or None) over the symbol file's sized data symbols"""
    rows = []
    for line in syms_text.splitlines():
        t = line.split()
        if len(t) in (4, 5) and t[0] not in ("section", "local", "held", "pool", "was") and \
                len(t[2]) == 1 and t[2] in "DdBbRrVvSsGg":
            rows.append((int(t[0], 16), int(t[1], 16), t[3]))
    rows.sort()
    starts = [r[0] for r in rows]

    def at(x):
        i = bisect.bisect_right(starts, x) - 1
        if i >= 0 and rows[i][0] <= x < rows[i][0] + max(rows[i][1], 1):
            return "%s+0x%x" % (rows[i][2], x - rows[i][0])
        return None
    return at


JUMPS = "jumps.z"  # a table's functions' jump tables, recorded after its locals.z (the jumps subcommand)
JUMP_RULE = "#define ICO_XB_JUMP_RULE"  # port/platform/state_xbuild.h: the load has the rule


def private_key(key):
    """a compiler-private object's key ("<file>:" and ".L...", ".rodata..L..." or a function's jump
    tables ".rodata.<function>"; state_xbuild.c private_name): no C name starts with a dot"""
    return key.split(":")[-1].startswith((".L", ".rodata."))


TAKEN = "taken.z"  # a table's functions whose address its build's code or data takes (taken_rows)
NOT_HELD = "not_held.txt"  # port/state_legacy: functions whose start no state can hold, with the proof


def saved_ranges(sec_lines):
    """the game's data and bss sections (ico_gdata, ico_gbss): the data every state saves whole"""
    return [(int(l.split()[1], 16), int(l.split()[1], 16) + int(l.split()[2], 16)) for l in sec_lines
            if l.split()[4:5] in (["ico_gdata"], ["ico_gbss"])]


def taken_rows(so, syms_text, map_path, root):
    """the build's functions whose address its code or data takes (port_positions' taken: ADR, ADRP
    and ADD, a dynamic relocation): [(start, class, game, name)], class "g" when a relocation writes
    it into the game's data or bss (every state holds it, by construction), "d" when one writes it
    elsewhere, "c" when only the code makes it (the states that stored it hold it); game 1 for a
    game function (the link map's ico2/ or ico/ object), "-" without the map (map_path None: the
    rest does not use it)"""
    sec_lines = [l for l in syms_text.splitlines() if l.startswith("section ")]
    lo, hi = code_range(sec_lines)
    units = unit_starts(syms_text, lo, hi)
    loads = load_map(so)
    game = game_functions(map_path, root) if map_path is not None else None
    port_positions(units, so, loads, game or {})
    taken = PORT_REACH["taken_starts"]
    holders = relative_holders(so)
    saved = saved_ranges(sec_lines)
    out = []
    for st, _, nm in units:
        if st not in taken:
            continue
        held = holders.get(st, [])
        cls = "g" if any(lo_ <= x < hi_ for x in held for lo_, hi_ in saved) else "d" if held else "c"
        out.append((st, cls, "-" if game is None else 1 if nm in game else 0, nm))
    return out


def taken_pack(rows):
    return deflate("".join("%x %s %s %s\n" % r for r in rows).encode())


def taken_unpack(b):
    out = []
    for line in inflate(b).decode().splitlines():
        t = line.split()
        if len(t) == 4:
            out.append((int(t[0], 16), t[1], None if t[2] == "-" else int(t[2]), t[3]))
    return out


def not_held(root):
    """port/state_legacy/not_held.txt: {function or function#N: why} for the functions whose start
    the code takes but no state can hold (each line's proof: where the address goes, and why that
    is never saved memory)"""
    out = {}
    p = os.path.join(root, NOT_HELD)
    if os.path.isfile(p):
        for line in open(p):
            t = line.split(None, 2)
            if len(t) == 3 and t[0] == "not_held":
                out[t[1]] = t[2].strip()
    return out


def gate_starts(name, root, old_units, old_hash, units, syms, sec_lines, so, rec, rule, game):
    """the load's verdict (start_verdict) on a word at the start of each of the release's functions
    a state of the release can hold: those whose address the release's code or data takes (the
    table's taken.z, made from the release's own library), with the ones this build's code or data
    takes (by name); without taken.z, every game function of a repeated name too. Judged by the
    release's units, so a function taken there and gone here is "missing". Each that differs is
    listed with where the release held its start (a relocation into its game data: every state
    holds it; other data; its code). Every refused one fails unless code_changes.txt records it
    ('changed <table> <name or name#N> <hash>') or not_held.txt proves no state can hold it
    ('not_held <name or name#N> <why>'). game: this build's game functions' names. Returns the
    failing keys."""
    tp = os.path.join(root, name, TAKEN)
    old_taken = {}
    if os.path.isfile(tp):
        for st, cls, gm, nm in taken_unpack(open(tp, "rb").read()):
            old_taken[st] = (cls, gm)
    taken = PORT_REACH.get("taken_starts", set())
    by_start = {a: nm for a, _, nm in units}
    old_by_start = {a: nm for a, _, nm in old_units}
    names = {by_start[a] for a in taken if a in by_start} | {old_by_start[a] for a in old_taken
                                                             if a in old_by_start}
    old_count = {}
    for _, _, nm in old_units:
        old_count[nm] = old_count.get(nm, 0) + 1
    if not old_taken:
        names |= {nm for nm in game if old_count.get(nm, 0) > 1}
    old_by_name, now_by_name = {}, {}
    for st, _, nm in old_units:
        if nm in names:
            old_by_name.setdefault(nm, []).append(st)
    for st, _, nm in units:
        if nm in names:
            now_by_name.setdefault(nm, []).append(st)
    now_h = {st: h for st, _, h in unit_hashes(syms, sec_lines, so, HASH_RULES, set(old_by_name))}
    holders = relative_holders(so)
    where = data_name_at(syms)
    saved = saved_ranges(sec_lines)
    proofs = not_held(root)
    counts, bad, rows = {}, [], []
    for nm in sorted(old_by_name):
        olds = [old_hash.get(st) for st in old_by_name[nm]]
        nows_st = now_by_name.get(nm, [])
        nows = [now_h.get(st) for st in nows_st]
        for j in range(len(olds)):
            v = start_verdict(olds, nows, j, rule)
            if v == "refused" and olds[j] is not None and nows[j] == olds[j] and old_taken and \
                    old_by_name[nm][j] not in old_taken:
                # only the name's count changed, and nothing in the release took its address
                # (taken.z): judged for this build's own taking alone, no state of the release holds it
                print("state_legacy_table: gate:   note: %s#%d has its code here among %d of the name, %s's %d; "
                      "the release never took its address, so no state holds its start" %
                      (nm, j, len(nows), name, len(olds)))
                v = "same"
            counts[v] = counts.get(v, 0) + 1
            if v == "same":
                continue
            key = nm if len(olds) == 1 and len(nows) <= 1 else "%s#%d" % (nm, j)
            ost = old_by_name[nm][j]
            st = nows_st[j] if j < len(nows_st) else None
            cls = old_taken.get(ost, (None, 0))[0]
            here = holders.get(st, []) if st is not None else []
            in_game = [x for x in here if any(lo <= x < hi for lo, hi in saved)]
            if cls == "g":
                hw = "the release held its start in its game data by construction"
            elif cls == "d":
                hw = "the release held its start in its other data"
            elif cls == "c":
                hw = "the release's code took its address"
            elif old_taken:
                hw = "this build takes its address, the release did not"
            else:
                hw = "the table records no %s: judged as taken" % TAKEN
            if in_game:
                hw += "; here in the game's data at %s" % ", ".join(where(x) or "0x%x" % x for x in in_game[:4])
            ok = v in ("unique", "told apart")
            recd = not ok and st is not None and rec.get(key) == now_h.get(st)
            proof = None if ok or recd else proofs.get(key)
            rows.append((key, v, hw, ok, recd, proof))
            if not ok and not recd and proof is None:
                bad.append(key)
    print("state_legacy_table: gate against %s: %d functions whose start its states can hold (a function "
          "pointer: taken by its code or data%s, or by this build's): %s; the namesake rule %s" %
          (name, sum(counts.values()), " (%s, %d)" % (TAKEN, len(old_taken)) if old_taken else
           ", the table records no %s: with every game function of a repeated name" % TAKEN,
           ", ".join("%d %s" % (counts[k], k) for k in sorted(counts)),
           "on (%s)" % NAMESAKE_RULE.split()[1] if rule else "off: this tree's state_xbuild.h has no " +
           NAMESAKE_RULE.split()[1]))
    for key, v, hw, ok, recd, proof in rows:
        if ok:
            print("state_legacy_table: gate:   start of a changed function (%s): translated (%s): %s" %
                  (hw, "its name held once in both" if v == "unique" else
                   "its namesakes unchanged at their own numbers", key))
        elif recd:
            print("state_legacy_table: gate:   start of a changed function (%s): refused, recorded in %s: %s" %
                  (hw, CHANGES, key))
        elif proof is not None:
            print("state_legacy_table: gate:   start of a changed function (%s): refused, no state holds it "
                  "(%s): %s: %s" % (hw, NOT_HELD, key, proof))
        else:
            print("state_legacy_table: gate: FAIL %s's states holding the start of %s (%s) take their checkpoint: "
                  "it %s, and the load cannot tell which function it is (%s); if on purpose, record "
                  "'changed %s %s <hash>' in port/state_legacy/%s, knowing every such state then takes its "
                  "checkpoint, or prove in port/state_legacy/%s that no state can hold it ('not_held %s <why>')" %
                  (name, key, hw, "is gone here" if v == "missing" else "changed",
                   "no function of that number here" if v == "missing" else
                   "a repeated name not told apart by its namesakes", name, key, CHANGES, NOT_HELD, key))
    return bad


NOT_POSITIONS = "not_positions.txt"  # port/state_legacy: port functions no state saves inside


def not_positions(root):
    """port/state_legacy/not_positions.txt: {function: why} for the port's functions the gate's
    call graph reaches but no save state can hold a paused frame of (each line's proof: the
    only way it reaches the yield, and why no save is taken then)"""
    out = {}
    p = os.path.join(root, NOT_POSITIONS)
    if os.path.isfile(p):
        for line in open(p):
            t = line.split(None, 2)
            if len(t) == 3 and t[0] == "not_position":
                out[t[1]] = t[2].strip()
    return out


def recorded_changes(root, table):
    """port/state_legacy/code_changes.txt: {(table, function): hash} the maintainer recorded"""
    out = {}
    p = os.path.join(root, CHANGES)
    if os.path.isfile(p):
        for line in open(p):
            t = line.split()
            if len(t) == 4 and t[0] == "changed" and t[1] == table:
                out[t[2]] = int(t[3], 16)
    return out


def release_order(root):
    """the android-arm64 release tables the index names, the newest first"""
    rows = []
    for line in open(os.path.join(root, "index.txt")):
        t = line.split()
        if len(t) == 4 and not line.startswith("#") and t[1] == "release" and t[0] == "android-arm64":
            rows.append((tuple(int(x) for x in re.findall(r"\d+", t[2].split("-")[0])), t[2]))
    return [name for _, name in sorted(rows, reverse=True)]


def newest_release(root):
    return next(iter(release_order(root)), None)


def keeps_locals(root, name):
    """whether the table keeps its compiler-private objects (locals.z, and jumps.z where it has
    one): the newest release's and the one before it, whose states a player updating by one
    release brings along.  Without them the load knows a word inside such an object by the bytes
    around it alone, which a later library can hold in more than one place.  Older ones drop them"""
    return name in release_order(root)[:2]


DATA_TYPES = "DdBbRrVv"


def data_rows(syms_text):
    """the symbol file's data symbols: {key: (type, address, size)} for each key held once (a line
    with a file column is "<file>:<name>", as port/platform/state_syms.c names it), and the sorted
    [(address, size, key)] of all of them"""
    rows, count, order = {}, {}, []
    for line in syms_text.splitlines():
        t = line.split()
        if len(t) in (4, 5) and t[0] not in ("section", "pool", "was") and len(t[2]) == 1 and \
                t[2] in DATA_TYPES:
            try:
                a, z = int(t[0], 16), int(t[1], 16)
            except ValueError:
                continue
            key = "%s:%s" % (t[4], t[3]) if len(t) == 5 else t[3]
            count[key] = count.get(key, 0) + 1
            rows[key] = (t[2], a, z)
            order.append((a, z, key))
    order.sort()
    return {k: v for k, v in rows.items() if count[k] == 1}, order


def section_rows(syms_text):
    """[(start, size, flags, name)] of the symbol file's section lines, sorted"""
    out = []
    for line in syms_text.splitlines():
        t = line.split()
        if len(t) == 5 and t[0] == "section":
            out.append((int(t[1], 16), int(t[2], 16), t[3], t[4]))
    return sorted(out)


def pool_rows(syms_text):
    """[(start, size, piece)] of the symbol file's pool lines (tools/android_syms_lines.py pools)"""
    out = []
    for line in syms_text.splitlines():
        t = line.split()
        if len(t) == 4 and t[0] == "pool":
            out.append((int(t[1], 16), int(t[2], 16), int(t[3])))
    return sorted(out)


def in_sections(secs, a, names):
    i = bisect.bisect_right([x[0] for x in secs], a) - 1
    return i >= 0 and a < secs[i][0] + secs[i][1] and secs[i][3] in names


def rela_pairs(so):
    """[(the address a dynamic relocation writes, the address it writes there)], sorted"""
    shoff, = struct.unpack_from("<Q", so, 0x28)
    shn, = struct.unpack_from("<H", so, 0x3C)
    sh = [struct.unpack_from("<IIQQQQIIQQ", so, shoff + 64 * i) for i in range(shn if shoff else 0)]
    out = []
    for h in sh:
        if h[1] != 4:  # SHT_RELA
            continue
        dsym = sh[h[6]] if h[6] < len(sh) else None
        for j in range(h[5] // 24):
            off, info, add = struct.unpack_from("<QQq", so, h[4] + 24 * j)
            kind, sym = info & 0xFFFFFFFF, info >> 32
            if kind == 1027:  # R_AARCH64_RELATIVE
                out.append((off, add))
            elif kind in (257, 1025) and dsym is not None and sym != 0:  # ABS64, GLOB_DAT
                value, = struct.unpack_from("<Q", so, dsym[4] + 24 * sym + 8)
                if value != 0:
                    out.append((off, value + add))
    return sorted(out)


def reached_data(order, relas, roots, secs):
    """the data keys a paused game thread or the saved bytes can hold an address into: every
    data symbol holding one of roots (the addresses the code a game thread runs makes, the
    initialised pointers of the game's data, the registered blocks' variables), then every one
    the reached ones' initialised pointers name (their relocations), until none is new; a
    .got entry stands for the address its relocation writes there"""
    starts = [x[0] for x in order]
    roffs = [x[0] for x in relas]

    def keys_at(x):
        """the symbols holding x (the nearest few below it: a symbol inside another)"""
        i = bisect.bisect_right(starts, x) - 1
        out = []
        for j in range(i, max(i - 8, -1), -1):
            a, z, k = order[j]
            if a <= x < a + max(z, 1):
                out.append(k)
        return out

    seen, work = set(), []

    def add(x):
        if in_sections(secs, x, (".got", ".got.plt")):
            i = bisect.bisect_left(roffs, x)
            if i < len(relas) and relas[i][0] == x:
                x = relas[i][1]
        for k in keys_at(x):
            if k not in seen:
                seen.add(k)
                work.append(k)

    for x in roots:
        add(x)
    span = {k: (a, z) for a, z, k in order}
    while work:
        a, z = span[work.pop()]
        i = bisect.bisect_left(roffs, a)
        while i < len(relas) and relas[i][0] < a + z:
            add(relas[i][1])
            i += 1
    return seen


REGISTER = re.compile(r"\bico_state_register\s*\(")
BLOCKS = "blocks.txt"  # port/state_legacy: the blocks no source line sizes


def call_args(text, at):
    """the top-level arguments of the call whose "(" is at text[at], and its end"""
    depth, cur, out, i, q = 0, "", [], at, None
    while i < len(text):
        c = text[i]
        if q:
            cur += c
            if c == "\\":
                cur += text[i + 1]
                i += 1
            elif c == q:
                q = None
        elif c in "\"'":
            q = c
            cur += c
        elif c == "(":
            depth += 1
            if depth > 1:
                cur += c
        elif c == ")":
            depth -= 1
            if depth == 0:
                out.append(cur.strip())
                return out, i
            cur += c
        elif c == "," and depth == 1:
            out.append(cur.strip())
            cur = ""
        else:
            cur += c
        i += 1
    return None, i


def block_rows(files, read, syms_text, sized_by):
    """the save state blocks a tree registers (every ico_state_register call of its port/ C
    files but tests): {name: (size, fresh, where, the variable's address)}, sized by the variable sizeof names in the
    call (the symbol file's size of that file's variable), or by port/state_legacy/blocks.txt's
    line for the name (a call whose name or size the line cannot give: a name from an array, a
    size a function returns); and the calls neither sizes ([where])"""
    rows, _ = data_rows(syms_text)
    out, unsized, covered = {}, [], {}
    for name, (site, vfile, var, fresh) in sized_by.items():
        covered.setdefault(site, []).append(name)
    for path in files:
        text = read(path)
        if text is None or "ico_state_register" not in text:
            continue
        for m in REGISTER.finditer(text):
            args, _ = call_args(text, m.end() - 1)
            line = text.count("\n", 0, m.start()) + 1
            if args is None or len(args) != 4 or args[0].startswith("const char"):
                continue  # the definition or a declaration
            where = "%s:%d" % (path, line)
            nm = re.fullmatch(r'"([^"]+)"', args[0])
            sz = re.fullmatch(r"sizeof\s*\(?\s*([A-Za-z_]\w*)\s*\)?", args[2])
            if nm and nm.group(1) in sized_by:
                continue  # sized by its line
            if nm and sz:
                key = "%s:%s" % (os.path.basename(path), sz.group(1))
                row = rows.get(key) or rows.get(sz.group(1))
                if row is not None:
                    fresh = "ICO_STATE_FRESH" in args[3] and "ICO_STATE_SCAN" not in args[3]
                    out[nm.group(1)] = (row[2], fresh, where, row[1])
                    continue
            if path in covered:
                continue  # its names and sizes are its blocks.txt lines'
            unsized.append(where)
    for name, (site, vfile, var, fresh) in sized_by.items():
        key = "%s:%s" % (os.path.basename(vfile), var)
        row = rows.get(key) or rows.get(var)
        if row is None:
            unsized.append("%s (%s's %s, %s)" % (name, vfile, var, BLOCKS))
        else:
            out[name] = (row[2], fresh, "%s (%s)" % (site, BLOCKS), row[1])
    return out, unsized


def read_sized_by(text):
    """port/state_legacy/blocks.txt: {block: (the registering file, the variable's file, the
    variable, fresh)}"""
    out = {}
    for line in (text or "").splitlines():
        t = line.split()
        if len(t) in (5, 6) and t[0] == "block":
            out[t[1]] = (t[2], t[3], t[4], len(t) == 6 and t[5] == "fresh")
    return out


def all_data(syms_text):
    """{bare name: [(file or None, address, size)]} of every data symbol"""
    out = {}
    for line in syms_text.splitlines():
        t = line.split()
        if len(t) in (4, 5) and t[0] not in ("section", "pool", "was") and len(t[2]) == 1 and \
                t[2] in DATA_TYPES:
            try:
                out.setdefault(t[3], []).append((t[4] if len(t) == 5 else None, int(t[0], 16), int(t[1], 16)))
            except ValueError:
                continue
    return out


def defines(text, name):
    """1 when the C text defines a variable name: a line naming it before its array bounds and
    an "=" or ";" (a static or global, at file or function scope; a struct's closing "} name ="
    too), not an extern declaration or a call"""
    pat = re.compile(r"^(?!\s*extern\b)[^\n;(#]*?\b%s\b\s*(\[[^\]\n]*\]\s*)*(=(?!=)|;)" % re.escape(name),
                     re.M)
    return pat.search(text or "") is not None


def local_files(syms_text):
    """{address: file} of the symbol file's "local" lines (tools/android_syms_lines.py locals)"""
    out = {}
    for line in syms_text.splitlines():
        t = line.split()
        if len(t) == 3 and t[0] == "local":
            try:
                out[int(t[1], 16)] = t[2]
            except ValueError:
                continue
    return out


def was_rows(old_syms, new_syms, read_old, old_paths, read_new, new_paths):
    """{old key: (new key, how)} for the release's named data whose key is not this build's.
    A name held once there that this build repeats (the symbol file then gives each one's file,
    "<file>:<name>"): the namesake of the file the release's "local" line gives it ("exact"),
    or, for a release before those lines, the one namesake of the release's symbol type and size
    whose file (by its base name, one such file in the release's tree) defined the name there
    ("by name, type, size and source").  One of a repeated name there that this build holds
    once: when this build's "local" line gives that one its file ("exact").  Anything else maps
    to nothing: the gate fails it as gone."""
    old_rows, _ = data_rows(old_syms)
    now_rows, _ = data_rows(new_syms)
    now_all = all_data(new_syms)
    old_local, new_local = local_files(old_syms), local_files(new_syms)
    by_base_old = {}
    for p in old_paths:
        by_base_old.setdefault(os.path.basename(p), []).append(p)
    out = {}
    for key, (ty, addr, size) in old_rows.items():
        if key in now_rows:
            continue
        if ":" not in key:
            cands = [(f, a, z) for f, a, z in now_all.get(key, []) if f]
            files = [f for f, _, _ in cands]
            if len(cands) < 2 or len(set(files)) != len(files):
                continue
            if old_local:
                f = old_local.get(addr)
                if f in files:
                    out[key] = ("%s:%s" % (f, key), "exact")
                continue
            new_ty = {}
            for line in new_syms.splitlines():
                t = line.split()
                if len(t) == 5 and t[3] == key and t[4] in files and len(t[2]) == 1:
                    new_ty[t[4]] = t[2]
            hit = [f for f, a, z in cands if z == size and new_ty.get(f) == ty and
                   len(by_base_old.get(f, [])) == 1 and defines(read_old(by_base_old[f][0]), key)]
            if len(hit) == 1:
                out[key] = ("%s:%s" % (hit[0], key), "by name, type, size and source")
        else:
            f, nm = key.split(":", 1)
            now = now_all.get(nm, [])
            if len(now) == 1 and now[0][0] is None and new_local.get(now[0][1]) == f:
                out[key] = (nm, "exact")
    return out


def was_lines(syms_text):
    """the symbol file's "was <old key> <old address> <old size> <new key>" lines:
    {(old key, address, size): new key}"""
    out = {}
    for line in syms_text.splitlines():
        t = line.split()
        if len(t) == 5 and t[0] == "was":
            try:
                out[(t[1], int(t[2], 16), int(t[3], 16))] = t[4]
            except ValueError:
                continue
    return out


def recorded_lines(root, table, kind):
    """port/state_legacy/code_changes.txt's lines "<kind> <table> <name> <value...>" of a table:
    {name: the rest}"""
    out = {}
    p = os.path.join(root, CHANGES)
    if os.path.isfile(p):
        for line in open(p):
            t = line.split()
            if len(t) >= 3 and t[0] == kind and t[1] == table:
                out[t[2]] = " ".join(t[3:])
    return out


def grown_rows(root):
    """port/platform/state_grown.h's rows: {(name, old size, new size)}"""
    p = os.path.join(root, "port/platform/state_grown.h")
    if not os.path.isfile(p):
        return set()
    return {(m.group(1), int(m.group(2)), int(m.group(3)))
            for m in re.finditer(r'\{\s*"([^"]+)"\s*,\s*(\d+)\s*,\s*(\d+)\s*\}', open(p).read())}


def ro_rows(syms_text, so):
    """ro.z's rows before deflate: every named read-only data symbol of .rodata (kind 0, its
    8-byte-aligned relocation sites zeroed: the pointers the load's masked hash leaves out) and
    every piece of a merged constant pool (kind: its size), as (kind, address, size, the first 8
    bytes of its contents' BLAKE2b)"""
    loads = load_map(so)
    secs = section_rows(syms_text)
    rows, _ = data_rows(syms_text)
    sites = sorted(o for o, _ in rela_pairs(so))
    out = []
    for key, (ty, a, z) in sorted(rows.items(), key=lambda kv: kv[1][1]):
        if ty in "Rr" and z > 0 and in_sections(secs, a, (".rodata",)):
            b = bytearray(va_bytes(so, loads, a, a + z))
            # a pointer (a relocation's site) masked, as the load's masked hash leaves it out
            i = bisect.bisect_left(sites, a)
            while i < len(sites) and sites[i] < a + z:
                o = sites[i] - a
                if o % 8 == (-a) % 8 and o + 8 <= z:
                    b[o:o + 8] = bytes(8)
                i += 1
            if len(b) == z:
                out.append((0, a, z, hashlib.blake2b(bytes(b), digest_size=8).digest()))
    for a, z, piece in pool_rows(syms_text):
        b = va_bytes(so, loads, a, a + z)
        for k in range(0, len(b) - piece + 1, piece):
            out.append((piece, a + k, piece, hashlib.blake2b(b[k:k + piece], digest_size=8).digest()))
    return out


def ro_pack(rows):
    return deflate(b"".join(struct.pack("<BQI8s", k, a, z, h) for k, a, z, h in rows))


def ro_unpack(raw):
    return [struct.unpack_from("<BQI8s", raw, i) for i in range(0, len(raw), 21)]


def gate(a):
    root = a.root
    name = a.against or newest_release(root)
    if name is None:
        sys.exit("state_legacy_table: gate: port/state_legacy/index.txt names no release table")
    m = manifest(os.path.join(root, name))
    if int(m["hash_rules"]) != HASH_RULES:
        sys.exit("state_legacy_table: gate: the table %s holds code hashes of rules %s, this build's are "
                 "%d: rebuild it (README.md)" % (name, m["hash_rules"], HASH_RULES))
    commit = m["commit"]
    # the release's functions: unique names, their current-rules hashes
    old_syms = gzip.decompress(read_syms(os.path.join(root, name))).decode()
    if os.path.isfile(os.path.join(root, name, "sections.txt")):
        # a format 2 table: the versions before v0.11.9 wrote no section lines into the file
        old_syms += open(os.path.join(root, name, "sections.txt")).read()
    hz = inflate(open(os.path.join(root, name, "hashes.z"), "rb").read())
    old_hash = {off: h for off, _, h in struct.iter_unpack("<IQQ", hz)}
    old_lo = min(int(l.split()[1], 16) for l in old_syms.splitlines()
                 if l.startswith("section ") and "X" in l.split()[3])
    old_hi = max(int(l.split()[1], 16) + int(l.split()[2], 16) for l in old_syms.splitlines()
                 if l.startswith("section ") and "X" in l.split()[3])
    old_units = unit_starts(old_syms, old_lo, old_hi)
    old_count = {}
    for _, _, nm in old_units:
        old_count[nm] = old_count.get(nm, 0) + 1
    old_by = {nm: old_hash.get(st) for st, _, nm in old_units if old_count[nm] == 1}
    # a repeated name by its ordinal (its place among the units of that name in address order, as
    # the loader names it: state_syms.h IcoSymUnit.ordinal)
    old_ord, seen = {}, {}
    for st, _, nm in old_units:
        o = seen.get(nm, 0)
        seen[nm] = o + 1
        if old_count[nm] > 1:
            old_ord["%s#%d" % (nm, o)] = old_hash.get(st)
    # this build's
    so = open(a.so, "rb").read()
    syms = gzip.decompress(open(a.syms, "rb").read()).decode()
    sec_lines = [l for l in syms.splitlines() if l.startswith("section ")]
    lo, hi = code_range(sec_lines)
    units = unit_starts(syms, lo, hi)
    count = {}
    for _, _, nm in units:
        count[nm] = count.get(nm, 0) + 1
    loads = load_map(so)
    game = game_functions(a.map, ROOT if a.git is None else a.git)
    holders = frame_holders(units, so, loads)
    want = {nm for nm in game if nm in holders and count.get(nm) == 1 and old_by.get(nm) is not None}
    # the port's units a paused game thread can sit in (port_positions), and the ones an older
    # record names through a function pointer (after_call_units: noted, the load settles them)
    port, taken = port_positions(units, so, loads, game)
    exempt = not_positions(root)
    for nm in sorted(nm for nm in port if nm in exempt):
        print("state_legacy_table: gate:   not a position at a save (%s): the port's %s: %s" %
              (NOT_POSITIONS, nm, exempt[nm]))
    port = {nm for nm in port if nm not in exempt}
    port_want = {nm for nm in port if count.get(nm) == 1 and old_by.get(nm) is not None}
    for nm in sorted(nm for nm in port if count.get(nm, 0) > 1):
        print("state_legacy_table: gate:   not compared: the port's %s (%d of that name here)" %
              (nm, count[nm]))
    after = {nm for nm in after_call_units(units, so, loads, taken)
             if count.get(nm) == 1 and old_by.get(nm) is not None} - port_want
    # repeated names: compared by ordinal when both builds hold as many of them; else named
    rep_names = {nm for nm in game if nm in holders and count.get(nm, 0) > 1}
    rep_want = {nm for nm in rep_names if old_count.get(nm) == count[nm]}
    for nm in sorted(rep_names - rep_want):
        print("state_legacy_table: gate:   not compared: %s (%d here, %d in %s)" %
              (nm, count[nm], old_count.get(nm, 0), name))
    if not want:
        sys.exit("state_legacy_table: gate: no game function to compare (the map names none, or the table "
                 "%s shares none)" % name)
    now = {}
    by_start, seen = {}, {}
    for st, _, nm in units:
        o = seen.get(nm, 0)
        seen[nm] = o + 1
        by_start[st] = "%s#%d" % (nm, o) if count[nm] > 1 else nm
    rep_keys = set()
    for st, _, h in unit_hashes(syms, sec_lines, so, HASH_RULES, want | rep_want | port_want | after):
        k = by_start[st]
        if "#" in k:
            if k.rsplit("#", 1)[0] not in rep_want or old_ord.get(k) is None:
                continue
            rep_keys.add(k)
            old_by[k] = old_ord[k]
            game[k] = ", ".join(sorted(GAME_FILES.get(k.rsplit("#", 1)[0], set())))
        now[k] = h
    want |= rep_keys
    # the game sources changed since the release
    if a.git is not None:
        g = re.search(r"-g([0-9a-f]{7,40})$", commit)
        base = g.group(1) if g else commit
        r = subprocess.run(["git", "-C", a.git, "diff", "--name-only", base, "HEAD", "--", "ico2", "ico"],
                           capture_output=True, text=True)
        if r.returncode != 0:
            sys.exit("state_legacy_table: gate: git diff %s HEAD failed in %s: %s" % (base, a.git, r.stderr.strip()))
        changed = set(r.stdout.split())
    else:
        changed = set(open(a.changed).read().split())
    rec = recorded_changes(root, name)
    differ = sorted(nm for nm in want if now[nm] != old_by[nm])
    # a repeated name ("name#ordinal") is explained by a change of any file holding one of them
    explained = [nm for nm in differ
                 if (GAME_FILES.get(nm.rsplit("#", 1)[0], set()) & changed if nm in rep_keys
                     else game[nm] in changed)]
    noted = [nm for nm in differ if nm not in explained and rec.get(nm) == now[nm]]
    bad = [nm for nm in differ if nm not in explained and nm not in noted]
    print("state_legacy_table: gate against %s (%s): %d game functions that can hold a paused frame, %d "
          "differ (%d in a changed source file, %d recorded in %s, %d unexplained)" %
          (name, commit, len(want), len(differ), len(explained), len(noted), CHANGES, len(bad)))
    for nm in explained:
        print("state_legacy_table: gate:   changed with its source %s: %s" % (game[nm], nm))
    # a changed source excuses a function a few states sit in, not one that every state does: a
    # thread's own function, and the waits the threads sleep in
    new_root = a.new_tree if a.new_tree is not None else (a.git if a.git is not None else ROOT)
    threads = thread_functions(new_root)
    every = [nm for nm in explained if (nm in threads or nm in WAIT_FUNCTIONS) and rec.get(nm) != now[nm]]
    for nm in every:
        print("state_legacy_table: gate: FAIL %s (%s) is %s: every state of %s holds a "
              "frame of it, and each would go to its checkpoint: hash %016x, the release's %016x; keep its code "
              "(new work inside a function it calls, port/state_legacy/README.md \"Before a merge\"), or record "
              "'changed %s %s %016x' in port/state_legacy/%s" %
              (nm, game[nm], "a thread's own function" if nm in threads else "a wait the game's threads sleep in",
               name, now[nm], old_by[nm], name, nm, now[nm], CHANGES))
    for nm in noted:
        print("state_legacy_table: gate:   recorded in %s: %s" % (CHANGES, nm))
    for nm in bad:
        print("state_legacy_table: gate: FAIL %s (%s, unchanged since %s): hash %016x, the release's %016x" %
              (nm, game[nm], commit, now[nm], old_by[nm]))
    port_differ = sorted(nm for nm in port_want if now[nm] != old_by[nm])
    port_noted = [nm for nm in port_differ if rec.get(nm) == now[nm]]
    port_bad = [nm for nm in port_differ if nm not in port_noted]
    print("state_legacy_table: gate against %s: %d port functions a paused game thread can sit in, %d "
          "differ (%d recorded in %s, %d unrecorded)" %
          (name, len(port_want), len(port_differ), len(port_noted), CHANGES, len(port_bad)))
    print("state_legacy_table: gate:   the port functions judged (objcheck --positions takes this line): %s" %
          " ".join(sorted(port_want)))
    for nm in port_noted:
        print("state_legacy_table: gate:   recorded in %s: the port's %s" % (CHANGES, nm))
    for nm in port_bad:
        print("state_legacy_table: gate: FAIL the port's %s: hash %016x, the release's %016x" %
              (nm, now[nm], old_by[nm]))
    for nm in sorted(nm for nm in after if now[nm] != old_by[nm]):
        print("state_legacy_table: gate:   differs, named by older records through a function pointer "
              "(the load reads the state's bytes for it): %s" % nm)
    if port_bad:
        print("state_legacy_table: gate: %s's states with a paused thread inside these port functions would go "
              "to their checkpoint. If the change is on purpose, add a line 'changed %s <function> <hash>' "
              "for each to port/state_legacy/%s, knowing those states then take the checkpoint path; else "
              "keep the function's code as the release's." % (name, name, CHANGES))
    if bad:
        print("state_legacy_table: gate: %s's states saved inside these functions would go to their checkpoint "
              "for a change of the build, not of the game. Find what differs (code_hash_a64.py masks only what "
              "the link moves: a new linker patch or an instruction its decoder misreads is a gap in the hash "
              "rules, fixed in port/platform/code_hash.c and tools/code_hash_a64.py together, with the tables "
              "rebuilt). Only when the game code changed on purpose (a compiler or flag change), add a line "
              "'changed %s <function> <hash>' for each to port/state_legacy/%s, knowing those states then "
              "take the checkpoint path." % (name, name, CHANGES))
    h = os.path.join(new_root, "port", "platform", "state_xbuild.h")
    rule = os.path.isfile(h) and NAMESAKE_RULE in open(h, errors="replace").read()
    start_bad = gate_starts(name, root, old_units, old_hash, units, syms, sec_lines, so, rec, rule, game)
    start_bad += gate_homes(name, root, old_units, old_hash, units, syms, sec_lines, so, a.map)
    more = gate_carry(a, root, name, commit, old_syms, syms, so)
    if bad or every or port_bad or start_bad or more:
        sys.exit(1)


# the game's own waits its sleeping threads sit in (ico2/fumi/ios/message.c, thread.c): iosMsgRecv
# for a thread on its message queue, iosThreadSleep for one that waits to be woken
WAIT_FUNCTIONS = ("iosMsgRecv", "iosThreadSleep")


def thread_functions(root):
    """the functions the game's sources under root start a thread with (iosThreadCreate's third
    argument in ico2/): a thread's own function stays on its stack for the thread's life, so
    every state of the game holds a frame of it"""
    out = set()
    for dp, _, fs in os.walk(os.path.join(root, "ico2")):
        for f in fs:
            if f.endswith(".c"):
                text = open(os.path.join(dp, f), errors="replace").read()
                out |= set(re.findall(r"\biosThreadCreate\(\s*(?:\([^,;()]*\)\s*)?[^,;()]+,[^,;()]+,\s*([A-Za-z_]\w*)\s*,", text))
    return out


def port_c_files(names):
    return sorted(p for p in names if p.startswith("port/") and p.endswith(".c") and "/test/" not in p
                  and not p.startswith("port/third_party/"))


def source_trees(a, commit):
    """the release's sources (--old-tree, or git show of its commit in --git; none without
    either) and this build's (--new-tree, --git, else this repository): (read_old, old port/ C
    files, read_new, new ones, the new tree's root)"""
    tree = a.git if a.git is not None else ROOT
    g = re.search(r"-g([0-9a-f]{7,40})$", commit)
    base = g.group(1) if g else commit
    if a.old_tree is not None:
        def read_old(p):
            q = os.path.join(a.old_tree, p)
            return open(q, errors="replace").read() if os.path.isfile(q) else None
        old_files = port_c_files(os.path.relpath(os.path.join(dp, f), a.old_tree).replace(os.sep, "/")
                                 for dp, _, fs in os.walk(os.path.join(a.old_tree, "port")) for f in fs)
    elif a.git is not None:
        def read_old(p):
            r = subprocess.run(["git", "-C", a.git, "show", "%s:%s" % (base, p)], capture_output=True)
            return r.stdout.decode(errors="replace") if r.returncode == 0 else None
        r = subprocess.run(["git", "-C", a.git, "ls-tree", "-r", "--name-only", base, "--", "port"],
                           capture_output=True, text=True)
        old_files = port_c_files(r.stdout.split())
    else:
        read_old, old_files = None, []
    new_root = a.new_tree if a.new_tree is not None else tree

    def read_new(p):
        q = os.path.join(new_root, p)
        return open(q, errors="replace").read() if os.path.isfile(q) else None
    new_files = port_c_files(os.path.relpath(os.path.join(dp, f), new_root).replace(os.sep, "/")
                             for dp, _, fs in os.walk(os.path.join(new_root, "port")) for f in fs)
    return read_old, old_files, read_new, new_files, new_root


def held_keys(so, syms, block_addrs, exempt):
    """the data keys a state holds by construction in this build (port_positions must have run):
    every one an address of the code of a unit on the yield chain (but the ones not_positions.txt
    proves are never a paused frame at a save, exempt) or of the game's own code falls in, or the
    game's initialised pointers name, then the ones those hold pointers to; never a registered
    block's variable (the save leaves a word into a block to the block)"""
    secs = section_rows(syms)
    rows, order = data_rows(syms)
    relas = rela_pairs(so)
    roots = set().union(*(r for nm, r in PORT_REACH.get("frame", []) if nm not in exempt))
    roots |= {t for o, t in relas if in_sections(secs, o, ("ico_gdata", "ico_gbss"))}
    at = {k: x for x, _, k in order}
    return {k for k in reached_data(order, relas, roots, secs) if at[k] not in block_addrs}


def held(a):
    """print this build's "held <key>" lines (held_keys), for its symbol file: the next
    release's package gate judges this release's states by them"""
    so = open(a.so, "rb").read()
    raw = open(a.syms, "rb").read()
    syms = (gzip.decompress(raw) if raw[:2] == b"\x1f\x8b" else raw).decode()
    sec_lines = [l for l in syms.splitlines() if l.startswith("section ")]
    lo, hi = code_range(sec_lines)
    units = unit_starts(syms, lo, hi)
    game = game_functions(a.map, ROOT if a.git is None else a.git)
    port_positions(units, so, load_map(so), game)
    _, _, read_new, new_files, _ = source_trees(a, "")
    blocks, _ = block_rows(new_files, read_new, syms, read_sized_by(read_new("port/state_legacy/" + BLOCKS)))
    for k in sorted(held_keys(so, syms, {v[3] for v in blocks.values()}, not_positions(a.root))):
        print("held %s" % k)


def held_lines(syms_text):
    """the symbol file's "held <key>" lines, or None when it has none (a release before them)"""
    out = {l.split()[1] for l in syms_text.splitlines() if l.startswith("held ") and len(l.split()) == 2}
    return out or None


def was(a):
    """print this build's "was" lines against the newest release table (or --against): the
    release's named data whose key this build's symbol file gives otherwise (was_rows)"""
    name = a.against or newest_release(a.root)
    if name is None:
        return
    commit = manifest(os.path.join(a.root, name))["commit"]
    old_syms = gzip.decompress(read_syms(os.path.join(a.root, name))).decode()
    raw = open(a.syms, "rb").read()
    syms = (gzip.decompress(raw) if raw[:2] == b"\x1f\x8b" else raw).decode()
    read_old, old_files, read_new, new_files, _ = source_trees(a, commit)
    if read_old is None:
        sys.exit("state_legacy_table: was: no source of %s's tree (--git or --old-tree)" % name)
    old_rows, _ = data_rows(old_syms)
    for key, (new_key, _) in sorted(was_rows(old_syms, syms, read_old, old_files, read_new, new_files).items()):
        print("was %s %x %x %s" % (key, old_rows[key][1], old_rows[key][2], new_key))


def gate_carry(a, root, name, commit, old_syms, syms, so):
    """the gate's other classes (every one a change that sends the release's states to their
    checkpoint): the port's named data an older state can hold an address into that changed
    size or is gone, the save state blocks, and the read-only contents.  Each difference
    fails unless port/state_legacy/code_changes.txt records it (or port/platform/state_grown.h,
    for data grown at its end); returns the number of unrecorded ones"""
    fails = []
    secs_old, secs_now = section_rows(old_syms), section_rows(syms)
    game_secs = ("ico_gdata", "ico_gbss")
    old_rows, _ = data_rows(old_syms)
    now_rows, now_order = data_rows(syms)
    relas = rela_pairs(so)

    # --- the save state blocks: the release's (its source and symbol file) against this tree's
    read_old, old_files, read_new, new_files, new_root = source_trees(a, commit)
    sized_now = read_sized_by(read_new("port/state_legacy/" + BLOCKS))
    blocks_now, unsized_now = block_rows(new_files, read_new, syms, sized_now)
    rec_block = recorded_lines(root, name, "block")
    if read_old is None:
        print("state_legacy_table: gate:   blocks not compared: no source of %s's tree (--git or "
              "--old-tree)" % name)
        fails.append("blocks")
    else:
        sized_old = read_sized_by(read_old("port/state_legacy/" + BLOCKS)) or sized_now
        blocks_old, unsized_old = block_rows(old_files, read_old, old_syms, sized_old)
        for w in unsized_now:
            print("state_legacy_table: gate: FAIL a save state block this gate cannot size: %s (give it a "
                  "line 'block <name> <registering file> <variable's file> <variable> [fresh]' in "
                  "port/state_legacy/%s)" % (w, BLOCKS))
            fails.append(w)
        for w in unsized_old:
            print("state_legacy_table: gate:   %s's block not sized there (its tree): %s" % (name, w))
        nb = 0
        for nm in sorted(set(blocks_old) | set(blocks_now)):
            o, n = blocks_old.get(nm), blocks_now.get(nm)
            if o is not None and n is not None and o[0] == n[0]:
                continue
            if o is None and n is not None and n[1]:
                print("state_legacy_table: gate:   a new block %s (%d bytes), FRESH: %s's states load "
                      "with this run's bytes in it" % (nm, n[0], name))
                continue
            if o is None and nm in [x.split(" ")[0] for x in unsized_old]:
                continue
            what = "gone" if n is None else "new" if o is None else str(n[0])
            if rec_block.get(nm) == what:
                print("state_legacy_table: gate:   recorded in %s: the block %s (%s)" % (CHANGES, nm, what))
                continue
            nb += 1
            fails.append(nm)
            print("state_legacy_table: gate: FAIL the save state block %s: %s (%s); record it as 'block %s "
                  "%s %s' in port/state_legacy/%s, knowing %s's states then take the checkpoint path" % (
                      nm, "gone (%s's states hold it: 'the block is missing here')" % name if n is None
                      else "new and not FRESH ('the block exists only here' refuses %s's states)" % name
                      if o is None else "%d bytes, %s's %d ('the block changed size')" % (n[0], name, o[0]),
                      (n or o)[2], name, nm, what, CHANGES, name))
        print("state_legacy_table: gate against %s: %d save state blocks there, %d here, %d differ "
              "unrecorded" % (name, len(blocks_old), len(blocks_now), nb))

    # --- the port's named data, as the load judges a release's state (state_xbuild.c): a live
    # word into a named variable outside the game's range and the blocks names it in the state's
    # record; at the load a name that is missing here, or no longer the only one of its name,
    # or of another exact size refuses the state.  Which variables a state names depends on what
    # it holds, so the gate fails on the ones a state holds by construction (an address the code
    # of a paused frame or the game's own code makes, the game's initialised pointers, and the
    # data those point to) and counts the rest as notes
    block_vars = {v[3] for v in blocks_now.values()}
    held = held_keys(so, syms, block_vars, not_positions(root))
    old_held = held_lines(old_syms)
    if old_held is None:
        print("state_legacy_table: gate:   the table %s records no held lines (tables built from v0.12.2 on "
              "do): its data judged by this build's (a variable held here, under its name or the one its was "
              "line gives); one gone with no namesake here is listed, not judged" % name)
    grown = grown_rows(new_root)
    was_want = was_rows(old_syms, syms, read_old, old_files, read_new, new_files) if read_old else {}
    was_have = was_lines(syms)
    rec_resized, rec_gone = recorded_lines(root, name, "resized"), recorded_lines(root, name, "gone")
    nd, kept, nres, notes = 0, 0, 0, {"resized": [], "gone": [], "unjudged": []}
    now_all = all_data(syms)

    def is_held(old_key, new_key):
        """a state of the release holds old_key by construction: the table's held lines, or
        for a table without them this build's held set under new_key or a namesake's key"""
        if old_held is not None:
            return old_key in old_held
        bare = old_key.split(":")[-1]
        keys = {new_key} | {"%s:%s" % (f, bare) if f else bare for f, _, _ in now_all.get(bare, [])}
        return any(k in held for k in keys if k)

    for key, (ty, addr, size) in sorted(old_rows.items()):
        if size == 0 or in_sections(secs_old, addr, game_secs):
            continue
        if private_key(key):
            continue  # a compiler-private object: the object rule judges it (rohold.z, locals.z)
        old_key = key
        now = now_rows.get(key)
        if now is None and key in was_want:
            new_key, how = was_want[key]
            if was_have.get((key, addr, size)) != new_key:
                nd += 1
                fails.append(key)
                print("state_legacy_table: gate: FAIL this build's symbol file has no line 'was %s %x %x %s' "
                      "(state_legacy_table.py was, tools/package_android.sh): %s's states naming %s would "
                      "not find it" % (key, addr, size, new_key, name, key))
                continue
            nres += 1
            print("state_legacy_table: gate:   %s's %s is %s here (%s; its 'was' line: the load finds it by it)"
                  % (name, key, new_key, how))
            key, now = new_key, now_rows.get(new_key)
        if now is not None and now[2] == size:
            continue
        if now is not None and now[1] in block_vars:
            continue  # a block's variable: the save never names a word into a block by its symbol
        if now is not None and (key, size, now[2]) in grown:
            kept += 1
            print("state_legacy_table: gate:   grown at its end (port/platform/state_grown.h): %s, %d -> %d"
                  % (key, size, now[2]))
            continue
        what = "gone" if now is None else "resized"
        if old_held is None and now is None and not now_all.get(key.split(":")[-1]):
            notes["unjudged"].append("%s (%c, %d bytes)" % (old_key, ty, size))
            continue
        if not is_held(old_key, key):
            notes[what].append(old_key if now is None else "%s %d->%d" % (key, size, now[2]))
            continue
        if now is None:
            if old_key in rec_gone:
                print("state_legacy_table: gate:   recorded in %s: %s gone" % (CHANGES, old_key))
                continue
            nd += 1
            fails.append(old_key)
            print("state_legacy_table: gate: FAIL the port's %s (%c, %d bytes in %s), which its states hold by "
                  "construction, is not here under that name, and no was line names it: those holding it take "
                  "their checkpoint ('the variable %s is missing here'); if on purpose, record 'gone %s %s' in "
                  "port/state_legacy/%s" % (old_key, ty, size, name, old_key, name, old_key, CHANGES))
            continue
        if rec_resized.get(key) == str(now[2]):
            print("state_legacy_table: gate:   recorded in %s: %s resized to %d" % (CHANGES, key, now[2]))
            continue
        nd += 1
        fails.append(key)
        print("state_legacy_table: gate: FAIL the port's %s (%c) is %d bytes, %s's %d: the code of a paused "
              "frame or the game's own (or a pointer they read) makes its address, and %s's states holding "
              "it take their checkpoint ('the variable %s changed size'). Grown at its end with every old "
              "byte in place: a row in port/platform/state_grown.h; else, if on purpose, record 'resized %s "
              "%s %d' in port/state_legacy/%s" % (key, ty, now[2], name, size, name, key, name, key, now[2],
                                                  CHANGES))
    for what, why in (("resized", "resized"), ("gone", "not found under their name and no was line names")):
        if notes[what]:
            print("state_legacy_table: gate:   note: %d variables %s that no paused frame, the game's code or "
                  "its data makes the address of (a state names one only when other port code stored its "
                  "address in the arena, the game's data or a block): %s" % (
                      len(notes[what]), why, ", ".join(notes[what])))
    if notes["unjudged"]:
        print("state_legacy_table: gate:   note: %d variables gone with no namesake here, not judged (the table "
              "%s records no held lines; a table built from v0.12.2 on does): %s" % (
                  len(notes["unjudged"]), name, ", ".join(notes["unjudged"])))
    print("state_legacy_table: gate against %s: the port's named data: %d unrecorded failures, %d grown at its "
          "end, %d found by a 'was' line; notes: %d resized, %d gone, %d not judged (%d held here of %d)" % (
              name, nd, kept, nres, len(notes["resized"]), len(notes["gone"]), len(notes["unjudged"]),
              len(held), len(now_rows)))

    # --- the read-only contents (ro.z, recorded from v0.12.2 on).  The load compares contents
    # only for a variable of a repeated name in read-only data (its masked hash: 'the read-only
    # data <name> (number N of its name) changed') and finds a window or a merged constant by its
    # bytes (missing: refused); which of those a state holds is its own, so they are counted
    rz = os.path.join(root, name, "ro.z")
    if not os.path.isfile(rz):
        print("state_legacy_table: gate:   read-only contents not compared: the table %s records none "
              "(ro.z: tables built from v0.12.2 on); named read-only data compared by size above" % name)
    elif not pool_rows(syms):
        print("state_legacy_table: gate: FAIL this build's symbol file has no pool lines "
              "(tools/android_syms_lines.py pools): the merged constants cannot be compared")
        fails.append("pools")
    else:
        old_ro = ro_unpack(inflate(open(rz, "rb").read()))
        now_ro = ro_rows(syms, so)
        by_addr = {v[1]: k for k, v in old_rows.items()}
        addr_key = {v[1]: k for k, v in now_rows.items()}
        now_named = {addr_key.get(ad): h for k, ad, z, h in now_ro if k == 0}
        rec_ro = recorded_lines(root, name, "rodata")
        nr, other = 0, 0
        for k, ad, z, h in old_ro:
            if k != 0:
                continue
            key = by_addr.get(ad)
            if key is None or key not in now_named or now_named[key] == h:
                continue  # gone or resized: named above
            if private_key(key):
                continue  # a compiler-private object: the object rule judges it (rohold.z, locals.z)
            if ":" not in key or key not in held:
                other += 1  # a unique name: the load compares its size alone
                continue
            if rec_ro.get(key) == now_named[key].hex():
                print("state_legacy_table: gate:   recorded in %s: the read-only %s's contents" % (CHANGES, key))
                continue
            nr += 1
            fails.append(key)
            print("state_legacy_table: gate: FAIL the read-only %s's contents differ from %s's: a state "
                  "naming it by its ordinal and contents is refused ('the read-only data ... changed'); if on "
                  "purpose, record 'rodata %s %s %s' in port/state_legacy/%s" % (
                      key, name, name, key, now_named[key].hex(), CHANGES))
        have = {}
        for k, ad, z, h in now_ro:
            if k != 0:
                have[(k, h)] = have.get((k, h), 0) + 1
        gone = [(k, ad, h) for k, ad, z, h in old_ro if k != 0 and (k, h) not in have]
        print("state_legacy_table: gate against %s: read-only contents: %d failures (a repeated name's "
              "contents where a paused frame reaches it); notes: %d named symbols' contents changed (the load "
              "compares their size alone), %d merged constants of %s in no pool here (a state holding a word "
              "into one of them is refused; the first: %s)" % (
                  name, nr, other, len(gone), name,
                  ", ".join("%d bytes at 0x%x" % (k, ad) for k, ad, _ in gone[:8]) or "none"))
    # --- the read-only windows the release's states hold by construction (rohold.z, from the
    # tables built with --map): a text, a constant's window or a merged constant's piece the load
    # finds again or refuses; each refusal fails
    gate_rohold(root, name, syms, so, new_root, fails)
    print("state_legacy_table: gate:   a word inside a changed port function held only in the saved plain "
          "data (the arena, the game's data, the blocks) is kept as it is at a load (state_held.h); one on "
          "a thread is a position, gated above")
    return len(fails)


# --- the read-only windows a release's states hold by construction (rohold.z) and the
# merged strings (the manifest's "strings" lines): the load's text rule and the gate's class

STR_SECTION = re.compile(r"^\s*([0-9a-f]+)\s+[0-9a-f]+\s+([0-9a-f]+)\s+\d+\s+<internal>:\(\.rodata\.str1\.\d+\)\s*$")
RELTABLE = re.compile(r"^\s*([0-9a-f]+)\s+[0-9a-f]+\s+([0-9a-f]+)\s+\d+\s+\S+:\(\.rodata\.\.Lreltable\.[^)]*\)\s*$")
XB_CONTENT = 24  # port/platform/state_xbuild.h ICO_XB_CONTENT
FWD_PLACES = 8  # port/platform/state_xbuild.c FWD_PLACES
DEAD_STEPS = 64  # dead_at_make: the words it follows from the making word
LITERAL_RULE = "#define ICO_XB_LITERAL_RULE"  # port/platform/state_xbuild.h: the load has the rule
ROHOLD_KINDS = ("data", "text", "piece")


def map_strings(map_path):
    """[(start, size)] of the link map's merged one-byte strings (lld's <internal>:(.rodata.str1.N):
    every SHF_MERGE | SHF_STRINGS input section of entry size 1 merged into one), sorted"""
    out = []
    for line in open(map_path, errors="replace"):
        m = STR_SECTION.match(line)
        if m and int(m.group(2), 16) > 0:
            out.append((int(m.group(1), 16), int(m.group(2), 16)))
    return sorted(out)


def map_reltables(map_path):
    """{start: size} of the link map's relative lookup tables in .rodata (LLVM's .Lreltable.*: 32-bit
    offsets from the table's start to each entry's target)"""
    out = {}
    for line in open(map_path, errors="replace"):
        m = RELTABLE.match(line)
        if m:
            out[int(m.group(1), 16)] = int(m.group(2), 16)
    return out


def manifest_strings(m_text):
    """the manifest's "strings <offset> <size>" lines: [(start, size)] (hexadecimal), or raises
    ValueError on a damaged line"""
    out = []
    for line in m_text.splitlines():
        t = line.split()
        if t and t[0] == "strings":
            if len(t) != 3 or int(t[2], 16) <= 0:
                raise ValueError("a damaged strings line: %r" % line)
            out.append((int(t[1], 16), int(t[2], 16)))
    return sorted(out)


def ro_spans(syms_text):
    """the read-only data a save's windows and a load's search cover: every .rodata section line
    (port/platform/state_xbuild.c ico_xb_image keeps the allocated sections before the code but
    the dynamic linker's and the unwinder's, which in libmain.so leaves .rodata alone)"""
    return [(a, a + z) for a, z, _, nm in section_rows(syms_text) if nm == ".rodata"]


def text_len(b, i):
    """state_xbuild.c text_len over the bytes b from i: the text's length with its zero byte, 0
    when it is none"""
    j = i
    while j < len(b):
        c = b[j]
        if c == 0:
            return j - i + 1
        if c < 0x20 and c not in (9, 10, 13, 0x1B):
            return 0
        j += 1
    return 0


class RoImage:
    """a library's read-only data (ro_spans) as one searchable byte string per span"""

    def __init__(self, so, syms_text):
        loads = load_map(so)
        self.spans = [(lo, hi, va_bytes(so, loads, lo, hi)) for lo, hi in ro_spans(syms_text)]

    def at(self, x):
        for lo, hi, b in self.spans:
            if lo <= x < hi:
                return lo, hi, b
        return None

    def count(self, pat, stop=2, lstart=False):
        """state_xbuild.c find_in: the places of pat (at a literal start: the byte before it zero,
        never a span's first byte), at most stop, and the first"""
        c, first = 0, None
        for lo, _, b in self.spans:
            i = b.find(pat)
            while i >= 0:
                if not lstart or (i > 0 and b[i - 1] == 0):
                    c += 1
                    first = lo + i if first is None else first
                    if c >= stop:
                        return c, first
                i = b.find(pat, i + 1)
        return c, first


def grow_window(img, x, tl):
    """state_xbuild.c grow_window: the save's window of the word x, [a, z), or None"""
    sp = img.at(x)
    if sp is None:
        return None
    rlo, rhi, b = sp
    lo, hi = (x, x + tl) if tl else (max(x - 8, rlo), min(x + 8, rhi))
    while True:
        ext = hi - lo
        if img.count(b[lo - rlo:hi - rlo])[0] == 1:
            return lo, hi
        if lo == rlo and hi == rhi:
            return None
        lo = lo - ext if lo - rlo > ext else rlo
        hi = hi + ext if rhi - hi > ext else rhi


def dead_at_make(c, k, rd, a):
    """1 when the address an ADD or ADR (word k of the unit's code c, at a) makes into the
    general register rd is provably on no paused frame: from there on, straight-line (an
    unconditional branch inside the unit followed), the value (and any register made from it by a
    move or an add, but the target an add of an offset loaded through it makes: a relative lookup
    table's entry) lies only in the caller-saved temporaries x8 to x18 at the next call or return,
    never stored, passed or returned in x0 to x7, kept in x19 to x30 or put in a SIMD register:
    AAPCS64 lets a callee clobber those, so no callee holds it and the caller never reads it again
    (x8 is the indirect result register only for a writable result, which read-only data never
    is).  Anything else (a conditional or indirect branch, a branch out of the unit, a store of it,
    an instruction it does not know, more than DEAD_STEPS words): 0, held.  The instructions are
    read exactly (CCMP and CCMN, RMIF and SETF write no register, PRFM loads none, an atomic
    stores its Rs, EXTR reads Rm, BFM keeps the rest of Rd): a misread never makes a value dead"""
    S, off = {rd}, set()
    n = len(c) // 4
    j, steps = k + 1, 0
    hi = set(range(19, 31))
    while 0 <= j < n and steps < DEAD_STEPS:
        steps += 1
        w = code_hash_a64.rd32(c, 4 * j)
        d, rn, rm = w & 31, (w >> 5) & 31, (w >> 16) & 31
        if S & hi:
            return 0
        if w & 0xFC000000 == 0x14000000:  # B
            j += code_hash_a64.sext(w & 0x3FFFFFF, 26)
            continue
        if w & 0xFC000000 == 0x94000000 or w & 0xFFFFFC1F == 0xD63F0000:  # BL, BLR
            return 0 if S & set(range(8)) else 1
        if w & 0xFFFFFC1F == 0xD65F0000:  # RET
            return 0 if S & set(range(8)) else 1
        if w & 0x1C000000 == 0x14000000:  # every other branch, exception, system
            if w & 0xFFFFF01F == 0xD503201F:  # NOP and the hints
                j += 1
                continue
            return 0
        if w & 0x0A000000 == 0x08000000:  # loads and stores
            v = (w >> 26) & 1
            if w & 0x3B200C00 == 0x38200000:  # the atomic memory operations (LDADD, SWP, ...)
                if d in S or rn in S or rm in S:
                    return 0  # Rs (bits 16-20) is the value stored
                if not v:
                    S.discard(d)
                    off.discard(d)
            elif w & 0x3A000000 == 0x28000000:  # LDP/STP (and their SIMD forms)
                rt2 = (w >> 10) & 31
                if (w >> 22) & 1:
                    if not v:
                        S.discard(d)
                        S.discard(rt2)
                        off.discard(d)
                        off.discard(rt2)
                elif not v and (d in S or rt2 in S):
                    return 0
            elif w & 0x3B000000 in (0x39000000, 0x38000000):  # LDR/STR, unsigned/register/indexed
                if not v and w >> 30 == 3 and (w >> 22) & 3 == 2:
                    pass  # PRFM: a prefetch, no register written
                elif (w >> 22) & 3 == 0:  # a store
                    if not v and d in S:
                        return 0
                elif not v:
                    S.discard(d)
                    if rn in S:
                        off.add(d)  # an offset loaded through it
                    else:
                        off.discard(d)
            else:  # exclusives, literals: conservative
                if d in S or rn in S or rm in S or ((w >> 10) & 31) in S:
                    return 0
                S.discard(d)
            j += 1
            continue
        if w & 0x0E000000 == 0x0E000000:  # SIMD and floating point
            if rn in S or d in S or rm in S:
                return 0
            j += 1
            continue
        if w & 0x1C000000 == 0x10000000:  # data processing (immediate)
            if w & 0x1F800000 == 0x12800000:  # MOVN/MOVZ/MOVK
                if (w >> 29) & 3 != 3:
                    S.discard(d)
                    off.discard(d)
            elif w & 0x1F000000 == 0x10000000:  # ADR/ADRP
                S.discard(d)
                off.discard(d)
            elif rn in S or (w & 0x1F800000 == 0x13800000 and rm in S):  # EXTR reads Rm too
                S.add(d)
            elif w & 0x7F800000 == 0x33000000 and d in S:
                pass  # BFM (BFI, BFXIL) keeps the rest of Rd
            else:
                S.discard(d)
                off.discard(d)
            j += 1
            continue
        if w & 0x0E000000 != 0x0A000000:
            return 0  # no instruction it knows (SVE, SME, reserved)
        # data processing (register)
        if w & 0x1FE00000 == 0x1A400000 or (w & 0x3FE00000 == 0x3A000000 and (w >> 10) & 0x3F):
            j += 1  # CCMP/CCMN, RMIF/SETF: the flags only, no register written
            continue
        if w & 0x1F000000 == 0x0B000000 and ((rn in S and rm in off) or (rm in S and rn in off)):
            S.discard(d)  # a relative table's target: another item
            off.discard(d)
        elif rn in S or rm in S or ((w >> 10) & 31) in S:
            S.add(d)
        else:
            S.discard(d)
            off.discard(d)
        j += 1
    return 0


def ro_made(units, so, loads, starts, ro):
    """{address: [(unit name, the making word's offset, dead)]} of the read-only addresses the
    units at starts make by an ADRP and the ADD after it or by an ADR (the save sees a word whose
    whole address a register holds; a load through a page leaves only the page, which the page
    rule names)"""
    by_start = {a: (e, nm) for a, e, nm in units}
    sx = code_hash_a64.sext
    out = {}
    for a in starts:
        if a not in by_start:
            continue
        e, nm = by_start[a]
        c = va_bytes(so, loads, a, e)
        page, sink = {}, set()
        for k in range(len(c) // 4):
            w = code_hash_a64.rd32(c, 4 * k)
            pc = a + 4 * k
            t = None
            if w & 0x9F000000 == 0x10000000:  # ADR
                t = pc + sx(((w >> 5) & 0x7FFFF) << 2 | (w >> 29) & 3, 21)
            elif w & 0xFF800000 == 0x91000000 and (w >> 5) & 31 in page:  # ADD Xd, Xn, #imm
                imm = (w >> 10) & 0xFFF
                t = (page[(w >> 5) & 31] + (imm << 12 if (w >> 22) & 1 else imm)) & ((1 << 64) - 1)
            # each register's page, dropped when the code writes the register (ref_page)
            ref_page(w, pc, page, sink)
            if t is not None and ro.at(t) is not None:
                out.setdefault(t, []).append((nm, pc - a, dead_at_make(c, k, w & 31, a)))
    return out


def rohold_rows(so, syms_text, map_path, root, exempt):
    """the release's read-only windows its states hold by construction, as its save records them:
    [(kind, word, window start, flags, bytes, maker)] (kind 0 data, 1 text, 2 a merged constant's
    piece; flags XW_LSTART 4 as the record's).  The words: every read-only address the code of a
    paused frame or the game's own code makes (port_positions' frame, but the units exempt proves
    never paused at a save) and a state can hold (dead_at_make), the targets
    of the relative lookup tables those make, and the read-only addresses the initialised pointers
    of the data they reach hold (reached_data); not one inside a named data symbol (the save names
    it, judged by the named data class) but a compiler-private one of .rodata (its window the
    object, judged by the object rule: the named data class leaves a repeated key out), a start-up value of the game's data (the save names it by
    its offset there) or a word no save would window.  Then (for the log) the dead count."""
    sec_lines = [l for l in syms_text.splitlines() if l.startswith("section ")]
    lo, hi = code_range(sec_lines)
    units = unit_starts(syms_text, lo, hi)
    loads = load_map(so)
    game = game_functions(map_path, root)
    port_positions(units, so, loads, game)
    by_start = {a: nm for a, _, nm in units}
    starts = [a for a in PORT_REACH["frame_starts"] if by_start.get(a) not in exempt]
    img = RoImage(so, syms_text)
    made = ro_made(units, so, loads, starts, img)
    words = {}
    dead = 0
    for t, sites in made.items():
        live = [s for s in sites if not s[2]]
        if live:
            words[t] = "%s+0x%x" % (live[0][0], live[0][1])
        else:
            dead += 1
    # the relative lookup tables' targets
    for t0, z in map_reltables(map_path).items():
        if t0 not in made:
            continue
        b = va_bytes(so, loads, t0, t0 + z)
        for i in range(0, len(b) - 3, 4):
            t = t0 + struct.unpack_from("<i", b, i)[0]
            if img.at(t) is not None:
                words.setdefault(t, "an entry of the relative table at 0x%x" % t0)
    # the pointers the reached data holds
    secs = section_rows(syms_text)
    rows, order = data_rows(syms_text)
    relas = rela_pairs(so)
    snap = {t for o, t in relas if in_sections(secs, o, ("ico_gdata", "ico_gbss"))}
    roots = set().union(*(r for nm, r in PORT_REACH.get("frame", []) if nm not in exempt)) | snap
    span = {k: (a, z) for a, z, k in order}
    for k in sorted(reached_data(order, relas, roots, secs)):  # sorted: the same maker every run
        a, z = span[k]
        i = bisect.bisect_left(relas, (a, -1))
        while i < len(relas) and relas[i][0] < a + z:
            if img.at(relas[i][1]) is not None:
                words.setdefault(relas[i][1], "a pointer of %s" % k)
            i += 1
    starts_d = [x[0] for x in order]
    pools = pool_rows(syms_text)
    out = []
    for x in sorted(words):
        if x in snap:
            continue  # the save names a start-up value of the game's data by its offset
        i = bisect.bisect_right(starts_d, x) - 1
        named, obj = False, None
        for j in range(i, max(i - 8, -1), -1):
            a, z, k = order[j]
            if a <= x <= a + z and (z > 0 or x == a) and not (x == a + z and x != a):
                if private_key(k) and x < a + z:
                    obj = (a, z)  # a compiler-private object: judged by the object rule below
                    break
                named = True
                break
        if named:
            continue
        pl = [p for p in pools if p[0] <= x < p[0] + p[1]]
        rlo, _, b = img.at(x)
        if obj is not None:
            # the save names it by its ordinal and contents (port/platform/state_xbuild.c
            # private_name); the row's window is the object itself, which the gate judges by
            # locals.z (ICO_XB_LOCAL_RULE), the named data class not judging a repeated key
            out.append((0, x, obj[0], 0, b[obj[0] - rlo:obj[0] + obj[1] - rlo], words[x]))
            continue
        if pl and 0 < pl[0][2] <= XB_CONTENT + 8:
            a = pl[0][0] + (x - pl[0][0]) // pl[0][2] * pl[0][2]
            out.append((2, x, a, 0, b[a - rlo:a - rlo + pl[0][2]], words[x]))
            continue
        tl = text_len(b, x - rlo)
        g = grow_window(img, x, tl)
        if g is None:
            continue  # the save keeps it as a number (no window is unique)
        a, z = g
        flags = 4 if tl and (b[a - rlo - 1] == 0 if a > rlo else False) else 0
        out.append((1 if tl else 0, x, a, flags, b[a - rlo:z - rlo], words[x]))
    return out, dead


def rohold_pack(rows):
    return deflate("".join("%d %x %x %d %s %s\n" % (k, x, a, f, b.hex(), m) for k, x, a, f, b, m in rows).encode())


def rohold_unpack(raw):
    out = []
    for line in inflate(raw).decode().splitlines():
        k, x, a, f, b, m = line.split(" ", 5)
        out.append((int(k), int(x, 16), int(a, 16), int(f), bytes.fromhex(b), m))
    return out


LOCAL_RULE = "#define ICO_XB_LOCAL_RULE"  # port/platform/state_xbuild.h: the load has the rule


def local_rows(map_path, so):
    """the library's compiler-private read-only objects (tools/android_syms_lines.py
    private_objects, type r: lld's .rodata..L* and jump-table input sections that hold no symbol), as locals.z
    records them: [(image offset, size, XXH3-64 of its bytes, ordinal among its key's objects in
    address order, key "<file>:<name>" as the next build's symbol file names it: "Packet.c:
    .rodata..Lswitch.table.pac_MakePacket")], sorted"""
    loads = load_map(so)
    objs = sorted((a, z, "%s:%s" % (obj, nm))
                  for a, z, nm, obj, kind in android_syms_lines.private_objects(map_path) if kind == "r")
    ords, out = {}, []
    for a, z, key in objs:
        o = ords.get(key, 0)
        ords[key] = o + 1
        out.append((a, z, code_hash_a64.xxh3_64(va_bytes(so, loads, a, a + z)), o, key))
    return out


def locals_pack(rows):
    return deflate("".join("%x %x %016x %d %s\n" % r for r in rows).encode())


def locals_unpack(raw):
    out = []
    for line in inflate(raw).decode().splitlines():
        a, z, h, o, key = line.split(" ", 4)
        out.append((int(a, 16), int(z, 16), int(h, 16), int(o), key))
    return out


def local_at(rows, x):
    """the locals.z row whose object holds the image offset x, or None"""
    if not rows:
        return None
    i = bisect.bisect_right(rows, (x, float("inf"))) - 1
    return rows[i] if i >= 0 and rows[i][0] <= x < rows[i][0] + rows[i][1] else None


def private_ro(syms_text, so):
    """{key: [(address, size or None, XXH3-64 of its bytes or None, exact)]} of this build's
    compiler-private objects as its symbol file names them (tools/android_syms_lines.py relro's
    lines, or any data line of such a name), each key's in address order (its ordinals, as
    port/platform/state_syms.c counts them, an unsized line included); exact when the line gives
    the size (state_syms.h IcoSymData.exact), the hash of a sized read-only one (type r) alone"""
    loads = load_map(so)
    out = {}
    for line in syms_text.splitlines():
        t = line.split()
        if not t or t[0] in ("section", "pool", "was"):
            continue
        if len(t) in (4, 5) and len(t[2]) == 1 and t[2] in DATA_TYPES:
            a, z, ty, nm = int(t[0], 16), int(t[1], 16), t[2], t[3]
            key = "%s:%s" % (t[4], nm) if len(t) == 5 else nm
        elif len(t) == 3 and len(t[1]) == 1 and t[1] in DATA_TYPES:
            a, z, ty, key = int(t[0], 16), None, t[1], t[2]  # no size: never exact
            nm = key.split(":")[-1]
        else:
            continue
        if nm.startswith((".L", ".rodata.")):
            out.setdefault(key, []).append((a, z, ty))
    return {k: [(a, z, code_hash_a64.xxh3_64(va_bytes(so, loads, a, a + z)) if ty == "r" and z else None,
                 z is not None)
                for a, z, ty in sorted(v)]
            for k, v in out.items()}


def local_place(lo, news):
    """the load's object rule (port/platform/state_xbuild.h ICO_XB_LOCAL_RULE) on a window word inside the
    release's compiler-private object lo: the object of its key and ordinal here, exact, of its size
    and bytes, else the one of its key that is; (how, None) or (None, why).  As the loader, an
    object the symbol file gives no size is never taken, but it counts in the ordinals"""
    _, z, h, o, key = lo
    cands = news.get(key, [])

    def fits(c):
        return c[3] and c[1] == z and c[2] == h

    if o < len(cands) and fits(cands[o]):
        return "its object", None
    same = [c for c in cands if fits(c)]
    if len(same) == 1:
        return "its object (another of its name, by its bytes)", None
    return None, "in more than one place" if same else "changed" if cands else "missing"


def rohold_place(row, img, pools, strings, rule):
    """the load's verdict on a rohold row in this build (port/platform/state_xbuild.c ico_xb_check,
    the window branch): (how it is found, or None and why it is refused)"""
    k, x, a, f, b, _ = row
    at = x - a
    text = k == 1
    if k == 2:
        same = [p for p in pools if p[2] == len(b)]
        if same:
            c = sum(1 for p0, z, pc in same for o in range(0, z - pc + 1, pc) if img_bytes(img, p0 + o, pc) == b)
            return ("its piece", None) if c == 1 else (None, "missing" if c == 0 else "in more than one place")
    c, _ = img.count(b, 2, lstart=bool(f & 4))
    if c == 1:
        return "its window", None
    if c == 2 and text and f & 4 and b[-1] == 0:
        return "its window (identical twins, the first taken)", None
    if rule and text and k != 2 and any(lo <= x < lo + z for lo, z in strings) and \
            (b[at - 1] == 0 if at > 0 else f & 4) and b.find(b"\0", at) >= 0:
        lit = b[at:b.index(b"\0", at) + 1]
        if img.count(lit, 1, lstart=True)[0] or img.count(lit, 1)[0]:
            return "its literal", None
    if not text and k != 2 and 0 < at and len(b) - at >= 8 and len(set(b[at:])) > 1 and x & 0xFFF:
        cf, _ = img.count(b[at:], FWD_PLACES + 1)
        if cf == 1:
            return "its bytes from the word on (not proven)", None
    return None, "missing" if c == 0 else "in more than one place"


def img_bytes(img, x, n):
    sp = img.at(x)
    return sp[2][x - sp[0]:x - sp[0] + n] if sp is not None and x + n <= sp[1] else b""


def show(b, at):
    t = b[at:].split(b"\0", 1)[0][:40]
    return t.decode("latin-1").encode("unicode_escape").decode()


def gate_rohold(root, name, syms, so, new_root, fails):
    """the gate's class of the read-only windows the release's states hold by construction (its
    table's rohold.z): each the load would refuse here fails, unless code_changes.txt records it
    ('window <table> <word>'); returns the rows judged"""
    p = os.path.join(root, name, "rohold.z")
    if not os.path.isfile(p):
        print("state_legacy_table: gate:   read-only windows not judged: the table %s records none (rohold.z: "
              "tables built with --map from v0.12.2's on)" % name)
        return 0
    rows = rohold_unpack(open(p, "rb").read())
    strings = manifest_strings(open(os.path.join(root, name, "manifest.txt")).read())
    h = os.path.join(new_root, "port", "platform", "state_xbuild.h")
    rule = os.path.isfile(h) and LITERAL_RULE in open(h, errors="replace").read()
    img = RoImage(so, syms)
    pools = pool_rows(syms)
    rec = recorded_lines(root, name, "window")
    lp = os.path.join(root, name, "locals.z")
    olds = locals_unpack(open(lp, "rb").read()) if os.path.isfile(lp) else None
    h_local = os.path.isfile(h) and LOCAL_RULE in open(h, errors="replace").read()
    h_jump = os.path.isfile(h) and JUMP_RULE in open(h, errors="replace").read()
    jp = os.path.join(root, name, JUMPS)
    n_jumps = 0
    if olds is not None and h_jump and os.path.isfile(jp):
        # ico_legacy_locals: the jump tables merged into the objects in address order
        jr = locals_unpack(open(jp, "rb").read())
        n_jumps = len(jr)
        olds = sorted(olds + jr)
    news = private_ro(syms, so)
    how, bad = {}, 0
    for row in rows:
        k, x, a, f, b, maker = row
        lo = local_at(olds, x) if olds and h_local else None
        if lo is not None:
            ok, why = local_place(lo, news)
        else:
            ok, why = rohold_place(row, img, pools, strings, rule)
        if ok is not None:
            how[ok] = how.get(ok, 0) + 1
            continue
        key = "%x" % x
        what = ("the read-only data %s (number %d of its name)" % (lo[4], lo[3] + 1) if lo is not None else
                "the text \"%s\"" % show(b, x - a) if k == 1 else
                "the merged constant at 0x%x (%d bytes)" % (a, len(b)) if k == 2 else
                "the read-only data at 0x%x (%d bytes)" % (a, len(b)))
        if key in rec:
            print("state_legacy_table: gate:   recorded in %s: %s's %s at 0x%x" % (CHANGES, name, what, x))
            continue
        bad += 1
        fails.append(key)
        print("state_legacy_table: gate: FAIL %s's %s at 0x%x (held by construction: %s) is %s here: its states "
              "holding it take their checkpoint ('%s is %s here'); if on purpose, record 'window %s %s' in "
              "port/state_legacy/%s" % (name, what, x, maker, why, what, why, name, key, CHANGES))
    kinds = [sum(1 for r in rows if r[0] == i) for i in range(3)]
    print("state_legacy_table: gate against %s: read-only windows its states hold by construction: %d (%d texts, "
          "%d data, %d merged constants), %d unrecorded failures; found by %s; the load's literal rule %s "
          "(%d merged strings ranges of %s); its object rule %s" % (
              name, len(rows), kinds[1], kinds[0], kinds[2], bad,
              ", ".join("%s %d" % kv for kv in sorted(how.items())) or "none",
              "on (%s)" % LITERAL_RULE.split()[1] if rule else "off: this tree's state_xbuild.h has no " +
              LITERAL_RULE.split()[1], len(strings), name,
              "off: the table has no locals.z" if olds is None else
              "off: this tree's state_xbuild.h has no " + LOCAL_RULE.split()[1] if not h_local else
              "on (%s; %d compiler-private objects of %s, %d of them jump tables from %s%s, %d of them named "
              "here)" % (LOCAL_RULE.split()[1], len(olds), name, n_jumps, JUMPS,
                         "" if h_jump else ": this tree's state_xbuild.h has no " + JUMP_RULE.split()[1],
                         sum(len(v) for v in news.values()))))
    return len(rows)


def elf_symbols(path):
    """an ELF64 little-endian relocatable's (an object file's) defined functions and data objects:
    [(kind "f" or "d", name, size, the function's bytes or None)]"""
    b = open(path, "rb").read()
    if b[:4] != b"\x7fELF" or b[4] != 2 or b[5] != 1:
        sys.exit("state_legacy_table: objcheck: %s is not a 64-bit little-endian ELF file" % path)
    shoff, = struct.unpack_from("<Q", b, 0x28)
    shentsize, shnum = struct.unpack_from("<HH", b, 0x3A)
    secs = [struct.unpack_from("<IIQQQQIIQQ", b, shoff + i * shentsize) for i in range(shnum)]
    out = []
    for st in secs:
        if st[1] != 2:  # SHT_SYMTAB
            continue
        strs = secs[st[6]]
        for k in range(st[5] // 24):
            nm, info, _, shndx, value, size = struct.unpack_from("<IBBHQQ", b, st[4] + 24 * k)
            kind = {1: "d", 2: "f"}.get(info & 15)
            if kind is None or shndx == 0 or shndx >= 0xFF00 or size == 0:
                continue
            o = strs[4] + nm
            name = b[o:b.index(b"\0", o)].decode()
            sec = secs[shndx]
            code = b[sec[4] + value:sec[4] + value + size] if kind == "f" and sec[1] != 8 else None
            out.append((kind, name, size, code))
    return out


def defines_function(text, name):
    """1 when the C text defines a function name: its head from a line's first column (a type,
    then the name and its parameters) up to the body's brace; a declaration (ending in ";"), a
    call and a use of the name are not"""
    pat = re.compile(r"^(?!(?:extern|typedef)\b)[A-Za-z_][^\n;(#=]*?\b%s\s*\([^;{}]*\)\s*\{" % re.escape(name),
                     re.M)
    return pat.search(text or "") is not None


def object_source(obj, paths):
    """the source file an object file was compiled from, among the tree's paths: the one the
    object's path ends in once CMake's CMakeFiles/<target>.dir/ is taken out (its objects keep the
    source's path from the build dir's top), else the only path of the object's file name; None
    when no path or more than one fits"""
    q = re.sub(r"/CMakeFiles/[^/]+\.dir/", "/", os.path.abspath(obj).replace(os.sep, "/"))
    q = q[:-2] if q.endswith(".o") else q
    best = [p for p in paths if q.endswith("/" + p)]
    if best:
        return max(best, key=len)
    best = [p for p in paths if os.path.basename(p) == os.path.basename(q)]
    return best[0] if len(best) == 1 else None


def gone_starts(taken, old_count, sources, defined, read_old, defining_files, proofs):
    """objcheck's judgment of the functions a state of the release can hold by their start (taken:
    {name: class}, the release table's taken.z) that the given objects no longer define: a name the
    release's text of one of the objects' sources (sources: the release tree's paths) defined
    (defines_function) and no given object defines now (defined: the objects' function names) is
    the package gate's "missing" (gate_starts: no function of that name or number here: the load
    cannot translate the word, the state takes its checkpoint).  Not judged: a name more files of
    the release's tree define than the release's library held functions of (old_count; one of
    the definitions was not built for Android, so which file's the library held is not known;
    defining_files(name) lists them).  proofs: not_held.txt's.  Returns [(source, name, class,
    verdict)], verdict "FAIL", "not held" (not_held.txt's proof) or "not judged"."""
    out = []
    for src in sources:
        text = read_old(src)
        if text is None:
            continue
        words = set(re.findall(r"[A-Za-z_]\w*", text))
        for nm in sorted(taken):
            if nm in defined or nm not in words or not defines_function(text, nm):
                continue
            if nm in proofs or any(k.startswith(nm + "#") for k in proofs):
                v = "not held"
            elif len(defining_files(nm)) > old_count.get(nm, 0):
                v = "not judged"
            else:
                v = "FAIL"
            out.append((src, nm, taken[nm], v))
    return out


HEAD_LINE = re.compile(r"^[A-Za-z_][^\n;(#=]*?\b([A-Za-z_]\w*)[ \t]*\(", re.M)
HEAD_END = re.compile(r"[;{}]")


def text_functions(text):
    """the functions a C text defines, [(name, its text up to the closing brace, comments out and
    white space folded)]: a head starts in a line's first column (attributes before it skipped) and
    its parameters are followed by a brace, not a semicolon"""
    text = re.sub(r"/\*.*?\*/|//[^\n]*", " ", text, flags=re.S)
    text = re.sub(r"__attribute__\s*\(\(.*?\)\)\s*", "", text)
    out = []
    for m in HEAD_LINE.finditer(text):
        e = HEAD_END.search(text, m.end())
        if m[0].split()[0] in ("extern", "typedef") or e is None or e[0] != "{":
            continue
        close = text.find("\n}", e.end())
        out.append((m[1], " ".join(text[m.start():close if close >= 0 else len(text)].split())))
    return out


def source_functions(files):
    """{name: [(path, text)]} of text_functions over (path, text) pairs"""
    out = {}
    for p, text in files:
        for nm, body in text_functions(text):
            out.setdefault(nm, []).append((p, body))
    return out


def source_starts(taken, old, new, settled):
    """the sources' judgment of the functions a state of the release can hold by their start
    (taken: names), old and new source_functions of the release's tree and of this one: [(name,
    what is wrong)].  Not judged: a name the release's text defines nowhere (a library's, a
    macro's) and one in settled (code_changes.txt or not_held.txt)."""
    out = []
    for nm in sorted(set(taken) - set(settled)):
        o, n = old.get(nm, []), new.get(nm, [])
        if not o:
            continue
        where = ", ".join(sorted(p for p, _ in n))
        if not n:
            out.append((nm, "gone (it was in %s): keep a function of this name for the states that hold it, "
                        "out of line, for the moved code to go through" % ", ".join(sorted(p for p, _ in o))))
        elif len(n) > len(o):
            out.append((nm, "defined %d times, %d in the release (%s): rename the new one" % (len(n), len(o), where)))
        elif len(n) < len(o):
            out.append((nm, "defined %d times, %d in the release (left in %s): keep the one gone under its name" %
                        (len(n), len(o), where)))
        elif len(o) > 1:
            left = list(n)
            changed = []
            for x in o:
                if x in left:
                    left.remove(x)
                else:
                    changed.append(x[0])
            if len(changed) > 1:
                out.append((nm, "%d of its %d definitions changed (%s): the load tells one changed function from "
                            "its namesakes, not more; move the change of all but one into a function they call" %
                            (len(changed), len(o), ", ".join(sorted(changed)))))
    return out


def frame_names(d, syms_text):
    """the names of the functions a paused thread can sit in (frames.z) of the table in d, whose
    symbol file syms_text is; none without frames.z"""
    p = os.path.join(d, FRAMES)
    if not os.path.isfile(p):
        return set()
    lo, hi = code_range([l for l in syms_text.splitlines() if l.startswith("section ")])
    units = unit_starts(syms_text, lo, hi)
    bits = inflate(open(p, "rb").read())
    if len(bits) != (len(units) + 7) // 8:
        sys.exit("state_legacy_table: %s is not of its table's symbol file (%d functions)" % (p, len(units)))
    return {nm for i, (_, _, nm) in enumerate(units) if bits[i // 8] >> (i % 8) & 1}


def source_namesakes(sits, old, new):
    """a new function of a name that a waiting thread's stack can hold a word inside (sits:
    frame_names), in source_starts' form.  The load finds the function by its name and number, so
    one more of the name leaves it unknown though its code is here (state_carry_check.py legacy's
    'stack refused', which needs the linked library).  A source Android does not build counts too"""
    return [(nm, "defined %d times, %d in the release (%s), and a waiting thread's stack can hold a word inside "
                 "it: rename the new one" % (len(new[nm]), len(old[nm]), ", ".join(sorted(p for p, _ in new[nm]))))
            for nm in sorted(sits) if old.get(nm) and len(new.get(nm, [])) > len(old[nm])]


C_WORDS = frozenset("if else for while do switch case default return sizeof goto break continue".split())


def game_headers(files):
    """the port's headers the game's sources include, directly or through another header (files:
    {path: text}); a header is found by its file name, whichever folder it is in"""
    by_name = {}
    for p in files:
        if p.endswith((".h", ".inc")):
            by_name.setdefault(os.path.basename(p), []).append(p)
    todo = [p for p in files if p.startswith("ico2/")]
    seen = set(todo)
    while todo:
        for inc in re.findall(r"^[ \t]*#[ \t]*include[ \t]*[<\"]([^>\"\n]+)", files[todo.pop()], re.M):
            for q in by_name.get(os.path.basename(inc), ()):
                if q not in seen:
                    seen.add(q)
                    todo.append(q)
    return sorted(p for p in seen if p.startswith("port/"))


def header_items(text, names):
    """{name: {what the header text gives the callers of it}} for those of names it declares: a
    macro's text, a prototype, or an inline function with its body; comments out, white space folded"""
    text = re.sub(r"/\*.*?\*/|//[^\n]*", " ", text, flags=re.S).replace("\\\n", " ")
    out = {}
    for m in re.finditer(r"^[ \t]*#[ \t]*define[ \t]+([A-Za-z_]\w*)([^\n]*)", text, re.M):
        if m[1] in names:
            out.setdefault(m[1], set()).add("macro " + " ".join(m[2].split()))
    text = re.sub(r"^[ \t]*#[^\n]*", "", text, flags=re.M)
    text = re.sub(r"__attribute__\s*\(\(.*?\)\)\s*", "", text)
    for m in re.finditer(r"(?:^|(?<=[;{}]))([^;{}()=]*?\b([A-Za-z_]\w*)\s*\([^;{}]*\)\s*)([;{])", text):
        head = m[1].split()
        if m[2] not in names or len(head) < 2 or head[0] in C_WORDS or head[0] == "typedef":
            continue
        close = text.find("\n}", m.end()) if m[3] == "{" else m.end(1)
        out.setdefault(m[2], set()).add(" ".join(text[m.start(1):close if close >= 0 else len(text)].split()))
    return out


def source_port_calls(sits, old, new, settled):
    """the game functions whose code a port header changed though their file did not (old and new:
    {path: text}, the release's and this tree's): a function of an ico2/ file that is the same in
    both, which a paused thread can sit in (sits: frame_names), using a name whose macro, prototype
    or inline body (header_items) in the port's headers is another now.  [(name, what is wrong)];
    settled as in source_starts"""
    users = {}
    for p, text in old.items():
        if p.startswith("ico2/") and p.endswith(".c") and new.get(p) == text:
            for nm, body in text_functions(text):
                if nm in sits and nm not in settled:
                    for w in set(re.findall(r"[A-Za-z_]\w*", body)) - C_WORDS:
                        users.setdefault(w, set()).add((nm, p))
    items = []
    for files in (old, new):
        got = {}
        for p in game_headers(files):
            for nm, what in header_items(files[p], users).items():
                got.setdefault(nm, set()).update(what)
        items.append(got)
    out = []
    for w in sorted(items[0]):
        was, now = items[0][w], items[1].get(w, set())
        if was != now:
            for nm, p in sorted(users[w]):
                out.append((nm, "%s did not change, but %s, which it uses, did in the port's headers (%s; in the "
                            "release %s): keep it as it was for the game, and give the port's own callers another "
                            "name" % (p, w, " | ".join(sorted(now)) or "gone", " | ".join(sorted(was)))))
    return out


SOURCE_EXT = (".c", ".cc", ".cpp", ".h", ".inc")  # .inc: a part of a .c kept in a file of its own
SOURCE_TOPS = ("port", "ico2", "ico")


# in the renderer's library, but linked by a release candidate's bench alone (rd_bench.cmake)
RC_LINKED = ("port/render/rd_bench.c", "port/render/rd_bench_undo.c", "port/render/rd_zhide_model.c",
             "port/platform/cut_watch.c", "port/platform/flick_watch.c", "port/render/rd_live_flick.c")


def rc_sources(tree):
    """the sources no release holds: the root CMakeLists.txt's if(ICO_RC_TOOLS AND ANDROID) block's
    and RC_LINKED"""
    m = re.search(r"^    if\(ICO_RC_TOOLS AND ANDROID\)\n(.*?)^    endif\(\)", open(
        os.path.join(tree, "CMakeLists.txt")).read(), re.M | re.S)
    if m is None:
        sys.exit("state_legacy_table: sources: CMakeLists.txt has no if(ICO_RC_TOOLS AND ANDROID) block")
    return set(re.findall(r"\bport/[\w/]+\.c\b", re.sub(r"#[^\n]*", "", m.group(1)))) | set(RC_LINKED)


def sources(a):
    """source_starts and source_namesakes of this tree against the newest release's sources (git archive of its commit)"""
    root = os.path.join(a.tree, "port/state_legacy")
    name = a.against or newest_release(root)
    commit = [l.split()[3] for l in open(os.path.join(root, "index.txt"))
              if len(l.split()) == 4 and l.split()[2] == name][0]
    g = re.search(r"-g([0-9a-f]{7,40})$", commit)
    base = g.group(1) if g else commit
    git = ["git", "-C", a.git or a.tree]
    r = subprocess.run(git + ["ls-tree", "--name-only", base], capture_output=True, text=True)
    if r.returncode != 0:
        print("state_legacy_table: sources: not judged: %s's commit %s is not in this repository" % (name, base))
        sys.exit(77)
    tops = [t for t in SOURCE_TOPS if t in r.stdout.split()]
    tar = subprocess.run(git + ["archive", "--format=tar", base, "--"] + tops, capture_output=True, check=True).stdout

    rc_only = rc_sources(a.tree)

    def wanted(p):
        return p.endswith(SOURCE_EXT) and "/test/" not in p and p not in rc_only

    with tarfile.open(fileobj=io.BytesIO(tar)) as t:
        old_text = {m.name: t.extractfile(m).read().decode(errors="replace")
                    for m in t if m.isfile() and wanted(m.name)}
    paths = [os.path.relpath(os.path.join(dp, f), a.tree).replace(os.sep, "/")
             for top in SOURCE_TOPS for dp, _, fs in os.walk(os.path.join(a.tree, top)) for f in fs]
    new_text = {p: open(os.path.join(a.tree, p), errors="replace").read() for p in sorted(paths) if wanted(p)}
    old, new = source_functions(old_text.items()), source_functions(new_text.items())
    taken = {nm for _, _, _, nm in taken_unpack(open(os.path.join(root, name, TAKEN), "rb").read())}
    settled = {k.split("#")[0] for k in not_held(root)}
    for line in open(os.path.join(root, CHANGES)):
        t = line.split()
        if len(t) >= 3 and t[0] == "changed" and t[1] == name:
            settled.add(t[2].split("#")[0])
    bad = source_starts(taken, old, new, settled)
    for nm, why in bad:
        print("state_legacy_table: sources: FAIL %s's states can hold the start of %s: %s" % (name, nm, why))
    d = os.path.join(root, name)
    sits = frame_names(d, gzip.decompress(read_syms(d)).decode())
    more = source_namesakes(sits - {nm for nm, _ in bad}, old, new)
    for nm, why in more:
        print("state_legacy_table: sources: FAIL %s: %s" % (nm, why))
    bad += more
    calls = source_port_calls(sits, old_text, new_text, settled)
    heads = game_headers(new_text)
    for nm, why in calls:
        print("state_legacy_table: sources: FAIL %s: %s" % (nm, why))
    bad += calls
    print("state_legacy_table: sources against %s: %d functions whose start its states can hold, %d of them in "
          "its sources, %d names a waiting thread can sit in, %d of the port's headers read by the game, "
          "%d failures%s" %
          (name, len(taken), sum(nm in old for nm in taken), len(sits), len(heads),
           len(bad),
           " (port/state_legacy/README.md, \"Before a merge\")" if bad else ""))
    sys.exit(1 if bad else 0)


def objcheck(a):
    """the gate's port functions and named data, judged from object files alone (a package
    author's check before a merge, README.md "Before a merge"): every function of the objects
    hashed under the current rules (an object's unrelocated calls, pages and page offsets are
    zero, which the hash masks to the same words as the linked library's) against the release
    table's hash of that name, and every data object's size against the release's"""
    root = a.root
    name = a.against or newest_release(root)
    d = os.path.join(root, name)
    syms = gzip.decompress(read_syms(d)).decode()
    hz = inflate(open(os.path.join(d, "hashes.z"), "rb").read())
    old_hash = {off: h for off, _, h in struct.iter_unpack("<IQQ", hz)}
    sec_lines = [l for l in syms.splitlines() if l.startswith("section ")]
    lo, hi = code_range(sec_lines)
    count, start = {}, {}
    for st, _, nm in unit_starts(syms, lo, hi):
        count[nm] = count.get(nm, 0) + 1
        start[nm] = st
    rows, _ = data_rows(syms)
    held = {l.split()[1] for l in syms.splitlines() if l.startswith("held ")}
    pos = set()
    if a.positions:
        for line in open(a.positions, errors="replace"):
            if "the port functions judged" in line:
                pos = set(line.split(": ", 2)[-1].split())
    fails = 0
    for path in a.obj:
        for kind, nm, size, code in elf_symbols(path):
            if kind == "f":
                if code is None or count.get(nm) != 1 or start[nm] not in old_hash:
                    continue
                h = code_hash_a64.code_hash(code, 0, HASH_RULES, None)
                if h == old_hash[start[nm]]:
                    continue
                bad = nm in pos
                fails += bad
                print("state_legacy_table: objcheck: %s%s: %s's code differs from %s's (%016x, %016x)%s" % (
                    "FAIL " if bad else "", os.path.basename(path), nm, name, h, old_hash[start[nm]],
                    ": a paused game thread can sit in it" if bad else ""))
            else:
                r = rows.get(nm)
                if r is None or r[2] == size:
                    continue
                bad = nm in held
                fails += bad
                print("state_legacy_table: objcheck: %s%s: %s is %d bytes, %s's %d%s" % (
                    "FAIL " if bad else "", os.path.basename(path), nm, size, name, r[2],
                    ": its states hold it by construction" if bad else ""))
    fails += objcheck_gone(a, root, name, d, count)
    print("state_legacy_table: objcheck against %s: %d failures%s" % (
        name, fails, "" if pos else " (no --positions: a function that differs is not judged)"))
    sys.exit(1 if fails else 0)


def objcheck_gone(a, root, name, d, count):
    """objcheck's functions gone from the objects (gone_starts) by the release's sources (git show
    of the table's commit in --git, or --old-tree): prints each, returns the failures"""
    tp = os.path.join(d, TAKEN)
    commit = None
    for line in open(os.path.join(root, "index.txt")):
        t = line.split()
        if len(t) == 4 and t[2] == name:
            commit = t[3]
    if commit is None or not os.path.isfile(tp):
        print("state_legacy_table: objcheck: a function gone from the objects is not judged (%s)" %
              ("%s is not in index.txt" % name if commit is None else "%s has no %s" % (name, TAKEN)))
        return 0
    g = re.search(r"-g([0-9a-f]{7,40})$", commit)
    base = g.group(1) if g else commit
    tree = a.git if a.git is not None else ROOT
    if a.old_tree is not None:
        paths = [os.path.relpath(os.path.join(dp, f), a.old_tree).replace(os.sep, "/")
                 for top in ("port", "ico2", "ico") for dp, _, fs in os.walk(os.path.join(a.old_tree, top))
                 for f in fs]

        def read_old(p):
            q = os.path.join(a.old_tree, p)
            return open(q, errors="replace").read() if os.path.isfile(q) else None

        def mentions(nm):
            return [p for p in paths if re.search(r"\b%s\b" % re.escape(nm), read_old(p) or "")]
    else:
        r = subprocess.run(["git", "-C", tree, "ls-tree", "-r", "--name-only", base, "--", "port", "ico2", "ico"],
                           capture_output=True, text=True)
        paths = r.stdout.split() if r.returncode == 0 else []

        def read_old(p):
            r = subprocess.run(["git", "-C", tree, "show", "%s:%s" % (base, p)], capture_output=True)
            return r.stdout.decode(errors="replace") if r.returncode == 0 else None

        def mentions(nm):
            r = subprocess.run(["git", "-C", tree, "grep", "-l", "-w", "-F", "-e", nm, base, "--", "port", "ico2",
                                "ico"], capture_output=True, text=True)
            return [x.split(":", 1)[1] for x in r.stdout.split() if ":" in x]
    paths = [p for p in paths if p.endswith((".c", ".cpp", ".cc")) and "/test/" not in p]
    if not paths:
        print("state_legacy_table: objcheck: a function gone from the objects is not judged (the release's "
              "sources are not read: %s's commit %s is not in %s; --old-tree takes a checkout of it)" %
              (name, base, tree))
        return 0

    def defining_files(nm):
        return [p for p in mentions(nm) if p in paths and defines_function(read_old(p), nm)]

    taken = {nm: cls for _, cls, _, nm in taken_unpack(open(tp, "rb").read())}
    defined, sources = set(), []
    for path in a.obj:
        defined |= {nm for kind, nm, _, _ in elf_symbols(path) if kind == "f"}
        src = object_source(path, paths)
        if src is None:
            print("state_legacy_table: objcheck: %s: its source is not one file of %s's tree (new, or a name "
                  "more than one file has): the functions gone from it are not judged" %
                  (os.path.basename(path), name))
        elif src not in sources:
            sources.append(src)
    fails = 0
    how = {"g": "the release held its start in its game data by construction",
           "d": "the release held its start in its other data", "c": "the release's code took its address"}
    for src, nm, cls, v in gone_starts(taken, count, sources, defined, read_old, defining_files, not_held(root)):
        if v == "FAIL":
            fails += 1
            print("state_legacy_table: objcheck: FAIL %s: %s's %s (%s: a state may hold its start, a function "
                  "pointer) is in none of the objects given: renamed, removed or moved to an object not given; "
                  "the package gate fails on it as gone (the load names a function by its name: keep the "
                  "function under this name, with a forward under the new one if other files need it, or prove "
                  "in port/state_legacy/%s that no state can hold it)" % (src, name, nm, how.get(cls, cls), NOT_HELD))
        elif v == "not held":
            print("state_legacy_table: objcheck: %s: %s's %s is in none of the objects given; no state holds it "
                  "(%s)" % (src, name, nm, NOT_HELD))
        else:
            print("state_legacy_table: objcheck: %s: %s's %s is in none of the objects given; not judged (more "
                  "files of the release define the name than its library held: %s)" %
                  (src, name, nm, ", ".join(defining_files(nm)[:4])))
    return fails


def jumps(a):
    """adds jumps.z to an existing table with locals.z from its release's own library (as taken):
    the release's functions' jump tables (local_rows' .rodata.<function> rows, which its locals.z,
    recorded before the jump-table rule, lacks), for the load's object rule (ICO_XB_JUMP_RULE)"""
    d = os.path.join(a.root, a.name)
    m = manifest(d)
    syms = gzip.decompress(open(a.syms, "rb").read())
    if "syms.gzip" not in m["files"] or gzip.decompress(read_syms(d)) != syms:
        sys.exit("state_legacy_table: jumps: %s is not the library of %s (its symbol file differs from the "
                 "table's)" % (a.syms, a.name))
    if "locals.z" not in m["files"]:
        sys.exit("state_legacy_table: jumps: %s has no locals.z (a table built with --map records its jump "
                 "tables in it)" % a.name)
    have = {r[4] for r in locals_unpack(open(os.path.join(d, "locals.z"), "rb").read())}
    rows = [r for r in local_rows(a.map, open(a.so, "rb").read()) if r[4] not in have]
    if any(not r[4].split(":")[-1].startswith(".rodata.") or r[4].split(":")[-1].startswith(".rodata..L")
           for r in rows):
        sys.exit("state_legacy_table: jumps: the library's .L objects differ from the table's locals.z")
    b = locals_pack(rows)
    with open(os.path.join(d, JUMPS), "wb") as f:
        f.write(b)
    lines = [l for l in open(os.path.join(d, "manifest.txt")) if not l.startswith("file %s " % JUMPS)]
    lines.append("file %s %d %s\n" % (JUMPS, len(b), sha(b)))
    head = [l for l in lines if not l.startswith("file ")]
    files = sorted(l for l in lines if l.startswith("file "))
    with open(os.path.join(d, "manifest.txt"), "w") as f:
        f.write("".join(head + files))
    print("state_legacy_table: %s: %d jump tables (%s)" % (a.name, len(rows), JUMPS))


def namesakes(a):
    """adds namesakes.gzip to an existing earlier release's record 3 table from its released APK
    (the APK's SHA-256 must be the manifest's): the part of its symbol file the load's namesake
    rule reads (namesakes_text)"""
    d = os.path.join(a.root, a.name)
    m = manifest(d)
    apk = open(a.apk, "rb").read()
    if sha(apk) != m.get("apk_sha256"):
        sys.exit("state_legacy_table: namesakes: %s is not the APK %s was built from (its SHA-256 differs)" %
                 (a.apk, a.name))
    if m.get("record") != "3" or "syms.gzip" in m["files"]:
        sys.exit("state_legacy_table: namesakes: %s is not an earlier release's record 3 table" % a.name)
    with zipfile.ZipFile(io.BytesIO(apk)) as z:
        st = gzip.decompress(z.read("assets/libmain.syms.gz")).decode()
    b = namesakes_gzip(st)
    with open(os.path.join(d, NAMESAKES), "wb") as f:
        f.write(b)
    lines = [l for l in open(os.path.join(d, "manifest.txt")) if not l.startswith("file %s " % NAMESAKES)]
    lines.append("file %s %d %s\n" % (NAMESAKES, len(b), sha(b)))
    head = [l for l in lines if not l.startswith("file ")]
    files = sorted(l for l in lines if l.startswith("file "))
    with open(os.path.join(d, "manifest.txt"), "w") as f:
        f.write("".join(head + files))
    u = namesake_units(st)
    print("state_legacy_table: %s: %s %d bytes: %d names held more than once, %d functions" %
          (a.name, NAMESAKES, len(b), len(u), sum(len(v) for v in u.values())))


def taken(a):
    """adds taken.z to an existing table from its release's own library (the package's staged
    dist/stage/android: the unstripped libmain.so, libmain.syms.gz and ico_pc.map), checked to be
    that release's by its symbol file (the table's own)"""
    d = os.path.join(a.root, a.name)
    m = manifest(d)
    if a.apk is not None:
        # an earlier release's table: from its released APK, without its link map
        apk = open(a.apk, "rb").read()
        if sha(apk) != m.get("apk_sha256"):
            sys.exit("state_legacy_table: taken: %s is not the APK %s was built from (its SHA-256 differs)" %
                     (a.apk, a.name))
        with zipfile.ZipFile(io.BytesIO(apk)) as z:
            so = z.read("lib/arm64-v8a/libmain.so")
            syms = gzip.decompress(z.read("assets/libmain.syms.gz"))
        st = syms.decode()
        if not any(l.startswith("section ") for l in st.splitlines()) and \
                os.path.isfile(os.path.join(d, "sections.txt")):
            st += open(os.path.join(d, "sections.txt")).read()  # a format 2 table's (before v0.11.9)
        rows = taken_rows(so, st, None, a.root_tree)
    else:
        if a.so is None or a.syms is None or a.map is None:
            sys.exit("state_legacy_table: taken: give --apk, or --so, --syms and --map")
        syms = gzip.decompress(open(a.syms, "rb").read())
        if "syms.gzip" not in m["files"] or gzip.decompress(read_syms(d)) != syms:
            sys.exit("state_legacy_table: taken: %s is not the library of %s (its symbol file differs from the "
                     "table's)" % (a.syms, a.name))
        so = open(a.so, "rb").read()
        rows = taken_rows(so, syms.decode(), a.map, a.root_tree)
    b = taken_pack(rows)
    with open(os.path.join(d, TAKEN), "wb") as f:
        f.write(b)
    lines = [l for l in open(os.path.join(d, "manifest.txt")) if not l.startswith("file %s " % TAKEN)]
    lines.append("file %s %d %s\n" % (TAKEN, len(b), sha(b)))
    head = [l for l in lines if not l.startswith("file ")]
    files = sorted(l for l in lines if l.startswith("file "))
    with open(os.path.join(d, "manifest.txt"), "w") as f:
        f.write("".join(head + files))
    print("state_legacy_table: %s: %d functions whose address its code or data takes (%d in its game data by "
          "construction, %d in other data, %d by the code alone; %d game functions)" %
          (a.name, len(rows), sum(r[1] == "g" for r in rows), sum(r[1] == "d" for r in rows),
           sum(r[1] == "c" for r in rows), sum(r[2] == 1 for r in rows)))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    b = sub.add_parser("build")
    b.add_argument("--apk", required=True)
    b.add_argument("--commit", required=True)
    b.add_argument("--name", required=True)
    b.add_argument("--kind", default="release", choices=("release", "rc"))
    b.add_argument("--record", type=int, default=2, choices=(2, 3),
                   help="the format of the version's states' records (3: v0.11.9 and later)")
    b.add_argument("--hashes-only", action="store_true",
                   help="record 3: no symbol file (every table but the newest release's: the gate reads it)")
    b.add_argument("--out", default=os.path.join(ROOT, "port/state_legacy"))
    b.add_argument("--map", help="the release's link map (dist/stage/android/ico_pc.map of its package): its "
                   "merged strings (the manifest's strings lines) and, without --hashes-only, rohold.z")
    b.add_argument("--root-tree", default=ROOT, help="the source tree the map's game objects are named from")
    c = sub.add_parser("check")
    c.add_argument("--root", default=os.path.join(ROOT, "port/state_legacy"))
    k = sub.add_parser("apkcheck")
    k.add_argument("apk")
    k.add_argument("--rc", action="store_true", help="a release candidate's APK: its tables too")
    g = sub.add_parser("gate")
    g.add_argument("--so", required=True, help="the unstripped libmain.so")
    g.add_argument("--syms", required=True, help="its libmain.syms.gz")
    g.add_argument("--map", required=True, help="its link map (lld's)")
    src = g.add_mutually_exclusive_group(required=True)
    src.add_argument("--git", help="the work tree whose HEAD the library is of")
    src.add_argument("--changed", help="a file listing the game source files changed since the release")
    g.add_argument("--against", help="the table to compare with (default: the newest release's)")
    g.add_argument("--root", default=os.path.join(ROOT, "port/state_legacy"))
    g.add_argument("--old-tree", help="the release's source tree (default: git show of its commit in --git)")
    g.add_argument("--new-tree", help="this build's source tree (default: --git, else this repository)")
    w = sub.add_parser("was")
    w.add_argument("--syms", required=True, help="this build's symbol file (plain or gzip)")
    w.add_argument("--git", help="the work tree whose HEAD the library is of")
    w.add_argument("--against", help="the table to compare with (default: the newest release's)")
    w.add_argument("--root", default=os.path.join(ROOT, "port/state_legacy"))
    w.add_argument("--old-tree", help="the release's source tree (default: git show of its commit in --git)")
    w.add_argument("--new-tree", help="this build's source tree (default: --git, else this repository)")
    h = sub.add_parser("held")
    h.add_argument("--so", required=True, help="the unstripped libmain.so")
    h.add_argument("--syms", required=True, help="its symbol file (plain or gzip)")
    h.add_argument("--map", required=True, help="its link map (lld's)")
    h.add_argument("--git", help="the work tree whose HEAD the library is of")
    h.add_argument("--root", default=os.path.join(ROOT, "port/state_legacy"))
    h.add_argument("--new-tree", help="this build's source tree (default: --git, else this repository)")
    t = sub.add_parser("taken")
    t.add_argument("--name", required=True, help="the table (port/state_legacy/<name>)")
    t.add_argument("--so", help="its release's unstripped libmain.so")
    t.add_argument("--syms", help="its release's libmain.syms.gz")
    t.add_argument("--map", help="its release's link map")
    t.add_argument("--apk", help="an earlier release's APK instead (no link map: the game column is \"-\")")
    t.add_argument("--root", default=os.path.join(ROOT, "port/state_legacy"))
    t.add_argument("--root-tree", default=ROOT, help="the source tree the map's game objects are named from")
    j = sub.add_parser("jumps")
    j.add_argument("--name", required=True, help="the table (port/state_legacy/<name>)")
    j.add_argument("--so", required=True, help="its release's unstripped libmain.so")
    j.add_argument("--syms", required=True, help="its release's libmain.syms.gz")
    j.add_argument("--map", required=True, help="its release's link map")
    j.add_argument("--root", default=os.path.join(ROOT, "port/state_legacy"))
    f = sub.add_parser("frames")
    f.add_argument("--name", required=True, help="the table (port/state_legacy/<name>)")
    f.add_argument("--so", help="its release's libmain.so")
    f.add_argument("--syms", help="its release's libmain.syms.gz")
    f.add_argument("--apk", help="its release's APK instead (the manifest's apk_sha256)")
    f.add_argument("--root", default=os.path.join(ROOT, "port/state_legacy"))
    h = sub.add_parser("homes")
    h.add_argument("--name", required=True, help="the table (port/state_legacy/<name>)")
    h.add_argument("--so", required=True, help="its release's libmain.so")
    h.add_argument("--syms", required=True, help="its release's libmain.syms.gz")
    h.add_argument("--map", required=True, help="its release's link map")
    h.add_argument("--root", default=os.path.join(ROOT, "port/state_legacy"))
    n = sub.add_parser("namesakes")
    n.add_argument("--name", required=True, help="the table (port/state_legacy/<name>)")
    n.add_argument("--apk", required=True, help="its release's APK (the manifest's apk_sha256)")
    n.add_argument("--root", default=os.path.join(ROOT, "port/state_legacy"))
    o = sub.add_parser("objcheck")
    o.add_argument("obj", nargs="+", help="object files built for Android (arm64) with the package's flags")
    o.add_argument("--positions", help="a package log holding the gate's 'the port functions judged' line")
    o.add_argument("--against", help="the table to compare with (default: the newest release's)")
    o.add_argument("--root", default=os.path.join(ROOT, "port/state_legacy"))
    o.add_argument("--git", help="the work tree holding the release's commit (default: this repository)")
    o.add_argument("--old-tree", help="a checkout of the release's sources instead of git show")
    s = sub.add_parser("sources")
    s.add_argument("--against", help="the table to compare with (default: the newest release's)")
    s.add_argument("--git", help="the work tree holding the release's commit (default: --tree)")
    s.add_argument("--tree", default=ROOT, help="the source tree to judge (default: this repository)")
    a = ap.parse_args()
    if not hasattr(a, "old_tree"):
        a.old_tree = None
    {"build": build, "check": check, "apkcheck": apkcheck, "gate": gate, "was": was, "held": held,
     "taken": taken, "objcheck": objcheck, "jumps": jumps, "frames": frames, "homes": homes, "namesakes": namesakes,
     "sources": sources}[a.cmd](a)


if __name__ == "__main__":
    main()

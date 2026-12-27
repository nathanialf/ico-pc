#!/usr/bin/env python3
"""The upload ring's mapping is written and never read (port/render/rd_ring.h).

g_rd.ringMap is memory mapped for writing: a read is undefined on OpenGL with
buffer storage and on Direct3D 12, and slow on Vulkan where it is
write-combined (a 4.7 MB copy out of it took 108 ms on a desktop card).

For every mention of ringMap in port/render, the statement it stands in must
be one of the forms that write:
    memcpy / memset with it in the first argument alone
    a pointer to write through taken from it (not a pointer to const)
    its assignment, or a test of the pointer itself
    an argument of a function named in WRITERS
Anything else is a read and fails, unless the file is listed in READERS with
its reason: diagnostics and tests that look at the ring's bytes.
Self-test: --selftest."""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
READERS = {
    "rd_vu_skin_check.c": "the skin check compares the ring's bones with the GPU's copy",
    "rd_bench_why.c": "a lost device's report hashes an upload's bytes",
    "rd_plain_draw.c": "the CPU-built draw: off but for the tests",
    "rd_replay_vu.c": "vuPlainAb, vuPlainStart, vuPlainCmd: the CPU-built draw, as above",
}
# rd_replay_vu.c reads only through these pointers; its other mentions are held to the rule
READ_FORM = {"rd_replay_vu.c": re.compile(r"^const uint8_t \*ring = g_rd\.ringMap\[[^;]*\];$")}
# (functions whose argument taken from the mapping is where they write)
WRITERS = (
    "rd__mesh_write_marks",
    "rd__mesh_write_indices",
    "rd__volume_bounds_in",
    "rd__sheet_bake_texels",
    "rd_vtx_pos_grid_list",
)


def statements(text):
    """the source without comments, cut at ; { } with the line each starts on"""
    text = re.sub(r"/\*.*?\*/", lambda m: re.sub(r"[^\n]", " ", m.group()), text, flags=re.S)
    text = re.sub(r"//[^\n]*", "", text)
    at, depth, line = 0, 0, 1
    for i, ch in enumerate(text):
        depth += (ch == "(") - (ch == ")")
        if (ch in ";" and depth <= 0) or ch in "{}":
            s = text[at : i + 1]
            yield line + s[: len(s) - len(s.lstrip())].count("\n"), " ".join(s.split())
            line += s.count("\n")
            at = i + 1


def args(call):
    """the arguments of the call text f(...)"""
    out, depth, cur = [], 0, ""
    for ch in call[call.index("(") + 1 :]:
        if ch == ")" and depth == 0:
            break
        if ch == "," and depth == 0:
            out.append(cur)
            cur = ""
            continue
        depth += (ch in "([") - (ch in ")]")
        cur += ch
    return out + [cur]


def writes(s):
    m = re.search(r"\bmem(cpy|set|move)\(", s)
    if m:
        a = args(s[m.start() :])
        return "ringMap" in a[0] and not any("ringMap" in x for x in a[1:])
    if any(w + "(" in s for w in WRITERS):
        return True
    if re.search(r"ringMap\[[^\]]*(\[[^\]]*\])?[^\]]*\] = ", s) or "uint8_t *ringMap[" in s:
        return True
    if re.match(r"(uint8_t|uint32_t|IcoSpriteVertex) \*(const )?\w+ =", s):
        return "ringMap" in s
    if re.search(r"\b(?!if\b|while\b|return\b)\w+\([^;]*ringMap", s):
        return False  # an argument of some other function
    return re.match(r"(if|return|while)\b", s) is not None and not re.search(
        r"\*\s*\(?\s*g_rd\.ringMap|ringMap\[[^\]]*\]\s*[\[+]", s
    )


def scan(name, text):
    form = READ_FORM.get(name)
    if name in READERS and form is None:
        return []
    bad = []
    for line, s in statements(text):
        if "ringMap" in s and not writes(s) and not (form and form.match(s)):
            bad.append((line, s))
    return bad


def selftest():
    good = """memcpy(g_rd.ringMap[s_slot] + off, data, size);
        uint8_t *p = g_rd.ringMap[slot] + at; if (!g_rd.ringMap[slot]) { return; }
        g_rd.ringMap[slot] = map; g_rd.ringMap[i] = NULL; /* memcpy(x, g_rd.ringMap[0], 4); */
        uint32_t *idx = (uint32_t *)(g_rd.ringMap[rd__ring_slot()] + iOff);"""
    reads = [
        "memcpy(map, g_rd.ringMap[slot], (size_t)written);",
        "const uint8_t *r = g_rd.ringMap[slot];",
        "x = g_rd.ringMap[slot][4];",
        "if (g_rd.ringMap[slot][4] == 1) { return; }",
        "h = hash(g_rd.ringMap[slot] + off, n);",
        "if (memcmp(g_rd.ringMap[slot], a, 4) == 0) { }",
    ]
    ok = scan("a.c", good) == []
    for r in reads:
        found = len(scan("a.c", r)) == 1
        ok = ok and found
        print(("found  " if found else "MISSED ") + r)
    print("check_ring_reads: selftest", "passed" if ok else "FAILED: " + str(scan("a.c", good)))
    return 0 if ok else 1


def main():
    if "--selftest" in sys.argv[1:]:
        return selftest()
    if selftest():
        return 1
    files = [p for g in ("*.c", "*.inc", "*.h") for p in (ROOT / "port/render").glob(g)]
    seen = bad = 0
    for p in sorted(files):
        text = p.read_text(encoding="utf-8")
        seen += text.count("ringMap")
        for line, s in scan(p.name, text):
            bad += 1
            print(f"{p.relative_to(ROOT)}:{line}: the upload ring's mapping read: {s[:160]}")
    if not seen:
        print("check_ring_reads: no mention of ringMap: the check is out of date")
        return 1
    print(f"check_ring_reads: {seen} mentions, {bad} reads outside the diagnostics listed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

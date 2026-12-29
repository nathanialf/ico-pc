#!/usr/bin/env python3
"""font_audit.py: every code point the port's text uses is inside the unicode
ranges the embedded font subsets were built with (Arimo's, the Japanese
text's font's for the characters Arimo has none for, the Korean text's
font's for Hangul and the Chinese text's font's for its own table's
ideographs).

Collects the code points of the string literals of port/ui/strings_*.c (the
community translations' tables among them), port/game/subtitles_*.c (their
subtitles, drawn as text) and port/game/model_viewer_table.c, and of the corpus
(port/ui/test/font_corpus/*.txt, '#' lines are provenance), and compares them
with the ranges recorded in port/ui/embed_font.cmake (the "# subset:" line,
Arimo's, the "# subset-ja:" line, Noto Sans JP's subset that
tools/subset_font_ja.py writes, and the "# subset-ko:" line, Noto Sans KR's
subset that tools/subset_font_ko.py writes, and the "# subset-zh:" and
"# subset-zh-cn:" lines for Noto Sans TC and SC (tools/subset_font_zh.py).
All of the tables must be inside the five subsets together.
The check on the font's own cmap
is font_coverage (it asks the embedded font for each code point); this one
runs without a build and names the code points to add to the subset.

Exit 0 when every code point is covered, 1 otherwise, 2 for a bad setup.
"""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

SIMPLE = {"n": 10, "t": 9, "r": 13, "a": 7, "b": 8, "f": 12, "v": 11,
          "\\": 92, "'": 39, '"': 34, "?": 63, "e": 27}


def decode_c_string(body):
    """The bytes of a C string literal's body (escapes resolved), as UTF-8
    text; \\xNN and octal escapes are bytes."""
    out = bytearray()
    i = 0
    while i < len(body):
        c = body[i]
        if c != "\\":
            out += c.encode("utf-8")
            i += 1
            continue
        i += 1
        c = body[i]
        if c in SIMPLE:
            out.append(SIMPLE[c])
            i += 1
        elif c == "x":
            j = i + 1
            while j < len(body) and body[j] in "0123456789abcdefABCDEF":
                j += 1
            out.append(int(body[i + 1:j], 16) & 0xFF)
            i = j
        elif c in "01234567":
            j = i
            while j < len(body) and j < i + 3 and body[j] in "01234567":
                j += 1
            out.append(int(body[i:j], 8) & 0xFF)
            i = j
        elif c in "uU":
            n = 4 if c == "u" else 8
            out += chr(int(body[i + 1:i + 1 + n], 16)).encode("utf-8")
            i += 1 + n
        else:
            raise ValueError("unknown escape \\%s" % c)
    return out.decode("utf-8", errors="replace")


TOKEN = re.compile(r'//[^\n]*|/\*.*?\*/|"((?:[^"\\\n]|\\.)*)"|\'(?:[^\'\\\n]|\\.)+\'|#[^\n]*',
                   re.S)


def literals(path, *, skip_sc_name=False):
    with open(path, encoding="utf-8") as f:
        src = f.read()
    if skip_sc_name:
        # Every menu names Simplified Chinese in its own script. Noto Sans SC
        # supplies this endonym even in locales whose font lacks U+7B80.
        src = re.sub(r'\[UI_STR_LANG_ZH_CN\]\s*=\s*"[^"]*"', '', src)
    for m in TOKEN.finditer(src):
        if m.group(1) is not None:
            yield decode_c_string(m.group(1))


def parse_ranges(text):
    out = set()
    for part in text.replace(" ", "").split(","):
        m = re.fullmatch(r"U\+([0-9A-Fa-f]+)(?:-([0-9A-Fa-f]+))?", part)
        if not m:
            raise ValueError("bad range %r" % part)
        lo = int(m.group(1), 16)
        hi = int(m.group(2), 16) if m.group(2) else lo
        out.update(range(lo, hi + 1))
    return out


# Hangul: the jamo, the compatibility jamo, the extended jamo and the
# syllables. The Korean text's font (tools/subset_font_ko.py) holds the ones
# the port's text uses; the Japanese text's font (tools/subset_font_ja.py)
# none, whatever table they are in (the language names put 한국어 in all).
HANGUL = [(0x1100, 0x11FF), (0x3130, 0x318F), (0xA960, 0xA97F), (0xAC00, 0xD7AF),
          (0xD7B0, 0xD7FF)]


def is_hangul(cp):
    return any(lo <= cp <= hi for lo, hi in HANGUL)


def cmake_ranges(path, key="subset"):
    with open(path, encoding="utf-8") as f:
        lines = [l for l in f if l.startswith("# %s:" % key)]
    if len(lines) != 1:
        raise ValueError("%s: expected one '# %s:' line" % (path, key))
    return lines[0].split(":", 1)[1].strip()


def main():
    cmake = os.path.join(ROOT, "port/ui/embed_font.cmake")
    try:
        ranges = cmake_ranges(cmake)
        covered = (parse_ranges(ranges) | parse_ranges(cmake_ranges(cmake, "subset-ja"))
                   | parse_ranges(cmake_ranges(cmake, "subset-ko"))
                   | parse_ranges(cmake_ranges(cmake, "subset-zh"))
                   | parse_ranges(cmake_ranges(cmake, "subset-zh-cn")))
    except (ValueError, OSError) as e:
        print("font_audit: %s" % e)
        return 2

    where = {}  # code point -> first file

    def add(text, name):
        for ch in text:
            where.setdefault(ord(ch), name)

    files = sorted(glob.glob(os.path.join(ROOT, "port/ui/strings_*.c")))
    files += sorted(glob.glob(os.path.join(ROOT, "port/game/subtitles_*.c")))
    files += [os.path.join(ROOT, "port/game/model_viewer_table.c")]
    for p in files:
        for lit in literals(p):
            add(lit, os.path.relpath(p, ROOT))
    corpus = sorted(glob.glob(os.path.join(ROOT, "port/ui/test/font_corpus/*.txt")))
    if len(corpus) < 9:
        print("font_audit: %d corpus files, expected one per language" % len(corpus))
        return 1
    for p in corpus:
        with open(p, encoding="utf-8") as f:
            for line in f:
                if not line.startswith("#"):
                    add(line.rstrip("\r\n"), os.path.relpath(p, ROOT))

    bad = False
    for cp in sorted(where):
        if cp == 0xFFFD or (cp < 0x20 and cp != 0x0A) or 0x7F <= cp < 0xA0:
            print("font_audit: U+%04X (%s) is a control or a replacement character"
                  % (cp, where[cp]))
            bad = True
        elif cp not in covered and cp != 0x0A:
            print("font_audit: U+%04X %r is not in the subset (first used in %s)"
                  % (cp, chr(cp), where[cp]))
            bad = True
    if bad:
        return 1
    print("font_audit: %d distinct code points, all inside the subset's ranges" % len(where))
    return 0


if __name__ == "__main__":
    sys.exit(main())

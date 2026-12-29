#!/usr/bin/env python3
"""Build or check the Chinese UI faces from the pinned Noto Sans sources.

    tools/subset_font_zh.py [--simplified] [--src FONT] [--check]

The default is Traditional Chinese (zh, Noto Sans TC). --simplified
selects Simplified Chinese (zh-cn, Noto Sans SC). tools/fetch_deps.sh
fetches the variable fonts from google/fonts (SIL OFL 1.1). As for the
other faces, the program embeds only the unhinted weight 400 subsets.

Both cover ASCII, CJK punctuation, fullwidth forms and the button marks,
then their own table and corpus outside Arimo, except Hangul. The SC face
supplies the Simplified Chinese name in all languages. The disc's own
lettering is not part of these fonts.

--check compares the recorded range to the text, with fontTools checks the
committed cmap, and with the source and the pinned fontTools release also
checks the font byte for byte. A skipped comparison is reported.
"""
import argparse

import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import font_audit  # noqa: E402  (the literal reader, the ranges' parser, HANGUL)

CMAKE = os.path.join(ROOT, "port/ui/embed_font.cmake")

BASE_RANGES = [(0x20, 0x7E), (0x3000, 0x303F), (0xFF01, 0xFF5E), (0x25A1, 0x25A1),
               (0x25B3, 0x25B3), (0x25CB, 0x25CB)]
FONTTOOLS_VERSION = "4.63.0"



def wanted(lang):
    arimo = font_audit.parse_ranges(font_audit.cmake_ranges(CMAKE))
    table = os.path.join(ROOT, "port/ui/strings_%s.c" % lang.replace("-", "_"))
    corpus = os.path.join(ROOT, "port/ui/test/font_corpus/%s.txt" % lang)
    texts = list(font_audit.literals(table, skip_sc_name=lang != "zh-cn"))
    with open(corpus, encoding="utf-8") as f:
        texts.extend(line.rstrip("\r\n") for line in f if not line.startswith("#"))
    cps = set()
    for lo, hi in BASE_RANGES:
        cps.update(range(lo, hi + 1))
    for text in texts:
        cps.update(ord(ch) for ch in text
                   if ord(ch) >= 0x20 and ord(ch) not in arimo and not font_audit.is_hangul(ord(ch)))
    return cps


def ranges_text(cps):
    out = []
    cps = sorted(cps)
    i = 0
    while i < len(cps):
        j = i
        while j + 1 < len(cps) and cps[j + 1] == cps[j] + 1:
            j += 1
        out.append("U+%04X" % cps[i] if i == j else "U+%04X-%04X" % (cps[i], cps[j]))
        i = j + 1
    return ",".join(out)


def write_cmake_line(key, text):
    with open(CMAKE, encoding="utf-8") as f:
        src = f.read()
    line = "# %s: %s" % (key, text)
    pat = r"^# %s:.*$" % re.escape(key)
    if re.search(pat, src, re.M):
        src = re.sub(pat, lambda m: line, src, flags=re.M)
    else:
        src = src.replace("\ncmake_policy(", "\n" + line + "\ncmake_policy(", 1)
    with open(CMAKE, "w", encoding="utf-8") as f:
        f.write(src)


def make(src, cps):
    """The subset font (a TTFont) of src for the code points cps."""
    from fontTools import subset
    from fontTools.ttLib import TTFont
    from fontTools.varLib import instancer

    font = TTFont(src, recalcTimestamp=False)
    font = instancer.instantiateVariableFont(font, {"wght": 400})
    font.recalcTimestamp = False
    opts = subset.Options()
    opts.layout_features = []
    opts.hinting = False
    opts.drop_tables += ["GSUB", "GPOS", "GDEF", "BASE", "vhea", "vmtx", "VORG", "DSIG"]
    opts.name_IDs = [0, 1, 2, 3, 4, 5, 6, 13, 14]
    opts.notdef_outline = True
    sub = subset.Subsetter(options=opts)
    sub.populate(unicodes=sorted(cps))
    sub.subset(font)
    return font


def check(src, out, key, text):
    bad = 0
    if font_audit.cmake_ranges(CMAKE, key) != text:
        print("subset_font_zh: FAIL the tables' characters changed: run tools/subset_font_zh.py")
        bad = 1
    else:
        print("subset_font_zh: the recorded subset is the tables' (%d code points)"
              % len(font_audit.parse_ranges(text)))
    try:
        import fontTools
        from fontTools.ttLib import TTFont
    except ImportError:
        print("subset_font_zh: skipped the font's cmap and bytes (no fontTools)")
        return bad
    want = font_audit.parse_ranges(text)
    have = set(TTFont(out).getBestCmap())
    if have != want:
        print("subset_font_zh: FAIL the committed font's cmap is not the recorded code points"
              " (%d missing, %d extra): run tools/subset_font_zh.py"
              % (len(want - have), len(have - want)))
        bad = 1
    else:
        print("subset_font_zh: the committed font's cmap is the recorded code points (%d mapped)"
              % len(have))
    if not os.path.exists(src):
        print("subset_font_zh: skipped the byte comparison (no %s: tools/fetch_deps.sh)"
              % os.path.relpath(src, ROOT))
    elif fontTools.version != FONTTOOLS_VERSION:
        print("subset_font_zh: skipped the byte comparison (fontTools %s, the file was made"
              " with %s)" % (fontTools.version, FONTTOOLS_VERSION))
    else:
        import io

        buf = io.BytesIO()
        make(src, want).save(buf)
        with open(out, "rb") as f:
            same = f.read() == buf.getvalue()
        if not same:
            print("subset_font_zh: FAIL the committed font is not what this tool makes from"
                  " the source: run tools/subset_font_zh.py")
            bad = 1
        else:
            print("subset_font_zh: the committed font is byte for byte this tool's output")
    return bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--simplified", action="store_true")
    ap.add_argument("--src")
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    lang, face = ("zh-cn", "SC") if a.simplified else ("zh", "TC")
    key = "subset-" + lang
    src = a.src or os.path.join(ROOT, "tools/toolchain/deps/noto-sans-%s/NotoSans%s[wght].ttf"
                                % (face.lower(), face))
    out = os.path.join(ROOT, "port/assets/fonts/NotoSans%s-Regular-subset.ttf" % face)
    cps = wanted(lang)
    text = ranges_text(cps)
    if a.check:
        return check(src, out, key, text)
    make(src, cps).save(out)
    write_cmake_line(key, text)
    print("subset_font_zh: %s, %d bytes, %d code points"
          % (os.path.relpath(out, ROOT), os.path.getsize(out), len(cps)))
    return 0


if __name__ == "__main__":
    sys.exit(main())

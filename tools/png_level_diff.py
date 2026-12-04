#!/usr/bin/env python3
"""tools/png_level_diff.py: how far one picture is from another, in levels
(the reduced sheets' A/B: port/render/test/rd_sheet_half_ab.cmake;
port/render/rd_sheet_half.h).

  python3 -I tools/png_level_diff.py A.png B.png

A pixel's difference is its largest channel difference over R, G and B (an
8-bit RGB or RGBA PNG, not interlaced; the alpha is not the picture's).
One line: "png_level_diff: WxH, the largest level difference D, P of M
pixels over 2 levels (S %), Q differ at all"; exit 0, 1 when the sizes
differ, 2 on a usage error.

  python3 -I tools/png_level_diff.py --over N A.png B.png

the same line with pixels over N levels counted instead of 2 (the shadow
composites' A/B prints both: port/render/test/rd_comp_three_ab.cmake).

  python3 -I tools/png_level_diff.py --selftest [sabotage]

checks the measure on three small known pictures held in the script (no
file read or written): identical (0, none over 2), one pixel 3 levels off
in G (3, one over), one pixel exactly 2 off and one 200 off in B (200, one
over: 2 is not over 2).  With sabotage the measure counts a pixel over 1
level instead, which must break the third case: exit 1 (the ctest holds it
to failing).  Standard library only (the PNG reader is
tools/png_dirs_diff.py's)."""
import struct
import sys
import zlib

OVER = 2  # a pixel "over 2 levels" differs by more than this


def load_png(path):
    """(w, h, bpp, rows of bytes) of an 8-bit RGB or RGBA PNG."""
    data = open(path, "rb").read()
    at, idat, w, h, ctype = 8, [], 0, 0, 6
    while at < len(data):
        n, kind = struct.unpack(">I4s", data[at:at + 8])
        chunk = data[at + 8:at + 8 + n]
        if kind == b"IHDR":
            w, h, depth, ctype, _, _, interlace = struct.unpack(">IIBBBBB", chunk[:13])
            if depth != 8 or ctype not in (2, 6) or interlace != 0:
                raise ValueError("%s: not an 8-bit non-interlaced RGB(A) PNG" % path)
        elif kind == b"IDAT":
            idat.append(chunk)
        at += 12 + n
    bpp = 4 if ctype == 6 else 3
    raw = zlib.decompress(b"".join(idat))
    stride = w * bpp
    rows, prev, k = [], bytearray(stride), 0
    for _ in range(h):
        f = raw[k]
        k += 1
        r = bytearray(raw[k:k + stride])
        k += stride
        if f == 1:
            for x in range(bpp, stride):
                r[x] = (r[x] + r[x - bpp]) & 255
        elif f == 2:
            r = bytearray((a + b) & 255 for a, b in zip(r, prev))
        elif f == 3:
            for x in range(stride):
                a = r[x - bpp] if x >= bpp else 0
                r[x] = (r[x] + (a + prev[x]) // 2) & 255
        elif f == 4:
            for x in range(stride):
                a = r[x - bpp] if x >= bpp else 0
                b = prev[x]
                c = prev[x - bpp] if x >= bpp else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                r[x] = (r[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(bytes(r))
        prev = r
    return w, h, bpp, rows


def measure(w, h, ba, ra, bb, rb, over=OVER):
    """(the largest level difference, pixels over `over`, pixels that differ)"""
    big, n_over, n_any = 0, 0, 0
    for y in range(h):
        a, b = ra[y], rb[y]
        if a == b and ba == bb:
            continue
        for x in range(w):
            pa, pb = x * ba, x * bb
            d = max(abs(a[pa + c] - b[pb + c]) for c in range(3))
            if d:
                n_any += 1
                big = d if d > big else big
                n_over += 1 if d > over else 0
    return big, n_over, n_any


def line(w, h, big, n_over, n_any, over=OVER):
    m = w * h
    return ("png_level_diff: %dx%d, the largest level difference %d, %d of %d pixels over %d "
            "levels (%.3f %%), %d differ at all" %
            (w, h, big, n_over, m, over, 100.0 * n_over / m if m else 0.0, n_any))


def selftest(sabotage):
    over = 1 if sabotage else OVER
    base = [bytes([10, 20, 30, 40, 50, 60, 70, 80, 90]), bytes([1, 2, 3, 4, 5, 6, 7, 8, 9])]
    one = [base[0], bytes([1, 2, 3, 4, 8, 6, 7, 8, 9])]                       # G 5 -> 8: 3
    two = [bytes([10, 20, 32, 40, 50, 60, 70, 80, 90]), bytes([1, 2, 3, 4, 5, 6, 7, 8, 209])]
    cases = [("identical", base, (0, 0, 0)), ("one pixel 3 off", one, (3, 1, 1)),
             ("2 off and 200 off", two, (200, 1, 2))]
    bad = 0
    for name, rows, want in cases:
        got = measure(3, 2, 3, base, 3, rows, over)
        ok = got == want
        bad += 0 if ok else 1
        print("png_level_diff selftest: %s: largest %d, %d over %d, %d differ: %s" %
              (name, got[0], got[1], OVER, got[2], "as expected" if ok else
               "expected %d, %d, %d%s" % (want + (", sabotage" if sabotage else "",))))
    return 1 if bad else 0


def main(argv):
    if len(argv) >= 2 and argv[1] == "--selftest":
        return selftest(len(argv) > 2 and argv[2] == "sabotage")
    over = OVER
    if len(argv) == 5 and argv[1] == "--over" and argv[2].isdigit():
        over = int(argv[2])
        argv = argv[:1] + argv[3:]
    if len(argv) != 3:
        sys.stderr.write(__doc__)
        return 2
    wa, ha, ba, ra = load_png(argv[1])
    wb, hb, bb, rb = load_png(argv[2])
    if (wa, ha) != (wb, hb):
        print("png_level_diff: the sizes differ: %dx%d and %dx%d" % (wa, ha, wb, hb))
        return 1
    big, n_over, n_any = measure(wa, ha, ba, ra, bb, rb, over)
    print(line(wa, ha, big, n_over, n_any, over))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

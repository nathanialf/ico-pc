#!/usr/bin/env python3
"""tools/png_dirs_diff.py: two folders of PNGs compared pixel by pixel (the
plain path's draw against the record path's: port/render/test/
rd_plain_draw_ab.cmake).

  python3 -I tools/png_dirs_diff.py A B

For every PNG name in either folder: the pixels that differ between A's and
B's (any channel), the first of them in row order (x, y) with both values,
and the largest channel difference; a name in one folder alone or a size
change is a difference.  One line an image that differs ("NAME: N of M
pixels differ, the first at (x, y): A rr gg bb [aa], B ..., the largest
channel difference D"), then a total line ("png_dirs_diff: K images, I
identical, J differ, P pixels differ"); exit 0 when every image is the same
pixel for pixel, 1 otherwise, 2 on a usage error.  Standard library only
(the PNG reader is tools/band_seam.py's: 8-bit RGB or RGBA, not
interlaced)."""
import os
import struct
import sys
import zlib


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


def compare(pa, pb):
    """(differing pixels, total, the first's text, the largest channel
    difference), or a reason string"""
    wa, ha, ba, ra = load_png(pa)
    wb, hb, bb, rb = load_png(pb)
    if (wa, ha) != (wb, hb):
        return "the sizes differ: %dx%d and %dx%d" % (wa, ha, wb, hb)
    n, first, big = 0, "", 0
    for y in range(ha):
        a, b = ra[y], rb[y]
        if a == b and ba == bb:
            continue
        for x in range(wa):
            ca = a[x * ba:x * ba + ba]
            cb = b[x * bb:x * bb + bb]
            ka = ca[:3] + (ca[3:4] if ba == 4 else b"\xff")
            kb = cb[:3] + (cb[3:4] if bb == 4 else b"\xff")
            if ka != kb:
                n += 1
                big = max(big, max(abs(p - q) for p, q in zip(ka, kb)))
                if not first:
                    first = "(%d, %d): A %s, B %s" % (x, y, " ".join("%02x" % v for v in ka),
                                                    " ".join("%02x" % v for v in kb))
    return n, wa * ha, first, big


def main(argv):
    if len(argv) != 3 or not os.path.isdir(argv[1]) or not os.path.isdir(argv[2]):
        print(__doc__)
        return 2
    da, db = argv[1], argv[2]
    names = sorted(set(f for f in os.listdir(da) if f.endswith(".png")) |
                   set(f for f in os.listdir(db) if f.endswith(".png")))
    same = differ = pixels = 0
    for name in names:
        pa, pb = os.path.join(da, name), os.path.join(db, name)
        if not os.path.exists(pa) or not os.path.exists(pb):
            print("%s: in %s alone" % (name, "A" if os.path.exists(pa) else "B"))
            differ += 1
            continue
        r = compare(pa, pb)
        if isinstance(r, str):
            print("%s: %s" % (name, r))
            differ += 1
            continue
        n, total, first, big = r
        if n == 0:
            same += 1
            continue
        differ += 1
        pixels += n
        print("%s: %d of %d pixels differ, the first at %s, the largest channel difference %d" %
              (name, n, total, first, big))
    print("png_dirs_diff: %d images, %d identical, %d differ, %d pixels differ" %
          (len(names), same, differ, pixels))
    return 0 if differ == 0 else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))

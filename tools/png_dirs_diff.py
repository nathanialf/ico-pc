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
interlaced).

  python3 -I tools/png_dirs_diff.py --gate LEVELS WIDE_PPM WIDE_MIN ANY_PPM [SHOWN_WIDE] A B

holds each image pair to a "looks the same" gate instead (the native
draw's, port/render/rd_native.h RD_NATIVE_GATE_*; port/render/test/
rd_native_ab.cmake).  A pixel's difference is its largest channel
difference (R, G, B and A, an RGB image's A 255); a pixel beyond LEVELS is
wide.  An image holds when its wide pixels are at most WIDE_PPM parts a
million of its pixels or WIDE_MIN, whichever is more, no 2 x 2 block of pixels is wide (no wide run is
more than one pixel across either way), and its differing pixels are at
most ANY_PPM a million.  One line an image ("NAME: gate holds:
P of M pixels differ (S ppm), the largest channel difference D, W wide (X
ppm), no 2 x 2 wide block" or "NAME: gate fails (REASONS): ..." with the
first wide pixel's place and both values), then "png_dirs_diff: gate L
levels, W ppm wide, A ppm any: K images, I identical, J within the gate, F
fail it, P pixels differ, the largest channel difference D, the most wide
pixels in an image N (X ppm)"; exit 0 when every image holds, 1
otherwise.  The shown targets (DISPLAY, PRESENT and SCENE, the presented
picture's source: SHOWN below) are held to SHOWN_WIDE wide pixels at most
(default 0: no pixel beyond LEVELS), the work targets (every other image:
the shadow counts, the aura, the work buffers) to the rule above; each
image's line names its class ("shown" or "work"), and the last line adds
each class's images, differing pixels, largest difference and wide
pixels ("| shown: K images, P pixels differ, the largest channel
difference D, W wide | work: ...")."""
import os
import struct
# the targets the player sees (DISPLAY, the presented picture) and their
# source (SCENE), by the file's stem
SHOWN = ("DISPLAY", "PRESENT", "SCENE")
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


def gate_compare(pa, pb, levels):
    """(differing pixels, total, largest difference, wide pixels, whether a
    2 x 2 block is wide, the first wide pixel's text), or a reason string"""
    wa, ha, ba, ra = load_png(pa)
    wb, hb, bb, rb = load_png(pb)
    if (wa, ha) != (wb, hb):
        return "the sizes differ: %dx%d and %dx%d" % (wa, ha, wb, hb)
    n, big, wide, first = 0, 0, 0, ""
    prev = set()  # the wide columns of the row above
    block = False
    for y in range(ha):
        a, b = ra[y], rb[y]
        cur = set()
        if a != b or ba != bb:
            for x in range(wa):
                ca = a[x * ba:x * ba + ba]
                cb = b[x * bb:x * bb + bb]
                ka = ca[:3] + (ca[3:4] if ba == 4 else b"\xff")
                kb = cb[:3] + (cb[3:4] if bb == 4 else b"\xff")
                if ka == kb:
                    continue
                n += 1
                d = max(abs(p - q) for p, q in zip(ka, kb))
                big = max(big, d)
                if d > levels:
                    wide += 1
                    cur.add(x)
                    if not first:
                        first = "(%d, %d): A %s, B %s" % (
                            x, y, " ".join("%02x" % v for v in ka),
                            " ".join("%02x" % v for v in kb))
        for x in cur:
            if x + 1 in cur and x in prev and x + 1 in prev:
                block = True
        prev = cur
    return n, wa * ha, big, wide, block, first


def gate_main(levels, wide_ppm, wide_min, any_ppm, shown_wide, da, db):
    names = sorted(set(f for f in os.listdir(da) if f.endswith(".png")) |
                   set(f for f in os.listdir(db) if f.endswith(".png")))
    same = held = failed = pixels = big = most = 0
    most_ppm = 0.0
    # per class: images, differing pixels, largest difference, wide pixels
    cls = {"shown": [0, 0, 0, 0], "work": [0, 0, 0, 0]}
    for name in names:
        kind = "shown" if os.path.splitext(name)[0] in SHOWN else "work"
        cls[kind][0] += 1
        pa, pb = os.path.join(da, name), os.path.join(db, name)
        if not os.path.exists(pa) or not os.path.exists(pb):
            print("%s: gate fails (in %s alone)" % (name, "A" if os.path.exists(pa) else "B"))
            failed += 1
            continue
        r = gate_compare(pa, pb, levels)
        if isinstance(r, str):
            print("%s: gate fails (%s)" % (name, r))
            failed += 1
            continue
        n, total, d, wide, block, first = r
        cls[kind][1] += n
        cls[kind][2] = max(cls[kind][2], d)
        cls[kind][3] += wide
        if n == 0:
            same += 1
            print("%s (%s): gate holds: 0 of %d pixels differ (0 ppm), the largest channel "
                  "difference 0, 0 wide (0 ppm), no 2 x 2 wide block" % (name, kind, total))
            continue
        pixels += n
        big = max(big, d)
        share = 1e6 * n / total
        wshare = 1e6 * wide / total
        if wide > most:
            most, most_ppm = wide, wshare
        why = []
        if kind == "shown" and wide > shown_wide:
            why.append("%d wide pixels in a shown target, over %d" % (wide, shown_wide))
        elif kind == "work" and wide * 1000000 > wide_ppm * total and wide > wide_min:
            why.append("%d wide pixels over %d ppm and %d" % (wide, wide_ppm, wide_min))
        if block:
            why.append("a 2 x 2 block of wide pixels")
        if n * 1000000 > any_ppm * total:
            why.append("%d differing pixels over %d ppm" % (n, any_ppm))
        text = ("%d of %d pixels differ (%.0f ppm), the largest channel difference %d, %d wide "
                "(%.0f ppm)%s" % (n, total, share, d, wide, wshare,
                                  ", the first at " + first if first else ""))
        if why:
            failed += 1
            print("%s (%s): gate fails (%s): %s" % (name, kind, "; ".join(why), text))
        else:
            held += 1
            print("%s (%s): gate holds: %s, no 2 x 2 wide block" % (name, kind, text))
    classes = " ".join(
        "| %s: %d images, %d pixels differ, the largest channel difference %d, %d wide" %
        (k, cls[k][0], cls[k][1], cls[k][2], cls[k][3]) for k in ("shown", "work"))
    print("png_dirs_diff: gate %d levels, %d ppm or %d wide, %d ppm any, %d wide in a shown target: "
          "%d images, %d identical, %d within the gate, %d fail it, %d pixels differ, the largest "
          "channel difference %d, the most wide pixels in an image %d (%.0f ppm) %s" %
          (levels, wide_ppm, wide_min, any_ppm, shown_wide, len(names), same, held, failed, pixels,
           big, most, most_ppm, classes))
    return 0 if failed == 0 else 1


def main(argv):
    if len(argv) in (8, 9) and argv[1] == "--gate":
        try:
            nums = [int(v) for v in argv[2:len(argv) - 2]]
        except ValueError:
            print(__doc__)
            return 2
        levels, wide_ppm, wide_min, any_ppm = nums[:4]
        shown_wide = nums[4] if len(nums) == 5 else 0
        da, db = argv[-2], argv[-1]
        if not os.path.isdir(da) or not os.path.isdir(db) or min(nums) < 0:
            print(__doc__)
            return 2
        return gate_main(levels, wide_ppm, wide_min, any_ppm, shown_wide, da, db)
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

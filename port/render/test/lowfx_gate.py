"""port/render/test/lowfx_gate.py: the low effects' gate over two PNGs (the
rule of port/render/rd_lowfx_gate.c, rd_lowfx.h; rd_lowfx_shadow_ab.cmake).

    python3 -I lowfx_gate.py --rule RX RY NEAR REL DARK LEVELS ANYPPM MOVED REF.png LOW.png [BASE.png]
    python3 -I lowfx_gate.py --shadow HEADER SX SY REF.png LOW.png BASE.png
    python3 -I lowfx_gate.py --selftest

REF is the reference (the shadow levels at the scene's scale), LOW the low
picture (at the PS2's sizes), BASE the picture without the shadow's
composites; each pixel's change is BASE less the picture (without BASE the
pictures themselves are compared, and the darkness is not judged), RGB only.
A pixel whose two pictures differ by more than its tolerance (NEAR levels
plus REL % of the larger of its two changes, with a base) must find within
RX x RY texels a pixel of the other picture whose change is within that
tolerance of its own, both ways ("moved" counts those that do not, and at
most MOVED texels may); with a base the low picture's summed change is
within 1 +- DARK % of the reference's; the largest channel difference at
most LEVELS, the differing pixels at most ANYPPM a million.  Prints one line,

    lowfx_gate: W x H: P of M pixels differ (S ppm), the largest by D levels, K beyond their tolerance, N moved beyond the reach (RX x RY texels, at most MOVED)[, the first at (x,y)][, darkness Q (L against R levels)]: holds|fails

and exits 0 when the gate holds, 1 when it fails, 2 when the files cannot be
read or differ in size.  --shadow takes the shadow path's rule from its
header (port/render/rd_lowfx.h: the RD_LOWFX_SHADOW_* numbers, the reach
ceil(REACH_GS x the scale) texels on each axis and MOVED floor(MOVED_GS2 x
SX x SY) texels as rd_lowfx_shadow_rule computes them) at a scene of SX x SY
texels a GS pixel.  --selftest runs rd_lowfx_test's cases (the same
pictures, built in whole numbers) and exits 0 when every verdict is that
test's.  Standard library only; run it with python3 -I.
"""
import math
import struct
import sys
import zlib


def load(path):
    """(w, h, bytes per pixel, rows of bytes) of an 8-bit RGB or RGBA PNG"""
    data = open(path, "rb").read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("%s: not a PNG" % path)
    at, idat, w, h, ctype = 8, [], 0, 0, 6
    while at + 8 <= len(data):
        n, kind = struct.unpack(">I4s", data[at:at + 8])
        chunk = data[at + 8:at + 8 + n]
        if kind == b"IHDR":
            w, h, depth, ctype = struct.unpack(">IIBB", chunk[:10])
            if depth != 8 or ctype not in (2, 6) or chunk[12] != 0:
                raise ValueError("%s: not an 8-bit RGB(A) PNG without interlace" % path)
        elif kind == b"IDAT":
            idat.append(chunk)
        elif kind == b"IEND":
            break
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
                pr = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
                r[x] = (r[x] + pr) & 255
        rows.append(r)
        prev = r
    return w, h, bpp, rows


class Pics:
    """the rows of the reference, the low picture and the base (or a flat
    base colour, or none), bpp bytes a pixel"""

    def __init__(self, w, h, bpp, ref, low, base=None, flat=None):
        self.w, self.h, self.bpp = w, h, bpp
        self.ref, self.low, self.base = ref, low, base
        self.flat = None if base is not None else flat

    def change(self, rows, x, y):
        i = x * self.bpp
        q = rows[y]
        if self.base is not None:
            b = self.base[y]
            return (b[i] - q[i], b[i + 1] - q[i + 1], b[i + 2] - q[i + 2])
        if self.flat is not None:
            f = self.flat
            return (f[0] - q[i], f[1] - q[i + 1], f[2] - q[i + 2])
        return (q[i], q[i + 1], q[i + 2])

    def based(self):
        return self.base is not None or self.flat is not None


def near3(a, b, tol):
    return abs(a[0] - b[0]) <= tol and abs(a[1] - b[1]) <= tol and abs(a[2] - b[2]) <= tol


def found(p, rows, x, y, rx, ry, want, tol):
    """a pixel of rows within (rx, ry) of (x, y), itself excluded, whose
    change is within tol of want: ring by ring outwards"""
    for k in range(1, max(rx, ry) + 1):
        for dy in range(-k, k + 1):
            if abs(dy) > ry:
                continue
            yy = y + dy
            if yy < 0 or yy >= p.h:
                continue
            edge = dy == -k or dy == k
            lim = min(k, rx)
            if edge:
                xs = range(-lim, lim + 1)
            else:
                xs = [d for d in (-k, k) if abs(d) <= rx]
            for dx in xs:
                xx = x + dx
                if xx < 0 or xx >= p.w:
                    continue
                if near3(p.change(rows, xx, yy), want, tol):
                    return True
    return False


def gate(p, rule):
    """rule: (rx, ry, near, rel, dark, levels, anyPpm, moved) -> a dict of the counts"""
    rx, ry, nearl, rel, darkp, levels, anyppm, movedmax = rule
    w, h, bpp = p.w, p.h, p.bpp
    g = dict(pixels=w * h, differ=0, searched=0, moved=0, largest=0, first=None,
             darkRef=0, darkLow=0, based=p.based())
    for y in range(h):
        ra, la = p.ref[y], p.low[y]
        if g["based"]:
            def rgb(r):
                return sum(r[0::bpp]) + sum(r[1::bpp]) + sum(r[2::bpp])
            if p.base is not None:
                bs = rgb(p.base[y])
            else:
                bs = (p.flat[0] + p.flat[1] + p.flat[2]) * w
            g["darkRef"] += bs - rgb(ra)
            g["darkLow"] += bs - rgb(la)
        if ra == la:
            continue
        for x in range(w):
            i = x * bpp
            d = max(abs(ra[i] - la[i]), abs(ra[i + 1] - la[i + 1]), abs(ra[i + 2] - la[i + 2]))
            if d == 0:
                continue
            g["differ"] += 1
            g["largest"] = max(g["largest"], d)
            cr = p.change(p.ref, x, y)
            cl = p.change(p.low, x, y)
            big = max(max(abs(v) for v in cr), max(abs(v) for v in cl))
            tol = nearl + (big * rel // 100 if g["based"] else 0)
            if d <= tol:
                continue
            g["searched"] += 1
            a = found(p, p.low, x, y, rx, ry, cr, tol)
            b = a and found(p, p.ref, x, y, rx, ry, cl, tol)
            if not (a and b):
                if not g["moved"]:
                    g["first"] = (x, y)
                g["moved"] += 1
    dark_ok = True
    if g["based"]:
        ref1 = max(abs(g["darkRef"]), 1.0)
        dark_ok = abs(g["darkLow"] - g["darkRef"]) <= darkp / 100.0 * ref1
    g["holds"] = (g["moved"] <= movedmax and g["largest"] <= levels and
                  g["differ"] * 1000000 <= anyppm * g["pixels"] and dark_ok)
    return g


def words(g, rule):
    ppm = g["differ"] * 1.0e6 / g["pixels"] if g["pixels"] else 0.0
    first = ", the first at (%d,%d)" % g["first"] if g["moved"] else ""
    dark = ""
    if g["based"]:
        ratio = g["darkLow"] / g["darkRef"] if g["darkRef"] != 0 else 0.0
        dark = ", darkness %.4f (%.0f against %.0f levels)" % (ratio, g["darkLow"], g["darkRef"])
    return ("%d of %d pixels differ (%.0f ppm), the largest by %d levels, %d beyond their "
            "tolerance, %d moved beyond the reach (%d x %d texels, at most %d)%s%s"
            % (g["differ"], g["pixels"], ppm, g["largest"], g["searched"], g["moved"], rule[0],
               rule[1], rule[7], first, dark))


# ------------------------------------------------------------ the selftest
W, H, BASE = 96, 64, 160


def ramp(x, e, w, d):
    t = 2 * x + 1 - 2 * e
    t = 0 if t < 0 else (2 * w if t > 2 * w else t)
    return (d * t + w) // (2 * w)


def paint(e, w, d, b0=-1, bd=0, spot=False, speck=False):
    rows = []
    for y in range(H):
        r = bytearray(W * 4)
        for x in range(W):
            dk = ramp(x, e, w, d) if d > 0 else 0
            if 0 <= b0 <= x < b0 + 4:
                dk = bd
            if speck and x == SPECK_X and y in SPECK_Y:
                dk = SPECK_DEPTH
            v = max(BASE - dk, 0)
            r[x * 4:x * 4 + 4] = bytes((v, v, v, 255))
        if spot and y == 30:
            r[20 * 4:20 * 4 + 3] = b"\x00\x00\x00"
        rows.append(r)
    return rows


# the speck: two texels deep in the shadow (its change 80) at a change of
# 140, beyond their tolerance (60 > 6 + 35 % of 140) and matched nowhere
# within the reach (the reference's darkest is 80): two moved texels
SPECK_X, SPECK_Y, SPECK_DEPTH = 60, (30, 31), 140

# rd_lowfx_test.c kCases: name, low (e, w, d, bar, bar depth), plain, spot,
# anyPpm (0 the rule's), holds, moved (1 some, 0 none), speck, the moved
# texels allowed (the test rule's 0 unless given)
CASES = [
    ("same", (40, 10, 80, -1, 0), 0, 0, 0, 1, 0, 0, 0),
    ("shift 4", (44, 10, 80, -1, 0), 0, 0, 0, 1, 0, 0, 0),
    ("shift 14", (54, 10, 80, -1, 0), 0, 0, 0, 0, 1, 0, 0),
    ("width", (40, 16, 80, -1, 0), 0, 0, 0, 1, 0, 0, 0),
    ("missing", (40, 10, 0, -1, 0), 0, 0, 0, 0, 1, 0, 0),
    ("bar 30", (40, 10, 80, 70, 56), 0, 0, 0, 1, 0, 0, 0),
    ("bar 75", (40, 10, 80, 70, 20), 0, 0, 0, 0, 1, 0, 0),
    ("darkness 12", (40, 10, 70, -1, 0), 0, 0, 0, 0, 0, 0, 0),
    ("plain shift 4", (44, 10, 80, -1, 0), 1, 0, 0, 1, 0, 0, 0),
    ("plain shift 14", (54, 10, 80, -1, 0), 1, 0, 0, 0, 1, 0, 0),
    ("spot", (40, 10, 80, -1, 0), 0, 1, 0, 0, 1, 0, 0),
    ("share", (44, 10, 80, -1, 0), 0, 0, 100000, 0, 0, 0, 0),
    ("speck", (40, 10, 80, -1, 0), 0, 0, 0, 0, 1, 1, 0),
    ("speck 1 allowed", (40, 10, 80, -1, 0), 0, 0, 0, 0, 1, 1, 1),
    ("speck 2 allowed", (40, 10, 80, -1, 0), 0, 0, 0, 1, 1, 1, 2),
    ("shift 14 64 allowed", (54, 10, 80, -1, 0), 0, 0, 0, 0, 1, 0, 64),
]


def selftest():
    ref = paint(40, 10, 80)
    bad = 0
    for name, (e, w, d, b0, bd), plain, spot, anyppm, holds, moved, speck, movedmax in CASES:
        low = paint(e, w, d, b0, bd, bool(spot), bool(speck))
        rule = (8, 8, 6, 35, 10, 128, anyppm or 1000000, movedmax)
        p = Pics(W, H, 4, ref, low, None, None if plain else (BASE, BASE, BASE))
        g = gate(p, rule)
        ok = g["holds"] == bool(holds) and (g["moved"] != 0) == bool(moved)
        if speck and g["moved"] != 2:
            ok = False
        print("  %-19s %s: %s%s" % (name, "holds" if g["holds"] else "fails", words(g, rule),
                                     "" if ok else "  <- WRONG"))
        bad += 0 if ok else 1
    print("lowfx_gate: selftest %s" % ("ok" if bad == 0 else "%d cases wrong" % bad))
    return 0 if bad == 0 else 1


def header_rule(path, sx, sy):
    """rd_lowfx_shadow_rule's numbers from the header at a scene of sx x sy"""
    want = ("REACH_GS", "NEAR", "REL_PCT", "DARK_PCT", "LEVELS", "ANY_PPM", "MOVED_GS2")
    got = {}
    for line in open(path, encoding="utf-8"):
        f = line.split()
        if len(f) >= 3 and f[0] == "#define" and f[1].startswith("RD_LOWFX_SHADOW_"):
            key = f[1][len("RD_LOWFX_SHADOW_"):]
            if key in want:
                got[key] = int(f[2].rstrip("uU"))
    missing = [k for k in want if k not in got]
    if missing:
        raise ValueError("%s: no RD_LOWFX_SHADOW_%s" % (path, missing[0]))

    def reach(s):
        # rd_lowfx_gate.c reachOf, in single precision there: a scale printed
        # to four digits lands on the same whole number
        t = float(got["REACH_GS"]) * (s if s > 1.0 else 1.0)
        c = math.ceil(t - 1.0e-4)
        return 1 if c < 1 else int(c)
    def area(x, y):
        # rd_lowfx_gate.c movedOf: floor(MOVED_GS2 x SX x SY) texels, each
        # scale at least 1 (the same single-precision guard as the reach)
        a = float(got["MOVED_GS2"]) * (x if x > 1.0 else 1.0) * (y if y > 1.0 else 1.0)
        return int(math.floor(a + 1.0e-4))
    return (reach(sx), reach(sy), got["NEAR"], got["REL_PCT"], got["DARK_PCT"], got["LEVELS"],
            got["ANY_PPM"], area(sx, sy))


def main(argv):
    args = argv[1:]
    if args == ["--selftest"]:
        return selftest()
    if len(args) == 7 and args[0] == "--shadow":
        try:
            rule = header_rule(args[1], float(args[2]), float(args[3]))
        except (OSError, ValueError) as e:
            print("lowfx_gate: %s" % e)
            return 2
        args = ["--rule"] + [str(v) for v in rule] + args[4:]
    if len(args) not in (11, 12) or args[0] != "--rule":
        print(__doc__)
        return 2
    try:
        rule = tuple(int(v) for v in args[1:9])
    except ValueError:
        print(__doc__)
        return 2
    try:
        pics = [load(f) for f in args[9:]]
    except (OSError, ValueError, zlib.error) as e:
        print("lowfx_gate: %s" % e)
        return 2
    w, h, bpp = pics[0][0], pics[0][1], pics[0][2]
    for o in pics[1:]:
        if o[0] != w or o[1] != h or o[2] != bpp:
            print("lowfx_gate: the sizes or formats differ")
            return 2
    base = pics[2][3] if len(pics) == 3 else None
    g = gate(Pics(w, h, bpp, pics[0][3], pics[1][3], base, None), rule)
    print("lowfx_gate: %d x %d: %s: %s" % (w, h, words(g, rule), "holds" if g["holds"] else "fails"))
    return 0 if g["holds"] else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))

#!/usr/bin/env python3
"""tools/crack_end_ab.py: the picture with the crack fill at the end against today's
(port/render/test/rd_crack_end_ab.cmake; port/render/rd_crack_end.h).

  python3 -I tools/crack_end_ab.py TODAY.png END.png NOFILL.png

TODAY the presented picture with the fill at its place after lists 4-6,
END with the fill made in the present fold's read of SCENE, NOFILL with no
crack fill at all (the replay tool's --no-crack-fill).  A pixel's difference
is its largest channel difference over R, G and B.  One line:

  crack_end_ab: WxH, today filled T, the end fill left U unfilled, D over 2
  levels from today (largest L; box x0,y0-x1,y1; grid G), first at (x, y) ...

T: pixels where TODAY differs from NOFILL (the cracks today's fill changed,
as presented); U: of those, the pixels where END equals NOFILL (a crack
the end fill did not change); D: pixels where END differs from TODAY by
more than 2 levels, with their bounding box, their count in each cell of a
4 x 4 grid over the picture (rows top to bottom, '/' between rows) and the
first eight.  Exit 0, 1 when the sizes differ, 2 on a usage error.

  python3 -I tools/crack_end_ab.py --selftest [sabotage]

checks the measure on small pictures held in the script (one crack filled
both ways, one crack the end fill leaves, one pixel 3 levels off): T 2,
U 1, D 2.  With sabotage the measure counts over 3 levels instead, which
must break it: exit 1.  Standard library only (the PNG reader is
tools/png_level_diff.py's)."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from png_level_diff import load_png  # noqa: E402

OVER = 2


def diff(a, b, pa, pb):
    return max(abs(a[pa + c] - b[pb + c]) for c in range(3))


def measure(w, h, today, late, nofill, over=OVER):
    (bt, rt), (bl, rl), (bn, rn) = today, late, nofill
    filled = unfilled = n_over = big = 0
    box = [w, h, -1, -1]
    grid = [0] * 16
    first = []
    for y in range(h):
        t, lt, n = rt[y], rl[y], rn[y]
        for x in range(w):
            pt, pl, pn = x * bt, x * bl, x * bn
            if diff(t, n, pt, pn):
                filled += 1
                if not diff(lt, n, pl, pn):
                    unfilled += 1
            d = diff(t, lt, pt, pl)
            if d > over:
                n_over += 1
                big = max(big, d)
                box = [min(box[0], x), min(box[1], y), max(box[2], x), max(box[3], y)]
                grid[(y * 4 // h) * 4 + x * 4 // w] += 1
                if len(first) < 8:
                    first.append("(%d, %d)" % (x, y))
    return filled, unfilled, n_over, big, box, grid, first


def line(w, h, r, over=OVER):
    filled, unfilled, n_over, big, box, grid, first = r
    g = "/".join(" ".join(str(v) for v in grid[k * 4:k * 4 + 4]) for k in range(4))
    where = "box %d,%d-%d,%d; grid %s; first at %s" % (box[0], box[1], box[2], box[3], g,
                                                       ", ".join(first)) if n_over else "none"
    return ("crack_end_ab: %dx%d, today filled %d, the end fill left %d unfilled, %d over %d levels "
            "from today (largest %d; %s)" % (w, h, filled, unfilled, n_over, over, big, where))


def selftest(sabotage):
    w, h = 4, 2
    base = [bytes([10, 20, 30] * w), bytes([40, 50, 60] * w)]

    def put(rows, x, y, rgb):
        r = bytearray(rows[y])
        r[x * 3:x * 3 + 3] = bytes(rgb)
        rows = list(rows)
        rows[y] = bytes(r)
        return rows

    nofill = put(put(base, 1, 0, (200, 200, 200)), 2, 1, (0, 0, 0))
    today = put(put(base, 1, 0, (10, 20, 30)), 2, 1, (40, 50, 60))
    late = put(put(today, 2, 1, (0, 0, 0)), 3, 1, (40, 53, 60))
    over = OVER + 1 if sabotage else OVER
    r = measure(w, h, (3, today), (3, late), (3, nofill), over)
    ok = r[0] == 2 and r[1] == 1 and r[2] == 2
    print("crack_end_ab: self-test %s%s: %s" % ("passed" if ok else "failed", " (sabotage)"
                                                 if sabotage else "", line(w, h, r, over)))
    return 0 if ok else 1


def main(argv):
    if len(argv) >= 2 and argv[1] == "--selftest":
        return selftest(len(argv) > 2 and argv[2] == "sabotage")
    if len(argv) != 4:
        print(__doc__)
        return 2
    wt, ht, bt, rt = load_png(argv[1])
    wl, hl, bl, rl = load_png(argv[2])
    wn, hn, bn, rn = load_png(argv[3])
    if (wt, ht) != (wl, hl) or (wt, ht) != (wn, hn):
        print("crack_end_ab: the sizes differ (%dx%d, %dx%d, %dx%d)" % (wt, ht, wl, hl, wn, hn))
        return 1
    print(line(wt, ht, measure(wt, ht, (bt, rt), (bl, rl), (bn, rn))))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

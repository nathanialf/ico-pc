#!/usr/bin/env python3
"""tools/png_flip.py: how visible the difference between two pictures is to a
person, by FLIP (docs/port/PICTURE_GATE.md).

FLIP is the difference evaluator of Andersson, Nilsson, Akenine-Moller,
Oskarsson, Astrom and Fairchild, "FLIP: A Difference Evaluator for
Alternating Images", Proceedings of the ACM on Computer Graphics and
Interactive Techniques 3(2), 2020.  This file is the paper's LDR-FLIP
written in the repository's own code (no code of NVIDIA's reference is
copied; its constants are the paper's, checked against the reference's
PyTorch file src/pytorch/flip_loss.py, BSD-3-Clause, NVlabs/flip on GitHub).
Per pixel a value from 0 (no difference a person sees) to 1 (the largest),
for an observer at a given number of pixels per degree of visual angle:

  1. both pictures (8-bit sRGB) into YCxCz, the linearised CIELAB;
  2. colour: each of Y, Cx, Cz filtered by its contrast sensitivity
     function (a Gaussian, or for Cz the sum of two, at the viewing
     distance), back to linear RGB clamped to [0, 1], into CIELAB, the Hunt
     adjustment (a and b times L / 100), the HyAB distance (|dL| plus the
     length of (da, db)) to the power 0.7, mapped to [0, 1] by the paper's
     redistribution (0.95 at 0.4 of the largest distance, the HyAB of
     linear green and linear blue);
  3. features: the luminance's edges (a Gaussian's first derivative) and
     points (its second) at a width of 0.082 degrees, each kernel's positive
     and negative weights normalised to 1 and -1; the larger of the
     differences of the two pictures' edge and point strengths, over
     sqrt(2), to the power 0.5;
  4. FLIP = colour ^ (1 - features).
Edges of the picture: the nearest pixel repeated (the reference's
padding).  The filters are separable and run one axis at a time.

  python3 -I tools/png_flip.py A.png B.png [--ppd F | --ppi N --distance-cm D]
        [--crop X,Y,W,H] [--step N] [--over T] [--map OUT.png] [--engine E] [--json]

One line: "png_flip: WxH (...) at P pixels a degree (python|numpy): mean M,
weighted median WM, 99th percentile Q, max X; K of N pixels (S %) over T".
The default viewing condition is the Pixel 4 XL's, 537 pixels an inch at
30 cm (PPD_PHONE, about 110.7 pixels a degree).  --crop takes a rectangle of
both pictures (the filters still read past its edges, within the picture);
--step N measures every Nth pixel across and down (the statistics of a
grid: the pixels measured are each exact, the others not measured).
--map writes the measured pixels' FLIP as an 8-bit grey PNG (0 black, 1
white; one pixel a measured pixel).  The weighted median is the FLIP value
below which half of the summed FLIP lies (the error weighted by itself);
the 99th percentile the nearest-rank one.  --over (default OVER, 0.1) is the
threshold of the count, a reporting choice: the gate's own ceiling is the
calibration's (PICTURE_GATE.md).  Exit 0, 1 when the sizes differ, 2 on a
usage error.

  python3 -I tools/png_flip.py --ppi 537 --distance-cm 30

prints the pixels a degree for that screen and distance and exits
(ppd = distance / (2.54 / ppi) * pi / 180).

The engines: python (the standard library alone) and numpy (the same
arithmetic on arrays, in bands of rows); auto (the default) takes numpy when
it imports.  The two agree within TOLERANCE (1e-9 a pixel: both compute in
double precision, only the order of the sums differs).  Time, measured on
the build host on a 3042x1440 pair: the python engine 171 s at --step 1,
70 s at --step 2, 32 s at --step 4; numpy 25 s at --step 1.

  python3 -I tools/png_flip.py --selftest [sabotage]

the measure on pictures built in memory (no file read or written): two
identical pictures give 0 everywhere; uniform pictures (one colour each)
give the colour term alone (a uniform picture has no edge or point, so the
feature term is 0) whose value follows from the paper's formulas by hand
(HAND below: black against white, grey 128 against grey 132); a picture
with a step against a uniform one gives a feature term above 0 at the step
and 0 far from it; the two engines agree where numpy imports.  With sabotage
the feature exponent's base is not divided by sqrt(2), which must move the
step case: exit 1 (the ctest holds it to failing).
"""
import json
import math
import os
import struct
import sys
import zlib
from operator import mul

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from png_level_diff import load_png  # noqa: E402  (the repo's PNG reader)

# the viewing condition by default: the Pixel 4 XL, 537 pixels an inch, at 30 cm
PHONE_PPI = 537.0
PHONE_CM = 30.0
OVER = 0.1           # --over's default: a reporting threshold, not the gate
TOLERANCE = 1e-9     # the python and numpy engines' largest difference a pixel
BAND = 64            # the numpy engine's rows of output a band

# the paper's constants
QC, QF, PC, PT = 0.7, 0.5, 0.4, 0.95
# the contrast sensitivity functions: (a1, b1, a2, b2) of Y, Cx, Cz
CSF_A = (1.0, 0.0047, 0.0, 1e-5)
CSF_RG = (1.0, 0.0053, 0.0, 1e-5)
CSF_BY = (34.1, 0.04, 13.5, 0.025)
CSF_BMAX = 0.04      # the largest b: every kernel's radius
FEATURE_W = 0.082    # degrees

# linear sRGB to XYZ (D65) and back
M_XYZ = ((10135552 / 24577794, 8788810 / 24577794, 4435075 / 24577794),
         (2613072 / 12288897, 8788810 / 12288897, 887015 / 12288897),
         (1425312 / 73733382, 8788810 / 73733382, 70074185 / 73733382))
M_RGB = ((3.241003275, -1.537398934, -0.498615861),
         (-0.969224334, 1.875930071, 0.041554224),
         (0.055639423, -0.204011202, 1.057148933))
WHITE = tuple(sum(r) for r in M_XYZ)   # XYZ of linear (1, 1, 1)
INV_WHITE = tuple(1.0 / w for w in WHITE)
LAB_D = 6.0 / 29.0


def ppd_of(ppi, cm):
    """pixels a degree of a screen of ppi pixels an inch seen from cm"""
    return cm / (2.54 / ppi) * math.pi / 180.0


PPD_PHONE = ppd_of(PHONE_PPI, PHONE_CM)


# ------------------------------------------------------------ colour pieces

def srgb_lut():
    out = []
    for v in range(256):
        c = v / 255.0
        out.append(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4)
    return out


SRGB = srgb_lut()


def ycxcz_of(r, g, b):
    """linear RGB to (Y, Cx, Cz) and the luminance (Y + 16) / 116"""
    x = (M_XYZ[0][0] * r + M_XYZ[0][1] * g + M_XYZ[0][2] * b) * INV_WHITE[0]
    y = (M_XYZ[1][0] * r + M_XYZ[1][1] * g + M_XYZ[1][2] * b) * INV_WHITE[1]
    z = (M_XYZ[2][0] * r + M_XYZ[2][1] * g + M_XYZ[2][2] * b) * INV_WHITE[2]
    return 116.0 * y - 16.0, 500.0 * (x - y), 200.0 * (y - z), y


def lab_f(t):
    return t ** (1.0 / 3.0) if t > LAB_D ** 3 else t / (3.0 * LAB_D * LAB_D) + 4.0 / 29.0


def hunt_lab_of_ycxcz(Y, Cx, Cz):
    """filtered YCxCz back to linear RGB clamped to [0, 1], into CIELAB, the
    Hunt adjustment: (L, a', b')"""
    y = (Y + 16.0) / 116.0
    X, Yv, Z = (y + Cx / 500.0) * WHITE[0], y * WHITE[1], (y - Cz / 200.0) * WHITE[2]
    rgb = []
    for row in M_RGB:
        v = row[0] * X + row[1] * Yv + row[2] * Z
        rgb.append(0.0 if v < 0.0 else 1.0 if v > 1.0 else v)
    return hunt_lab_of_rgb(*rgb)


def hunt_lab_of_rgb(r, g, b):
    fx = lab_f((M_XYZ[0][0] * r + M_XYZ[0][1] * g + M_XYZ[0][2] * b) * INV_WHITE[0])
    fy = lab_f((M_XYZ[1][0] * r + M_XYZ[1][1] * g + M_XYZ[1][2] * b) * INV_WHITE[1])
    fz = lab_f((M_XYZ[2][0] * r + M_XYZ[2][1] * g + M_XYZ[2][2] * b) * INV_WHITE[2])
    L = 116.0 * fy - 16.0
    return L, 0.01 * L * 500.0 * (fx - fy), 0.01 * L * 200.0 * (fy - fz)


def hyab(p, q):
    return abs(p[0] - q[0]) + math.hypot(p[1] - q[1], p[2] - q[2])


CMAX = hyab(hunt_lab_of_rgb(0.0, 1.0, 0.0), hunt_lab_of_rgb(0.0, 0.0, 1.0)) ** QC


def redistribute(e):
    """HyAB ^ qc into [0, 1] (the paper's two lines)"""
    pc = PC * CMAX
    if e < pc:
        return PT / pc * e
    return PT + (e - pc) / (CMAX - pc) * (1.0 - PT)


def combine(lab_a, lab_b, feat_a, feat_b, sabotage=False, terms=False):
    """one pixel's FLIP from each picture's (L, a', b') and (edge strength,
    point strength); terms: (FLIP, the colour term, the feature term)"""
    c = redistribute(hyab(lab_a, lab_b) ** QC)
    df = max(abs(feat_a[0] - feat_b[0]), abs(feat_a[1] - feat_b[1]))
    f = (df if sabotage else df / math.sqrt(2.0)) ** QF
    return (c ** (1.0 - f), c, f) if terms else c ** (1.0 - f)


# ------------------------------------------------------------ the kernels

def kernels(ppd):
    """the 1-D weights: the colour filters' (each applied across and down:
    A, RG, BY1, BY2; BY is BY1's result plus BY2's) and the features' (h the
    Gaussian, f its first derivative, p its second, each normalised as the
    paper's 2-D kernel factors); their radii"""
    rc = int(math.ceil(3.0 * math.sqrt(CSF_BMAX / (2.0 * math.pi ** 2)) * ppd))
    xs = [k / ppd for k in range(-rc, rc + 1)]

    def gauss(b):
        return [math.exp(-math.pi ** 2 * x * x / b) for x in xs]

    def norm(w):
        s = sum(w)
        return [v / s for v in w]

    a1, b1, a2, b2 = CSF_BY
    g1, g2 = gauss(b1), gauss(b2)
    c1, c2 = a1 * math.sqrt(math.pi / b1), a2 * math.sqrt(math.pi / b2)
    s = c1 * sum(g1) ** 2 + c2 * sum(g2) ** 2  # the 2-D kernel's sum
    k = {"A": norm(gauss(CSF_A[1])), "RG": norm(gauss(CSF_RG[1])),
         "BY1": [v * math.sqrt(c1 / s) for v in g1],
         "BY2": [v * math.sqrt(c2 / s) for v in g2]}
    sd = 0.5 * FEATURE_W * ppd
    rf = int(math.ceil(3.0 * sd))
    e = [math.exp(-(i * i) / (2.0 * sd * sd)) for i in range(-rf, rf + 1)]

    def pos_neg(w):
        pos = sum(v for v in w if v > 0)
        neg = -sum(v for v in w if v < 0)
        return [v / neg if v < 0 else v / pos for v in w]

    k["h"] = norm(e)
    k["f"] = pos_neg([-i * v for i, v in zip(range(-rf, rf + 1), e)])
    k["p"] = pos_neg([(i * i / (sd * sd) - 1.0) * v for i, v in zip(range(-rf, rf + 1), e)])
    return k, rc, rf


# horizontal passes (filter, the channel it reads) and vertical ones (output,
# the horizontal result it reads, the filter down)
H_PASSES = (("A", 0, "A"), ("RG", 1, "RG"), ("BY1", 2, "BY1"), ("BY2", 2, "BY2"),
            ("h", 3, "h"), ("f", 3, "f"), ("p", 3, "p"))
V_PASSES = (("A", "A", "A"), ("RG", "RG", "RG"), ("BY1", "BY1", "BY1"), ("BY2", "BY2", "BY2"),
            ("ex", "f", "h"), ("ey", "h", "f"), ("px", "p", "h"), ("py", "h", "p"))


class Picture:
    """a picture's rows as YCxCz and luminance, made on demand"""

    def __init__(self, w, h, bpp, rows):
        self.w, self.h, self.bpp, self.rows = w, h, bpp, rows

    def row(self, y):
        raw, bpp = self.rows[y], self.bpp
        ch = ([], [], [], [])
        for x in range(self.w):
            i = x * bpp
            v = ycxcz_of(SRGB[raw[i]], SRGB[raw[i + 1]], SRGB[raw[i + 2]])
            for c in range(4):
                ch[c].append(v[c])
        return ch


# ------------------------------------------------------------ python engine

def features_of(v, x):
    return (math.hypot(v["ex"][x], v["ey"][x]), math.hypot(v["px"][x], v["py"][x]))


def lab_of(v, x):
    return hunt_lab_of_ycxcz(v["A"][x], v["RG"][x], v["BY1"][x] + v["BY2"][x])


def run_python(pa, pb, ppd, xs, ys, sabotage=False, terms=False):
    """FLIP at the columns xs of the rows ys (ascending); a list of rows
    (terms: each pixel's (FLIP, colour term, feature term))"""
    k, rc, rf = kernels(ppd)
    R = max(rc, rf)
    w, h = pa.w, pa.h
    pics = (pa, pb)
    caches = ({}, {})

    def hrow(pi, y):
        c = caches[pi]
        if y not in c:
            ch = pics[pi].row(y)
            out = {}
            for name, src, kn in H_PASSES:
                wts = k[kn]
                r = (len(wts) - 1) // 2
                row = ch[src]
                pad = [row[0]] * r + row + [row[-1]] * r
                n = len(wts)
                out[name] = [sum(map(mul, wts, pad[x:x + n])) for x in xs]
            c[y] = out
        return c[y]

    result = []
    for y in ys:
        for c in caches:
            for old in [yy for yy in c if yy < y - R]:
                del c[old]
        vals = ([], [])
        for pi in (0, 1):
            v = {}
            for name, src, kn in V_PASSES:
                wts = k[kn]
                r = (len(wts) - 1) // 2
                col_rows = [hrow(pi, min(h - 1, max(0, y + d)))[src] for d in range(-r, r + 1)]
                v[name] = [sum(map(mul, wts, col)) for col in zip(*col_rows)]
            vals[pi].append(v)
        va, vb = vals[0][0], vals[1][0]
        result.append([combine(lab_of(va, i), lab_of(vb, i), features_of(va, i),
                               features_of(vb, i), sabotage, terms) for i in range(len(xs))])
    del w
    return result


# ------------------------------------------------------------ numpy engine

def run_numpy(pa, pb, ppd, xs, ys, sabotage=False):
    """the same arithmetic on arrays, in bands of BAND output rows"""
    import numpy as np
    k, rc, rf = kernels(ppd)
    R = max(rc, rf)
    w, h = pa.w, pa.h
    lut = np.array(SRGB)
    M = np.array(M_XYZ)
    Mi = np.array(M_RGB)
    inv_w = np.array(INV_WHITE)
    white = np.array(WHITE)
    xs_a = np.array(xs)

    def ycx(pic, y0, y1):
        raw = np.frombuffer(b"".join(pic.rows[y] for y in range(y0, y1)), dtype=np.uint8)
        raw = raw.reshape(y1 - y0, w, pic.bpp)[:, :, :3]
        lin = lut[raw]
        xyz = np.einsum("ij,hwj->hwi", M, lin) * inv_w
        return (116.0 * xyz[..., 1] - 16.0, 500.0 * (xyz[..., 0] - xyz[..., 1]),
                200.0 * (xyz[..., 1] - xyz[..., 2]), xyz[..., 1])

    def lab_f_np(t):
        return np.where(t > LAB_D ** 3, np.cbrt(np.maximum(t, 0.0)),
                        t / (3.0 * LAB_D * LAB_D) + 4.0 / 29.0)

    def hunt_lab(Y, Cx, Cz):
        yy = (Y + 16.0) / 116.0
        xyz = np.stack(((yy + Cx / 500.0) * white[0], yy * white[1],
                        (yy - Cz / 200.0) * white[2]), axis=-1)
        rgb = np.clip(np.einsum("ij,...j->...i", Mi, xyz), 0.0, 1.0)
        t = np.einsum("ij,...j->...i", M, rgb) * inv_w
        f = lab_f_np(t)
        L = 116.0 * f[..., 1] - 16.0
        return L, 0.01 * L * 500.0 * (f[..., 0] - f[..., 1]), 0.01 * L * 200.0 * (f[..., 1] -
                                                                                   f[..., 2])

    out = []
    ys = list(ys)
    for b0 in range(0, len(ys), BAND):
        band = ys[b0:b0 + BAND]
        lo, hi = max(0, band[0] - R), min(h, band[-1] + R + 1)
        vals = []
        for pic in (pa, pb):
            ch = ycx(pic, lo, hi)
            hres = {}
            for name, src, kn in H_PASSES:
                wts = k[kn]
                r = (len(wts) - 1) // 2
                acc = np.zeros((hi - lo, len(xs)))
                for j, wt in enumerate(wts):
                    acc += wt * ch[src][:, np.clip(xs_a + j - r, 0, w - 1)]
                hres[name] = acc
            v = {}
            for name, src, kn in V_PASSES:
                wts = k[kn]
                r = (len(wts) - 1) // 2
                acc = np.zeros((len(band), len(xs)))
                for j, wt in enumerate(wts):
                    rows = np.clip(np.array(band) + j - r, 0, h - 1) - lo
                    acc += wt * hres[src][rows]
                v[name] = acc
            vals.append((hunt_lab(v["A"], v["RG"], v["BY1"] + v["BY2"]),
                         np.hypot(v["ex"], v["ey"]), np.hypot(v["px"], v["py"])))
        (la, ea, qa), (lb, eb, qb) = vals
        dh = np.abs(la[0] - lb[0]) + np.hypot(la[1] - lb[1], la[2] - lb[2])
        e = dh ** QC
        pc = PC * CMAX
        c = np.where(e < pc, PT / pc * e, PT + (e - pc) / (CMAX - pc) * (1.0 - PT))
        df = np.maximum(np.abs(ea - eb), np.abs(qa - qb))
        f = (df if sabotage else df / math.sqrt(2.0)) ** QF
        out.extend((c ** (1.0 - f)).tolist())
    return out


def have_numpy():
    try:
        import numpy  # noqa: F401
        return True
    except ImportError:
        return False


# ------------------------------------------------------------ statistics

def stats(values, over):
    """mean, weighted median, 99th percentile (nearest rank), max, count over"""
    v = sorted(values)
    n = len(v)
    if n == 0:
        return {"n": 0, "mean": 0.0, "wmedian": 0.0, "p99": 0.0, "max": 0.0, "over": 0}
    total = sum(v)
    wm = 0.0
    if total > 0:
        acc = 0.0
        for x in v:
            acc += x
            if acc >= total / 2.0:
                wm = x
                break
    return {"n": n, "mean": total / n, "wmedian": wm,
            "p99": v[max(0, int(math.ceil(0.99 * n)) - 1)], "max": v[-1],
            "over": sum(1 for x in v if x > over)}


def write_grey_png(path, rows):
    h, w = len(rows), len(rows[0]) if rows else 0
    raw = b"".join(b"\0" + bytes(max(0, min(255, int(round(x * 255.0)))) for x in r)
                   for r in rows)

    def chunk(kind, data):
        c = struct.pack(">I", len(data)) + kind + data
        return c + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 0, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def measure(pa, pb, ppd, crop=None, step=1, engine="auto", sabotage=False):
    x0, y0, cw, ch = crop if crop else (0, 0, pa.w, pa.h)
    xs = list(range(x0, x0 + cw, step))
    ys = list(range(y0, y0 + ch, step))
    use = engine
    if engine == "auto":
        use = "numpy" if have_numpy() else "python"
    fn = run_numpy if use == "numpy" else run_python
    return fn(pa, pb, ppd, xs, ys, sabotage), use


# ------------------------------------------------------------ self-check

def uniform(w, h, rgb):
    return Picture(w, h, 3, [bytes(rgb) * w for _ in range(h)])


def hand_uniform(c1, c2):
    """FLIP of two uniform grey pictures from the formulas alone (HAND): no
    filter changes a uniform picture, no edge or point: the colour term"""
    l1 = hunt_lab_of_rgb(SRGB[c1], SRGB[c1], SRGB[c1])
    l2 = hunt_lab_of_rgb(SRGB[c2], SRGB[c2], SRGB[c2])
    return redistribute(abs(l1[0] - l2[0]) ** QC)


# the hand values (docs/port/PICTURE_GATE.md, "The measure"), worked from the
# paper's formulas: a grey's a and b are 0, so HyAB is |L1 - L2|.  Black L 0,
# white L 100; grey 128 (linear 0.215861) L 53.5850, grey 132 (linear
# 0.230740) L 55.1485.  CMAX: linear green's Hunt-adjusted Lab (87.7362,
# -75.6099, 72.9812), linear blue's (32.2982, 25.5781, -34.8364): HyAB
# 55.4380 + 147.8636 = 203.3017, ^0.7 = 41.2761; 0.4 x CMAX = 16.5104.
# Black / white: 100 ^ 0.7 = 25.1189 >= 16.5104: 0.95 + (25.1189 - 16.5104) /
# (41.2761 - 16.5104) x 0.05 = 0.96738.  128 / 132: 1.5635 ^ 0.7 = 1.3673 <
# 16.5104: 0.95 / 16.5104 x 1.3673 = 0.07867
HAND = {"black/white": 0.96738, "128/132": 0.07867, "cmax": 41.2761}
HAND_TOL = 5e-5


def selftest(sabotage):
    bad = []

    def ok(cond, what):
        print("png_flip selftest: %s: %s" % (what, "as expected" if cond else "NOT as expected"))
        if not cond:
            bad.append(what)

    ppd = PPD_PHONE
    ok(abs(ppd - 110.70) < 0.01, "537 ppi at 30 cm is %.2f pixels a degree" % ppd)
    ok(abs(CMAX - HAND["cmax"]) < 1e-3, "the largest colour distance %.4f (hand %.4f)"
       % (CMAX, HAND["cmax"]))
    w, h = 40, 34
    import random
    rnd = random.Random(1234)
    noise = Picture(w, h, 3, [bytes(rnd.randrange(256) for _ in range(w * 3)) for _ in range(h)])
    eng = ("python", "numpy") if have_numpy() else ("python",)
    xs, ys = list(range(0, w, 3)), list(range(0, h, 3))
    for e in eng:
        fn = run_numpy if e == "numpy" else run_python
        v = fn(noise, noise, ppd, xs, ys, sabotage)
        ok(max(max(r) for r in v) == 0.0, "%s: identical pictures give 0" % e)
        for name, (c1, c2) in (("black/white", (0, 255)), ("128/132", (128, 132))):
            got = fn(uniform(w, h, (c1,) * 3), uniform(w, h, (c2,) * 3), ppd, [0, 20, 39],
                     [0, 17, 33], sabotage)
            flat = [x for r in got for x in r]
            hand = hand_uniform(c1, c2)
            ok(abs(hand - HAND[name]) < HAND_TOL and
               all(abs(x - HAND[name]) < HAND_TOL for x in flat),
               "%s: %s uniform pictures give %.5f everywhere (hand %.5f)"
               % (e, name, flat[0], HAND[name]))
    # a step: left half grey 100, right half 156, against uniform grey 100.
    # The step's last dark pixel x = w/2 - 1: across, the edge kernel meets
    # the bright side at offsets 1 .. r, so the stepped picture's edge
    # strength is |dy x (the sum of f's weights at offsets >= 1)| (down, the
    # column is constant and f sums to 0: nothing), its point strength the
    # same with p's weights; the uniform picture's both 0.  The feature term
    # by hand is (max of the two / sqrt 2) ^ 0.5, and FLIP the colour term to
    # the power 1 - it.  Far left the pictures agree (0); far right the
    # colour term alone.
    step_rows = [bytes((100,) * 3 * (w // 2) + (156,) * 3 * (w - w // 2)) for _ in range(h)]
    stepped = Picture(w, h, 3, step_rows)
    flat100 = uniform(w, h, (100, 100, 100))
    got = run_python(stepped, flat100, ppd, [0, w // 2 - 1, w - 1], [h // 2], sabotage,
                     terms=True)[0]
    k, _, _ = kernels(ppd)
    dy = ycxcz_of(*(SRGB[156],) * 3)[3] - ycxcz_of(*(SRGB[100],) * 3)[3]
    r = (len(k["f"]) - 1) // 2
    edge = abs(dy * sum(k["f"][r + 1:]))
    point = abs(dy * sum(k["p"][r + 1:]))
    f_hand = (max(edge, point) / math.sqrt(2.0)) ** QF
    ok(got[0][0] < 1e-9, "step: far left the pictures agree (%.2g)" % got[0][0])
    ok(abs(got[2][0] - hand_uniform(100, 156)) < 1e-3 and got[2][2] < 1e-9,
       "step: far right the colour term alone, %.4f (hand %.4f)"
       % (got[2][0], hand_uniform(100, 156)))
    ok(abs(got[1][2] - f_hand) < 1e-9,
       "step: at the step the feature term %.6f (hand %.6f from the kernel's weights)"
       % (got[1][2], f_hand))
    ok(abs(got[1][0] - got[1][1] ** (1.0 - got[1][2])) < 1e-12 and got[1][0] > got[1][1],
       "step: FLIP %.4f is the colour term %.4f to the power 1 - the feature term"
       % (got[1][0], got[1][1]))
    if have_numpy():
        a = run_python(noise, uniform(w, h, (90, 120, 200)), ppd, xs, ys)
        b = run_numpy(noise, uniform(w, h, (90, 120, 200)), ppd, xs, ys)
        d = max(abs(p - q) for ra, rb in zip(a, b) for p, q in zip(ra, rb))
        ok(d <= TOLERANCE, "the engines agree within %g (%.3g)" % (TOLERANCE, d))
    else:
        print("png_flip selftest: numpy does not import: the engines' agreement not checked")
    return 1 if bad else 0


# ------------------------------------------------------------ main

def parse_ints(text, n):
    parts = text.split(",")
    if len(parts) != n or not all(p.strip().isdigit() for p in parts):
        raise ValueError(text)
    return tuple(int(p) for p in parts)


def main(argv):
    if len(argv) >= 2 and argv[1] == "--selftest":
        return selftest(len(argv) > 2 and argv[2] == "sabotage")
    args, files = {}, []
    i = 1
    takes = {"--ppd", "--ppi", "--distance-cm", "--crop", "--step", "--over", "--map", "--engine"}
    while i < len(argv):
        a = argv[i]
        if a in takes and i + 1 < len(argv):
            args[a] = argv[i + 1]
            i += 2
        elif a == "--json":
            args[a] = True
            i += 1
        elif a.startswith("--"):
            sys.stderr.write(__doc__)
            return 2
        else:
            files.append(a)
            i += 1
    try:
        if "--ppd" in args:
            ppd = float(args["--ppd"])
        elif "--ppi" in args or "--distance-cm" in args:
            ppd = ppd_of(float(args.get("--ppi", PHONE_PPI)),
                         float(args.get("--distance-cm", PHONE_CM)))
        else:
            ppd = PPD_PHONE
        step = int(args.get("--step", "1"))
        over = float(args.get("--over", OVER))
        crop = parse_ints(args["--crop"], 4) if "--crop" in args else None
        engine = args.get("--engine", "auto")
        if ppd <= 0 or step < 1 or engine not in ("auto", "python", "numpy"):
            raise ValueError("range")
    except ValueError:
        sys.stderr.write(__doc__)
        return 2
    if not files and ("--ppi" in args or "--distance-cm" in args):
        print("png_flip: %.2f pixels a degree (%.0f pixels an inch at %.1f cm)"
              % (ppd, float(args.get("--ppi", PHONE_PPI)),
                 float(args.get("--distance-cm", PHONE_CM))))
        return 0
    if len(files) != 2:
        sys.stderr.write(__doc__)
        return 2
    if engine == "numpy" and not have_numpy():
        print("png_flip: --engine numpy: numpy does not import", file=sys.stderr)
        return 2
    wa, ha, ba, ra = load_png(files[0])
    wb, hb, bb, rb = load_png(files[1])
    if (wa, ha) != (wb, hb):
        print("png_flip: the sizes differ: %dx%d and %dx%d" % (wa, ha, wb, hb))
        return 1
    if crop and (crop[2] < 1 or crop[3] < 1 or crop[0] + crop[2] > wa or crop[1] + crop[3] > ha):
        print("png_flip: --crop %s is not inside %dx%d" % (args["--crop"], wa, ha),
              file=sys.stderr)
        return 2
    rows, used = measure(Picture(wa, ha, ba, ra), Picture(wb, hb, bb, rb), ppd, crop, step,
                         engine)
    s = stats([x for r in rows for x in r], over)
    if "--map" in args:
        write_grey_png(args["--map"], rows)
    where = "crop %d,%d %dx%d" % crop if crop else "whole"
    d = dict(s, width=wa, height=ha, where=where, step=step, ppd=ppd, engine=used, over_t=over)
    if args.get("--json"):
        print(json.dumps(d, sort_keys=True))
    else:
        print("png_flip: %dx%d (%s, step %d) at %.2f pixels a degree (%s): mean %.4f, weighted "
              "median %.4f, 99th percentile %.4f, max %.4f; %d of %d pixels (%.3f %%) over %g"
              % (wa, ha, where, step, ppd, used, s["mean"], s["wmedian"], s["p99"], s["max"],
                 s["over"], s["n"], 100.0 * s["over"] / s["n"] if s["n"] else 0.0, over))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

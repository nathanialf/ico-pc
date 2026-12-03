#!/usr/bin/python3
"""crack_late_model.py FILLDIR NOFILLDIR RX RY: the crack fill drawn after lists 4-6 modelled
on two pass dumps of one frame with lists 7-12 turned into NOPs (rd_replay_tool --nop), the
fill drawn before the fog (FILLDIR, the build before v0.9.8's change) and not drawn (NOFILLDIR).

NOFILLDIR's SCENE is the late variant's picture before its fill exactly (the late fill draws
nothing before list 7).  The cracks C are the texels whose bytes differ between the two (the
fill's own texels and any texel of lists 4-6 whose Z test or blend changed over a filled
texel).  The late fill gives a crack its nearer end's colour from NOFILLDIR; the end is the
first non-crack texel within the reach along the row or the column.  Which end the shader
picks needs the depth, which the dumps do not hold, so for each crack the model takes every
candidate end: 'likely' is the end whose colour is nearest the early fill's (the end the early
fill copied: its colour differs from the crack's only by the fog's dither cell and lists 4-6),
'worst' the farthest candidate.  Prints the crack count, its share of SCENE and, per estimate,
the largest channel difference and the histogram |d| = 0, 1, 2, 3-7, 8+."""
import sys
import numpy as np
from PIL import Image

fa, fb, rx, ry = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
A = np.asarray(Image.open(fa + "/SCENE.png").convert("RGBA")).astype(np.int32)
B = np.asarray(Image.open(fb + "/SCENE.png").convert("RGBA")).astype(np.int32)
if A.shape != B.shape:
    print("size %s vs %s" % (A.shape, B.shape)); sys.exit(1)
h, w = A.shape[0], A.shape[1]
C = (A != B).any(axis=2)
ys, xs = np.nonzero(C)
likely, worst, none = [], [], 0
for y, x in zip(ys, xs):
    cand = []
    for dx, dy, r in ((-1, 0, rx), (1, 0, rx), (0, -1, ry), (0, 1, ry)):
        for k in range(1, r + 1):
            qx, qy = x + dx * k, y + dy * k
            if qx < 0 or qy < 0 or qx >= w or qy >= h:
                break
            if not C[qy, qx]:
                cand.append(int(np.abs(A[y, x] - B[qy, qx]).max()))
                break
    if not cand:
        none += 1
        continue
    likely.append(min(cand))
    worst.append(max(cand))

def hist(v):
    v = np.array(v, dtype=np.int32)
    if v.size == 0:
        return "none"
    return "max %d, |d|=0:%d 1:%d 2:%d 3-7:%d 8+:%d" % (
        v.max(), (v == 0).sum(), (v == 1).sum(), (v == 2).sum(), ((v >= 3) & (v <= 7)).sum(),
        (v >= 8).sum())

n = int(C.sum())
print("cracks %d of %d texels (%.4f%%), %d without a non-crack end in reach" %
      (n, h * w, 100.0 * n / (h * w), none))
print("  likely end: " + hist(likely))
print("  worst end:  " + hist(worst))

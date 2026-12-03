"""Local comb spacing along x: the column profile (rows y0..y1, high-passed
over 17 px) autocorrelated in windows of 96 px stepped 48; prints the first
autocorrelation peak above 0.3 (the local spacing) and the profile's local
std. usage: local.py PNG y0 y1"""
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert('L'); W, H = im.size; px = im.load()
y0, y1 = int(sys.argv[2]), int(sys.argv[3])
p = [0.0] * W
for y in range(y0, y1):
    row = [px[x, y] for x in range(W)]
    pre = [0]
    for v in row: pre.append(pre[-1] + v)
    for i in range(W):
        a, b = max(0, i - 8), min(W, i + 9)
        p[i] += row[i] - (pre[b] - pre[a]) / (b - a)
p = [v / (y1 - y0) for v in p]
win = int(sys.argv[4]) if len(sys.argv) > 4 else 96
for x0 in range(0, W - win, win // 2):
    q = p[x0:x0 + win]; m = sum(q) / win; q = [v - m for v in q]
    var = sum(v * v for v in q) / win
    ac = [sum(q[i] * q[i + L] for i in range(win - L)) / ((win - L) * var + 1e-12) for L in range(win // 2)]
    pk = [L for L in range(2, win // 2 - 1) if ac[L] > ac[L - 1] and ac[L] >= ac[L + 1] and ac[L] > 0.3]
    print('x %4d..%4d (frac %.3f..%.3f): std %.2f, spacing %s' % (x0, x0 + win, x0 / W, (x0 + win) / W, var ** .5,
          ' '.join('%d(%.2f)' % (L, ac[L]) for L in pk[:3]) or '-'))
